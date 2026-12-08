#include "coco_settings.h"
#include <stdlib.h>
#include <string.h>
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mbedtls/platform_util.h"

static SemaphoreHandle_t lock;
static esp_err_t storage_error = ESP_ERR_INVALID_STATE;
static const char *partition = "sysmeta", *name_space = "coco_keys";
static esp_err_t erase_saved_key(const char *part, const char *ns);
static const char *key_name = "openai_api_key";
static const char *telegram_namespace = "coco_chat";
static const char *telegram_key = "usb_profile_v1";

static bool valid(const uint8_t *value, size_t length)
{
    if (!value || !length || length > COCO_API_KEY_MAX) return false;
    for (size_t i = 0; i < length; ++i) if (value[i] < 33 || value[i] > 126) return false;
    return true;
}

esp_err_t coco_settings_init(void)
{
    if (lock) return storage_error;
    lock = xSemaphoreCreateMutex();
    if (!lock) return ESP_ERR_NO_MEM;
    storage_error = nvs_flash_init_partition(partition);
    if (storage_error != ESP_OK) return storage_error;
    char *key = calloc(1, COCO_API_KEY_MAX + 1);
    if (!key) return storage_error = ESP_ERR_NO_MEM;
    esp_err_t err = coco_settings_key_read(key, COCO_API_KEY_MAX + 1);
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        err = nvs_flash_init_partition("nvs");
        nvs_handle_t old;
        if (err == ESP_OK) err = nvs_open_from_partition("nvs", "coco", NVS_READONLY, &old);
        if (err == ESP_OK) {
            size_t bytes = COCO_API_KEY_MAX + 1;
            err = nvs_get_str(old, key_name, key, &bytes);
            nvs_close(old);
            if (err == ESP_OK) {
                err = coco_settings_key_save((const uint8_t *)key, strlen(key));
                if (err == ESP_OK) err = erase_saved_key("nvs", "coco");
            }
        }
    }
    mbedtls_platform_zeroize(key, COCO_API_KEY_MAX + 1); free(key);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) storage_error = err;
    return storage_error;
}

esp_err_t coco_settings_key_read(char *out, size_t capacity)
{
    if (!out || !capacity) return ESP_ERR_INVALID_ARG;
    mbedtls_platform_zeroize(out, capacity);
    if (!lock || storage_error != ESP_OK) return storage_error;
    xSemaphoreTake(lock, portMAX_DELAY);
    nvs_handle_t handle;
    esp_err_t err = nvs_open_from_partition(partition, name_space, NVS_READONLY, &handle);
    if (err == ESP_OK) {
        size_t size = capacity;
        err = nvs_get_str(handle, key_name, out, &size);
        if (err == ESP_OK && (!size || size > capacity || out[size - 1] ||
                             !valid((const uint8_t *)out, size - 1))) err = ESP_ERR_INVALID_RESPONSE;
        nvs_close(handle);
    }
    xSemaphoreGive(lock);
    if (err != ESP_OK) mbedtls_platform_zeroize(out, capacity);
    return err;
}

esp_err_t coco_settings_key_save(const uint8_t *key, size_t length)
{
    if (!valid(key, length)) return ESP_ERR_INVALID_ARG;
    if (!lock || storage_error != ESP_OK) return storage_error;
    /* Two short-lived heap buffers keep secrets off the small Iris RPC stack. */
    char *buffers = calloc(2, COCO_API_KEY_MAX + 1);
    if (!buffers) return ESP_ERR_NO_MEM;
    char *verify = buffers + COCO_API_KEY_MAX + 1;
    memcpy(buffers, key, length);
    xSemaphoreTake(lock, portMAX_DELAY);
    nvs_handle_t handle;
    esp_err_t err = nvs_open_from_partition(partition, name_space, NVS_READWRITE, &handle);
    if (err == ESP_OK) {
        err = nvs_set_str(handle, key_name, buffers);
        if (err == ESP_OK) err = nvs_commit(handle);
        nvs_close(handle);
        if (err == ESP_OK) {
            err = nvs_open_from_partition(partition, name_space, NVS_READONLY, &handle);
            if (err == ESP_OK) {
                size_t size = COCO_API_KEY_MAX + 1;
                err = nvs_get_str(handle, key_name, verify, &size);
                if (err == ESP_OK && (size != length + 1 || memcmp(buffers, verify, length + 1))) err = ESP_ERR_INVALID_RESPONSE;
                nvs_close(handle);
            }
        }
    }
    xSemaphoreGive(lock);
    mbedtls_platform_zeroize(buffers, 2 * (COCO_API_KEY_MAX + 1));
    free(buffers);
    return err;
}

