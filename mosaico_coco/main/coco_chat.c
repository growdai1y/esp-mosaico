#include "coco_chat.h"
#include "coco_settings.h"
#include "coco_sim_storage.h"
#include "sdkconfig.h"
#include <inttypes.h>

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"

#define CHAT_RESPONSE_LIMIT (3 * 1024 * 1024)
#define CHAT_DATE_MIN 1704067200
#define CHAT_POLL_INTERVAL_SECONDS 15
#define HOME_POLL_INTERVAL_SECONDS 30
#define CHAT_HISTORY_VERSION 2
enum { CHAT_VIEW_CHANGED = 1, CHAT_SAVE_NEEDED = 2 };

typedef struct {
    unsigned count;
    size_t text_bytes;
    coco_chat_message_t items[COCO_CHAT_CAPACITY];
} chat_history_t;

typedef struct {
    uint64_t account;
    int64_t offset;
    int64_t updated_at;
    uint32_t version;
    uint32_t count;
} stored_header_t;

typedef struct {
    int64_t date;
    uint16_t bytes;
    uint8_t flags;
    uint8_t reserved[5];
} stored_message_t;

typedef struct {
    uint64_t account;
    int64_t offset;
    uint32_t count;
    coco_chat_message_t items[16];
} legacy_history_t;

#define CHAT_STORAGE_LIMIT (sizeof(stored_header_t) + COCO_CHAT_CAPACITY * sizeof(stored_message_t) + COCO_CHAT_HISTORY_TEXT_LIMIT)
_Static_assert(CHAT_STORAGE_LIMIT <= 10240, "History must fit alongside the existing Coco state");

static const char *TAG = "coco_chat";
static coco_telegram_settings_t telegram_settings;
static int64_t contact;
static uint64_t account;
static int64_t received_offset, saved_offset;
static time_t last_update;
static bool history_dirty;
static uint8_t *storage_buffer;
#if !CONFIG_COCO_SIM_CONSOLE
static nvs_handle_t storage;
#endif
static SemaphoreHandle_t history_lock;
static TaskHandle_t polling;
static chat_history_t *history;
static atomic_bool chat_open, configured;
static atomic_uint revision, unread;
static time_t yesterday(void);

static bool within_window(time_t date, time_t minimum)
{
    return minimum >= CHAT_DATE_MIN && date >= minimum && date < minimum + 2 * 86400;
}

static void update_unread_locked(void)
{
    unsigned total = 0;
    time_t minimum = yesterday();
    for (unsigned i = 0; i < history->count; ++i) {
        total += history->items[i].unread && within_window(history->items[i].date, minimum);
    }
    atomic_store(&unread, total);
}

static void publish_locked(void)
{
    update_unread_locked();
    atomic_fetch_add(&revision, 1);
}

static time_t yesterday(void)
{
    const time_t day = 86400, kst = 9 * 3600;
    time_t now = time(NULL) + kst;
    return now - now % day - day - kst;
}

static void remove_oldest(void)
{
    history->text_bytes -= strlen(history->items[0].text);
    --history->count;
    memmove(history->items, history->items + 1, history->count * sizeof(history->items[0]));
}

static bool prune_locked(void)
{
    time_t minimum = yesterday();
    if (minimum < CHAT_DATE_MIN) return false;
    unsigned before = history->count;
    while (history->count && history->items[0].date < minimum) remove_oldest();
    while (history->count && history->items[history->count - 1].date >= minimum + 2 * 86400) {
        history->text_bytes -= strlen(history->items[--history->count].text);
    }
    if (history->count == before) return false;
    history_dirty = true;
    return true;
}

static bool append_locked(const char *text, time_t date, bool outgoing, bool is_unread)
{
    size_t size = strlen(text);
    if (size > COCO_CHAT_TEXT_BYTES) {
        size = COCO_CHAT_TEXT_BYTES;
        while (((unsigned char)text[size] & 0xc0) == 0x80) --size;
    }
    while (history->count == COCO_CHAT_CAPACITY ||
           history->text_bytes + size > COCO_CHAT_HISTORY_TEXT_LIMIT) {
        if (date < history->items[0].date) return false;
        remove_oldest();
    }
    unsigned index = history->count;
    while (index && date < history->items[index - 1].date) {
        history->items[index] = history->items[index - 1];
        --index;
    }
    coco_chat_message_t *entry = &history->items[index];
    *entry = (coco_chat_message_t){.date = date, .outgoing = outgoing, .unread = is_unread};
    memcpy(entry->text, text, size);
    history->text_bytes += size;
    ++history->count;
    history_dirty = true;
    return true;
}

