#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { WATER_TIME_SLIDER_LEFT=84, WATER_TIME_SLIDER_RIGHT=396,
       WATER_TIME_SLIDER_CENTER=240, WATER_TIME_SLIDER_Y=449,
       WATER_TIME_SLIDER_LIMIT=12*3600 };
typedef struct {
    bool dragging,returning;
    float offset_seconds,release_offset,return_elapsed,return_duration,center_flash;
    float drag_delta,thumb_speed;
} WaterTimeSlider;
bool water_time_slider_pointer(WaterTimeSlider *slider,int x,int y,bool pressed,bool new_press);
bool water_time_slider_step(WaterTimeSlider *slider,float seconds);
float water_time_slider_thumb_x(const WaterTimeSlider *slider);
int64_t water_time_slider_now(const WaterTimeSlider *slider,int64_t real_now);
void water_time_slider_render(uint16_t *frame,const WaterTimeSlider *slider,float daylight);
