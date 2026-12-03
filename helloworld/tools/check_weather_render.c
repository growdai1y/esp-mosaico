#include "weather_render.h"
#include "water_settings.h"
#include "weather_service.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint16_t frame[480*480],clear[480*480];
static WeatherServiceState service;
static char search_query[WATER_MESSAGE_BYTES];
static bool place_search;
void weather_service_get(WeatherServiceState *out){*out=service;}
bool weather_service_search(const char *query)
{
    if(!query[0])return false;
    place_search=false;
    snprintf(search_query,sizeof search_query,"%s",query);
    service.candidate_count=0;service.searching=true;
    snprintf(service.search_status,sizeof service.search_status,"지역 검색 중");
    return true;
}
bool weather_service_search_places(const char *query)
{
    const bool accepted=weather_service_search(query);place_search=true;return accepted;
}
bool weather_service_select(int index)
{
    if(index<0||index>=service.candidate_count)return false;
    const WeatherLocation location=service.candidates[index];
    memset(&service.weather,0,sizeof service.weather);service.weather.location=location;
    return true;
}
void weather_service_refresh(void){}
static void save(const char *name)
{
    char path[1024];snprintf(path,sizeof path,"%s/%s.ppm",WEATHER_RENDER_PATH,name);
    FILE *f=fopen(path,"wb");assert(f);fprintf(f,"P6\n480 480\n255\n");
    for(int i=0;i<480*480;++i){const uint16_t c=frame[i];unsigned char rgb[]={((c>>11)*255/31),(((c>>5)&63)*255/63),((c&31)*255/31)};fwrite(rgb,1,3,f);}fclose(f);
}
static void check_horizon(const WeatherSnapshot *s,int64_t boundary,bool sunrise)
{
    const int offsets[]={-1800,-450,0,450,1800};
    int previous_sun=0,previous_moon=0;
    for(unsigned i=0;i<sizeof offsets/sizeof *offsets;++i){
        weather_render_sky(frame,s,boundary+offsets[i],0);
        int sun=0,moon=0;
        for(int y=0;y<480;++y)for(int x=0;x<480;++x){
            const uint16_t color=frame[y*480+x];
            if(color!=0xfe68&&color!=0xfdc8&&color!=0xf77b)continue;
            assert(y<WEATHER_HORIZON_Y);
            sun+=color==0xfe68;
            moon+=color==0xf77b;
        }
        if(i){
            if(sunrise)assert(sun>previous_sun&&moon<previous_moon);
            else assert(sun<previous_sun&&moon>previous_moon);
        }
        if(offsets[i]==0)assert(sun>350&&sun<550&&moon>300&&moon<550);
        previous_sun=sun;previous_moon=moon;
    }
}
static void check_map_search(WaterSettings *settings)
{
    const WeatherSnapshot previous=service.weather;
    settings->map_page=true;settings->dirty=false;settings->error="previous error";
    snprintf(settings->input,sizeof settings->input,"previous input");
    water_settings_begin_map_search(settings);
    if(!settings->open||!settings->weather_page||!settings->map_search||settings->map_page||
       settings->field!=6||settings->keyboard!=2||settings->input[0]||
       settings->initial!=-1||settings->vowel!=-1||settings->final||settings->error||!settings->dirty){
        fputs("FAIL: map search must open a clean Korean place keyboard and suspend the map\n",stderr);exit(1);
    }
    /* Compose 동탄 through the same touch keyboard used by the device. */
    water_settings_tap(settings,125,220);water_settings_tap(settings,260,270);
    water_settings_tap(settings,125,270);water_settings_tap(settings,35,325);
    water_settings_tap(settings,350,270);water_settings_tap(settings,80,270);
    assert(water_settings_tap(settings,400,445));
    assert(strcmp(search_query,"동탄")==0);
    if(!place_search){fputs("FAIL: map search must include named places, not only cities\n",stderr);exit(1);}
    assert(settings->map_search&&!settings->map_page&&settings->weather_page&&settings->field==-1);
    assert(memcmp(&service.weather,&previous,sizeof previous)==0);
    /* Search is asynchronous: empty and out-of-range rows must keep results open. */
    water_settings_tap(settings,100,270);
    assert(settings->map_search&&!settings->map_page);
    service.searching=false;service.candidate_count=2;
    service.candidates[0]=weather_default_location();
    service.candidates[1]=(WeatherLocation){.latitude=35.1796,.longitude=129.0756,.utc_offset=32400};
    snprintf(service.candidates[1].name,sizeof service.candidates[1].name,"부산");
    snprintf(service.candidates[1].area,sizeof service.candidates[1].area,"대한민국");
    snprintf(service.candidates[1].timezone,sizeof service.candidates[1].timezone,"Asia/Seoul");
    snprintf(service.search_status,sizeof service.search_status,"지역을 선택하세요");
    water_settings_render(settings,frame);save("weather-map-search");
    assert(frame[135*480+20]==0x2249&&frame[195*480+20]==0x0863);
    assert(frame[259*480+20]==0x2249&&frame[294*480+20]==0x2249);
    water_settings_tap(settings,100,420);
    assert(settings->map_search&&!settings->map_page);
    water_settings_tap(settings,100,310);
    assert(!settings->map_search&&settings->map_page&&settings->weather_page);
    assert(service.weather.location.latitude==35.1796&&service.weather.location.longitude==129.0756);

    /* A fresh search can switch to English and retry from its results. */
    water_settings_begin_map_search(settings);
    water_settings_tap(settings,40,445);assert(settings->keyboard==0);
    water_settings_tap(settings,80,270);water_settings_tap(settings,395,220);
    assert(water_settings_tap(settings,400,445));
    assert(strcmp(search_query,"so")==0);
    water_settings_tap(settings,100,155);
    assert(settings->map_search&&!settings->map_page&&settings->field==6&&settings->keyboard==2&&!settings->input[0]);
    const WeatherSnapshot selected=service.weather;
    water_settings_tap(settings,400,35);
    assert(!settings->map_search&&settings->map_page&&settings->field==-1);
    assert(memcmp(&service.weather,&selected,sizeof selected)==0);

    water_settings_begin_map_search(settings);
    water_settings_tap(settings,40,445);water_settings_tap(settings,35,220);
    assert(water_settings_tap(settings,400,445));
    water_settings_tap(settings,400,35);
    assert(!settings->map_search&&settings->map_page&&settings->weather_page);
    assert(memcmp(&service.weather,&selected,sizeof selected)==0);

    /* Ordinary weather-region selection continues to stay on its weather page. */
    settings->map_page=false;
    water_settings_tap(settings,100,155);
    assert(!settings->map_search&&settings->field==6);
    water_settings_tap(settings,40,445);water_settings_tap(settings,35,220);
    assert(water_settings_tap(settings,400,445));
    assert(!place_search);
    service.candidate_count=1;service.candidates[0]=weather_default_location();
    water_settings_tap(settings,100,270);
    assert(!settings->map_search&&!settings->map_page&&settings->weather_page&&settings->field==-1);
}
int main(void)
{
    WaterSettings settings;assert(water_settings_init(&settings));
    WeatherSnapshot provisional={.location={.latitude=37.2,.longitude=127.1}};
    for(int i=0;i<480*480;++i)frame[i]=clear[i]=0x1234;
    weather_render_clock(frame,&provisional,1796007600);
    if(memcmp(frame,clear,sizeof frame)!=0){fputs("FAIL: unconfirmed timezone must not display a local clock\n",stderr);return 1;}
    WeatherSnapshot s={.valid=true,.location={.utc_offset=32400},.day_count=1,
        .days={{.date=1795964400,.sunrise=1795986000,.sunset=1796029200}}};
    const int64_t noon=1796007600;
    for(int i=0;i<480*480;++i)frame[i]=0x1234;
    weather_render_clock(frame,&s,noon);
    assert(frame[7*480+10]==0x1234&&frame[51*480+177]==0x1234);
    s.location=weather_default_location();
    weather_render_sky(frame,&s,noon,0);assert(frame[30*480+240]!=0);
    const uint16_t shallow=frame[285*480+100],deep=frame[470*480+100];
    if(!deep||(shallow&31)<=(deep&31)||(deep&31)<=(deep>>11)){
        fputs("FAIL: daytime water needs a blue background that darkens with depth\n",stderr);return 1;
    }
    const uint16_t before=frame[239*480+100],after=frame[240*480+100];
    if(!before||!after||abs((int)(before&31)-(int)(after&31))>2){
        fputs("FAIL: sky must blend continuously into water at the horizon\n",stderr);return 1;
    }
    weather_render_clock(frame,&s,noon);
    weather_render_info(frame,&s);
    memcpy(clear,frame,sizeof frame);
    s.temperature_valid=true;s.temperature_c=-3.4f;
    weather_render_sky(frame,&s,noon,0);weather_render_clock(frame,&s,noon);weather_render_info(frame,&s);
    assert(memcmp(frame+11*480,clear+11*480,16*480*sizeof *frame)!=0);
    assert(memcmp(frame+31*480,clear+31*480,449*480*sizeof *frame)==0);
    save("weather-noon");
    weather_render_sky(clear,&s,noon,0);
    s.code=63;s.cloud_cover=100;s.precipitation=3;s.wind_speed=5;s.wind_direction=270;
    weather_render_sky(frame,&s,noon,2);assert(memcmp(frame,clear,sizeof frame)!=0);
    weather_render_clock(frame,&s,noon);weather_render_info(frame,&s);save("weather-rain");
    s.code=0;s.cloud_cover=0;s.precipitation=0;
    weather_render_sky(frame,&s,1796040000,2);assert(frame[30*480+240]==0);
    if(frame[470*480+100]!=0){fputs("FAIL: night water should stay dark\n",stderr);return 1;}
    weather_render_clock(frame,&s,1796040000);save("weather-night");
    WeatherSnapshot lunar={.valid=true,.location={.utc_offset=32400},.day_count=3};
    for(int i=0;i<3;++i)lunar.days[i]=(WeatherDay){.date=1795964400+(i-1)*86400,
        .sunrise=1795964400+(i-1)*86400+6*3600,.sunset=1795964400+(i-1)*86400+18*3600,
        .moon_phase_valid=true,.moon_phase=0.25f};
    weather_render_sky(frame,&lunar,1795964400,0);
    if(frame[30*480+247]<0x8000||frame[30*480+233]>0x8000){fputs("FAIL: waxing quarter must illuminate the right half\n",stderr);return 1;}
    for(int i=0;i<3;++i)lunar.days[i].moon_phase=0.75f;
    weather_render_sky(frame,&lunar,1795964400,0);
    if(frame[30*480+247]>0x8000||frame[30*480+233]<0x8000){fputs("FAIL: waning quarter must illuminate the left half\n",stderr);return 1;}
    for(int i=0;i<3;++i)lunar.days[i].moon_phase=0.5f;
    weather_render_sky(frame,&lunar,1795964400,0);
    if(frame[30*480+247]<0x8000||frame[30*480+233]<0x8000){fputs("FAIL: full moon must illuminate both halves\n",stderr);return 1;}
    check_horizon(&lunar,lunar.days[1].sunrise,true);
    check_horizon(&lunar,lunar.days[1].sunset,false);
    settings.open=true;service.weather=s;
    water_settings_render(&settings,frame);weather_render_clock(frame,&s,noon);save("weather-settings");
    /* Weather settings now starts with a place search for the map. */
    water_settings_tap(&settings,310,35);
    if(!settings.weather_page||!settings.map_search||settings.field!=6||settings.keyboard!=2){
        fputs("FAIL: the weather settings button must start map place search\n",stderr);return 1;
    }
    water_settings_tap(&settings,400,35);assert(settings.map_page&&!settings.map_search);
    settings.map_page=false;
    water_settings_render(&settings,frame);weather_render_clock(frame,&s,noon);save("weather-region");
    water_settings_tap(&settings,350,155);assert(settings.map_page);
    settings.map_page=false;
    water_settings_tap(&settings,100,155);assert(settings.field==6);
    water_settings_render(&settings,frame);weather_render_clock(frame,&s,noon);save("weather-region-edit");
    check_map_search(&settings);
    water_settings_close_font();puts("PASS: sky/clock layers, weather settings, and map place search; wrote seven visual fixtures");return 0;
}
