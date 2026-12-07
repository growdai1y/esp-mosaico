#include "face_render.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define check(c) do { if(!(c)) { fprintf(stderr,"FAIL %d: %s\n",__LINE__,#c); exit(1); } } while(0)
static const unsigned char stream[]={0,0,100,0,0,248,1,0,31,0,219,0,224,7,64,1};
static uint16_t original(unsigned x,unsigned y) {
    if(x>=480 || y<24 || y>=384) return 0;
    if(((y-24)*2/3)%2) return 0x07e0;
    unsigned sx=x*2/3;
    return sx<100 ? 0 : sx==100 ? 0xf800 : 0x001f;
}
static void region(face_renderer_t *r,const face_frame_t *frame,unsigned x,unsigned y,unsigned w,unsigned h,unsigned bpp) {
    size_t stride=w*bpp+7, size=stride*h;
    unsigned char *buffer=malloc(size+32);
    check(buffer); memset(buffer,0xa5,size+32);
    face_render_region(r,frame,stream,buffer,stride,x,y,w,h,bpp);
    for(unsigned row=0;row<h;row++) {
        for(unsigned col=0;col<w;col++) {
            uint16_t color=original(x+col,y+row);
            const unsigned char *p=buffer+row*stride+col*bpp;
            if(bpp==2) check(p[0]==(color&255) && p[1]==(color>>8));
            else { unsigned red=(color>>11)&31,green=(color>>5)&63,blue=color&31;
                check(p[0]==((red<<3)|(red>>2)) && p[1]==((green<<2)|(green>>4)) && p[2]==((blue<<3)|(blue>>2))); }
        }
        for(size_t i=w*bpp;i<stride;i++) check(buffer[row*stride+i]==0xa5);
    }
    for(size_t i=size;i<size+32;i++) check(buffer[i]==0xa5);
    free(buffer);
}
static void actual_assets(const char *path,face_renderer_t *renderer) {
    FILE *file=fopen(path,"rb"); check(file);
    unsigned char *data=malloc(face_pixels_size),*pixels=malloc(480*384*2);
    check(data && pixels); check(fread(data,1,face_pixels_size,file)==face_pixels_size); fclose(file);
    renderer->valid=0; /* Synthetic test used a different stream. */
    unsigned total=0;
    for(unsigned a=0;a<face_asset_count;a++) for(unsigned f=0;f<face_assets[a].count;f++) {
        const face_frame_t *frame=&face_assets[a].frames[f];
        face_render_region(renderer,frame,data,pixels,960,0,0,480,384,2);
        for(unsigned y=0;y<384;y++) {
            unsigned end=0,color=0;
            const unsigned char *run=y>=24 ? data+frame->rows[(y-24)*2/3] : NULL;
            for(unsigned x=0;x<480;x++) {
                if(run) while(end<=x*2/3) { color=run[0]|((unsigned)run[1]<<8); end+=run[2]|((unsigned)run[3]<<8); run+=4; }
                const unsigned char *p=pixels+y*960+x*2;
                check(p[0]==(color&255) && p[1]==(color>>8));
            }
        }
        total++;
    }
    free(data);free(pixels);
    printf("Optimized renderer matches reference for all %u RGB565 animation frames: PASS\n",total);
}
int main(int argc,char **argv) {
    uint32_t rows[241];
    for(unsigned i=0;i<240;i++) rows[i]=(i%2) ? 12 : 0;
    rows[240]=sizeof(stream);
    face_frame_t frame={rows,70};
    face_renderer_t *renderer=calloc(1,sizeof(*renderer)); check(renderer);
    for(unsigned bpp=2;bpp<=3;bpp++) {
        region(renderer,&frame,0,0,480,384,bpp);
        region(renderer,&frame,149,23,8,6,bpp); /* split run and 3:2 boundary */
        region(renderer,&frame,477,380,11,10,bpp); /* canvas and bottom clipping */
        region(renderer,&frame,501,1,4,4,bpp); /* entirely outside width */
        region(renderer,&frame,0,24,480,1,bpp); /* cached row after format switch */
        region(renderer,&frame,100,24,200,1,bpp);
    }
    puts("RLE span render, 3:2 scale, RGB565/RGB888, clipped regions and guards: PASS");
    if(argc>1) actual_assets(argv[1],renderer);
    free(renderer);
}
