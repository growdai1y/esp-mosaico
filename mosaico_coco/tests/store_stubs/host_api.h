#pragma once
#include <stddef.h>
#include <stdlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#define ESP_OK 0
#define ESP_ERR_NO_MEM 1
#define ESP_LOGW(...) ((void)0)
#define ESP_ERROR_CHECK(x) do { if ((x)!=0) abort(); } while(0)
#define MALLOC_CAP_SPIRAM 0
#define MALLOC_CAP_8BIT 0
#define NVS_READWRITE 0
#define pdTRUE 1
#define pdPASS 1
#define portMAX_DELAY 0
#define pdMS_TO_TICKS(x) (x)
typedef int esp_err_t;
typedef int nvs_handle_t;
typedef void *SemaphoreHandle_t;
typedef void *TaskHandle_t;
static unsigned char disk[20000];
static size_t disk_bytes;
static bool voice_saved;
static uint8_t disk_voice;
static int notifications;
static void *heap_caps_calloc(size_t n,size_t s,int flags) {(void)flags;return calloc(n,s);}
static void *heap_caps_malloc(size_t n,int flags) {(void)flags;return malloc(n);}
static void *xSemaphoreCreateMutex(void) {return (void *)1;}
#define xSemaphoreTake(...) ((void)0)
#define xSemaphoreGive(...) ((void)0)
#define ulTaskNotifyTake(...) ((void)0)
#define vTaskDelay(...) ((void)0)
#define xTaskNotifyGive(...) (++notifications)
static int xTaskCreate(void (*f)(void *),const char *n,int stack,void *arg,int pri,TaskHandle_t *out) {(void)f;(void)n;(void)stack;(void)arg;(void)pri;*out=(void *)1;return 1;}
static int nvs_flash_init_partition(const char *p) {(void)p;return 0;}
static int nvs_open_from_partition(const char *p,const char *n,int mode,nvs_handle_t *h) {(void)p;(void)n;(void)mode;*h=1;return 0;}
static int nvs_get_blob(int h,const char *k,void *out,size_t *n) {(void)h;(void)k;if(!disk_bytes)return 2;if(*n<disk_bytes)return 3;memcpy(out,disk,disk_bytes);*n=disk_bytes;return 0;}
static int nvs_set_blob(int h,const char *k,const void *in,size_t n) {(void)h;(void)k;memcpy(disk,in,n);disk_bytes=n;return 0;}
static int nvs_get_u8(int h,const char *k,uint8_t *out) {(void)h;(void)k;if(!voice_saved)return 2;*out=disk_voice;return 0;}
static int nvs_set_u8(int h,const char *k,uint8_t value) {(void)h;(void)k;disk_voice=value;voice_saved=true;return 0;}
static int nvs_commit(int h) {(void)h;return 0;}
