#include "coco_store.h"
#include "coco_sim_storage.h"
#include "sdkconfig.h"
#include <stdatomic.h>
#include <string.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
static coco_saved_t *saved, *snapshot;
static SemaphoreHandle_t lock;
static TaskHandle_t writer;
static nvs_handle_t handle;
static bool available;
static atomic_int voice_language = COCO_VOICE_KO;

void coco_store_load_voice_language(void)
{
    uint8_t value;
#if CONFIG_COCO_SIM_CONSOLE
    size_t bytes = 0;
    bool loaded = coco_sim_storage_read("voice-language", "device", &value, sizeof(value), &bytes) &&
                  bytes == sizeof(value);
#else
    bool loaded = available && nvs_get_u8(handle, "voice_language", &value) == ESP_OK;
#endif
    atomic_store(&voice_language, loaded && value <= COCO_VOICE_ENG ? value : COCO_VOICE_KO);
}

coco_voice_language_t coco_store_voice_language(void)
{
    return atomic_load(&voice_language);
}

bool coco_store_set_voice_language(coco_voice_language_t language)
{
    if ((unsigned)language > COCO_VOICE_ENG) return false;
    if (language == coco_store_voice_language()) return true;
#if CONFIG_COCO_SIM_CONSOLE
    uint8_t value = language;
    bool stored = coco_sim_storage_write("voice-language", "device", &value, sizeof(value));
#else
    bool stored = available && nvs_set_u8(handle, "voice_language", language) == ESP_OK && nvs_commit(handle) == ESP_OK;
#endif
    if (!stored) {
        ESP_LOGW("coco_store", "Voice language could not be saved");
        return false;
    }
    atomic_store(&voice_language, language);
    return true;
}
static void save_once(void)
{
    xSemaphoreTake(lock, portMAX_DELAY);
    memcpy(snapshot, saved, sizeof(*snapshot));
    xSemaphoreGive(lock);
    if (available) {
        esp_err_t err = nvs_set_blob(handle, "state", snapshot, sizeof(*snapshot));
        if (err == ESP_OK) err = nvs_commit(handle);
        if (err != ESP_OK) ESP_LOGW("coco_store", "Save failed: %s", esp_err_to_name(err));
    }
}
static void save_task(void *unused)
{
    (void)unused;
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        vTaskDelay(pdMS_TO_TICKS(350));
        save_once();
    }
}
const coco_saved_t *coco_store_init(void)
{
    saved = heap_caps_calloc(1, sizeof(*saved), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    snapshot = heap_caps_malloc(sizeof(*snapshot), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    ESP_ERROR_CHECK(saved && snapshot ? ESP_OK : ESP_ERR_NO_MEM);
    saved->version = 3; saved->scale = 100; saved->volume = 50;
    lock = xSemaphoreCreateMutex();
    ESP_ERROR_CHECK(lock ? ESP_OK : ESP_ERR_NO_MEM);
    esp_err_t err = nvs_flash_init_partition("nvs");
    if (err == ESP_OK) err = nvs_open_from_partition("nvs", "coco", NVS_READWRITE, &handle);
    available = err == ESP_OK;
    if (available) {
        size_t bytes = sizeof(*snapshot);
        if (nvs_get_blob(handle, "state", snapshot, &bytes) == ESP_OK && bytes == sizeof(*snapshot) &&
            snapshot->version >= 1 && snapshot->version <= 3 && snapshot->scale >= 50 && snapshot->scale <= 150 &&
            snapshot->volume >= 0 && snapshot->volume <= 100 &&
            memchr(snapshot->question, 0, sizeof(snapshot->question)) &&
            memchr(snapshot->answer, 0, sizeof(snapshot->answer)) &&
            memchr(snapshot->sources, 0, sizeof(snapshot->sources))) {
            memcpy(saved, snapshot, sizeof(*saved));
            if (saved->version == 1) saved->scale = 100;
            if (saved->version < 3) saved->volume = 50;
            saved->version = 3;
        }
    } else ESP_LOGW("coco_store", "Local persistence unavailable: %s", esp_err_to_name(err));
#if !CONFIG_COCO_SIM_CONSOLE
    coco_store_load_voice_language();
#endif
    ESP_ERROR_CHECK(xTaskCreate(save_task, "coco_save", 4096, NULL, 2, &writer) == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    return saved;
}
void coco_store_preferences(int scale, int volume)
{
    if (scale < 50 || scale > 150 || volume < 0 || volume > 100) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    saved->scale = scale; saved->volume = volume;
    xSemaphoreGive(lock); xTaskNotifyGive(writer);
}
void coco_store_reply(const coco_openai_reply_t *reply)
{
    if (!reply || !reply->question || !reply->text) return;
    if (strlen(reply->question) >= sizeof(saved->question) || strlen(reply->text) >= sizeof(saved->answer) ||
        (reply->sources && strlen(reply->sources) >= sizeof(saved->sources))) return;
    xSemaphoreTake(lock, portMAX_DELAY);
    if (!strcmp(saved->question, reply->question) && !strcmp(saved->answer, reply->text) &&
        !strcmp(saved->sources, reply->sources ? reply->sources : "")) {
        xSemaphoreGive(lock); return;
    }
    strcpy(saved->question, reply->question); strcpy(saved->answer, reply->text);
    strcpy(saved->sources, reply->sources ? reply->sources : "");
    xSemaphoreGive(lock); xTaskNotifyGive(writer);
}
