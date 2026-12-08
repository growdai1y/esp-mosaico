#pragma once
#include "lvgl.h"
#include "coco_openai_protocol.h"
#include "esp_err.h"
typedef void (*coco_mic_event_t)(lv_event_t *event);
/* NULL opens editing, empty text cancels, nonempty text submits. */
typedef bool (*coco_text_event_t)(const char *text);
void coco_ui_create(lv_obj_t *root, coco_mic_event_t microphone, coco_text_event_t text_input,
                    esp_err_t (*reset_key)(void));
/* Caller holds display lock for these functions. */
void coco_ui_state(const char *expression, const char *error);
void coco_ui_setup_notice(const char *message);
void coco_ui_reply(const coco_openai_reply_t *reply);
void coco_ui_show_history(void);
void coco_ui_failure(const char *question, const char *answer, const char *reason);
int coco_ui_volume(void);
bool coco_ui_chat_open(void);
void coco_ui_chat_status(const char *message);
