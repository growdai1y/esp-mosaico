#include "water_time_slider.h"
#include "water_settings.h"
#include "water_control_color.h"
#include <math.h>
static void pixel(uint16_t *frame,int x,int y,uint16_t color)
{
    if((unsigned)x<480&&(unsigned)y<480)frame[y*480+x]=color;
}
static void scale_label(uint16_t *frame,int center,const char *text)
{
    /* Keep small footer labels readable over both water and reflections. */
    const int x=center-30,y=462;
    water_text_draw_center(frame,x-1,y,60,text,16,0x0000);
    water_text_draw_center(frame,x+1,y,60,text,16,0x0000);
    water_text_draw_center(frame,x,y-1,60,text,16,0x0000);
    water_text_draw_center(frame,x,y+1,60,text,16,0x0000);
    water_text_draw_center(frame,x,y,60,text,16,0xffff);
}

static void light_at_center(uint16_t *frame,int cy,float flash)
{
    const float radius=16+11*(1-flash);
    const uint16_t light=water_control_rgb(190,248,252);
    const unsigned alpha=(unsigned)(186*flash);
    for(int y=-27;y<=27;++y)for(int x=-27;x<=27;++x){
        if(fabsf(x*x+y*y-radius*radius)>radius*1.7f)continue;
        uint16_t *dst=&frame[(cy+y)*480+WATER_TIME_SLIDER_CENTER+x];
        *dst=water_control_blend(*dst,light,alpha);
    }
}

static void droplet(uint16_t *frame,int thumb,int cy,uint16_t tint,const WaterTimeSlider *s)
{
    const uint16_t shadow=water_control_rgb(16,58,83);
    const uint16_t sparkle=water_control_rgb(239,254,255);
    /* Respond to slow drags early and taper the stretch at higher speeds. */
    const float motion=s->thumb_speed/(90+fabsf(s->thumb_speed));
    const float stretch=1+0.50f*fabsf(motion);
    const float rx=13*stretch,ry=13/stretch;
    for(int y=-(int)ry;y<=(int)ry;++y){
        const float v=y/ry;
        const float center=-0.29f*motion*y;
        const float span=rx*sqrtf(fmaxf(0,1-v*v));
        const int first=(int)ceilf(center-span),last=(int)floorf(center+span);
        for(int x=first;x<=last;++x){
            uint16_t *dst=&frame[(cy+y)*480+thumb+x];
            const bool edge=x==first||x==last||fabsf(v)>0.91f;
            const unsigned shade=y<1?0:(unsigned)(y*6);
            uint16_t paint=water_control_blend(tint,shadow,shade);
            unsigned alpha=s->dragging?222:179;
            if(edge){paint=water_control_blend(tint,shadow,y<2?42:136);alpha=243;}
            const float sheen_x=(x-center)/stretch+4;
            if(sheen_x*sheen_x+(y+4)*(y+4)<8){paint=sparkle;alpha=240;}
            *dst=water_control_blend(*dst,paint,alpha);
        }
    }
}

void water_time_slider_render(uint16_t *frame,const WaterTimeSlider *s,float daylight)
{
    const int thumb=(int)lroundf(water_time_slider_thumb_x(s)),cy=WATER_TIME_SLIDER_Y;
    const uint16_t night=water_control_rgb(153,220,245),day=water_control_rgb(255,210,113);
    const uint16_t tint=water_control_blend(night,day,(unsigned)(255*fmaxf(0,fminf(1,daylight))));
    if(s->center_flash>0)light_at_center(frame,cy,s->center_flash);
    for(int y=-4;y<=4;++y)for(int x=80;x<=400;++x){
        const int end=x<84?84-x:x>396?x-396:0;
        if(end*end+y*y>16)continue;
        uint16_t *dst=&frame[(cy+y)*480+x];
        const uint16_t color=y==-4?water_control_rgb(53,110,144):water_control_rgb(10,28,47);
        *dst=water_control_blend(*dst,color,200);
    }
    for(int x=84;x<=396;++x){
        const bool selected=(x>=240&&x<=thumb)||(x<=240&&x>=thumb);
        pixel(frame,x,cy,selected?tint:water_control_rgb(84,136,166));
        if(selected&&thumb!=240)pixel(frame,x,cy+1,water_control_blend(0x0863,tint,154));
    }
    for(int i=0;i<=4;++i){
        const int x=84+i*78,extent=i==2?5:3;
        for(int y=-extent;y<=extent;++y)pixel(frame,x,cy+y,water_control_rgb(132,181,201));
    }
    droplet(frame,thumb,cy,tint,s);
    scale_label(frame,84,"-12h");
    scale_label(frame,240,"0");
    scale_label(frame,396,"+12h");
}
