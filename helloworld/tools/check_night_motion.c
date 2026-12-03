#include "water_time_policy.h"
#include "water_reset.h"
#include "weather_service.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);return 1;}}while(0)
static WaterPhysics day,night;
void weather_service_get(WeatherServiceState *s){memset(s,0,sizeof *s);}
bool weather_service_search(const char *q){(void)q;return false;}
bool weather_service_search_places(const char *q){(void)q;return false;}
bool weather_service_select(int i){(void)i;return false;}
void weather_service_refresh(void){}
int main(void)
{
    const int64_t midnight=1795964400;
    WeatherSnapshot weather={.valid=true,.location={.utc_offset=32400},.day_count=4};
    for(int i=0;i<4;++i)weather.days[i]=(WeatherDay){.date=midnight+(i-1)*86400,
        .sunrise=midnight+(i-1)*86400+6*3600,.sunset=midnight+(i-1)*86400+18*3600};
    WaterTimePolicy policy={0};WaterSettings settings;CHECK(water_settings_init(&settings));
    CHECK(settings.wave==2&&settings.viscosity==7);
    water_physics_init(&night);
    CHECK(water_time_policy_apply(&policy,&settings,&night,&weather,midnight+18*3600));
    CHECK(settings.wave==0&&settings.viscosity==10&&night.damping==10&&night.energy==0&&night.interaction_scale<=0.5f);
    settings.wave=3;settings.viscosity=7;
    CHECK(!water_time_policy_apply(&policy,&settings,&night,&weather,midnight+21*3600));
    CHECK(!water_time_policy_apply(&policy,&settings,&night,&weather,midnight+86400+4*3600));
    CHECK(settings.wave==3&&settings.viscosity==7);
    CHECK(water_time_policy_apply(&policy,&settings,&night,&weather,midnight+86400+6*3600));
    CHECK(settings.wave==2&&settings.viscosity==7&&night.damping==7&&night.interaction_scale==1);
    settings.wave=12;settings.viscosity=2;
    CHECK(!water_time_policy_apply(&policy,&settings,&night,&weather,midnight+86400+12*3600));
    CHECK(settings.wave==12&&settings.viscosity==2);
    CHECK(water_time_policy_apply(&policy,&settings,&night,&weather,midnight+86400+18*3600));
    CHECK(settings.wave==0&&settings.viscosity==10);
    settings.wave=19;settings.viscosity=9; /* Temporary night override. */
    CHECK(!water_time_policy_apply(&policy,&settings,&night,&weather,midnight+2*86400+4*3600));
    CHECK(settings.wave==19&&settings.viscosity==9);
    CHECK(water_time_policy_apply(&policy,&settings,&night,&weather,midnight+2*86400+6*3600));
    CHECK(settings.wave==12&&settings.viscosity==2); /* Restore previous daytime user settings. */
    CHECK(water_time_policy_apply(&policy,&settings,&night,&weather,midnight+2*86400+18*3600));
    CHECK(settings.wave==0&&settings.viscosity==10); /* Every sunset reapplies defaults. */
    /* No valid solar data must not override a manual setting. */
    weather.valid=false;settings.wave=9;
    CHECK(!water_time_policy_apply(&policy,&settings,&night,&weather,midnight+86400+19*3600)&&settings.wave==9);

    water_physics_init(&day);day.count=1;day.energy=0;day.body_count=0;
    day.particles[0]=(WaterParticle){.x=360,.y=100};night=day;night.interaction_scale=0.4f;
    water_physics_attract(&day,240,100);water_physics_attract(&night,240,100);
    water_physics_step(&day,1.0f/120,0);water_physics_step(&night,1.0f/120,0);
    CHECK(fabsf(night.particles[0].vx)<=fabsf(day.particles[0].vx)*0.5f);
    WaterReset normal_reset,slow_reset;
    water_physics_init(&day);night=day;day.count=night.count=0;day.body_count=night.body_count=0;night.interaction_scale=0.4f;
    water_reset_begin(&normal_reset,&day);water_reset_begin(&slow_reset,&night);
    water_reset_step(&normal_reset,&day,0.5f);water_reset_step(&slow_reset,&night,0.5f);
    CHECK(slow_reset.phase<=normal_reset.phase*0.5f);
    water_physics_init(&day);day.count=1;day.body_count=0;
    day.particles[0]=(WaterParticle){.x=240,.y=200};night=day;night.interaction_scale=0.4f;
    water_reset_begin(&normal_reset,&day);water_reset_begin(&slow_reset,&night);
    water_reset_step(&normal_reset,&day,1.0f/120);water_reset_step(&slow_reset,&night,1.0f/120);
    CHECK(hypotf(night.particles[0].vx,night.particles[0].vy)<=0.5f*hypotf(day.particles[0].vx,day.particles[0].vy));
    /* The actual settings input accepts 10 and rejects values above 10. */
    settings.open=true;settings.field=1;strcpy(settings.input,"10");
    CHECK(water_settings_tap(&settings,400,440)&&settings.viscosity==10);
    settings.field=1;strcpy(settings.input,"11");
    CHECK(!water_settings_tap(&settings,400,440)&&settings.field==1);
    water_settings_close_font();puts("PASS: every sunset 0/10, temporary night edits, daytime preference restoration, weaker touch/reset, viscosity 0..10");return 0;
}
