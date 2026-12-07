#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
typedef int esp_gsp_err_t;
typedef void *esp_gsp_handle_t;
#define ESP_GSP_OK 0
#define ESP_GSP_ERR_INVALID_ARG -1
#define ESP_GSP_ERR_NO_MEM -2
#define ESP_GSP_ERR_TIMEOUT 0x107
#define ESP_GSP_CANVAS_PIXEL_RGB888 3
typedef struct { unsigned pixel_format; void *pixels; size_t stride_bytes; unsigned x,y,width,height; } esp_gsp_canvas_surface_t;
extern int gsp_result,gsp_flush_failures,observer_result;
extern bool pointer_registered,flush_without_pointer;
static inline int esp_gsp_flush(void *ui,unsigned timeout) { (void)ui;(void)timeout;if(!pointer_registered) flush_without_pointer=true; if(gsp_flush_failures) { gsp_flush_failures--; return ESP_GSP_ERR_TIMEOUT; } return gsp_result; }
static inline int esp_gsp_canvas_invalidate(void *ui,unsigned bind) { (void)ui;(void)bind;return gsp_result; }
static inline int esp_gsp_canvas_stop(void *ui,unsigned bind) { (void)ui;(void)bind;return 0; }
static inline int esp_gsp_canvas_set_draw_cb(void *ui,unsigned bind,void (*cb)(const esp_gsp_canvas_surface_t*,void*),void *ctx) { (void)ui;(void)bind;(void)cb;(void)ctx;return 0; }
static inline int esp_gsp_set_pointer_observer(void *ui,void (*cb)(void*,int32_t,int32_t,bool,void*),void *ctx) { (void)ui;(void)ctx;if(observer_result) return observer_result; pointer_registered=cb!=NULL;return 0; }
