#include "water_light.h"
#include <math.h>
#include <string.h>
static uint16_t rgb(unsigned r,unsigned g,unsigned b){return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static float smooth(float x)
{
    x=fmaxf(0,fminf(1,x));return x*x*(3-2*x);
}
static float daylight(const WeatherSnapshot *weather,int64_t now)
{
    if(!weather->valid)return 1;
    for(int i=0;i<weather->day_count&&i<WEATHER_DAYS;++i){
        const WeatherDay *d=&weather->days[i];
        if((d->date+weather->location.utc_offset)/86400!=(now+weather->location.utc_offset)/86400||
           d->sunrise<=0||d->sunset<=d->sunrise)continue;
        /* A centred 90-minute twilight keeps the solar boundary continuous
           in both real time and fast slider previews. */
        const float dawn=smooth((float)(now-d->sunrise+2700)/5400);
        const float dusk=1-smooth((float)(now-d->sunset+2700)/5400);
        return fminf(dawn,dusk);
    }
    return 1;
}
void water_light_init(WaterLight *light,const WeatherSnapshot *weather,int64_t now,double elapsed)
{
    memset(light,0,sizeof *light);light->elapsed=elapsed;
    light->day_amount=daylight(weather,now);
    light->night=weather_caption_mode(weather,now)!=WEATHER_CAPTIONS_CONFIGURED;
    WeatherVisual v;weather_visual(weather,now,&v);
    if(v.sun_visible){
        light->sun_x=v.sun_x;light->sun_green=v.daylight_progress<0.5f?172:132;
        light->sun_blue=v.daylight_progress<0.5f?76:46;
        for(int i=0;i<weather->day_count&&i<WEATHER_DAYS;++i){
            const WeatherDay *d=&weather->days[i];
            if(now<d->sunrise||now>=d->sunset)continue;
            const float horizon_seconds=(float)fmin((double)(now-d->sunrise),(double)(d->sunset-now));
            /* Fade in/out at the exact horizon, strongest shortly afterwards
               or before sunset; disappear smoothly into the normal day. */
            light->sun_strength=0.9f*(1-smooth(horizon_seconds/2700))*smooth(horizon_seconds/300)*
                (1-0.75f*v.cloud_amount);
            break;
        }
    }
    if(v.moon_visible){
        light->moon_x=v.moon_x;
        const float illuminated=0.5f*(1-cosf(v.moon_phase*6.283185307f));
        const float altitude=0.25f+0.75f*fmaxf(0,fminf(1,(240-v.moon_y)/210));
        const float horizon_fade=smooth((240-v.moon_y)/45);
        light->moon_strength=illuminated*altitude*(1-0.75f*v.cloud_amount)*horizon_fade;
    }
    if(light->moon_strength<=0&&light->sun_strength<=0)return;
    const float phase=(float)fmod(elapsed,3600.0);
    for(int i=0;i<96;++i){
        const float y=i*5.0f;
        light->ripple[i]=9*sinf(y*0.09f+phase*1.2f)+4*sinf(y*0.23f+phase*0.7f);
    }
}
void water_light_colors(const WaterLight *light,float x,float y,float surface_y,float density,float wake,
                        uint16_t *core,uint16_t *edge)
{
    const unsigned green=density<1?205:125;
    if(light->day_amount>=1&&light->sun_strength<=0){
        /* Preserve the original daytime RGB565 palette exactly. */
        *core=wake>0?rgb(30+(unsigned)(45*wake),green+(unsigned)((248-green)*wake),255):rgb(30,green,255);
        *edge=rgb(12,70,160);return;
    }
    const float depth=fmaxf(0,y-surface_y),above=fmaxf(0,surface_y-y);
    const float row=fmaxf(0,fminf(95,y/5));const int a=(int)row,b=a<95?a+1:a;
    const float ripple=light->ripple[a]+(light->ripple[b]-light->ripple[a])*(row-a);
    const float spread=28+depth*0.1f;
    const float distance=(x-light->moon_x-ripple)/spread;
    const float band=1/(1+distance*distance);
    /* A soft, broken vertical reflection follows the moon. Surface highlights
       fade with depth, phase, low elevation, clouds, and distance from its path.
       Rational falloff avoids per-particle exp/pow on the real device. */
    const float shine=0.92f*light->moon_strength*band*band/
        ((1+depth/95)*(1+above/28));
    const float w=fmaxf(0,fminf(1,wake));
    const float r=8+22*w,g=(density<1?50:35)+55*w,blue=(density<1?104:82)+38*w;
    const float night_r=r+(174-r)*shine,night_g=g+(211-g)*shine,night_b=blue+(232-blue)*shine;
    const float day_r=wake>0?30+(unsigned)(45*wake):30;
    const float day_g=wake>0?green+(unsigned)((248-green)*wake):green;
    const float t=light->day_amount;
    float cr=night_r+(day_r-night_r)*t,cg=night_g+(day_g-night_g)*t,cb=night_b+(255-night_b)*t;
    const float er=4+71*shine,eg=15+100*shine,eb=38+112*shine;
    float rr=er+(12-er)*t,rg=eg+(70-eg)*t,rb=eb+(160-eb)*t;
    if(light->sun_strength>0){
        const float solar_distance=(x-light->sun_x-ripple)/(32+depth*0.12f);
        const float solar_band=1/(1+solar_distance*solar_distance);
        const float gold=fminf(0.85f,1.7f*light->sun_strength*solar_band*solar_band/
            ((1+depth/110)*(1+above/28)));
        cr+=(255-cr)*gold;cg+=(light->sun_green-cg)*gold;cb+=(light->sun_blue-cb)*gold;
        rr+=(190-rr)*gold*0.75f;rg+=(103-rg)*gold*0.75f;rb+=(36-rb)*gold*0.75f;
    }
    *core=rgb((unsigned)(cr+0.5f),(unsigned)(cg+0.5f),(unsigned)(cb+0.5f));
    *edge=rgb((unsigned)(rr+0.5f),(unsigned)(rg+0.5f),(unsigned)(rb+0.5f));
}
