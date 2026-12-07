#pragma once
#define BSP_AUDIO_I2S_MCLK 1
#define BSP_AUDIO_I2S_SCLK 2
#define BSP_AUDIO_I2S_LRCLK 3
#define BSP_AUDIO_I2S_SDOUT 4
#define BSP_AUDIO_I2S_DSIN 5
#include "esp_err.h"
#include <stdbool.h>
#define BSP_AUDIO_CODEC_I2C_ADDR 0x32
#define BSP_AUDIO_PA_CTRL 6
#define GPIO_NUM_NC -1
esp_err_t bsp_power_set_vcc_3v3(bool);
esp_err_t bsp_power_set_codec_3v3(bool);
esp_err_t bsp_i2c_init(void);
void *bsp_i2c_get_handle(void);
