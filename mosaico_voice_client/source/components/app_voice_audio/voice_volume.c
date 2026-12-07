// SPDX-License-Identifier: Apache-2.0
#include "voice_volume.h"
#include "nvs.h"
#include <stdatomic.h>
static struct {
    SemaphoreHandle_t lock;
    voice_volume_apply_t apply;
    void *ctx;
    atomic_uint current;
    esp_err_t status;
} volume = {.current=80,.status=ESP_ERR_INVALID_STATE};
static esp_err_t save(uint8_t percent)
{
    nvs_handle_t handle;
    esp_err_t e=nvs_open("app_voice",NVS_READWRITE,&handle); if(e)return e;
    e=nvs_set_u8(handle,"volume",percent);
    if(!e)e=nvs_commit(handle);
    nvs_close(handle); return e;
}
esp_err_t voice_volume_init(SemaphoreHandle_t lock,voice_volume_apply_t apply,void *ctx)
{
    if(!lock || !apply)return ESP_ERR_INVALID_ARG;
    volume.lock=lock; volume.apply=apply; volume.ctx=ctx;
    xSemaphoreTake(lock,portMAX_DELAY);
    atomic_store(&volume.current,80);
    nvs_handle_t handle;
    esp_err_t e=nvs_open("app_voice",NVS_READONLY,&handle);
    if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
    else if(!e) {
        uint8_t percent=80; e=nvs_get_u8(handle,"volume",&percent);
        nvs_close(handle);
        if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
        if(!e && percent>100)e=ESP_ERR_INVALID_ARG;
        if(!e)atomic_store(&volume.current,percent);
    }
    volume.status=e; xSemaphoreGive(lock); return e;
}
esp_err_t voice_volume_get(uint8_t *percent)
{
    if(!percent)return ESP_ERR_INVALID_ARG;
    *percent=(uint8_t)atomic_load(&volume.current);
    if(!volume.lock)return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(volume.lock,portMAX_DELAY);
    *percent=(uint8_t)atomic_load(&volume.current);
    esp_err_t e=volume.status; xSemaphoreGive(volume.lock); return e;
}
float voice_volume_db(void)
{
    unsigned percent=atomic_load(&volume.current);
    return percent ? ((int)percent*6-600)/10.0f : -96.0f;
}
esp_err_t voice_volume_set(uint8_t percent)
{
    if(percent>100)return ESP_ERR_INVALID_ARG;
    if(!volume.lock)return ESP_ERR_INVALID_STATE;
    xSemaphoreTake(volume.lock,portMAX_DELAY);
    uint8_t old=(uint8_t)atomic_load(&volume.current);
    esp_err_t e=save(percent);
    if(e) {
        /* Even an unsuccessful commit may have reached storage. */
        if(save(old)!=ESP_OK)volume.status=ESP_ERR_INVALID_STATE;
        xSemaphoreGive(volume.lock); return e;
    }
    e=volume.apply(percent,volume.ctx);
    if(e) {
        esp_err_t restored_storage=save(old);
        esp_err_t restored_audio=volume.apply(old,volume.ctx);
        if(restored_storage || restored_audio)volume.status=ESP_ERR_INVALID_STATE;
        xSemaphoreGive(volume.lock); return e;
    }
    atomic_store(&volume.current,percent); volume.status=ESP_OK;
    xSemaphoreGive(volume.lock); return ESP_OK;
}
