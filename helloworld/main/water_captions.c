#include "water_captions.h"
#include <math.h>
#include <string.h>
void water_captions_apply(WaterPhysics *physics,const WaterSettings *settings,
                          WaterText messages[WATER_BODIES],WeatherCaptionMode mode)
{
    const char *replacement=weather_caption_text(mode);
    const int count=replacement?1:WATER_BODIES;
    if(physics->dragging)water_physics_release(physics);
    water_physics_set_body_count(physics,count);
    for(int i=0;i<WATER_BODIES;++i){
        if(i<count){
            water_text_rasterize(replacement?replacement:settings->messages[i],&messages[i]);
            water_physics_set_text_width(physics,i,messages[i].width+6);
            water_physics_set_text_contact(physics,i,messages[i].contact,messages[i].width,WATER_TEXT_HEIGHT);
        }else{
            memset(&messages[i],0,sizeof messages[i]);
            water_physics_set_text_contact(physics,i,NULL,0,0);
        }
    }
}

void water_captions_begin(WaterCaptionTransition *transition,WaterPhysics *physics,
                          const WaterSettings *settings,WaterText messages[WATER_BODIES],WeatherCaptionMode mode)
{
    *transition=(WaterCaptionTransition){.mode=mode,.entering=true};
    water_captions_apply(physics,settings,messages,mode);
}

void water_captions_step(WaterCaptionTransition *transition,WaterPhysics *physics,
                         const WaterSettings *settings,WaterText messages[WATER_BODIES],
                         WeatherCaptionMode desired,float seconds)
{
    if(transition->mode!=desired){
        transition->opacity=fmaxf(0,transition->opacity-seconds/0.15f);
        if(transition->opacity==0){
            /* Commit the newest request at zero alpha, including its collision shape. */
            water_captions_apply(physics,settings,messages,desired);
            transition->mode=desired;
            transition->entering=false;
        }
    }else if(transition->opacity<1){
        const float duration=transition->entering?0.40f:0.25f;
        transition->opacity=fminf(1,transition->opacity+seconds/duration);
    }
}