static bool save_locked(void)
{
    if (!history_dirty) return true;
    const stored_header_t header = {
        .account = account, .offset = received_offset, .updated_at = last_update,
        .version = CHAT_HISTORY_VERSION, .count = history->count,
    };
    memcpy(storage_buffer, &header, sizeof(header));
    size_t size = sizeof(header);
    for (unsigned i = 0; i < history->count; ++i) {
        const coco_chat_message_t *item = &history->items[i];
        const stored_message_t record = {
            .date = item->date, .bytes = strlen(item->text),
            .flags = (item->outgoing ? 1 : 0) | (item->unread ? 2 : 0),
        };
        memcpy(storage_buffer + size, &record, sizeof(record));
        size += sizeof(record);
        memcpy(storage_buffer + size, item->text, record.bytes);
        size += record.bytes;
    }
#if CONFIG_COCO_SIM_CONSOLE
    char scope[17];
    snprintf(scope, sizeof(scope), "%016" PRIx64, account);
    bool saved = coco_sim_storage_write("chat-history", scope, storage_buffer, size);
#else
    bool saved = nvs_set_blob(storage, "chat_v2", storage_buffer, size) == ESP_OK &&
                 nvs_commit(storage) == ESP_OK;
#endif
    if (saved) {
        saved_offset = received_offset;
        history_dirty = false;
    } else ESP_LOGW(TAG, "Could not save chat history");
    return saved;
}

static bool load_current(size_t size)
{
    stored_header_t header;
    if (size < sizeof(header) || size > CHAT_STORAGE_LIMIT) return false;
    memcpy(&header, storage_buffer, sizeof(header));
    if (header.account != account || header.version != CHAT_HISTORY_VERSION ||
        header.count > COCO_CHAT_CAPACITY || header.offset < 0) return false;
    size_t cursor = sizeof(header);
    for (unsigned i = 0; i < header.count; ++i) {
        stored_message_t record;
        if (size - cursor < sizeof(record)) return false;
        memcpy(&record, storage_buffer + cursor, sizeof(record));
        cursor += sizeof(record);
        if (!record.bytes || record.bytes > COCO_CHAT_TEXT_BYTES || record.bytes > size - cursor ||
            history->text_bytes + record.bytes > COCO_CHAT_HISTORY_TEXT_LIMIT ||
            record.flags > 3 || memchr(storage_buffer + cursor, 0, record.bytes)) return false;
        char text[COCO_CHAT_TEXT_BYTES + 1];
        memcpy(text, storage_buffer + cursor, record.bytes);
        text[record.bytes] = 0;
        append_locked(text, record.date, record.flags & 1, record.flags & 2);
        cursor += record.bytes;
    }
    if (cursor != size) return false;
    received_offset = saved_offset = header.offset;
    last_update = header.updated_at;
    history_dirty = false;
    return true;
}

static void restore_history(void)
{
    size_t size = sizeof(legacy_history_t);
#if CONFIG_COCO_SIM_CONSOLE
    char scope[17];
    snprintf(scope, sizeof(scope), "%016" PRIx64, account);
    bool loaded = coco_sim_storage_read("chat-history", scope, storage_buffer, size, &size);
#else
    bool loaded = nvs_get_blob(storage, "chat_v2", storage_buffer, &size) == ESP_OK;
    if (!loaded) {
        size = sizeof(legacy_history_t);
        loaded = nvs_get_blob(storage, "history_v1", storage_buffer, &size) == ESP_OK;
    }
#endif
    if (!loaded) return;
    if (load_current(size)) return;
    history->count = history->text_bytes = 0;
    history_dirty = false;
    if (size != sizeof(legacy_history_t)) return;
    const legacy_history_t *legacy = (const legacy_history_t *)storage_buffer;
    if (legacy->account != account || legacy->offset < 0 || legacy->count > 16) return;
    for (unsigned i = 0; i < legacy->count; ++i) {
        const coco_chat_message_t *item = &legacy->items[i];
        if (!memchr(item->text, 0, sizeof(item->text)) || !item->text[0]) continue;
        append_locked(item->text, item->date, item->outgoing, item->unread);
        if (item->date > last_update) last_update = item->date;
    }
    received_offset = saved_offset = legacy->offset;
    history_dirty = true;
}

