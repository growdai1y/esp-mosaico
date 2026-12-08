#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#define COCO_API_KEY_MAX 1024
/* Initialize once at startup before registering RPC or starting requests.
 * No NVS erase/recovery or build-time credential fallback is performed. */
esp_err_t coco_settings_init(void);
esp_err_t coco_settings_key_read(char *out, size_t capacity);
esp_err_t coco_settings_key_save(const uint8_t *key, size_t length);
esp_err_t coco_settings_key_present(bool *present);
esp_err_t coco_settings_key_delete(void);

typedef struct {
    char bot_token[128];
    char chat_id[24];
    char telegram_name[65];
    char mosaico_name[65];
} coco_telegram_settings_t;

esp_err_t coco_settings_telegram_read(coco_telegram_settings_t *out);
esp_err_t coco_settings_telegram_save(const uint8_t *payload, size_t size);
