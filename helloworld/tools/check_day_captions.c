#include "water_captions.h"
#include "weather_service.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static WaterPhysics physics;
static WaterText text[WATER_BODIES],expected;
void weather_service_get(WeatherServiceState *s){memset(s,0,sizeof *s);}
bool weather_service_search(const char *query){(void)query;return false;}
bool weather_service_select(int index){(void)index;return false;}
void weather_service_refresh(void){}
int main(void)
{
    WaterSettings settings;CHECK(water_settings_init(&settings));
    char saved[sizeof settings.messages];memcpy(saved,settings.messages,sizeof saved);
    water_physics_init(&physics);
    water_captions_apply(&physics,&settings,text,WEATHER_CAPTIONS_EVENING);
    CHECK(physics.body_count==1&&text[1].width==0&&text[2].width==0);
    water_text_rasterize("행복한 저녁!!",&expected);
    CHECK(text[0].width==expected.width&&memcmp(text[0].alpha,expected.alpha,sizeof expected.alpha)==0);
    physics.bodies[1].x=100;physics.bodies[1].y=100;
    CHECK(!water_physics_grab(&physics,100,90));
    physics.bodies[1]=physics.bodies[2]=physics.bodies[0];
    const float x=physics.bodies[0].x;
    water_physics_set_text_width(&physics,0,text[0].width+6);CHECK(fabsf(physics.bodies[0].x-x)<0.01f);
    water_captions_apply(&physics,&settings,text,WEATHER_CAPTIONS_SLEEP);
    water_text_rasterize("꿀잠 자는 밤!!",&expected);CHECK(text[0].width==expected.width);
    water_captions_apply(&physics,&settings,text,WEATHER_CAPTIONS_DAWN);
    water_text_rasterize("오늘 하루도 Good!!",&expected);CHECK(text[0].width==expected.width);
    water_captions_apply(&physics,&settings,text,WEATHER_CAPTIONS_CONFIGURED);
    CHECK(physics.body_count==3&&text[1].width>0&&text[2].width>0);
    CHECK(memcmp(saved,settings.messages,sizeof saved)==0);
    for(int i=0;i<3;++i){water_text_rasterize(settings.messages[i],&expected);CHECK(text[i].width==expected.width);}
    water_settings_close_font();puts("PASS: night has one real caption body, hidden bodies do not collide/grab, dawn restores saved texts");return 0;
}
