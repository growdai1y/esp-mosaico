#include "water_reset.h"
#include <math.h>
static const float rotation_seconds=3.25f;
static const float tau=6.28318531f;

static float ease(float t)
{
    t=fmaxf(0,fminf(1,t));
    return t*t*(3-2*t);
}

float water_reset_angle(const WaterReset *reset)
{
    const float turn=tau*reset->phase/rotation_seconds;
    /* Slow down through the ceiling without stopping between revolutions. */
    return turn+0.52f*sinf(turn);
}

void water_reset_begin(WaterReset *reset,WaterPhysics *physics)
{
    *reset=(WaterReset){.active=true};
    water_physics_stop_attract(physics);
    water_physics_release(physics);
}

void water_reset_step(WaterReset *reset,WaterPhysics *physics,float seconds)
{
    const float scale=fmaxf(0,fminf(1,physics->interaction_scale));
    reset->phase+=seconds*scale;
    if(reset->phase>=rotation_seconds)reset->phase=fmodf(reset->phase,rotation_seconds);
    reset->gravity_ramp=fminf(1,reset->gravity_ramp+seconds*scale/0.30f);
    const float angle=water_reset_angle(reset);
    const float gravity=(360+950*ease(reset->gravity_ramp))*scale;
    water_physics_step_tilt(physics,seconds,gravity*sinf(angle),gravity*cosf(angle));
}

void water_reset_end(WaterReset *reset,WaterPhysics *physics)
{
    reset->active=false;
    water_physics_end_tilt(physics);
}
