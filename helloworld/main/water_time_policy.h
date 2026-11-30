#pragma once
#include "weather.h"
#include "water_settings.h"
typedef struct {
    bool initialized;
    int64_t last_day,last_night;
    bool night;
    int32_t day_wave;
    float day_viscosity;
} WaterTimePolicy;
/* Apply each solar period's defaults once; later manual edits survive polls. */
bool water_time_policy_apply(WaterTimePolicy *policy,WaterSettings *settings,WaterPhysics *physics,
                             const WeatherSnapshot *weather,int64_t now);
