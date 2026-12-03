// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "app_water.h"

void water_network_time_start(void);
bool water_network_ready(void);
app_water_time_status_t water_network_time_status(int64_t *unix_seconds);
int64_t water_network_time_load(void);
void water_network_time_save(int64_t unix_seconds);
