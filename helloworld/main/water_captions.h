#pragma once
#include "weather.h"
#include "water_settings.h"
typedef struct {
    WeatherCaptionMode mode;
    float opacity;
    bool entering;
} WaterCaptionTransition;
/* Rendered/physical captions only; saved user settings are never overwritten. */
void water_captions_apply(WaterPhysics *physics,const WaterSettings *settings,
                          WaterText messages[WATER_BODIES],WeatherCaptionMode mode);
void water_captions_begin(WaterCaptionTransition *transition,WaterPhysics *physics,
                          const WaterSettings *settings,WaterText messages[WATER_BODIES],WeatherCaptionMode mode);
void water_captions_step(WaterCaptionTransition *transition,WaterPhysics *physics,
                         const WaterSettings *settings,WaterText messages[WATER_BODIES],
                         WeatherCaptionMode desired,float seconds);
