// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "water_clock.h"
#include "water_regions.h"

typedef struct {
    water_location_t center;
    water_location_t pin;
    const water_region_t *region;
    const water_region_t *results[3];
    char keys[41];
    unsigned page, zoom;
    int start_x, start_y;
    water_location_t drag_origin;
    bool open, keyboard, shifted, dragging, moved, dirty, more_results;
} water_region_ui_t;

enum {
    WATER_REGION_BUTTON_LEFT = 240, WATER_REGION_BUTTON_TOP = 10,
    WATER_REGION_BUTTON_RIGHT = 466, WATER_REGION_BUTTON_BOTTOM = 82,
};

void water_region_ui_open(water_region_ui_t *view, water_location_t current);
bool water_region_ui_pointer(water_region_ui_t *view, int x, int y, bool pressed,
                             bool new_press, water_location_t *applied);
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

void water_region_ui_draw_home(water_datetime_t date, const water_region_t *region,
                               const water_weather_t *weather, bool manual, bool sample, const esp_gsp_canvas_surface_t *surface);
