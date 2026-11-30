#pragma once
#include "weather.h"
typedef struct {
    bool night;
    float moon_x,moon_strength;
    float sun_x,sun_strength,sun_green,sun_blue;
    float day_amount;
    double elapsed;
    float ripple[96];
} WaterLight;
void water_light_init(WaterLight *light,const WeatherSnapshot *weather,int64_t now,double elapsed);
void water_light_colors(const WaterLight *light,float x,float y,float surface_y,float density,float wake,
                        uint16_t *core,uint16_t *edge);
