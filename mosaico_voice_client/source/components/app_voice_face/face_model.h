#pragma once
#include "face_assets.h"
typedef struct {
    const face_asset_t *asset;
    const face_asset_t *selected;
    const face_asset_t *base;
    unsigned frame;
    uint64_t started_ms;
    uint64_t expires_ms;
    char animation[32];
} face_model_t;
void face_model_init(face_model_t *m, uint64_t now_ms);
void face_model_select(face_model_t *m, const char *id, uint32_t ttl_ms, uint64_t now_ms);
void face_model_update(face_model_t *m, const char *stage, const char *expression, const char *animation, uint32_t ttl_ms, uint64_t now_ms);
void face_model_tick(face_model_t *m, uint64_t now_ms);
const char *face_model_id(const face_model_t *m);
