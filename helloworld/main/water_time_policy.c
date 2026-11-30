#include "water_time_policy.h"
bool water_time_policy_apply(WaterTimePolicy *p,WaterSettings *settings,WaterPhysics *physics,
                             const WeatherSnapshot *weather,int64_t now)
{
    if(!p->initialized){
        p->initialized=true;p->last_day=p->last_night=-1;
        p->day_wave=settings->wave;p->day_viscosity=settings->viscosity;
    }
    const WeatherCaptionMode mode=weather_caption_mode(weather,now);
    WeatherVisual visual;weather_visual(weather,now,&visual);
    if(mode==WEATHER_CAPTIONS_CONFIGURED&&!visual.sun_visible)return false;
    const int64_t local=now+weather->location.utc_offset;
    const int64_t today=local/86400;
    if(mode!=WEATHER_CAPTIONS_CONFIGURED){
        /* Both sides of midnight belong to the same sunset period. */
        const int64_t night_id=today-(local%86400<12*3600?1:0);
        physics->interaction_scale=0.4f;
        if(p->last_night==night_id)return false;
        if(!p->night){p->day_wave=settings->wave;p->day_viscosity=settings->viscosity;}
        p->night=true;p->last_night=night_id;
        settings->wave=0;settings->viscosity=WATER_VISCOSITY_MAX;
        physics->energy=physics->amplitude=0;physics->damping=settings->viscosity;
        settings->dirty=true;return true;
    }
    physics->interaction_scale=1;p->last_day=today;
    if(p->night){
        p->night=false;settings->wave=p->day_wave;settings->viscosity=p->day_viscosity;
        physics->damping=settings->viscosity;settings->dirty=true;return true;
    }
    p->day_wave=settings->wave;p->day_viscosity=settings->viscosity;
    return false;
}
