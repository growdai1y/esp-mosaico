#pragma once
#include "weather.h"
#include "water_settings.h"
/* Rendered/physical captions only; saved user settings are never overwritten. */
void water_captions_apply(WaterPhysics *physics,const WaterSettings *settings,
                          WaterText messages[WATER_BODIES],WeatherCaptionMode mode);
