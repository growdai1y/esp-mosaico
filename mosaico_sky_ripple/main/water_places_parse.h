// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include "water_city.h"
bool water_places_url(const char *query, char *url, size_t capacity);
bool water_places_parse(const char *json, size_t length, water_city_search_t *out);
bool water_places_valid(const water_city_t *city);
bool water_places_accept(unsigned completed, unsigned latest);
