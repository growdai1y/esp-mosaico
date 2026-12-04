// SPDX-License-Identifier: Apache-2.0
#include "water_gravity.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#define CHECK(expr) do { if (!(expr)) { fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #expr); exit(1); } } while (0)

int main(void)
{
    water_gravity_t s = {0};
    CHECK(water_gravity_sample(&s, 0, -1, 0, 0, 0, 0, 0.02f));
    CHECK(fabsf(s.y - 1) < 0.001f);
    /* A short lateral acceleration must not rotate a stationary tank. */
    for (int i = 0; i < 5; ++i)
        CHECK(water_gravity_sample(&s, 0.8f, -1, 0, 0, 0, 0, 0.02f));
    CHECK(fabsf(s.x) < 0.05f);
    /* Rotate 90 degrees around sensor Z while acceleration is unreliable. */
    for (int i = 0; i < 50; ++i)
        CHECK(water_gravity_sample(&s, 0, 0, 0, 0, 0, 90, 0.02f));
    CHECK(s.x > 0.99f && fabsf(s.y) < 0.02f);
    /* No gyroscope is represented by NaNs: settle using acceleration only. */
    for (int i = 0; i < 300; ++i)
        CHECK(water_gravity_sample(&s, 0, -1, 0, NAN, NAN, NAN, 0.02f));
    CHECK(s.y > 0.99f && fabsf(s.x) < 0.02f);
    /* Accel-only recovery must not lock forever at the antipodal direction. */
    for (int i = 0; i < 300; ++i)
        CHECK(water_gravity_sample(&s, 0, 1, 0, NAN, NAN, NAN, 0.02f));
    CHECK(s.y < -0.99f);
    CHECK(!water_gravity_sample(&s, NAN, 0, 0, NAN, NAN, NAN, 0.02f));
    /* A stale sample must never integrate the whole missing interval. */
    CHECK(water_gravity_sample(&s, 0, 0, -1, 0, 0, 180, 2.0f));
    CHECK(s.z > 0.99f && fabsf(s.x) < 0.01f);
    water_gravity_t empty = {0};
    CHECK(!water_gravity_sample(&empty, 0, 0, 0, 0, 0, 0, 0.02f));
    CHECK(!water_gravity_sample(&empty, 0, -1, 0, 0, 0, 0, 0));
    /* Measured with the camera toward the user: raw accel Y is +0.97 g.
     * Gravity must land below the screen centre, not above it. */
    water_gravity_t upright = {0};
    int screen_x, screen_y;
    CHECK(water_gravity_sample(&upright, 0.003f, 0.971f, 0.093f, 0, 0, 0, 0.02f));
    water_gravity_screen(&upright, &screen_x, &screen_y);
    CHECK(abs(screen_x) < 10 && screen_y > 980);
    water_gravity_t inverted = {0};
    CHECK(water_gravity_sample(&inverted, 0, -1, 0, 0, 0, 0, 0.02f));
    water_gravity_screen(&inverted, &screen_x, &screen_y);
    CHECK(screen_x == 0 && screen_y == -1000);
    water_gravity_t flat = {0};
    CHECK(water_gravity_sample(&flat, 0, 0, 1, 0, 0, 0, 0.02f));
    water_gravity_screen(&flat, &screen_x, &screen_y);
    CHECK(screen_x == 0 && screen_y == 0);
    water_gravity_screen(&empty, &screen_x, &screen_y);
    CHECK(screen_x == 0 && screen_y == 0);
    puts("PASS: static gravity, acceleration rejection, gyro prediction, fallback, invalid input, sample gaps");
    return 0;
}