esp_err_t coco_settings_key_present(bool *present)
{
    if (!present) return ESP_ERR_INVALID_ARG;
    *present = false;
    char *key = malloc(COCO_API_KEY_MAX + 1);
    if (!key) return ESP_ERR_NO_MEM;
    esp_err_t err = coco_settings_key_read(key, COCO_API_KEY_MAX + 1);
    *present = err == ESP_OK;
    mbedtls_platform_zeroize(key, COCO_API_KEY_MAX + 1);
    free(key);
    return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
}

static esp_err_t erase_saved_key(const char *part, const char *ns)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open_from_partition(part, ns, NVS_READWRITE, &handle);
    if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
    if (err != ESP_OK) return err;
    err = nvs_erase_key(handle, key_name);
    if (err == ESP_ERR_NVS_NOT_FOUND) err = ESP_OK;
    if (err == ESP_OK) err = nvs_commit(handle);
    nvs_close(handle);
    return err;
}
esp_err_t coco_settings_key_delete(void)
{
    if (!lock || storage_error != ESP_OK) return storage_error;
    xSemaphoreTake(lock, portMAX_DELAY);
    // Remove legacy first so a reset cannot cause migration to resurrect it.
    esp_err_t err = nvs_flash_init_partition("nvs");
    if (err == ESP_OK) err = erase_saved_key("nvs", "coco");
    if (err == ESP_OK) err = erase_saved_key(partition, name_space);
    xSemaphoreGive(lock);
    return err;
}

static bool valid_display_name(const char *name, size_t capacity)
{
    if (!memchr(name, 0, capacity) || name[strspn(name, " ")] == 0) return false;
    const unsigned char *p = (const unsigned char *)name;
    while (*p) {
        unsigned int code = *p++;
        if (code < 0x80) {
            if (code < 0x20 || code == 0x7f) return false;
            continue;
        }
        if (code < 0xc2 || code > 0xf4) return false;
        unsigned int count = code < 0xe0 ? 1 : code < 0xf0 ? 2 : 3;
        unsigned int minimum = count == 1 ? 0x80 : count == 2 ? 0x800 : 0x10000;
        code &= (1u << (6 - count)) - 1;
        for (unsigned int i = 0; i < count; i++) {
            if ((*p & 0xc0) != 0x80) return false;
            code = (code << 6) | (*p++ & 0x3f);
        }
        if (code < minimum || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff) ||
            (code >= 0x80 && code <= 0x9f) || code == 0x2028 || code == 0x2029) return false;
    }
    return true;
}

static bool valid_telegram(const coco_telegram_settings_t *profile)
{
    const char *token = profile->bot_token, *id = profile->chat_id;
    const char *digits = "0123456789";
    if (!memchr(token, 0, sizeof(profile->bot_token)) || !memchr(id, 0, sizeof(profile->chat_id))) return false;
    size_t prefix = strspn(token, digits);
    if (!prefix || prefix > 16 || token[prefix] != ':' || !token[prefix + 1] ||
        strspn(token + prefix + 1, "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_-") != strlen(token + prefix + 1) ||
        !strtoull(token, NULL, 10)) return false;
    const char *absolute = id + (*id == '-');
    if (*absolute < '1' || *absolute > '9' || strlen(absolute) > 16 || absolute[strspn(absolute, digits)]) return false;
    return strtoull(absolute, NULL, 10) <= 4503599627370495ULL &&
           valid_display_name(profile->telegram_name, sizeof(profile->telegram_name)) &&
           valid_display_name(profile->mosaico_name, sizeof(profile->mosaico_name));
}

static void read_legacy_name(nvs_handle_t handle, const char *key, char *name, size_t size,
                             const char *fallback)
{
    if (nvs_get_str(handle, key, name, &size) != ESP_OK || !valid_display_name(name, size)) {
        strcpy(name, fallback);
    }
}

