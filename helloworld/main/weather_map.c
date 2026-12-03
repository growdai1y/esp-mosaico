#include "weather_map.h"
#include <math.h>
#include <string.h>
static const double pi=3.14159265358979323846;
static double wrap(double value,double span){value=fmod(value,span);return value<0?value+span:value;}
static double world(int zoom){return ldexp(256.0,zoom);}
static void normalize(WeatherMap *m)
{
    const double span=world(m->zoom);
    m->x=wrap(m->x,span);m->y=fmax(0,fmin(span,m->y));
}
void weather_map_project(double lat,double lon,int z,double *x,double *y)
{
    const double span=world(z);
    lat=fmax(-85.0511287798066,fmin(85.0511287798066,lat));
    const double rad=lat*pi/180;
    *x=wrap((lon+180)/360*span,span);
    *y=fmax(0,fmin(span,(1-log(tan(rad)+1/cos(rad))/pi)/2*span));
}
void weather_map_unproject(double x,double y,int z,double *lat,double *lon)
{
    const double span=world(z);
    *lon=wrap(x,span)/span*360-180;
    *lat=atan(sinh(pi*(1-2*fmax(0,fmin(span,y))/span)))*180/pi;
}
void weather_map_init(WeatherMap *m,double lat,double lon)
{
    memset(m,0,sizeof *m);m->zoom=12;m->latitude=lat;m->longitude=lon;
    weather_map_project(lat,lon,m->zoom,&m->x,&m->y);
}
bool weather_map_zoom(WeatherMap *m,int d)
{
    const int z=m->zoom+d;
    if(z<WEATHER_MAP_ZOOM_MIN||z>WEATHER_MAP_ZOOM_MAX||z==m->zoom)return false;
    m->x=ldexp(m->x,d);m->y=ldexp(m->y,d);m->zoom=z;
    m->pressed=m->dragged=false;normalize(m);return true;
}
WeatherMapEvent weather_map_pointer(WeatherMap *m,int x,int y,bool pressed)
{
    const bool inside=x>=WEATHER_MAP_X&&x<WEATHER_MAP_X+WEATHER_MAP_W&&
        y>=WEATHER_MAP_Y&&y<WEATHER_MAP_Y+WEATHER_MAP_H;
    if(pressed&&!m->pressed){
        if(!inside)return WEATHER_MAP_NONE;
        m->pressed=true;m->dragged=false;m->down_x=x;m->down_y=y;m->start_x=m->x;m->start_y=m->y;
        return WEATHER_MAP_NONE;
    }
    if(!m->pressed)return WEATHER_MAP_NONE;
    const int dx=x-m->down_x,dy=y-m->down_y;
    if(dx*dx+dy*dy>=64)m->dragged=true;
    if(m->dragged){
        m->x=m->start_x-dx;m->y=m->start_y-dy;normalize(m);
        if(!pressed)m->pressed=false;
        return WEATHER_MAP_MOVED;
    }
    if(!pressed){
        m->pressed=false;
        if(inside){
            weather_map_unproject(m->x+x-WEATHER_MAP_X-WEATHER_MAP_W/2,
                m->y+y-WEATHER_MAP_Y-WEATHER_MAP_H/2,m->zoom,&m->latitude,&m->longitude);
            return WEATHER_MAP_SELECTED;
        }
    }
    return WEATHER_MAP_NONE;
}
