#include "face_render.h"
#include <string.h>

#define FACE_WIDTH 480u
#define FACE_TOP 24u
#define FACE_BOTTOM 384u

static unsigned read_u16(const unsigned char *p) { return (unsigned)p[0] | ((unsigned)p[1]<<8); }

static void fill565(unsigned char *dest,unsigned count,uint16_t color)
{
    /* The cache base is word-aligned; one leading pixel aligns odd spans.
     * Writing through its declared uint32_t storage permits paired stores. */
    if(((uintptr_t)dest&3u) && count) {
        dest[0]=(unsigned char)color; dest[1]=(unsigned char)(color>>8);
        dest+=2; --count;
    }
    uint32_t pair=(uint32_t)color|((uint32_t)color<<16);
    uint32_t *words=(uint32_t *)dest;
    while(count>=2) { *words++=pair; count-=2; }
    if(count) { dest=(unsigned char *)words; dest[0]=(unsigned char)color; dest[1]=(unsigned char)(color>>8); }
}

static void fill888(unsigned char *dest,unsigned count,uint16_t color)
{
    unsigned r=(color>>11)&31,g=(color>>5)&63,b=color&31;
    dest[0]=(unsigned char)((r<<3)|(r>>2));
    dest[1]=(unsigned char)((g<<2)|(g>>4));
    dest[2]=(unsigned char)((b<<3)|(b>>2));
    /* Double the initialized prefix: bounded memcpy calls, no per-pixel RGB
     * expansion. The source/destination prefixes never overlap. */
    size_t written=3,total=(size_t)count*3;
    while(written<total) {
        size_t copy=total-written;
        if(copy>written) copy=written;
        memcpy(dest+written,dest,copy);
        written+=copy;
    }
}

static void cache_row(face_renderer_t *r,const unsigned char *stream,uint32_t offset,unsigned bpp)
{
    if(r->valid && r->row_offset==offset && r->bytes_per_pixel==bpp) return;
    unsigned char *row=(unsigned char *)r->row_words;
    memset(row,0,FACE_WIDTH*bpp);
    const unsigned char *run=stream+offset;
    unsigned source_end=0,target_start=0;
    while(source_end<320) {
        uint16_t color=(uint16_t)read_u16(run);
        source_end+=read_u16(run+2);
        run+=4;
        /* floor(destination*2/3) maps to source; inverse boundary is ceil(3*s/2). */
        unsigned target_end=(source_end*3+1)/2;
        if(target_end>FACE_WIDTH) target_end=FACE_WIDTH;
        if(color && target_end>target_start) {
            unsigned char *dest=row+target_start*bpp;
            unsigned count=target_end-target_start;
            if(bpp==2) fill565(dest,count,color);
            else fill888(dest,count,color);
        }
        target_start=target_end;
    }
    r->row_offset=offset; r->bytes_per_pixel=bpp; r->valid=1;
}

void face_render_region(face_renderer_t *r,const face_frame_t *frame,
    const unsigned char *stream,void *pixels,size_t stride,unsigned x,unsigned y,
    unsigned width,unsigned height,unsigned bpp)
{
    unsigned visible=x<FACE_WIDTH ? FACE_WIDTH-x : 0;
    if(visible>width) visible=width;
    for(unsigned row=0;row<height;row++) {
        unsigned char *dest=(unsigned char *)pixels+(size_t)row*stride;
        unsigned dy=y+row;
        if(dy<FACE_TOP || dy>=FACE_BOTTOM || !visible) {
            memset(dest,0,(size_t)width*bpp);
            continue;
        }
        unsigned source_y=(dy-FACE_TOP)*2/3;
        cache_row(r,stream,frame->rows[source_y],bpp);
        memcpy(dest,(const unsigned char *)r->row_words+(size_t)x*bpp,(size_t)visible*bpp);
        if(visible<width) memset(dest+(size_t)visible*bpp,0,(size_t)(width-visible)*bpp);
    }
}
