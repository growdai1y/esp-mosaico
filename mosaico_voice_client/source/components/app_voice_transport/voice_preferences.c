// SPDX-License-Identifier: Apache-2.0
#include "voice_preferences.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include <stdatomic.h>
#include <string.h>
static const char *const codes[]={"ko","auto","en","ja","ar","bg","cs","da","de","el","es","et","fi","fr","hi","hr","hu","id","it","lt","lv","nl","pl","pt","ro","ru","sk","sl","sv","tr","uk","vi"};
static atomic_uint selected;
static SemaphoreHandle_t lock;
static esp_err_t status=ESP_ERR_INVALID_STATE;
static int index_of(const char *code) { if(code)for(unsigned i=0;i<sizeof(codes)/sizeof(*codes);i++)if(!strcmp(code,codes[i]))return (int)i; return -1; }
const char *voice_preferences_snapshot(void) { return codes[atomic_load(&selected)]; }
static esp_err_t save(const char *code) { nvs_handle_t h;esp_err_t e=nvs_open("app_voice",NVS_READWRITE,&h);if(e)return e;e=nvs_set_str(h,"language",code);if(!e)e=nvs_commit(h);nvs_close(h);return e; }
esp_err_t voice_preferences_init(void) {
 if(!lock)lock=xSemaphoreCreateMutex();
 if(!lock)return ESP_ERR_NO_MEM;
 xSemaphoreTake(lock,portMAX_DELAY);atomic_store(&selected,0);nvs_handle_t h;
 esp_err_t e=nvs_open("app_voice",NVS_READONLY,&h);
 if(!e){char code[8];size_t n=sizeof(code);e=nvs_get_str(h,"language",code,&n);nvs_close(h);if(!e){int i=index_of(code);if(i<0)e=ESP_ERR_INVALID_ARG;else atomic_store(&selected,(unsigned)i);}}
 if(e==ESP_ERR_NVS_NOT_FOUND)e=ESP_OK;
 status=e;xSemaphoreGive(lock);return e;
}
esp_err_t voice_preferences_get(char *out,size_t capacity) {
 if(!out || capacity<5)return ESP_ERR_INVALID_ARG;
 if(!lock){strcpy(out,voice_preferences_snapshot());return ESP_ERR_INVALID_STATE;}
 xSemaphoreTake(lock,portMAX_DELAY);strcpy(out,voice_preferences_snapshot());esp_err_t e=status;xSemaphoreGive(lock);return e;
}
esp_err_t voice_preferences_set(const char *code) {
 int i=index_of(code);if(i<0)return ESP_ERR_INVALID_ARG;if(!lock)return ESP_ERR_INVALID_STATE;
 xSemaphoreTake(lock,portMAX_DELAY);const char *old=voice_preferences_snapshot();esp_err_t e=save(code);
 if(!e){atomic_store(&selected,(unsigned)i);status=ESP_OK;}else if(save(old))status=ESP_ERR_INVALID_STATE;
 xSemaphoreGive(lock);return e;
}
