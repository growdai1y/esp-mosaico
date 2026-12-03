#include "weather_map_ui.h"
#include "weather_service.h"
#include "weather_map_service.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int selections,service_opens,address_resolutions;
static double selected_lat,selected_lon;
static uint16_t frame[480*480];
static WeatherServiceState service;
static char rendered[2048];
void weather_service_get(WeatherServiceState *out){*out=service;}
void weather_service_resolve_address(void){++address_resolutions;}
void weather_map_service_open(const WeatherLocation *location){++service_opens;(void)location;}
void weather_map_service_close(void){}
void weather_map_service_view(const WeatherMap *map){(void)map;}
void weather_map_service_render(const WeatherMap *map,uint16_t *f){(void)map;(void)f;}
void weather_map_service_status(char *out,size_t size){snprintf(out,size,"지도 준비");}
bool weather_service_select_coordinates(double lat,double lon){++selections;selected_lat=lat;selected_lon=lon;return true;}
void water_text_draw(uint16_t *f,int x,int y,int w,const char *text,int size,uint16_t c){assert(x>=0&&x+w<=480);assert(strlen(rendered)+strlen(text)+2<sizeof rendered);strcat(rendered,text);strcat(rendered,"|");(void)f;(void)y;(void)size;(void)c;}
void water_text_draw_center(uint16_t *f,int x,int y,int w,const char *text,int size,uint16_t c){water_text_draw(f,x,y,w,text,size,c);}
int main(void)
{
#ifdef _WIN32
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
    _set_error_mode(_OUT_TO_STDERR);
#endif
    WeatherMapUi ui;WeatherLocation location=weather_default_location();
    if(weather_map_ui_open(&ui,&location,false)){
        fputs("FAIL: map must stay closed when weather startup failed\n",stderr);return 1;
    }
    assert(service_opens==0&&address_resolutions==0);
    assert(weather_map_ui_open(&ui,&location,true));
    assert(address_resolutions==1);
    assert(!weather_map_ui_pointer(&ui,240,234,true));
    assert(!weather_map_ui_pointer(&ui,240,234,false));
    assert(selections==1&&selected_lat>37.20&&selected_lat<37.21&&selected_lon>127.09&&selected_lon<127.10);
    weather_map_ui_pointer(&ui,240,234,true);weather_map_ui_pointer(&ui,290,234,true);weather_map_ui_pointer(&ui,290,234,false);
    assert(selections==1);
    const int old_zoom=ui.map.zoom;
    weather_map_ui_pointer(&ui,40,420,true);weather_map_ui_pointer(&ui,40,420,false);
    assert(ui.map.zoom==old_zoom+1&&selections==1);
    weather_map_ui_render(&ui,frame);assert(frame[0]!=0);
    service.weather=(WeatherSnapshot){.valid=true,.temperature_valid=true,
        .location=location,.code=63,.temperature_c=12.5f,.wind_speed=3.2f,.wind_direction=90};
    snprintf(service.weather.location.name,sizeof service.weather.location.name,"서울");
    rendered[0]=0;weather_map_ui_render(&ui,frame);
    if(!strstr(rendered,"12.5℃")||!strstr(rendered,"비")||!strstr(rendered,"3.2m/s")){
        fputs("FAIL: selected location weather must be visible on the map\n",stderr);return 1;
    }
    service.weather.location.latitude+=1;
    rendered[0]=0;weather_map_ui_render(&ui,frame);
    assert(!strstr(rendered,"12.5℃")&&strstr(rendered,"불러오는 중"));
    service.weather.location=location;service.weather.valid=false;service.fetching=true;
    rendered[0]=0;weather_map_ui_render(&ui,frame);
    assert(!strstr(rendered,"12.5℃")&&strstr(rendered,"불러오는 중"));
    service.fetching=false;snprintf(service.status,sizeof service.status,"날씨 연결 실패 / 다시 시도 중");
    rendered[0]=0;weather_map_ui_render(&ui,frame);assert(strstr(rendered,"날씨 연결 실패"));
    service.weather.valid=true;service.weather.temperature_valid=false;
    rendered[0]=0;weather_map_ui_render(&ui,frame);assert(strstr(rendered,"--℃")&&!strstr(rendered,"12.5℃"));
    snprintf(service.address,sizeof service.address,"경기도 화성시 동탄역로 160");
    rendered[0]=0;weather_map_ui_render(&ui,frame);
    if(!strstr(rendered,"경기도 화성시")||!strstr(rendered,"동탄역로 160")){
        fputs("FAIL: selected map location address must be visible\n",stderr);return 1;
    }
    service.weather.location.latitude+=1;rendered[0]=0;weather_map_ui_render(&ui,frame);
    assert(!strstr(rendered,"동탄역로 160"));
    service.weather.location=location;service.address[0]=0;service.locating=true;
    rendered[0]=0;weather_map_ui_render(&ui,frame);assert(strstr(rendered,"주소 확인 중"));
    service.locating=false;snprintf(service.address_status,sizeof service.address_status,"주소를 찾지 못했습니다");
    rendered[0]=0;weather_map_ui_render(&ui,frame);assert(strstr(rendered,"주소를 찾지 못했습니다"));
    weather_map_ui_pointer(&ui,240,40,false);
    if(weather_map_ui_pointer(&ui,240,40,true)!=WEATHER_MAP_UI_SEARCH){
        fputs("FAIL: map place search button must open the name keyboard\n",stderr);return 1;
    }
    weather_map_ui_pointer(&ui,240,40,false);
    assert(weather_map_ui_pointer(&ui,400,40,true)==WEATHER_MAP_UI_CLOSE);
    puts("PASS: map tap applies coordinates; drag and controls do not select; back closes");return 0;
}
