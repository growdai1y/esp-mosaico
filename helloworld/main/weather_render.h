#pragma once
#include "weather.h"
void weather_render_sky(uint16_t *frame,const WeatherSnapshot *snapshot,int64_t now,double elapsed);
void weather_render_clock(uint16_t *frame,const WeatherSnapshot *snapshot,int64_t now);
void weather_render_info(uint16_t *frame,const WeatherSnapshot *snapshot);
