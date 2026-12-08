#include "coco_settings_rpc.h"
#include "coco_settings.h"
#include "esp_iris.h"
#include "mbedtls/platform_util.h"
#include "nvs.h"

static esp_err_t presence(const esp_iris_rpc_request_t *request, uint8_t *response,
                          size_t capacity, size_t *size, void *context)
{
    (void)context;
    *size = 0;
    if (request->payload_size) return ESP_ERR_INVALID_ARG;
    if (!response || capacity < 1) return ESP_ERR_INVALID_SIZE;
    bool present = false;
    esp_err_t err = coco_settings_key_present(&present);
    if (err == ESP_OK) {response[0] = present ? 1 : 0; *size = 1;}
    return err;
}

static esp_err_t save(const esp_iris_rpc_request_t *request, uint8_t *response,
                      size_t capacity, size_t *size, void *context)
{
    (void)response; (void)capacity; (void)context;
    *size = 0;
    return coco_settings_key_save(request->payload, request->payload_size);
}

static esp_err_t telegram_presence(const esp_iris_rpc_request_t *request, uint8_t *response,
                                   size_t capacity, size_t *size, void *context)
{
    (void)context;
    *size = 0;
    if (request->payload_size) return ESP_ERR_INVALID_ARG;
    if (!response || capacity < 1) return ESP_ERR_INVALID_SIZE;
    coco_telegram_settings_t profile;
    esp_err_t err = coco_settings_telegram_read(&profile);
    mbedtls_platform_zeroize(&profile, sizeof(profile));
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND && err != ESP_ERR_INVALID_RESPONSE) return err;
    response[0] = err == ESP_OK;
    *size = 1;
    return ESP_OK;
}

static esp_err_t telegram_save(const esp_iris_rpc_request_t *request, uint8_t *response,
                               size_t capacity, size_t *size, void *context)
{
    (void)response; (void)capacity; (void)context;
    *size = 0;
    return coco_settings_telegram_save(request->payload, request->payload_size);
}

esp_err_t coco_settings_rpc_start(void)
{
    esp_err_t err = esp_iris_rpc_register(0xc0c0, 0x10, presence, NULL);
    if (err == ESP_OK) err = esp_iris_rpc_register(0xc0c0, 0x11, save, NULL);
    if (err == ESP_OK) err = esp_iris_rpc_register(0xc0c0, 0x12, telegram_presence, NULL);
    if (err == ESP_OK) err = esp_iris_rpc_register(0xc0c0, 0x13, telegram_save, NULL);
    return err;
}
