#pragma once
#include <stdbool.h>
typedef struct audio_codec_if_t audio_codec_if_t;
typedef struct { int sample_rate, channel, bits_per_sample; } esp_codec_dev_sample_info_t;
struct audio_codec_if_t {
    int (*enable)(const audio_codec_if_t *, bool);
    int (*set_fs)(const audio_codec_if_t *, esp_codec_dev_sample_info_t *);
    int (*set_vol)(const audio_codec_if_t *, float);
    int (*set_mic_gain)(const audio_codec_if_t *, float);
    int (*mute)(const audio_codec_if_t *, bool);
};
typedef struct { int unused; } audio_codec_ctrl_if_t;
typedef struct { int (*setup)(int,int,int); int (*set)(int,bool); } audio_codec_gpio_if_t;
#define AUDIO_GPIO_DIR_OUT 0
#define AUDIO_GPIO_MODE_FLOAT 0
typedef struct { int addr; void *bus_handle; int clock_speed_hz; } audio_codec_i2c_cfg_t;
typedef struct {
 const audio_codec_ctrl_if_t *ctrl_if; const audio_codec_gpio_if_t *gpio_if;
 int codec_mode, pa_pin; bool master_mode, use_mclk, digital_mic, no_dac_ref;
 struct { float pa_voltage, codec_dac_voltage; } hw_gain;
} es8311_codec_cfg_t;
#define ESP_CODEC_DEV_WORK_MODE_ADC 1
#define ESP_CODEC_DEV_WORK_MODE_DAC 2
const audio_codec_gpio_if_t *audio_codec_new_gpio(void);
const audio_codec_ctrl_if_t *audio_codec_new_i2c_ctrl(audio_codec_i2c_cfg_t *);
const audio_codec_if_t *es8311_codec_new(es8311_codec_cfg_t *);
int audio_codec_delete_codec_if(const audio_codec_if_t *);
int audio_codec_delete_ctrl_if(const audio_codec_ctrl_if_t *);
int audio_codec_delete_gpio_if(const audio_codec_gpio_if_t *);
