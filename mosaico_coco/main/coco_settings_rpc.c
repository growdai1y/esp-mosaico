#include "coco_settings_rpc.h"
#include "coco_settings.h"
#include "esp_iris.h"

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

esp_err_t coco_settings_rpc_start(void)
{
    esp_err_t err = esp_iris_rpc_register(0xc0c0, 0x10, presence, NULL);
    return err == ESP_OK ? esp_iris_rpc_register(0xc0c0, 0x11, save, NULL) : err;
}
