#include "water_time_slider.h"
#include <math.h>
static void position(WaterTimeSlider *s,int x)
{
    float delta=(float)(x-WATER_TIME_SLIDER_CENTER);
    if(delta<-156)delta=-156;
    if(delta>156)delta=156;
    s->offset_seconds=fabsf(delta)<=2?0:delta*(WATER_TIME_SLIDER_LIMIT/156.0f);
}
bool water_time_slider_pointer(WaterTimeSlider *s,int x,int y,bool pressed,bool new_press)
{
    if(!s->dragging){
        if(!pressed||!new_press||x<68||x>412||y<429||y>472)return false;
        s->dragging=true;s->returning=false;position(s,x);return true;
    }
    if(pressed)position(s,x);
    else{
        s->dragging=false;s->release_offset=s->offset_seconds;s->return_elapsed=0;
        s->return_duration=fmaxf(0.15f,1.5f*fabsf(s->offset_seconds)/WATER_TIME_SLIDER_LIMIT);
        s->returning=fabsf(s->offset_seconds)>0.001f;
    }
    return true;
}
bool water_time_slider_step(WaterTimeSlider *s,float seconds)
{
    if(!s->returning||s->dragging||seconds<=0)return false;
    s->return_elapsed+=seconds;
    const float t=fminf(1,s->return_elapsed/s->return_duration);
    s->offset_seconds=s->release_offset*(1-t*t*(3-2*t));
    if(t>=1){s->offset_seconds=0;s->returning=false;}
    return true;
}
float water_time_slider_thumb_x(const WaterTimeSlider *s)
{
    return WATER_TIME_SLIDER_CENTER+s->offset_seconds*(156.0f/WATER_TIME_SLIDER_LIMIT);
}
int64_t water_time_slider_now(const WaterTimeSlider *s,int64_t real_now)
{
    return real_now+(int64_t)lroundf(s->offset_seconds);
}
