// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "app_water.h"

water_location_t water_weather_load(void);
void water_weather_start(water_location_t location);
void water_weather_select(water_location_t location);
bool water_weather_read(water_location_t location, water_weather_t *out);