static esp_err_t read_telegram_profile(coco_telegram_settings_t *out, bool legacy)
{
    nvs_handle_t handle;
    esp_err_t err = nvs_open_from_partition(partition, telegram_namespace, NVS_READONLY, &handle);
    if (err != ESP_OK) return err;
    size_t size = sizeof(*out);
    err = nvs_get_blob(handle, telegram_key, out, &size);
    if (err == ESP_ERR_NVS_NOT_FOUND && legacy) {
        size = sizeof(out->bot_token);
        err = nvs_get_str(handle, "bot_token", out->bot_token, &size);
        if (err == ESP_OK) {
            size = sizeof(out->chat_id);
            err = nvs_get_str(handle, "chat_id", out->chat_id, &size);
            if (err == ESP_ERR_NVS_NOT_FOUND) {
                size = sizeof(out->chat_id);
                err = nvs_get_str(handle, "daddy_id", out->chat_id, &size);
            }
        }
        read_legacy_name(handle, "display_name", out->telegram_name, sizeof(out->telegram_name), "Telegram");
        read_legacy_name(handle, "mosaico_name", out->mosaico_name, sizeof(out->mosaico_name), "Coco");
        size = sizeof(*out);
    }
    nvs_close(handle);
    if (err == ESP_ERR_NVS_INVALID_LENGTH) return ESP_ERR_INVALID_RESPONSE;
    if (err == ESP_OK && (size != sizeof(*out) || !valid_telegram(out))) return ESP_ERR_INVALID_RESPONSE;
    return err;
}

esp_err_t coco_settings_telegram_read(coco_telegram_settings_t *out)
{
    if (!out) return ESP_ERR_INVALID_ARG;
    mbedtls_platform_zeroize(out, sizeof(*out));
    if (!lock || storage_error != ESP_OK) return storage_error;
    xSemaphoreTake(lock, portMAX_DELAY);
    esp_err_t err = read_telegram_profile(out, true);
    xSemaphoreGive(lock);
    if (err != ESP_OK) mbedtls_platform_zeroize(out, sizeof(*out));
    return err;
}

// Each field is sent as one byte of length followed by UTF-8 bytes without a terminator.
static bool take_field(const uint8_t **payload, size_t *size, char *dest, size_t capacity)
{
    if (!*size) return false;
    size_t length = *(*payload)++;
    --*size;
    if (!length || length >= capacity || length > *size || memchr(*payload, 0, length)) return false;
    memcpy(dest, *payload, length);
    *payload += length;
    *size -= length;
    return true;
}

esp_err_t coco_settings_telegram_save(const uint8_t *payload, size_t size)
{
    if (!payload) return ESP_ERR_INVALID_ARG;
    if (!lock || storage_error != ESP_OK) return storage_error;
    coco_telegram_settings_t profiles[2] = {0};
    coco_telegram_settings_t *value = &profiles[0], *stored = &profiles[1];
    esp_err_t err = ESP_ERR_INVALID_ARG;
    if (take_field(&payload, &size, value->bot_token, sizeof(value->bot_token)) &&
        take_field(&payload, &size, value->chat_id, sizeof(value->chat_id)) &&
        take_field(&payload, &size, value->telegram_name, sizeof(value->telegram_name)) &&
        take_field(&payload, &size, value->mosaico_name, sizeof(value->mosaico_name)) &&
        !size && valid_telegram(value)) {
        xSemaphoreTake(lock, portMAX_DELAY);
        nvs_handle_t handle;
        err = nvs_open_from_partition(partition, telegram_namespace, NVS_READWRITE, &handle);
        if (err == ESP_OK) {
            err = nvs_set_blob(handle, telegram_key, value, sizeof(*value));
            if (err == ESP_OK) err = nvs_commit(handle);
            nvs_close(handle);
            if (err == ESP_OK) err = read_telegram_profile(stored, false);
            if (err == ESP_OK && memcmp(value, stored, sizeof(*value))) err = ESP_ERR_INVALID_RESPONSE;
        }
        xSemaphoreGive(lock);
    }
    mbedtls_platform_zeroize(profiles, sizeof(profiles));
    return err;
}
