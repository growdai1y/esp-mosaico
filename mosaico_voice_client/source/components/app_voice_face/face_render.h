#pragma once
#include "face_assets.h"
/* One reusable, word-aligned RGB888-sized scanline; no frame allocation. */
typedef struct {
    uint32_t row_words[360];
    uint32_t row_offset;
    unsigned bytes_per_pixel;
    unsigned valid;
} face_renderer_t;
void face_render_region(face_renderer_t *renderer,const face_frame_t *frame,
    const unsigned char *stream,void *pixels,size_t stride,unsigned x,unsigned y,
    unsigned width,unsigned height,unsigned bytes_per_pixel);
