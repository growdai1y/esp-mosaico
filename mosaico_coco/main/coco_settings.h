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