static int64_t number(const cJSON *object, const char *name)
{
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(object, name);
    return cJSON_IsNumber(value) && value->valuedouble >= 0 &&
           value->valuedouble <= 4503599627370496.0 ? (int64_t)value->valuedouble : -1;
}

static cJSON *telegram(const char *method, const char *body, int *status)
{
    char url[200];
    snprintf(url, sizeof(url), "https://api.telegram.org/bot%s/%s", telegram_settings.bot_token, method);
    const esp_http_client_config_t config = {
        .url = url, .method = HTTP_METHOD_POST, .timeout_ms = 20000,
        .crt_bundle_attach = esp_crt_bundle_attach, .disable_auto_redirect = true,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    mbedtls_platform_zeroize(url, sizeof(url));
    char *buffer = NULL;
    cJSON *root = NULL;
    *status = 0;
    if (!http) goto done;
    if (esp_http_client_set_header(http, "Content-Type", "application/json") != ESP_OK ||
        esp_http_client_open(http, strlen(body)) != ESP_OK) goto done;
    size_t sent = 0, total = strlen(body);
    while (sent < total) {
        int written = esp_http_client_write(http, body + sent, total - sent);
        if (written <= 0) goto done;
        sent += written;
    }
    int64_t length = esp_http_client_fetch_headers(http);
    *status = esp_http_client_get_status_code(http);
    if (*status != 200 || length < 0 || length > CHAT_RESPONSE_LIMIT) goto done;
    size_t capacity = length > 0 ? (size_t)length : CHAT_RESPONSE_LIMIT;
    buffer = heap_caps_malloc(capacity + 1, MALLOC_CAP_SPIRAM);
    if (!buffer) goto done;
    int read = esp_http_client_read_response(http, buffer, capacity);
    if (read >= 0 && esp_http_client_is_complete_data_received(http)) {
        buffer[read] = 0;
        root = cJSON_Parse(buffer);
        if (!cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(root, "ok"))) {
            cJSON_Delete(root);
            root = NULL;
        }
    }
done:
    if (http) esp_http_client_cleanup(http);
    free(buffer);
    return root;
}

#if CONFIG_COCO_SIM_CONSOLE
static uint64_t simulator_poll_time(void)
{
    uint64_t milliseconds;
    size_t bytes = 0;
    if (coco_sim_storage_read("clock", "device", &milliseconds, sizeof(milliseconds), &bytes) &&
        bytes == sizeof(milliseconds)) return milliseconds;
    return 0;
}
#endif

typedef struct {
    TickType_t ticks;
#if CONFIG_COCO_SIM_CONSOLE
    uint64_t host_ms;
#endif
} poll_start_t;

static poll_start_t poll_start(void)
{
    poll_start_t start = {.ticks = xTaskGetTickCount()};
#if CONFIG_COCO_SIM_CONSOLE
    start.host_ms = simulator_poll_time();
#endif
    return start;
}

static void wait_for_poll(unsigned seconds, poll_start_t start)
{
    while (true) {
        TickType_t interval = pdMS_TO_TICKS(seconds * 1000);
        TickType_t elapsed = xTaskGetTickCount() - start.ticks;
        if (elapsed >= interval) return;
        TickType_t remaining = interval - elapsed;
#if CONFIG_COCO_SIM_CONSOLE
        // An emulated second often takes several real seconds on the PC.
        if (start.host_ms) {
            uint64_t now = simulator_poll_time();
            if (now >= start.host_ms && now - start.host_ms >= seconds * 1000ULL) return;
            TickType_t sample_interval = pdMS_TO_TICKS(500);
            if (remaining > sample_interval) remaining = sample_interval;
        }
#endif
        uint32_t events;
        if (xTaskNotifyWait(0, UINT32_MAX, &events, remaining) != pdTRUE) continue;
        if (events & CHAT_SAVE_NEEDED) {
            xSemaphoreTake(history_lock, portMAX_DELAY);
            save_locked();
            xSemaphoreGive(history_lock);
        }
        if (events & CHAT_VIEW_CHANGED) {
            if (atomic_load(&chat_open)) return;
            start = poll_start();
            seconds = HOME_POLL_INTERVAL_SECONDS;
        }
    }
}

