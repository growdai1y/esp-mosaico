#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef struct { unsigned connection; unsigned activity; bool dirty; } face_status_t;
void face_status_rendered(face_status_t *s,bool success);
void face_status_init(face_status_t *s);
bool face_status_set_connection(face_status_t *s,const char *stage);
void face_status_set_stage(face_status_t *s,const char *stage);
bool face_status_busy(const face_status_t *s);
bool face_status_can_start(const face_status_t *s);
const char *face_status_connection_text(const face_status_t *s);
const char *face_status_ptt_text(const face_status_t *s);
uint32_t face_status_connection_color(const face_status_t *s);
uint32_t face_status_ptt_color(const face_status_t *s);
