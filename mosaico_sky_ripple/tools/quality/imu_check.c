// SPDX-License-Identifier: Apache-2.0
#include "water_state.h"
#include "water_gravity.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

/* UI styling is unrelated to this standalone physics test. */
const water_constellation_style_t water_constellation_defaults = {0};

#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

int main(void)
{
    static water_state_t water;
    water_state_init(&water);
    for (int i = 0; i < 200; ++i) {
        water_state_sample_gravity(&water, 0, -1000, 20);
        water_state_step(&water, 0);
    }
    CHECK(water.roll_cos < -16000);
    for (int i = 0; i < 400; ++i) {
        water_state_sample_gravity(&water, 10, -10, 20);
        water_state_step(&water, 0);
    }
    CHECK(water.roll_cos > 16000);
    CHECK(abs(water.roll_sin) < 100);
    CHECK(fabsf(water.spin_rate) < 0.01f);
    /* Noise in the hysteresis band must not reacquire a flat heading. */
    water_state_sample_gravity(&water, 200, 0, 20);
    CHECK(!water.has_gravity);
    water_state_sample_gravity(&water, 1000, 0, 20);
    CHECK(water.has_gravity);
    for (int i = 0; i < 200; ++i) water_state_step(&water, 0);
    CHECK(water.roll_sin > 16000 && abs(water.roll_cos) < 100);
    water_state_sample_gravity(&water, 200, 0, 20);
    CHECK(water.has_gravity);
    water_state_sample_gravity(&water, 100, 0, 20);
    CHECK(!water.has_gravity);
    /* Crossing the angle wrap is a small physical turn, not a full spin. */
    for (int i = 0; i < 200; ++i) water_state_sample_gravity(&water, 10, -1000, 20);
    water_state_sample_gravity(&water, -10, -1000, 20);
    CHECK(fabsf(water.spin_rate) < 1.1f);
    /* End-to-end measured upright sample -> screen transform -> water side. */
    water_gravity_t sensor = {0};
    CHECK(water_gravity_sample(&sensor, 0.003f, 0.971f, 0.093f, 0, 0, 0, 0.02f));
    int screen_x, screen_y;
    water_gravity_screen(&sensor, &screen_x, &screen_y);
    water_state_init(&water);
    for (int i = 0; i < 200; ++i) {
        water_state_sample_gravity(&water, screen_x, screen_y, 20);
        water_state_step(&water, 0);
    }
    CHECK(water.roll_cos > 16000 && abs(water.roll_sin) < 100);
    puts("PASS: flat posture returns to default surface");
    return 0;
}
