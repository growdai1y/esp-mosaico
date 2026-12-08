#pragma once
#include <stdint.h>
#include "coco_openai_protocol.h"
typedef struct {
    uint32_t version;
    int32_t scale, volume;
    char question[8193], answer[8193], sources[2049];
} coco_saved_t;
const coco_saved_t *coco_store_init(void);
void coco_store_preferences(int scale, int volume);
void coco_store_load_voice_language(void);
coco_voice_language_t coco_store_voice_language(void);
bool coco_store_set_voice_language(coco_voice_language_t language);
void coco_store_reply(const coco_openai_reply_t *reply);
