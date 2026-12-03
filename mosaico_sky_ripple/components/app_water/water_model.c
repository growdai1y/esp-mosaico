// SPDX-License-Identifier: Apache-2.0
#include "water_state.h"

#include <string.h>

enum {
    WATER_LEVEL = 267,
    WATER_MAX_WAVE = 44 * WATER_FIXED,
    WATER_MAX_SPEED = 10 * WATER_FIXED,
};

static int clamp(int value, int lower, int upper)
{
    return value < lower ? lower : (value > upper ? upper : value);
}

static uint32_t random_next(water_state_t *state)
{
    uint32_t value = state->random;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    return state->random = value;
}

static void update_surface(water_state_t *state)
{
    state->surface_min = WATER_HEIGHT;
    state->surface_max = 0;
    for (int sample = 0; sample < WATER_SAMPLES; ++sample) {
        const int x_start = sample * WATER_SAMPLE_WIDTH;
        const int current = state->height[sample];
        const int next = sample + 1 < WATER_SAMPLES ? state->height[sample + 1] : current;
        for (int j = 0; j < WATER_SAMPLE_WIDTH; ++j) {
            const int x = x_start + j;
            const int slope = state->tilt * (x - WATER_WIDTH / 2) / (WATER_WIDTH / 2);
            const int wave = current + (next - current) * j / WATER_SAMPLE_WIDTH;
            const int y = clamp(WATER_LEVEL + (slope + wave) / WATER_FIXED,
                                WATER_SKY_ROWS + 18, WATER_HEIGHT - 65);
            state->surface[x] = (uint16_t)y;
            if (y < state->surface_min) {
                state->surface_min = y;
            }
            if (y > state->surface_max) {
                state->surface_max = y;
            }
        }
    }
}

static void index_tracers(water_state_t *state)
{
    for (unsigned band = 0; band < WATER_BANDS; ++band) {
        state->tracer_band[band] = WATER_TRACERS;
    }
    for (unsigned i = 0; i < WATER_TRACERS; ++i) {
        const water_tracer_t *tracer = &state->tracers[i];
        const int top = state->surface[tracer->x / WATER_FIXED];
        const int y = top + 4 + (tracer->depth * (WATER_HEIGHT - top - 9) >> 15);
        const unsigned band = (unsigned)y / WATER_BAND_ROWS;
        state->tracer_y[i] = (uint16_t)y;
        state->tracer_next[i] = state->tracer_band[band];
        state->tracer_band[band] = (uint16_t)i;
    }
}

void water_state_init(water_state_t *state)
{
    memset(state, 0, sizeof(*state));
    state->random = 0x9571432fu;
    for (int i = 0; i < WATER_TRACERS; ++i) {
        const uint32_t random = random_next(state);
        water_tracer_t *tracer = &state->tracers[i];
        tracer->x = (uint32_t)((i % 40) * 12) * WATER_FIXED + random % (12u * WATER_FIXED);
        tracer->depth = (uint16_t)((i / 40) * 1024 + ((random >> 12) & 1023u));
        tracer->size = (random & 7u) == 0 ? 3 : 2;
        tracer->drift = (uint8_t)(random >> 24);
    }
    update_surface(state);
    index_tracers(state);
    water_state_disturb(state, WATER_WIDTH / 3, 2 * WATER_FIXED, false);
}

void water_state_disturb(water_state_t *state, int x, int strength, bool spray)
{
    x = clamp(x, 0, WATER_WIDTH - 1);
    const int center = x / WATER_SAMPLE_WIDTH;
    strength = clamp(strength, -WATER_MAX_SPEED, WATER_MAX_SPEED);
    for (int delta = -8; delta <= 8; ++delta) {
        const int sample = center + delta;
        if (sample < 0 || sample >= WATER_SAMPLES) {
            continue;
        }
        const int distance = delta < 0 ? -delta : delta;
        const int velocity = state->speed[sample] + strength * (9 - distance) / 9;
        state->speed[sample] = (int16_t)clamp(velocity, -WATER_MAX_SPEED, WATER_MAX_SPEED);
    }
    if (!spray) {
        return;
    }
    for (unsigned i = 0; i < 16; ++i) {
        const uint32_t random = random_next(state);
        water_drop_t *drop = &state->spray[state->spray_slot++ % WATER_SPRAY];
        const int start_x = clamp(x + (int)(random & 15u) - 7, 0, WATER_WIDTH - 1);
        drop->x = start_x * WATER_FIXED;
        drop->y = (state->surface[start_x] - 4) * WATER_FIXED;
        drop->vx = (int16_t)((int)((random >> 4) & 255u) * 4 - 510);
        drop->vy = (int16_t)(-(int)((random >> 12) & 511u) - 660);
        drop->life = (uint8_t)(27 + ((random >> 21) & 15u));
        drop->size = (uint8_t)(2 + ((random >> 25) & 3u));
    }
}

