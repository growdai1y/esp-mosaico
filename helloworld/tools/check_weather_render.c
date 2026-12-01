#include "weather_render.h"
#include "water_settings.h"
#include "weather_service.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint16_t frame[480*480],clear[480*480];
static WeatherServiceState service;
void weather_service_get(WeatherServiceState *out){*out=service;}
bool weather_service_search(const char *query){return query[0]!=0;}
bool weather_service_select(int index){return index==0;}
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
int main(void)
{
    WaterSettings settings;assert(water_settings_init(&settings));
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
    /* New weather button opens a separate region page without stealing a field. */
    water_settings_tap(&settings,310,35);assert(settings.weather_page&&settings.field==-1);
    water_settings_render(&settings,frame);weather_render_clock(frame,&s,noon);save("weather-region");
    water_settings_tap(&settings,100,155);assert(settings.field==6);
    water_settings_render(&settings,frame);weather_render_clock(frame,&s,noon);save("weather-region-edit");
    water_settings_close_font();puts("PASS: sky/clock layers and weather settings; wrote six visual fixtures");return 0;
}
