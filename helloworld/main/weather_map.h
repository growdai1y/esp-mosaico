#pragma once
#include <stdbool.h>
#include <stdint.h>
enum { WEATHER_MAP_X=20, WEATHER_MAP_Y=104, WEATHER_MAP_W=440, WEATHER_MAP_H=260,
       WEATHER_MAP_ZOOM_MIN=3, WEATHER_MAP_ZOOM_MAX=17, WEATHER_MAP_TILE=256 };
typedef struct {
    double x,y,latitude,longitude,start_x,start_y;
    int zoom,down_x,down_y;
    bool pressed,dragged;
} WeatherMap;
typedef enum { WEATHER_MAP_NONE, WEATHER_MAP_MOVED, WEATHER_MAP_SELECTED } WeatherMapEvent;
void weather_map_project(double latitude,double longitude,int zoom,double *x,double *y);
void weather_map_unproject(double x,double y,int zoom,double *latitude,double *longitude);
void weather_map_init(WeatherMap *map,double latitude,double longitude);
bool weather_map_zoom(WeatherMap *map,int change);
WeatherMapEvent weather_map_pointer(WeatherMap *map,int x,int y,bool pressed);
