#include "coco_media.h"
void coco_pcm_expand(const uint8_t *pcm, size_t samples, int16_t next, int16_t *out)
{
    for (size_t i=0; i<samples; ++i) {
        int16_t value=(int16_t)(pcm[i*2] | (uint16_t)pcm[i*2+1]<<8);
        int16_t after=i+1<samples ? (int16_t)(pcm[i*2+2] | (uint16_t)pcm[i*2+3]<<8) : next;
        int16_t middle=((int32_t)value+after)/2;
        out[i*4]=value; out[i*4+1]=value; out[i*4+2]=middle; out[i*4+3]=middle;
    }
}
void coco_indexed_scale(const uint8_t *indices, unsigned w, unsigned h, const uint16_t *colors,
                        uint16_t *pixels, unsigned out_w, unsigned out_h, unsigned stride)
{
    for (unsigned y=0; y<out_h; ++y) {
        uint16_t *row=(uint16_t *)((uint8_t *)pixels+y*stride);
        const uint8_t *source=indices+(size_t)(y*h/out_h)*w;
        for (unsigned x=0; x<out_w; ++x) row[x]=colors[source[x*w/out_w]&31];
    }
}
