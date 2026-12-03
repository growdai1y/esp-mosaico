#include "weather_map.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
int main(void)
{
#ifdef _WIN32
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
    double x,y,lat,lon;
    weather_map_project(0,0,3,&x,&y);assert(fabs(x-1024)<0.00001&&fabs(y-1024)<0.00001);
    weather_map_project(37.20036,127.09558,12,&x,&y);
    weather_map_unproject(x,y,12,&lat,&lon);assert(fabs(lat-37.20036)<1e-7&&fabs(lon-127.09558)<1e-7);
    weather_map_project(90,540,3,&x,&y);assert(x==0&&y>=0&&y<0.001);
    weather_map_unproject(-256,1024,3,&lat,&lon);assert(fabs(lon-135)<1e-7);
    WeatherMap map;weather_map_init(&map,37.20036,127.09558);
    const double initial_x=map.x,initial_y=map.y;
    assert(weather_map_zoom(&map,1));assert(fabs(map.x-2*initial_x)<1e-7&&fabs(map.y-2*initial_y)<1e-7);
    weather_map_pointer(&map,240,234,true);
    assert(weather_map_pointer(&map,240,234,false)==WEATHER_MAP_SELECTED);
    assert(fabs(map.latitude-37.20036)<1e-7&&fabs(map.longitude-127.09558)<1e-7);
    weather_map_pointer(&map,240,234,true);
    assert(weather_map_pointer(&map,300,234,true)==WEATHER_MAP_MOVED);
    assert(weather_map_pointer(&map,300,234,false)!=WEATHER_MAP_SELECTED);
    assert(map.x<2*initial_x);
    weather_map_pointer(&map,0,0,true);assert(weather_map_pointer(&map,240,234,false)==WEATHER_MAP_NONE);
    map.zoom=WEATHER_MAP_ZOOM_MAX;assert(!weather_map_zoom(&map,1));
    puts("PASS: projection, wrap, poles, zoom center, tap and drag");return 0;
}