static void step_tracers(water_state_t *state)
{
    const int width = WATER_WIDTH * WATER_FIXED;
    for (unsigned i = 0; i < WATER_TRACERS; ++i) {
        water_tracer_t *tracer = &state->tracers[i];
        const int sample = (int)tracer->x / (WATER_FIXED * WATER_SAMPLE_WIDTH);
        const int facing = (tracer->drift & 1u) ? 1 : -1;
        const int drift = facing * (7 + (tracer->drift >> 3));
        int x = (int)tracer->x + state->current + state->speed[sample] / 7 + drift + state->weather.wind_x / 3;
        if (x < 0) {
            x += width;
        } else if (x >= width) {
            x -= width;
        }
        tracer->x = (uint32_t)x;
    }
}

static void step_spray(water_state_t *state)
{
    for (unsigned i = 0; i < WATER_SPRAY; ++i) {
        water_drop_t *drop = &state->spray[i];
        if (!drop->life) {
            continue;
        }
        drop->x += drop->vx;
        drop->y += drop->vy;
        drop->vy += 51;
        --drop->life;
        const int x = drop->x / WATER_FIXED;
        const int y = drop->y / WATER_FIXED;
        const bool hits_water = x >= 0 && x < WATER_WIDTH && y >= state->surface[x];
        if (x < 0 || x >= WATER_WIDTH || y - drop->size < WATER_SKY_ROWS || hits_water) {
            drop->life = 0;
        }
    }
}

void water_state_step(water_state_t *state, int tilt_per_mille)
{
    const int old_tilt = state->tilt;
    const int tilt = clamp(tilt_per_mille, -1000, 1000) * WATER_FIXED * 72 / 1000;
    state->tilt += (tilt - state->tilt) / 10;
    state->current = state->current * 15 / 16 + (state->tilt - old_tilt) / 15;
    /* Read the complete old surface before integrating the new heights. */
    for (int i = 0; i < WATER_SAMPLES; ++i) {
        const int y = state->height[i];
        const int left = state->height[i > 0 ? i - 1 : i];
        const int right = state->height[i + 1 < WATER_SAMPLES ? i + 1 : i];
        const int force = (state->tilt - old_tilt) * (i - WATER_SAMPLES / 2) / 960;
        const int speed = state->speed[i];
        state->speed[i] = (int16_t)clamp(speed + (left + right - 2 * y) / 5
                                      - speed / 26 - y / 440 + force,
                                      -WATER_MAX_SPEED, WATER_MAX_SPEED);
    }
    for (int i = 0; i < WATER_SAMPLES; ++i) {
        const int y = state->height[i] + state->speed[i];
        state->height[i] = (int16_t)clamp(y, -WATER_MAX_WAVE, WATER_MAX_WAVE);
    }
    ++state->steps;
    /* Small periodic disturbances keep a still device gently moving. */
    if (state->steps % 53u == 0) {
        const uint32_t random = random_next(state);
        water_state_disturb(state, (int)(random % WATER_WIDTH), 52, false);
    }
    const unsigned wind = state->weather.wind;
    if (wind >= 15 && state->steps % (32u - wind / 16u) == 0) {
        const uint32_t random = random_next(state);
        water_state_disturb(state, (int)(random % WATER_WIDTH), 42 + wind / 2, false);
    }
    update_surface(state);
    step_tracers(state);
    step_spray(state);
}

int water_state_prepare_frame(water_state_t *state)
{
    /* Tracer bands are consumed by the renderer, after all physics steps. */
    index_tracers(state);
    int top = state->surface_min;
    for (unsigned i = 0; i < WATER_SPRAY; ++i) {
        const water_drop_t *drop = &state->spray[i];
        const int edge = drop->y / WATER_FIXED - drop->size;
        if (drop->life && edge < top) {
            top = edge;
        }
    }
    return top < WATER_SKY_ROWS ? WATER_SKY_ROWS : top;
}
