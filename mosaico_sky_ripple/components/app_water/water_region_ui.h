// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "water_clock.h"
#include "water_city.h"

typedef struct {
    water_city_t current;
    water_city_search_t response;
    char text[WATER_CITY_QUERY_BYTES], keys[41];
    unsigned page, request;
    bool open, korean, shifted, dirty, submit, results;
    int pressed_x, pressed_y;
    bool pressing;
} water_region_ui_t;

enum {
    WATER_REGION_BUTTON_LEFT = 16, WATER_REGION_BUTTON_TOP = 14,
    WATER_REGION_BUTTON_RIGHT = 466, WATER_REGION_BUTTON_BOTTOM = 84,
};

void water_region_ui_open(water_region_ui_t *view, const water_city_t *current);
bool water_region_ui_pointer(water_region_ui_t *view, int x, int y, bool pressed,
                             bool new_press, water_city_t *applied);
void water_region_ui_query(const water_region_ui_t *view, char out[WATER_CITY_QUERY_BYTES]);
void water_region_ui_poll(water_region_ui_t *view, const app_water_weather_options_t *options);
void water_region_ui_draw(const water_region_ui_t *view, const esp_gsp_canvas_surface_t *surface);
typedef struct {
    water_weather_t draft;
    int active_slider;
    bool open, dirty;
} water_weather_ui_t;

typedef enum {
    WATER_WEATHER_EDIT_NONE,
    WATER_WEATHER_EDIT_APPLY,
    WATER_WEATHER_EDIT_LIVE,
} water_weather_edit_t;

void water_weather_ui_open(water_weather_ui_t *view, const water_weather_t *current);
water_weather_edit_t water_weather_ui_pointer(water_weather_ui_t *view, int x, int y,
                                             bool pressed, bool new_press);
void water_weather_ui_draw(const water_weather_ui_t *view, bool sample, const esp_gsp_canvas_surface_t *surface);

void water_region_ui_draw_home(water_datetime_t date, const water_city_t *city, int32_t utc_offset,
                               const water_weather_t *weather, bool manual, bool sample, const esp_gsp_canvas_surface_t *surface);
