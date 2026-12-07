// SPDX-License-Identifier: Apache-2.0
#pragma once

#include <stdint.h>

#include "esp_gsp.h"
#include "water_city.h"

typedef struct app_water *app_water_handle_t;

typedef struct {
    unsigned frames;
    unsigned physics_steps;
    unsigned inputs;
    unsigned light_changes;
    esp_gsp_err_t last_error;
} app_water_stats_t;

typedef enum {
    APP_WATER_TIME_PENDING,
    APP_WATER_TIME_UNAVAILABLE,
    APP_WATER_TIME_SYNCED,
} app_water_time_status_t;

typedef struct {
    app_water_time_status_t (*read_time)(int64_t *unix_seconds);
} app_water_clock_options_t;

typedef struct {
    int16_t temperature_tenths;
    uint16_t wind_tenths, wind_degrees;
    uint8_t code;
} water_weather_t;

typedef struct {
    water_location_t location;
    void (*select)(water_location_t location);
    bool (*read)(water_location_t location, water_weather_t *out);
    bool sample;
    water_city_t city;
    void (*select_city)(const water_city_t *city);
    void (*search)(const char *query, unsigned request);
    void (*search_read)(water_city_search_t *out);
} app_water_weather_options_t;

esp_gsp_err_t app_water_create(esp_gsp_handle_t ui, const app_water_clock_options_t *clock_options,
                               const app_water_weather_options_t *weather_options, app_water_handle_t *out);
/* Screen coordinates, with +x to the right and +y toward the bottom. */
void app_water_set_gravity(app_water_handle_t app, int x_mg, int y_mg);

/* Called by the simulator after polling stops, with the GSP instance still alive. */
app_water_stats_t app_water_stats(app_water_handle_t app);
esp_gsp_err_t app_water_destroy(app_water_handle_t *app);
