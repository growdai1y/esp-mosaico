#pragma once
#include <stdint.h>
#include <stddef.h>
void coco_pcm_expand(const uint8_t *pcm, size_t samples, int16_t next, int16_t *stereo);
void coco_indexed_scale(const uint8_t *indices, unsigned w, unsigned h, const uint16_t *colors,
                        uint16_t *pixels, unsigned out_w, unsigned out_h, unsigned stride);
