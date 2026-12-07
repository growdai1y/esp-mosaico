#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../../include/app_voice_settings.h"
typedef int esp_err_t;
typedef int esp_gsp_err_t;
typedef void *esp_gsp_handle_t;
typedef void *app_voice_face_handle_t;
typedef void *QueueHandle_t;
typedef int esp_gsp_config_t;
typedef int esp_gsp_esp_lcd_config_t;
#define ESP_OK 0
#define ESP_GSP_OK 0
#define pdTRUE 1
#define pdPASS 1
#define pdMS_TO_TICKS(x) (x)
#define ESP_ERROR_CHECK(x) assert((x)==0)
#define ESP_ERROR_CHECK_WITHOUT_ABORT(x) ((void)(x))
#define ESP_LOGE(...) ((void)0)
#define APP_VOICE_PTT_START 0
#define APP_VOICE_PTT_END 1
extern int task_result, queue_fail_at, queue_calls, deleted, transport_starts, face_create_result;
extern int connection_calls, connection_failures;
extern int ptt_result,overwrite_calls;
extern char overwritten_stage[24];
extern unsigned volume_reported,requested_volume;
extern app_voice_volume_feedback_t volume_feedback;
extern int volume_set_result,volume_get_result;
extern char language_actual[8],language_reported[8];
extern int language_set_result;
extern bool language_closed;
extern app_voice_volume_feedback_t language_feedback;
extern uint8_t actual_volume;
extern int (*queue_receiver)(void*,void*,int);
static inline int esp_iris_boot_probe(void) { return 0; }
static inline int nvs_flash_init(void) { return 0; }
static inline void iris_ota_support_start(void) {}
static inline int ui_bundle_open(esp_gsp_config_t *p) { *p=0; return 0; }
static inline int app_display_init(esp_gsp_esp_lcd_config_t *p) { *p=0; return 0; }
static inline int iris_screen_mirror_init(void) { return 0; }
static inline int esp_gsp_esp_lcd_start(void *a,void *b,esp_gsp_handle_t *p) { (void)a;(void)b; *p=(void*)1; return 0; }
static inline int iris_screen_mirror_attach(void *p) { (void)p; return 0; }
static inline int app_voice_face_create(void *ui,void **p) { (void)ui;*p=(void*)2; return face_create_result; }
static inline QueueHandle_t xQueueCreate(unsigned n,unsigned size) { (void)n;(void)size;return ++queue_calls==queue_fail_at ? NULL:(void*)(uintptr_t)(queue_calls+3); }
static inline void vQueueDelete(void *p) { (void)p;deleted++; }
static inline int xQueueOverwrite(void *p,void *e) { (void)p;memcpy(overwritten_stage,e,24);overwrite_calls++;return 1; }
static inline int xQueueReceive(void *p,void *e,int timeout) { return queue_receiver ? queue_receiver(p,e,timeout) : 0; }
static inline int app_voice_face_set_connection(void *f,const char *s) { (void)f;(void)s;connection_calls++;return connection_calls<=connection_failures ? -1:0; }
static inline int app_voice_face_update(void *f,const char *s,const char *e,const char *a,uint32_t t,uint64_t n) { (void)f;(void)s;(void)e;(void)a;(void)t;(void)n;return 0; }
static inline int app_voice_face_tick(void *f,uint64_t n) { (void)f;(void)n;return 0; }
static inline int64_t esp_timer_get_time(void) { return 0; }
static inline int app_voice_transport_ptt(int p) { (void)p;return ptt_result; }
static inline int app_voice_face_set_ptt_callback(void *f,void (*cb)(bool,void*),void *p) { (void)f;(void)cb;(void)p;return 0; }
static inline int xTaskCreate(void (*fn)(void*),const char *s,unsigned stack,void *p,unsigned pri,void *handle) { (void)fn;(void)s;(void)stack;(void)p;(void)pri;(void)handle;return task_result; }
static inline int app_voice_transport_start(void (*cb)(const char*,const char*,const char*,uint32_t,void*),void *p) { (void)cb;(void)p;transport_starts++;return 0; }

static inline int xQueueSend(void *p,void *e,int timeout) { (void)p;(void)e;(void)timeout;return 1; }
static inline int app_voice_face_set_settings_callback(void *f,bool (*cb)(app_voice_settings_command_t,void*),void *ctx) { (void)f;(void)cb;(void)ctx;return 0; }
static inline bool app_voice_face_settings_command(void *f,app_voice_settings_command_t command,unsigned *requested) { (void)f;(void)command;*requested=requested_volume;return true; }
static inline int app_voice_face_set_volume(void *f,unsigned actual,app_voice_volume_feedback_t feedback) { (void)f;volume_reported=actual;volume_feedback=feedback;return 0; }
static inline int app_voice_audio_get_volume(uint8_t *actual) { *actual=actual_volume;return volume_get_result; }
static inline int app_voice_audio_set_volume(uint8_t requested) { if(!volume_set_result) actual_volume=requested;return volume_set_result; }

static inline int app_voice_transport_get_language(char *actual,size_t capacity) { if(capacity<3) return -1; memcpy(actual,language_actual,8);return 0; }
static inline int app_voice_transport_set_language(const char *code) { if(!language_set_result) snprintf(language_actual,8,"%s",code);return language_set_result; }
static inline const char *app_voice_face_language_code(unsigned index) { return index ? "en":"ko"; }
static inline int app_voice_face_set_language(void *face,const char *code,app_voice_volume_feedback_t feedback,bool close_picker) { (void)face;snprintf(language_reported,8,"%s",code);language_feedback=feedback;language_closed=close_picker;return 0; }
