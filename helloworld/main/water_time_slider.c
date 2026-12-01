#include "water_time_slider.h"
#include <math.h>
static void position(WaterTimeSlider *s,int x)
{
    const float previous=s->offset_seconds;
    float delta=(float)(x-WATER_TIME_SLIDER_CENTER);
    if(delta<-156)delta=-156;
    if(delta>156)delta=156;
    s->offset_seconds=fabsf(delta)<=2?0:delta*(WATER_TIME_SLIDER_LIMIT/156.0f);
    if(previous!=0&&s->offset_seconds==0)s->center_flash=1;
}
bool water_time_slider_pointer(WaterTimeSlider *s,int x,int y,bool pressed,bool new_press)
{
    if(!s->dragging){
        if(!pressed||!new_press||x<68||x>412||y<429||y>472)return false;
        s->dragging=true;s->returning=false;s->drag_delta=0;
        position(s,x);return true;
    }
    if(pressed){
        const float before=water_time_slider_thumb_x(s);
        position(s,x);
        s->drag_delta+=water_time_slider_thumb_x(s)-before;
    }else{
        s->dragging=false;s->release_offset=s->offset_seconds;s->return_elapsed=0;
        s->drag_delta=0;
        s->return_duration=0.30f+2.0f*fabsf(s->offset_seconds)/WATER_TIME_SLIDER_LIMIT;
        s->returning=fabsf(s->offset_seconds)>0.001f;
    }
    return true;
}
bool water_time_slider_step(WaterTimeSlider *s,float seconds)
{
    if(seconds<=0)return false;
    s->center_flash=fmaxf(0,s->center_flash-seconds/0.36f);
    const bool returning=s->returning&&!s->dragging;
    float delta=s->drag_delta;
    s->drag_delta=0;
    if(returning){
        const float before=water_time_slider_thumb_x(s);
        s->return_elapsed+=seconds;
        const float t=fminf(1,s->return_elapsed/s->return_duration);
        s->offset_seconds=s->release_offset*(1-t*t*(3-2*t));
        if(t>=1){s->offset_seconds=0;s->returning=false;s->center_flash=1;}
        delta=water_time_slider_thumb_x(s)-before;
    }
    if(delta!=0||s->thumb_speed!=0){
        const float measured=delta/fmaxf(seconds,1.0f/120);
        const float target=fmaxf(-840,fminf(840,measured));
        const float response=delta!=0?22:8.5f;
        s->thumb_speed=target+(s->thumb_speed-target)*expf(-seconds*response);
        if(delta==0&&fabsf(s->thumb_speed)<5)s->thumb_speed=0;
    }
    return returning;
}
float water_time_slider_thumb_x(const WaterTimeSlider *s)
{
    return WATER_TIME_SLIDER_CENTER+s->offset_seconds*(156.0f/WATER_TIME_SLIDER_LIMIT);
}
int64_t water_time_slider_now(const WaterTimeSlider *s,int64_t real_now)
{
    return real_now+(int64_t)lroundf(s->offset_seconds);
}
