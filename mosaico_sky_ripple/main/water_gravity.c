// SPDX-License-Identifier: Apache-2.0
#include "water_gravity.h"
#include <math.h>

void water_gravity_screen(const water_gravity_t *state, int *x_mg, int *y_mg)
{
    *x_mg = state->ready ? (int)lroundf(state->x * 1000) : 0;
    *y_mg = state->ready ? (int)lroundf(-state->y * 1000) : 0;
}

bool water_gravity_sample(water_gravity_t *s, float ax, float ay, float az,
                          float wx, float wy, float wz, float seconds)
{
    if (!isfinite(seconds) || seconds <= 0 ||
            !isfinite(ax) || !isfinite(ay) || !isfinite(az)) {
        s->ready = false;
        return false;
    }
    const float magnitude = sqrtf(ax * ax + ay * ay + az * az);
    const bool trusted = isfinite(magnitude) && magnitude >= 0.85f && magnitude <= 1.15f;
    if (seconds > 0.25f) {
        s->ready = false;
    }
    if (!s->ready) {
        if (!trusted) return false;
        s->x = -ax / magnitude;
        s->y = -ay / magnitude;
        s->z = -az / magnitude;
        s->ready = true;
        return true;
    }
    float x = s->x, y = s->y, z = s->z;
    if (isfinite(wx) && isfinite(wy) && isfinite(wz)) {
        const float radians = 0.01745329252f;
        /* Body-frame gravity obeys dg/dt = g cross angular_velocity.
         * Rodrigues rotation preserves length during fast three-axis turns. */
        const float speed = sqrtf(wx * wx + wy * wy + wz * wz);
        if (speed > 0.001f && isfinite(speed)) {
            const float ux = wx / speed, uy = wy / speed, uz = wz / speed;
            const float angle = speed * radians * seconds;
            const float c = cosf(angle), sn = sinf(angle);
            const float dot = x * ux + y * uy + z * uz;
            const float nx = x * c + (y * uz - z * uy) * sn + ux * dot * (1 - c);
            const float ny = y * c + (z * ux - x * uz) * sn + uy * dot * (1 - c);
            z = z * c + (x * uy - y * ux) * sn + uz * dot * (1 - c);
            x = nx;
            y = ny;
        }
    }
    if (trusted) {
        /* Slow absolute correction removes gyro drift without following jolts. */
        const float blend = seconds / (0.6f + seconds);
        const float tx = -ax / magnitude, ty = -ay / magnitude, tz = -az / magnitude;
        const float dot = fminf(1, fmaxf(-1, x * tx + y * ty + z * tz));
        if (dot < -0.9999f) {
            /* Opposite vectors cannot be linearly blended: that locks the
             * old heading. Choose a perpendicular direction for this step. */
            const float xy = sqrtf(x * x + y * y);
            const float px = xy > 0.01f ? -y / xy : 1;
            const float py = xy > 0.01f ? x / xy : 0;
            const float angle = 3.14159265359f * blend;
            x = x * cosf(angle) + px * sinf(angle);
            y = y * cosf(angle) + py * sinf(angle);
            z *= cosf(angle);
        } else {
            x += (tx - x) * blend;
            y += (ty - y) * blend;
            z += (tz - z) * blend;
        }
    }
    const float length = sqrtf(x * x + y * y + z * z);
    if (!isfinite(length) || length < 0.01f) {
        s->ready = false;
        return false;
    }
    s->x = x / length;
    s->y = y / length;
    s->z = z / length;
    return true;
}
