#pragma once

#include <stdbool.h>
#include "water_physics.h"

typedef struct {
    bool active;
    float phase,gravity_ramp;
} WaterReset;

void water_reset_begin(WaterReset *reset,WaterPhysics *physics);
void water_reset_step(WaterReset *reset,WaterPhysics *physics,float seconds);
float water_reset_angle(const WaterReset *reset);
void water_reset_end(WaterReset *reset,WaterPhysics *physics);
