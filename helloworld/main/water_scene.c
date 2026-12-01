#include "water_scene.h"
#include "weather_render.h"
#include "water_light.h"
#include <math.h>
#include <stdlib.h>
#define WIDTH 480
#define HEIGHT 480
static void draw_text(uint16_t *frame,const WaterText *text,const WaterBody *body,unsigned opacity)
{
    const float cs=cosf(body->angle),sn=sinf(body->angle);
    const float cx=body->x+body->half_height*sn,cy=body->y-body->half_height*cs;
    const int width=text->width,height=WATER_TEXT_HEIGHT;
    const float hw=width*0.5f,hh=height*0.5f;
    const float ex=hw*fabsf(cs)+hh*fabsf(sn),ey=hw*fabsf(sn)+hh*fabsf(cs);
    const int x0=(int)fmaxf(0,floorf(cx-ex)),x1=(int)fminf(WIDTH,ceilf(cx+ex));
    const int y0=(int)fmaxf(0,floorf(cy-ey)),y1=(int)fminf(HEIGHT,ceilf(cy+ey));
    for(int y=y0;y<y1;++y){
        const float dx=x0+0.5f-cx,dy=y+0.5f-cy;
        float u=dx*cs+dy*sn+hw,v=-dx*sn+dy*cs+hh;
        for(int x=x0;x<x1;++x,u+=cs,v-=sn){
            if(u<0||u>=width||v<0||v>=height)continue;
            const unsigned alpha=(text->alpha[(int)v*width+(int)u]*opacity+127)/255;
            if(alpha==0)continue;
            uint16_t *dst=frame+y*WIDTH+x;
            const uint16_t color=0xffff;
            if(alpha==255){*dst=color;continue;}
            const unsigned inv=255-alpha;
            const unsigned r=((color>>11)*alpha+(*dst>>11)*inv+127)/255;
            const unsigned g=(((color>>5)&63)*alpha+((*dst>>5)&63)*inv+127)/255;
            const unsigned b=((color&31)*alpha+(*dst&31)*inv+127)/255;
            *dst=(uint16_t)((r<<11)|(g<<5)|b);
        }
    }
}
void water_scene_render(uint16_t *frame,const WaterSceneSnapshot *scene,
                        const WaterText messages[WATER_BODIES],const WeatherSnapshot *weather,
                        int64_t now,double elapsed)
{
    weather_render_sky(frame,weather,now,elapsed);
    WaterLight light;water_light_init(&light,weather,now,elapsed);
    for(int i=0;i<scene->particle_count;++i){
        const int x=(int)(scene->particles[i].x+0.5f),cy=(int)(scene->particles[i].y+0.5f);
        const int cx=x>WIDTH-5?WIDTH-5:x;
        int column=x/5;if(column<0)column=0;if(column>95)column=95;
        uint16_t core,edge;
        water_light_colors(&light,scene->particles[i].x,scene->particles[i].y,scene->surface[column],
                           scene->particles[i].density,scene->particles[i].wake,&core,&edge);
        static const int span[]={0,2,3,3,4,3,3,2,0};
        static const int inner[]={-1,-1,1,2,2,2,1,-1,-1};
        for(int row=0;row<9;++row){
            uint16_t *dst=frame+(cy+row-4)*WIDTH+cx;
            for(int x=-span[row];x<=span[row];++x)dst[x]=abs(x)<=inner[row]?core:edge;
        }
    }
    const float t=scene->caption_opacity;
    const unsigned opacity=(unsigned)(255*t*t*(3-2*t)+0.5f);
    if(opacity){
        for(int i=0;i<scene->body_count;++i)draw_text(frame,&messages[i],&scene->bodies[i],opacity);
    }
    water_reset_icon(frame,scene->reset_active,scene->reset_angle,scene->reset_ripple);
    water_settings_gear(frame,scene->gear_turn);
    float daylight=light.day_amount;
    if(!weather->valid){
        const int64_t seconds=(now+weather->location.utc_offset)%86400;
        /* Use the clock for the control colour while forecast times are unavailable. */
        daylight=seconds>=6*3600&&seconds<18*3600?1:0;
    }
    water_time_slider_render(frame,&scene->time_slider,daylight);
    weather_render_clock(frame,weather,now);
    weather_render_info(frame,weather);
}
