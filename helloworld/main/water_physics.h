#pragma once
#include <stdint.h>
#define WATER_WAVE_MAX 20
#define WATER_WAVE_DEFAULT 5
#define WATER_VISCOSITY_DEFAULT 5.0f
#define WATER_VISCOSITY_MAX 10.0f
#define WATER_PARTICLES 1200
#define WATER_PARTICLES_DEFAULT 1200
#define WATER_PARTICLES_MIN 640
#define WATER_GRID_W 30
#define WATER_GRID_H 30
#define WATER_CONTACT_CELLS 57
#define WATER_TRAIL_SAMPLES 32

typedef struct {
    float x,y,vx,vy,ox,oy,density,pressure,near_pressure;
    float wake;
} WaterParticle;
#define WATER_BODIES 3
/* Ink bounds at 24px plus four pixels padding on each side. Shared with renderer. */
#define WATER_BODY_WIDTHS {132,202,141}
#define WATER_BODY_HEIGHT 32

typedef struct {
    /* x,y is the centre of the lower edge, matching the buoyancy samples. */
    float x,y,vx,vy,angle,angular_velocity;
    float impact_time;
    float half_width,half_height;
    float relative_density; /* Density divided by water density. */
    int rotating_drop;
    int contacts,wall_hits;
} WaterBody;
typedef struct {
    float phase,amplitude,energy,time,damping;
    float interaction_scale; /* Day 1.0, night 0.4: attraction/stir/reset. */
    WaterBody bodies[WATER_BODIES];
    int body_count;
    struct { const uint8_t *contact; int width,height; } ink[WATER_BODIES];
    int dragging; /* selected index + 1; zero means no selection */
    float grab_x,grab_y,grab_local_x,grab_local_y;
    float caption_waterline;
    int caption_afloat;
    int attracting;
    float attract_x,attract_y;
    float stir_dx,stir_dy,stir_vx,stir_vy;
    float trail_elapsed;
    unsigned trail_head;
    struct { float x,y; } trail[WATER_TRAIL_SAMPLES];
    uint8_t trail_delay[WATER_PARTICLES];
    int count;
    float inverse_radius,pressure_scale;
    uint32_t resize_seed;
    WaterParticle particles[WATER_PARTICLES];
    int16_t heads[WATER_GRID_W*WATER_GRID_H],next[WATER_PARTICLES];
    int16_t contact_heads[WATER_CONTACT_CELLS*WATER_CONTACT_CELLS];
    float surface[96],surface_velocity[96];
} WaterPhysics;
float water_height(const WaterPhysics *state,float x);
void water_physics_init(WaterPhysics *state);
void water_physics_separate_particles(WaterPhysics *state);
void water_physics_set_particle_count(WaterPhysics *state,int count);
void water_physics_step(WaterPhysics *state,float seconds,float strength);
void water_physics_step_tilt(WaterPhysics *state,float seconds,float gravity_x,float gravity_y);
void water_physics_end_tilt(WaterPhysics *state);
void water_physics_set_text_width(WaterPhysics *state,int index,int width);
void water_physics_set_body_count(WaterPhysics *state,int count);
void water_physics_build_text_contact(const uint8_t *alpha,int width,int height,uint8_t *contact);
void water_physics_set_text_contact(WaterPhysics *state,int index,const uint8_t *contact,int width,int height);
int water_physics_grab(WaterPhysics *state,float x,float y);
void water_physics_drag(WaterPhysics *state,float x,float y);
void water_physics_release(WaterPhysics *state);
void water_physics_attract(WaterPhysics *state,float x,float y);
void water_physics_stop_attract(WaterPhysics *state);

/* Positive penetration depth, or zero for disjoint rotated rectangles. */
float water_body_overlap(const WaterBody *a,const WaterBody *b);