static void poll_task(void *unused)
{
    (void)unused;
    while (true) {
        poll_start_t start = poll_start();
        unsigned wait = 5;
        time_t now = time(NULL);
        if (now >= CHAT_DATE_MIN) {
            xSemaphoreTake(history_lock, portMAX_DELAY);
            if (prune_locked()) publish_locked();
            if (last_update && now - last_update >= 7 * 86400) {
                received_offset = 0;
                last_update = 0;
                history_dirty = true;
            }
            save_locked();
            int64_t offset = received_offset ? saved_offset : 0;
            xSemaphoreGive(history_lock);
            char request[100];
            snprintf(request, sizeof(request), "{\"offset\":%" PRId64 ",\"limit\":20,\"allowed_updates\":[\"message\"]}", offset);
            int status;
            cJSON *root = telegram("getUpdates", request, &status);
            const cJSON *results = cJSON_GetObjectItemCaseSensitive(root, "result");
            if (cJSON_IsArray(results)) {
                time_t minimum = yesterday();
                const cJSON *entry;
                unsigned received = 0;
                xSemaphoreTake(history_lock, portMAX_DELAY);
                cJSON_ArrayForEach(entry, results) {
                    int64_t id = number(entry, "update_id");
                    if (id <= 0 || id < received_offset) continue;
                    received_offset = id + 1;
                    last_update = now;
                    history_dirty = true;
                    const cJSON *message = cJSON_GetObjectItemCaseSensitive(entry, "message");
                    const cJSON *chat = cJSON_GetObjectItemCaseSensitive(message, "chat");
                    const cJSON *from = cJSON_GetObjectItemCaseSensitive(message, "from");
                    const cJSON *id_field = cJSON_GetObjectItemCaseSensitive(chat, "id");
                    const cJSON *type = cJSON_GetObjectItemCaseSensitive(chat, "type");
                    const cJSON *text = cJSON_GetObjectItemCaseSensitive(message, "text");
                    time_t date = number(message, "date");
                    if (!cJSON_IsNumber(id_field) || id_field->valuedouble != (double)contact ||
                        !cJSON_IsString(type) || !cJSON_IsString(text) || !text->valuestring[0] ||
                        !within_window(date, minimum)) continue;
                    int64_t sender = number(from, "id");
                    bool private_message = !strcmp(type->valuestring, "private") && sender == contact;
                    bool group_message = (!strcmp(type->valuestring, "group") || !strcmp(type->valuestring, "supergroup")) &&
                                         sender > 0 && cJSON_IsFalse(cJSON_GetObjectItemCaseSensitive(from, "is_bot"));
                    if (private_message || group_message) {
                        received += append_locked(text->valuestring, date, false, !atomic_load(&chat_open));
                    }
                }
                save_locked();
                if (received) publish_locked();
                else update_unread_locked();
                xSemaphoreGive(history_lock);
                ESP_LOGI(TAG, "Telegram poll complete (%u accepted)", received);
            } else {
                ESP_LOGW(TAG, "Telegram polling failed (HTTP %d)", status);
            }
            cJSON_Delete(root);
            wait = atomic_load(&chat_open) ? CHAT_POLL_INTERVAL_SECONDS : HOME_POLL_INTERVAL_SECONDS;
        }
        wait_for_poll(wait, start);
    }
}

