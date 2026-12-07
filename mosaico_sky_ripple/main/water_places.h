// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "water_city.h"
water_city_t water_places_load(void);
void water_places_start(void);
void water_places_search(const char *utf8, unsigned request);
void water_places_read(water_city_search_t *out);
void water_places_select(const water_city_t *city);
