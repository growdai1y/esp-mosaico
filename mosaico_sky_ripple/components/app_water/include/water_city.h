// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>

enum { WATER_LOCATION_SCALE = 10000, WATER_CITY_RESULTS = 6, WATER_CITY_QUERY_BYTES = 128 };
typedef struct {
    int32_t lat, lon; /* Decimal degrees in units of 0.0001. */
} water_location_t;

typedef struct {
    water_location_t location;
    char name[64], country[48], admin[64], timezone[48];
} water_city_t;

typedef enum {
    WATER_SEARCH_IDLE, WATER_SEARCH_BUSY, WATER_SEARCH_READY,
    WATER_SEARCH_OFFLINE, WATER_SEARCH_ERROR,
} water_search_state_t;

typedef struct {
    unsigned request, count;
    water_search_state_t state;
    water_city_t cities[WATER_CITY_RESULTS];
} water_city_search_t;
