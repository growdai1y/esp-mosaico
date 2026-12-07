// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "app_water.h"

enum {
    WATER_CLOCK_FIRST_YEAR = 2000,
    WATER_CLOCK_LAST_YEAR = 2099,
    WATER_LIGHT_TWILIGHT = 32,
    WATER_LIGHT_DAY = 64,
    WATER_HORIZON_Y = 267,
    WATER_BODY_RADIUS = 18,
    WATER_STAR_COUNT = 52,
};

typedef struct {
    int year;
    int month;
    int day;
    int hour;
    int minute;
    int second;
} water_datetime_t;

typedef struct {
    int64_t local_seconds;
    uint64_t started_ms;
} water_clock_t;

typedef struct {
    int x;
    int y;
    int visibility;  /* Reflected light, from 0 at the horizon to WATER_LIGHT_DAY. */
} water_body_t;

typedef struct {
    water_body_t sun;
    water_body_t moon;
    int light;
    int moon_x, moon_y, moon_z;  /* Direction of the lit hemisphere in screen coordinates. */
    bool dawn;
} water_sky_t;

typedef struct {
    int16_t x, y;
    uint8_t size;  /* Zero when outside the view. */
} water_star_t;

typedef enum {
    WATER_CONSTELLATION_ORION, WATER_CONSTELLATION_TAURUS, WATER_CONSTELLATION_LEO,
    WATER_CONSTELLATION_SCORPIUS, WATER_CONSTELLATION_CYGNUS, WATER_CONSTELLATION_PEGASUS,
    WATER_CONSTELLATION_COUNT,
} water_constellation_id_t;

typedef struct {
    uint8_t start, end, constellation;
} water_star_link_t;

extern const water_star_link_t water_star_links[];
extern const unsigned water_star_link_count;

void water_clock_stars(int64_t local_seconds, water_location_t where, water_star_t stars[WATER_STAR_COUNT]);
int water_clock_constellation_at(const water_star_t stars[WATER_STAR_COUNT], int x, int y);
void water_clock_constellation_diagram(int id, const water_star_t sky[WATER_STAR_COUNT],
                                       water_star_t diagram[WATER_STAR_COUNT],
                                       int center_x, int center_y, int width, int height);
bool water_clock_set(water_clock_t *clock, water_datetime_t date, uint64_t now_ms);
bool water_clock_sync(water_clock_t *clock, int64_t unix_seconds, uint64_t now_ms);
int64_t water_clock_now(const water_clock_t *clock, uint64_t now_ms);
water_datetime_t water_clock_date(int64_t local_seconds);
/* Convert the fixed astronomy reference to the selected city's calendar. */
water_datetime_t water_clock_date_in_zone(int64_t reference_seconds, const char *timezone, int32_t *utc_offset);
water_sky_t water_clock_sky(int64_t local_seconds, water_location_t where);
