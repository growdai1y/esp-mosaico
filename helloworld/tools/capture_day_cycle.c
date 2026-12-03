#include "water_scene.h"
#include "water_captions.h"
#include "water_time_policy.h"
#include "weather_service.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static WaterPhysics physics;
static WaterText text[WATER_BODIES];
static WaterSceneSnapshot scene;
static uint16_t frame[480*480];
/* The exporter has no network or worker; all data/time is explicit input. */
void weather_service_get(WeatherServiceState *s){memset(s,0,sizeof *s);}
bool weather_service_search(const char *q){(void)q;return false;}
bool weather_service_search_places(const char *q){(void)q;return false;}
bool weather_service_select(int i){(void)i;return false;}
void weather_service_refresh(void){}
static bool save(const char *folder,const char *name)
{
    char path[1024];snprintf(path,sizeof path,"%s/%s.ppm",folder,name);
    FILE *f=fopen(path,"wb");if(!f)return false;
    fprintf(f,"P6\n480 480\n255\n");
    for(int i=0;i<480*480;++i){
        const uint16_t c=frame[i];const unsigned char rgb[]={((c>>11)*255/31),(((c>>5)&63)*255/63),((c&31)*255/31)};
        if(fwrite(rgb,1,3,f)!=3){fclose(f);return false;}
    }
    return fclose(f)==0;
}
static bool capture_offset(WeatherSnapshot *weather,const WaterSettings *settings,int64_t real_now,float offset,const char *folder,const char *name)
{
    WaterTimeSlider slider={.offset_seconds=offset};
    const int64_t now=water_time_slider_now(&slider,real_now);
    const WeatherCaptionMode mode=weather_caption_mode(weather,now);
    WaterSettings active=*settings;WaterTimePolicy policy={0};
    water_physics_init(&physics);water_time_policy_apply(&policy,&active,&physics,weather,real_now);
    water_captions_apply(&physics,&active,text,mode);
    for(int i=0;i<180;++i)water_physics_step(&physics,1.0f/60,(float)active.wave);
    scene.particle_count=physics.count;scene.body_count=physics.body_count;
    scene.time_slider=slider;
    scene.caption_opacity=1;
    memcpy(scene.bodies,physics.bodies,sizeof scene.bodies);
    memcpy(scene.surface,physics.surface,sizeof scene.surface);
    for(int i=0;i<physics.count;++i){
        const WaterParticle *p=&physics.particles[i];
        scene.particles[i].x=p->x;scene.particles[i].y=p->y;scene.particles[i].density=p->density;scene.particles[i].wake=p->wake;
    }
    water_scene_render(frame,&scene,text,weather,now,3.0);
    char date[64],clock[64];weather_clock(now,weather->location.utc_offset,date,sizeof date,clock,sizeof clock);
    printf("%s | %s %s | captions=%d | %s\n",name,date,clock,physics.body_count,weather_caption_text(mode)?weather_caption_text(mode):"configured");
    return save(folder,name);
}
static bool capture(WeatherSnapshot *weather,const WaterSettings *settings,int64_t now,const char *folder,const char *name)
{
    return capture_offset(weather,settings,now,0,folder,name);
}
static bool animation(WeatherSnapshot *weather,const WaterSettings *settings,int64_t now,const char *folder,const char *name)
{
    WaterSettings active=*settings;WaterTimePolicy policy={0};
    memset(&scene,0,sizeof scene);water_physics_init(&physics);
    scene.caption_opacity=1;
    water_time_policy_apply(&policy,&active,&physics,weather,now);
    physics.damping=active.viscosity;
    water_captions_apply(&physics,&active,text,weather_caption_mode(weather,now));
    for(int i=0;i<180;++i)water_physics_step(&physics,1.0f/60,(float)active.wave);
    /* Five seconds at 20 fps, with the same brief gesture in both clips. */
    for(int n=0;n<100;++n){
        if(n>=20&&n<40)water_physics_attract(&physics,160+(n-20)*8.0f,310);
        else water_physics_stop_attract(&physics);
        for(int step=0;step<3;++step)water_physics_step(&physics,1.0f/60,(float)active.wave);
        scene.particle_count=physics.count;scene.body_count=physics.body_count;
        memcpy(scene.bodies,physics.bodies,sizeof scene.bodies);
        memcpy(scene.surface,physics.surface,sizeof scene.surface);
        for(int i=0;i<physics.count;++i){
            const WaterParticle *p=&physics.particles[i];
            scene.particles[i].x=p->x;scene.particles[i].y=p->y;
            scene.particles[i].density=p->density;scene.particles[i].wake=p->wake;
        }
        water_scene_render(frame,&scene,text,weather,now+n/20,3.0+(n+1)/20.0);
        char filename[64];snprintf(filename,sizeof filename,"%s-%03d",name,n);
        if(!save(folder,filename))return false;
    }
    return true;
}
int main(int argc,char **argv)
{
    if(argc<3||argc>4||(argc==4&&strcmp(argv[3],"--animation"))){
        fprintf(stderr,"usage: capture_day_cycle FORECAST_JSON OUTPUT_FOLDER [--animation]\n");return 1;
    }
    FILE *f=fopen(argv[1],"rb");if(!f)return 1;
    char *json=calloc(65536,1);if(!json){fclose(f);return 1;}
    const size_t n=fread(json,1,65535,f);fclose(f);
    WeatherSnapshot weather={.location=weather_default_location()};
    const char *start=json;
    if(n>=3&&(unsigned char)json[0]==0xef&&(unsigned char)json[1]==0xbb&&(unsigned char)json[2]==0xbf)start+=3;
    const bool valid=weather_parse_forecast(start,&weather);free(json);
    if(!valid||weather.day_count<3)return 1;
    WaterSettings settings;if(!water_settings_init(&settings))return 1;
    /* Deterministic clear/partly-cloudy sky makes the palette and moon visible.
       Solar times and daily moon phase remain the real regional API values. */
    weather.code=1;weather.cloud_cover=14;weather.precipitation=0;
    const WeatherDay today=weather.days[1],tomorrow=weather.days[2];
    const int64_t midnight=today.date;
    if(argc==4){
        const bool ok=animation(&weather,&settings,midnight+12*3600,argv[2],"day")&&
            animation(&weather,&settings,midnight+21*3600+30*60,argv[2],"night");
        water_settings_close_font();return ok?0:1;
    }
    struct {const char *name;int64_t now;} cases[]={
        {"01-sunrise",today.sunrise+20*60},
        {"02-noon",midnight+12*3600},
        {"03-sunset",today.sunset-30*60},
        {"04-evening",today.sunset+30*60},
        {"05-night",midnight+21*3600+30*60},
        {"06-midnight",tomorrow.date+10*60},
        {"07-dawn",tomorrow.date+4*3600},
        {"08-next-sunrise",tomorrow.sunrise+60}
    };
    bool ok=true;
    for(unsigned i=0;i<sizeof cases/sizeof *cases;++i)ok=capture(&weather,&settings,cases[i].now,argv[2],cases[i].name)&&ok;
    ok=capture_offset(&weather,&settings,tomorrow.date,-43200,argv[2],"slider-minus12")&&ok;
    ok=capture_offset(&weather,&settings,tomorrow.date,0,argv[2],"slider-realtime")&&ok;
    ok=capture_offset(&weather,&settings,tomorrow.date,43200,argv[2],"slider-plus12")&&ok;
    ok=capture_offset(&weather,&settings,tomorrow.date,21600,argv[2],"slider-return-half")&&ok;
    /* Phase comparison is explicitly synthetic, keeping one midnight scene. */
    const struct {const char *name;float phase;} phases[]={
        {"moon-waxing-crescent",0.12f},{"moon-first-quarter",0.25f},{"moon-full",0.5f},{"moon-waning-crescent",0.88f}
    };
    for(unsigned i=0;i<sizeof phases/sizeof *phases;++i){
        for(int j=0;j<weather.day_count;++j){weather.days[j].moon_phase_valid=true;weather.days[j].moon_phase=phases[i].phase;}
        ok=capture(&weather,&settings,tomorrow.date,argv[2],phases[i].name)&&ok;
    }
    water_settings_close_font();return ok?0:1;
}
