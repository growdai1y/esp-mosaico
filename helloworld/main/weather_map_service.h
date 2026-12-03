#pragma once
#include "weather.h"
#include "weather_map.h"
#include <stddef.h>

void weather_map_service_open(const WeatherLocation *location);
void weather_map_service_close(void);
void weather_map_service_view(const WeatherMap *map);
void weather_map_service_step(void);
void weather_map_service_render(const WeatherMap *map,uint16_t *frame);
void weather_map_service_status(char *out,size_t size);
