#include "weather.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(void)
{
    const int64_t midnight=1795964400; /* 2026-11-30 KST */
    WeatherSnapshot s={.valid=true,.location={.utc_offset=32400},.day_count=4};
    for(int i=0;i<4;++i){
        s.days[i]=(WeatherDay){.date=midnight+(i-1)*86400,.sunrise=midnight+(i-1)*86400+7*3600,
            .sunset=midnight+(i-1)*86400+18*3600,.moon_phase_valid=true,.moon_phase=0.5f};
    }
    CHECK(weather_caption_mode(&s,midnight+18*3600-1)==WEATHER_CAPTIONS_CONFIGURED);
    CHECK(weather_caption_mode(&s,midnight+18*3600)==WEATHER_CAPTIONS_EVENING);
    CHECK(weather_caption_mode(&s,midnight+21*3600-1)==WEATHER_CAPTIONS_EVENING);
    CHECK(weather_caption_mode(&s,midnight+21*3600)==WEATHER_CAPTIONS_SLEEP);
    CHECK(weather_caption_mode(&s,midnight)==WEATHER_CAPTIONS_SLEEP);
    CHECK(weather_caption_mode(&s,midnight+4*3600-1)==WEATHER_CAPTIONS_SLEEP);
    CHECK(weather_caption_mode(&s,midnight+4*3600)==WEATHER_CAPTIONS_DAWN);
    CHECK(weather_caption_mode(&s,midnight+7*3600-1)==WEATHER_CAPTIONS_DAWN);
    CHECK(weather_caption_mode(&s,midnight+7*3600)==WEATHER_CAPTIONS_CONFIGURED);
    CHECK(strcmp(weather_caption_text(WEATHER_CAPTIONS_EVENING),"행복한 저녁!!")==0);
    CHECK(strcmp(weather_caption_text(WEATHER_CAPTIONS_SLEEP),"꿀잠 자는 밤!!")==0);
    CHECK(strcmp(weather_caption_text(WEATHER_CAPTIONS_DAWN),"오늘 하루도 Good!!")==0);
    CHECK(weather_caption_text(WEATHER_CAPTIONS_CONFIGURED)==NULL);
    WeatherVisual v;weather_visual(&s,midnight+18*3600,&v);
    CHECK(!v.daylight&&v.sun_visible&&v.moon_visible&&fabsf(v.moon_x-30)<0.01f&&fabsf(v.moon_y-240)<0.01f);
    weather_visual(&s,midnight+24*3600+1800,&v);
    CHECK(v.moon_visible&&fabsf(v.moon_x-240)<0.01f&&fabsf(v.moon_y-30)<0.01f);
    weather_visual(&s,midnight+7*3600-1,&v);
    CHECK(v.moon_visible&&v.moon_x>449.9f);
    weather_visual(&s,midnight+7*3600,&v);CHECK(v.daylight&&v.sun_visible&&v.moon_visible);
    weather_visual(&s,midnight+7*3600+600,&v);
    CHECK(v.sun_y<WEATHER_HORIZON_Y&&v.moon_y>WEATHER_HORIZON_Y&&v.moon_visible);
    s.days[1].moon_phase=0.12f;weather_visual(&s,midnight+20*3600,&v);CHECK(v.moon_phase>0.1f&&v.moon_phase<0.51f);
    uint8_t top[3],horizon[3],next_top[3],next_horizon[3];
    weather_sky_colors(&s,midnight+7*3600+1800,top,horizon);CHECK(horizon[0]>horizon[2]);
    weather_sky_colors(&s,midnight+12*3600,top,horizon);CHECK(top[2]>top[0]&&horizon[2]>horizon[0]);
    weather_sky_colors(&s,midnight+18*3600-1800,top,horizon);CHECK(horizon[0]>horizon[2]);
    for(int t=7*3600;t<18*3600;t+=11){
        weather_sky_colors(&s,midnight+t,top,horizon);
        weather_sky_colors(&s,midnight+t+1,next_top,next_horizon);
        for(int c=0;c<3;++c)CHECK(abs((int)top[c]-next_top[c])<=1&&abs((int)horizon[c]-next_horizon[c])<=1);
    }
    weather_sky_colors(&s,midnight+18*3600,top,horizon);CHECK(top[0]==0&&top[1]==0&&top[2]==0);
    s.valid=false;CHECK(weather_caption_mode(&s,midnight)==WEATHER_CAPTIONS_CONFIGURED);
    weather_visual(&s,midnight,&v);CHECK(!v.sun_visible&&!v.moon_visible);
    puts("PASS: night captions, 21/04/solar boundaries, midnight moon arc and continuous daytime palettes");return 0;
}
