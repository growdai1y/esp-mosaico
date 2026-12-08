#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "cJSON.h"
#define COCO_REPLY_LIMIT (4 * 1024 * 1024)
#define COCO_MAX_AUDIO_SAMPLES (24000 * 8)
#define COCO_MULTIPART_BOUNDARY "----MosaicoCocoRecordedAudio"
typedef enum {
    COCO_VOICE_AUTO, COCO_VOICE_KO, COCO_VOICE_ENG
} coco_voice_language_t;

typedef struct {
    char *question;
    char *text;
    char *sources;
    unsigned char *pcm;
    size_t pcm_bytes;
    char error[256];
} coco_openai_reply_t;
void coco_openai_format_error(char *out, size_t capacity, const char *stage, int http_status, const char *detail);
unsigned char *coco_openai_transcription_body(const char *model, coco_voice_language_t language, const int16_t *pcm,
                                            size_t count, size_t *bytes);
char *coco_openai_build_response(const char *model, const char *text, const cJSON *history,
                                const char *local_time, const char *location);
bool coco_openai_parse_response(const char *body, coco_openai_reply_t *out);
char *coco_openai_speech_body(const char *model, const char *text);
void coco_openai_reply_free(coco_openai_reply_t *reply);
