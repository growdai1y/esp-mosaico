#pragma once
#include "water_settings.h"
#include "weather.h"
#include "water_time_slider.h"
typedef struct {
    int particle_count,body_count;
    struct {float x,y,density,wake;} particles[WATER_PARTICLES];
    WaterBody bodies[WATER_BODIES];
    float surface[96];
    WaterTimeSlider time_slider;
    bool reset_active;
    float reset_angle,reset_ripple,gear_turn,caption_opacity;
} WaterSceneSnapshot;
/* Shared by the hardware app, simulator and deterministic screenshot exporter. */
void water_scene_render(uint16_t *frame,const WaterSceneSnapshot *scene,
                        const WaterText messages[WATER_BODIES],const WeatherSnapshot *weather,
                        int64_t now,double elapsed);
