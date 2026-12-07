#pragma once
#include "esp_err.h"
#include "coco_openai_protocol.h"

/* Initialize once before services start; JSON buffers use PSRAM when available. */
void coco_openai_init(void);
/* Serialized STT -> Responses -> TTS calls. Speech is 24 kHz mono PCM16;
 * a successful Responses answer remains available if speech synthesis fails. */
esp_err_t coco_openai_request(const char *text, const int16_t *pcm, size_t count,
                             coco_openai_reply_t *reply);
