#pragma once
#include <stdint.h>
#define WATER_PARTICLES 2048
#define WATER_GRID_W 30
#define WATER_GRID_H 27

typedef struct {
    float x,y,vx,vy,ox,oy,density,near_density;
} WaterParticle;
typedef struct {
    float phase,amplitude,energy,time;
    float x,y,vx,vy,angle,angular_velocity;
    int contacts,wall_hits,dragging;
    float grab_dx,grab_dy,damping;
    int attracting;
    float attract_x,attract_y;
    int count;
    WaterParticle particles[WATER_PARTICLES];
    int16_t heads[WATER_GRID_W*WATER_GRID_H],next[WATER_PARTICLES];
    float surface[96],surface_velocity[96];
} WaterPhysics;
float water_height(const WaterPhysics *state,float x);
void water_physics_init(WaterPhysics *state);
void water_physics_step(WaterPhysics *state,float seconds,float strength);
int water_physics_grab(WaterPhysics *state,float x,float y);
void water_physics_drag(WaterPhysics *state,float x,float y);
void water_physics_release(WaterPhysics *state);
void water_physics_attract(WaterPhysics *state,float x,float y);
void water_physics_stop_attract(WaterPhysics *state);
