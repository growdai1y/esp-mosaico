#pragma once
#include "weather_map.h"
#include "weather.h"
typedef struct { WeatherMap map; bool pressed; } WeatherMapUi;
typedef enum { WEATHER_MAP_UI_NONE, WEATHER_MAP_UI_CLOSE, WEATHER_MAP_UI_SEARCH } WeatherMapUiEvent;
bool weather_map_ui_open(WeatherMapUi *ui,const WeatherLocation *location,bool weather_available);
/* Returns true when the user requests returning to weather settings. */
WeatherMapUiEvent weather_map_ui_pointer(WeatherMapUi *ui,int x,int y,bool pressed);
void weather_map_ui_render(const WeatherMapUi *ui,uint16_t *frame);