void coco_chat_start(void)
{
    if (coco_settings_telegram_read(&telegram_settings) != ESP_OK) return;
    contact = strtoll(telegram_settings.chat_id, NULL, 10);

    history = heap_caps_calloc(1, sizeof(*history), MALLOC_CAP_SPIRAM);
    history_lock = xSemaphoreCreateMutex();
    storage_buffer = heap_caps_malloc(sizeof(legacy_history_t), MALLOC_CAP_SPIRAM);
    if (!history || !history_lock || !storage_buffer) return;
#if !CONFIG_COCO_SIM_CONSOLE
    if (nvs_open("coco_telegram", NVS_READWRITE, &storage) != ESP_OK) return;
#endif
    account = (uint64_t)contact ^ ((uint64_t)strtoull(telegram_settings.bot_token, NULL, 10) << 24);
    restore_history();
    prune_locked();
    publish_locked();
    if (xTaskCreate(poll_task, "coco_chat", 10000, NULL, 3, &polling) != pdPASS) polling = NULL;
    atomic_store(&configured, polling != NULL);
}

bool coco_chat_is_configured(void) { return atomic_load(&configured); }
const char *coco_chat_display_name(bool outgoing)
{
    if (!coco_chat_is_configured()) return outgoing ? "Coco" : "Telegram";
    return outgoing ? telegram_settings.mosaico_name : telegram_settings.telegram_name;
}
unsigned coco_chat_unread(void) { return atomic_load(&unread); }
uint32_t coco_chat_revision(void) { return atomic_load(&revision); }

void coco_chat_set_open(bool open)
{
    atomic_store(&chat_open, open);
    if (coco_chat_is_configured()) xTaskNotify(polling, CHAT_VIEW_CHANGED, eSetBits);
}

size_t coco_chat_snapshot(coco_chat_message_t *messages)
{
    if (!coco_chat_is_configured()) return 0;
    time_t minimum = yesterday();
    size_t count = 0;
    xSemaphoreTake(history_lock, portMAX_DELAY);
    bool changed = prune_locked();
    for (unsigned i = 0; i < history->count; ++i) {
        coco_chat_message_t *item = &history->items[i];
        if (within_window(item->date, minimum)) {
            if (item->unread) { item->unread = false; changed = true; }
            messages[count++] = *item;
        }
    }
    if (changed) { history_dirty = true; publish_locked(); }
    xSemaphoreGive(history_lock);
    if (changed) xTaskNotify(polling, CHAT_SAVE_NEEDED, eSetBits);
    return count;
}

esp_err_t coco_chat_clear(void)
{
    if (!coco_chat_is_configured()) return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(history_lock, portMAX_DELAY);
    unsigned count = history->count;
    size_t text_bytes = history->text_bytes;
    history->count = 0;
    history->text_bytes = 0;
    history_dirty = true;
    // Commit the empty history with the current Telegram offset so old messages stay cleared.
    bool saved = save_locked();
    if (saved) {
        mbedtls_platform_zeroize(history->items, count * sizeof(history->items[0]));
        publish_locked();
    } else {
        history->count = count;
        history->text_bytes = text_bytes;
    }
    xSemaphoreGive(history_lock);
    return saved ? ESP_OK : ESP_FAIL;
}

esp_err_t coco_chat_send(const char *text)
{
    if (!coco_chat_is_configured() || time(NULL) < CHAT_DATE_MIN) return ESP_ERR_INVALID_STATE;
    if (!text || !text[0] || strlen(text) > COCO_CHAT_TEXT_BYTES) return ESP_ERR_INVALID_ARG;
    cJSON *request = cJSON_CreateObject();
    if (!request || !cJSON_AddStringToObject(request, "chat_id", telegram_settings.chat_id) ||
        !cJSON_AddStringToObject(request, "text", text)) {
        cJSON_Delete(request);
        return ESP_ERR_NO_MEM;
    }
    char *body = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (!body) return ESP_ERR_NO_MEM;
    int status;
    cJSON *root = telegram("sendMessage", body, &status);
    cJSON_free(body);
    if (!root) {
        ESP_LOGW(TAG, "Telegram send failed (HTTP %d)", status);
        return ESP_FAIL;
    }
    time_t date = number(cJSON_GetObjectItemCaseSensitive(root, "result"), "date");
    cJSON_Delete(root);
    xSemaphoreTake(history_lock, portMAX_DELAY);
    prune_locked();
    append_locked(text, date > 0 ? date : time(NULL), true, false);
    save_locked();
    publish_locked();
    xSemaphoreGive(history_lock);
    return ESP_OK;
}
