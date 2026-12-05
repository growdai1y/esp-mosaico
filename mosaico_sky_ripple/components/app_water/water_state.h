// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "water_constellation.h"

enum {
    WATER_WIDTH = 480,
    WATER_HEIGHT = 480,
    WATER_SKY_ROWS = 140,
    WATER_SAMPLES = 96,
    WATER_TRACERS = 1200,
    WATER_SPRAY = 64,
    WATER_SAMPLE_WIDTH = WATER_WIDTH / WATER_SAMPLES,
    WATER_FIXED = 256,
    WATER_VIEW_FIXED = 16384,
    WATER_BAND_ROWS = 16,
    WATER_BANDS = WATER_HEIGHT / WATER_BAND_ROWS,
    WATER_WEATHER_TOP = 76,
    WATER_WEATHER_STEPS_PER_FRAME = 4,
};

typedef struct {
    uint16_t reflection;
    uint16_t foam;
    uint16_t tracer;
    uint16_t lit_tracer;
} water_colors_t;

typedef struct {
    uint32_t x;
    uint16_t depth;
    uint8_t size;
    uint8_t drift;
} water_tracer_t;

typedef struct {
    int32_t x;
    int32_t y;
    int16_t vx;
    int16_t vy;
    uint8_t life;
    uint8_t size;
} water_drop_t;

typedef struct {
    uint8_t clouds, rain, snow, fog;
    int8_t warmth;
    int16_t wind_x;
    uint16_t wind;
} water_weather_style_t;

typedef struct {
    int16_t height[WATER_SAMPLES];
    int16_t speed[WATER_SAMPLES];
    uint16_t surface[WATER_WIDTH];
    water_tracer_t tracers[WATER_TRACERS];
    uint16_t tracer_y[WATER_TRACERS];
    uint16_t tracer_next[WATER_TRACERS];
    uint16_t tracer_band[WATER_BANDS];
    water_drop_t spray[WATER_SPRAY];
    uint16_t sky[WATER_HEIGHT];
    uint16_t fill[WATER_HEIGHT];
    uint32_t random;
    uint32_t steps;
    int32_t tilt;
    float gravity_angle, gravity_target, roll_velocity;
    float spin_rate, spin_acceleration;
    float slosh, slosh_velocity;
    bool has_gravity;
    int roll_sin, roll_cos, water_level;
    int32_t current;
    unsigned spray_slot;
    int surface_min;
    int surface_max;
    int visual_top;
    water_sky_t lighting;
    water_weather_style_t weather;
    water_star_t stars[WATER_STAR_COUNT];
    water_constellation_style_t constellation_style;
    water_colors_t colors;
    bool has_lighting;
} water_state_t;

/* Stars and their hit targets fade out with daylight and opaque weather. */
static inline bool water_stars_visible(const water_state_t *state)
{
    return state->lighting.light < WATER_LIGHT_TWILIGHT &&
           state->weather.clouds * 5 + state->weather.fog * 5 < WATER_LIGHT_TWILIGHT;
}

void water_state_init(water_state_t *state);
void water_state_sample_gravity(water_state_t *state, int gravity_x, int gravity_y,
                                unsigned elapsed_ms);
void water_state_step(water_state_t *state, int touch_tilt);
int water_state_prepare_frame(water_state_t *state);
void water_state_disturb(water_state_t *state, int x, int strength, bool spray);
bool water_state_set_weather(water_state_t *state, const water_weather_t *reading);
bool water_state_set_sky(water_state_t *state, water_sky_t lighting);
static inline bool water_view_rotated(const water_state_t *state)
{
    return state->roll_sin != 0 || state->roll_cos != WATER_VIEW_FIXED;
}

void water_view_point(const water_state_t *state, int *x, int *y);
void water_view_blit(const water_state_t *state, const uint16_t *scene, uint16_t *pixels, size_t stride,
                     int x, int y, int width, int height);
void water_draw(const water_state_t *state, uint16_t *pixels, size_t stride,
                int x, int y, int w, int h);
void water_draw_fixed_sky(const water_state_t *state, uint16_t *pixels, size_t stride,
                          int x, int y, int w, int h);
void water_draw_layer(const water_state_t *state, uint16_t *pixels);
