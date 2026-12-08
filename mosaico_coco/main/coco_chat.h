#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define COCO_CHAT_TEXT_BYTES 1024
#define COCO_CHAT_CAPACITY 64
#define COCO_CHAT_HISTORY_TEXT_LIMIT (8 * 1024)

typedef struct {
    time_t date;
    bool outgoing;
    bool unread;
    char text[COCO_CHAT_TEXT_BYTES + 1];
} coco_chat_message_t;

void coco_chat_start(void);
void coco_chat_set_open(bool open);
bool coco_chat_is_configured(void);
const char *coco_chat_display_name(bool outgoing);
unsigned coco_chat_unread(void);
uint32_t coco_chat_revision(void);
size_t coco_chat_snapshot(coco_chat_message_t *messages);
esp_err_t coco_chat_clear(void);
esp_err_t coco_chat_send(const char *text);
