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
