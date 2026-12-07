#pragma once
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdint.h>
typedef esp_err_t (*voice_volume_apply_t)(uint8_t,void *);
esp_err_t voice_volume_init(SemaphoreHandle_t lock,voice_volume_apply_t apply,void *ctx);
esp_err_t voice_volume_get(uint8_t *percent);
esp_err_t voice_volume_set(uint8_t percent);
/* Caller owns the shared audio/volume mutex when applying this gain. */
float voice_volume_db(void);
