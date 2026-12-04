// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>

/* Unit gravity in sensor coordinates. Zero-initialize before the first sample. */
typedef struct {
    float x, y, z;
    bool ready;
} water_gravity_t;

/* Acceleration in g, angular velocity in degrees/s. NaN gyro selects accel-only
 * fallback. False means no usable sample; caller must publish neutral gravity. */
bool water_gravity_sample(water_gravity_t *state, float ax, float ay, float az,
                          float wx, float wy, float wz, float seconds);

/* Mosaico display mounting: sensor +Y is screen up. Return screen gravity
 * in mg with +X right, +Y down; an unready estimator returns neutral input. */
void water_gravity_screen(const water_gravity_t *state, int *x_mg, int *y_mg);
