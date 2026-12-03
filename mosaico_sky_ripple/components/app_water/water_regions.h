// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "app_water.h"

enum {
    WATER_LAT_MIN = 327000, WATER_LAT_MAX = 391000,
    WATER_LON_MIN = 1243000, WATER_LON_MAX = 1321000,
};
#define WATER_DEFAULT_LOCATION ((water_location_t){375665, 1269780})

typedef struct {
    int16_t lon, lat; /* 0.001 degrees from 124E, 32N. */
} water_region_point_t;

typedef struct {
    uint16_t start, count;
    int16_t west, south, east, north;
} water_region_ring_t;

typedef struct {
    const char *name;
    water_location_t center;
    uint16_t first_ring, ring_count;
} water_region_t;

extern const water_region_point_t water_region_points[];
extern const water_region_ring_t water_region_rings[];
extern const water_region_t water_regions[];
extern const unsigned water_regions_count;
extern const unsigned water_region_rings_count;

void water_location_clamp(water_location_t *location);
const water_region_t *water_region_at(water_location_t location);
