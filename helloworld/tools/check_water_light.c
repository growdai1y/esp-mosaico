#include "water_light.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static int brightness(uint16_t c){return (c>>11)*2+((c>>5)&63)*3+(c&31);}
int main(void)
{
    const int64_t midnight=1795964400;
    WeatherSnapshot s={.valid=true,.location={.utc_offset=32400},.day_count=3};
    for(int i=0;i<3;++i)s.days[i]=(WeatherDay){.date=midnight+(i-1)*86400,
        .sunrise=midnight+(i-1)*86400+6*3600,.sunset=midnight+(i-1)*86400+18*3600,
        .moon_phase_valid=true,.moon_phase=0.5f};
    WaterLight light;uint16_t core,edge,far,deep,full,crescent,cloud;
    water_light_init(&light,&s,midnight+12*3600,0);
    water_light_colors(&light,240,250,240,2,0,&core,&edge);
    CHECK(!light.night&&light.sun_strength>0);
    CHECK((core>>11)>(0x1bff>>11)+4);
    water_light_colors(&light,42,250,240,2,0,&far,&edge);CHECK(far==0x1bff&&edge==0x0a34);
    water_light_colors(&light,42,250,240,0.5f,0,&core,&edge);CHECK(core==0x1e7f);
    water_light_colors(&light,42,250,240,2,1,&core,&edge);CHECK(core==0x4fdf);
    water_light_init(&light,&s,midnight,0);CHECK(light.night);
    water_light_colors(&light,240,250,240,2,0,&full,&edge);
    water_light_colors(&light,440,250,240,2,0,&far,&edge);
    const uint16_t night_far=far;
    water_light_colors(&light,240,430,240,2,0,&deep,&edge);
    CHECK(brightness(far)<brightness(0x1bff)/2);
    CHECK(brightness(full)>brightness(far)*2&&brightness(full)>brightness(deep));
    const float first_x=light.moon_x;
    water_light_init(&light,&s,midnight+4*3600,0);CHECK(light.moon_x>first_x+100);
    water_light_colors(&light,light.moon_x,250,240,2,0,&core,&edge);
    water_light_colors(&light,50,250,240,2,0,&far,&edge);CHECK(brightness(core)>brightness(far));
    for(int i=0;i<3;++i)s.days[i].moon_phase=0.05f;
    water_light_init(&light,&s,midnight,0);
    water_light_colors(&light,240,250,240,2,0,&crescent,&edge);CHECK(brightness(crescent)<brightness(full));
    for(int i=0;i<3;++i)s.days[i].moon_phase=0.5f;
    s.cloud_cover=100;water_light_init(&light,&s,midnight,0);
    water_light_colors(&light,240,250,240,2,0,&cloud,&edge);CHECK(brightness(cloud)<brightness(full));
    water_light_init(&light,&s,midnight+8*3600,0);
    water_light_colors(&light,240,250,240,2,0,&core,&edge);CHECK(core==0x1bff&&!light.night);
    s.cloud_cover=0;
    water_light_init(&light,&s,midnight+6*3600+15*60,0);
    water_light_colors(&light,30,250,240,2,0,&core,&edge);
    water_light_colors(&light,450,250,240,2,0,&far,&deep);
    CHECK((core>>11)>(far>>11)+3); /* Warm sunrise reflection on the left. */
    CHECK((core>>11)>(core&31)); /* The reflection reads as gold, not just pale blue. */
    const uint16_t sunrise_core=core;
    water_light_colors(&light,30,430,240,2,0,&deep,&edge);CHECK((deep>>11)<(sunrise_core>>11));
    water_light_init(&light,&s,midnight+18*3600-15*60,0);
    water_light_colors(&light,450,250,240,2,0,&core,&edge);
    water_light_colors(&light,30,250,240,2,0,&far,&deep);
    CHECK((core>>11)>(far>>11)+3); /* Sunset reflection follows the sun right. */
    s.cloud_cover=100;water_light_init(&light,&s,midnight+6*3600+15*60,0);
    water_light_colors(&light,30,250,240,2,0,&cloud,&edge);CHECK((cloud>>11)<(sunrise_core>>11));
    /* Sunrise/sunset must not swap the palette on a single second, including
       particles below the moon at the edge of its night arc. */
    s.cloud_cover=0;
    const int boundaries[]={6*3600,18*3600};
    for(int k=0;k<2;++k){
        for(int dt=-600;dt<=600;dt+=600){
            water_light_init(&light,&s,midnight+boundaries[k]+dt,0);
            CHECK(light.sun_strength>0&&light.moon_strength>0);
            water_light_colors(&light,light.sun_x,250,240,2,0,&core,&edge);
            water_light_colors(&light,240,250,240,2,0,&far,&deep);
            CHECK((core>>11)>(far>>11)+2);
            water_light_colors(&light,light.moon_x,250,240,2,0,&core,&edge);
            CHECK(((core>>5)&63)>((far>>5)&63));
        }
        for(int x=30;x<=450;x+=210){
            uint16_t previous=0,previous_edge=0;
            for(int dt=-60;dt<=60;++dt){
                water_light_init(&light,&s,midnight+boundaries[k]+dt,0);
                water_light_colors(&light,(float)x,250,240,2,0,&core,&edge);
                if(dt>-60){
                    CHECK(abs((core>>11)-(previous>>11))<=1);
                    CHECK(abs(((core>>5)&63)-((previous>>5)&63))<=1);
                    CHECK(abs((core&31)-(previous&31))<=1);
                    CHECK(abs(((edge>>5)&63)-((previous_edge>>5)&63))<=1);
                }
                previous=core;previous_edge=edge;
            }
        }
    }
    water_light_init(&light,&s,midnight+6*3600,0);
    water_light_colors(&light,240,250,240,2,0,&core,&edge);
    CHECK(brightness(core)>brightness(night_far)&&brightness(core)<brightness(0x1bff));
    s.valid=false;water_light_init(&light,&s,midnight,0);
    water_light_colors(&light,240,250,240,2,0,&core,&edge);CHECK(core==0x1bff);
    puts("PASS: midday reflections, reflected sun and moon across the horizon, and depth/phase/cloud falloff");return 0;
}
