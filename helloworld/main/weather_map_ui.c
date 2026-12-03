#include "weather_map_ui.h"
#include "weather_map_service.h"
#include "weather_service.h"
#include "water_settings.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void box(uint16_t *f,int x,int y,int w,int h,uint16_t c)
{
    for(int row=y;row<y+h;++row)for(int col=x;col<x+w;++col)f[row*480+col]=c;
}
static void button(uint16_t *f,int x,int y,int w,int h,const char *text)
{
    box(f,x,y,w,h,0x2249);water_text_draw_center(f,x,y+8,w,text,20,0xffff);
}
static void address_text(uint16_t *frame,const char *text)
{
    /* Conservative glyph widths keep UTF-8 addresses inside two short lines. */
    const unsigned char *cursor=(const unsigned char *)text;
    for(int row=0;row<2&&*cursor;++row){
        char line[192];size_t used=0;int width=0;
        while(*cursor){
            size_t bytes=*cursor<128?1:(*cursor&0xe0)==0xc0?2:(*cursor&0xf0)==0xe0?3:4;
            for(size_t i=1;i<bytes;++i)if(!cursor[i]||(cursor[i]&0xc0)!=0x80){bytes=1;break;}
            const int advance=*cursor<128?9:14;
            if(width+advance>(row?408:426)||used+bytes+4>=sizeof line)break;
            memcpy(line+used,cursor,bytes);used+=bytes;cursor+=bytes;width+=advance;
        }
        if(row==1&&*cursor){
            while(used&&((unsigned char)line[used-1]&0xc0)==0x80)--used;
            if(used)--used;
            memcpy(line+used,"...",3);used+=3;
        }
        line[used]=0;water_text_draw(frame,24,369+row*16,436,line,14,0xbdf7);
    }
}
bool weather_map_ui_open(WeatherMapUi *ui,const WeatherLocation *location,bool weather_available)
{
    if(!weather_available)return false;
    weather_map_init(&ui->map,location->latitude,location->longitude);ui->pressed=false;
    weather_service_resolve_address();
    weather_map_service_open(location);weather_map_service_view(&ui->map);
    return true;
}
WeatherMapUiEvent weather_map_ui_pointer(WeatherMapUi *ui,int x,int y,bool pressed)
{
    const bool down=pressed&&!ui->pressed;ui->pressed=pressed;
    if(down&&y>=16&&y<62&&x>=365&&x<460){weather_map_service_close();return WEATHER_MAP_UI_CLOSE;}
    if(down&&y>=16&&y<62&&x>=190&&x<355){weather_map_service_close();return WEATHER_MAP_UI_SEARCH;}
    if(down&&y>=403&&y<439){
        if(x>=20&&x<68)weather_map_zoom(&ui->map,1);
        else if(x>=78&&x<126)weather_map_zoom(&ui->map,-1);
        else if(x>=140&&x<460){
            weather_map_project(ui->map.latitude,ui->map.longitude,ui->map.zoom,&ui->map.x,&ui->map.y);
            ui->map.pressed=false;
        }
        weather_map_service_view(&ui->map);return false;
    }
    const WeatherMapEvent event=weather_map_pointer(&ui->map,x,y,pressed);
    if(event==WEATHER_MAP_SELECTED)
        weather_service_select_coordinates(ui->map.latitude,ui->map.longitude);
    if(event==WEATHER_MAP_MOVED)weather_map_service_view(&ui->map);
    return false;
}
void weather_map_ui_render(const WeatherMapUi *ui,uint16_t *frame)
{
    box(frame,0,0,480,480,0x0863);
    WeatherServiceState weather;weather_service_get(&weather);
    const WeatherSnapshot *snapshot=&weather.weather;
    const bool matches=fabs(snapshot->location.latitude-ui->map.latitude)<0.00001&&
        fabs(remainder(snapshot->location.longitude-ui->map.longitude,360))<0.00001;
    char title[128],summary[192],temperature[24];
    snprintf(title,sizeof title,"%s",matches&&snapshot->location.name[0]?snapshot->location.name:"날씨 지도");
    water_text_draw(frame,24,23,155,title,23,0xffff);
    button(frame,190,16,165,45,"지명 검색");
    button(frame,365,16,95,45,"뒤로");
    if(matches&&snapshot->valid){
        if(snapshot->temperature_valid)snprintf(temperature,sizeof temperature,"%.1f℃",snapshot->temperature_c);
        else snprintf(temperature,sizeof temperature,"--℃");
        snprintf(summary,sizeof summary,"%s%s  %s  %.1fm/s %s",
            strstr(weather.status,"실패")?"이전 날씨: ":"",weather_condition(snapshot->code),temperature,
            snapshot->wind_speed,weather_wind_name(snapshot->wind_direction));
    }else snprintf(summary,sizeof summary,"%s",!matches||weather.fetching||!weather.status[0]?
        "선택한 지역 날씨 불러오는 중":weather.status);
    water_text_draw(frame,24,75,436,summary,18,0xffff);
    weather_map_service_render(&ui->map,frame);
    double px,py;weather_map_project(ui->map.latitude,ui->map.longitude,ui->map.zoom,&px,&py);
    const double span=ldexp(256.0,ui->map.zoom);
    double dx=px-ui->map.x;if(dx>span/2)dx-=span;if(dx< -span/2)dx+=span;
    const int cx=WEATHER_MAP_X+WEATHER_MAP_W/2+(int)round(dx);
    const int cy=WEATHER_MAP_Y+WEATHER_MAP_H/2+(int)round(py-ui->map.y);
    for(int y=-12;y<=12;++y)for(int x=-12;x<=12;++x){
        const int xx=cx+x,yy=cy+y,d=x*x+y*y;
        if(xx<WEATHER_MAP_X||xx>=WEATHER_MAP_X+WEATHER_MAP_W||yy<WEATHER_MAP_Y||yy>=WEATHER_MAP_Y+WEATHER_MAP_H)continue;
        if(d<=100)frame[yy*480+xx]=d<36?0xf8c3:0xffff;
        else if((abs(x)<=1||abs(y)<=1)&&d<=144)frame[yy*480+xx]=0xf8c3;
    }
    char text[448];
    if(matches&&weather.address[0])snprintf(text,sizeof text,"인근 주소: %s",weather.address);
    else if(matches&&weather.address_status[0]&&!weather.locating)snprintf(text,sizeof text,"%s  %.5f, %.5f",weather.address_status,ui->map.latitude,ui->map.longitude);
    else snprintf(text,sizeof text,"주소 확인 중  %.5f, %.5f",ui->map.latitude,ui->map.longitude);
    address_text(frame,text);
    button(frame,20,403,48,36,"+");button(frame,78,403,48,36,"-");button(frame,140,403,320,36,"선택 위치로 이동");
    weather_map_service_status(text,sizeof text);water_text_draw(frame,24,442,436,text,15,0xbdf7);
    water_text_draw(frame,24,462,436,"(c) OpenStreetMap contributors / Photon",13,0xbdf7);
}
