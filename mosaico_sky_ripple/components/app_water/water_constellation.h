// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "water_clock.h"

enum {
    WATER_STAR_SIZE_MAX = 5,
    WATER_STAR_LINE_WIDTH_MAX = 5,
    WATER_STAR_COLOR_COUNT = 8,
};

typedef struct {
    uint8_t show_names, star_color, star_size, line_color, line_width;
} water_constellation_style_t;

extern const water_constellation_style_t water_constellation_defaults;

bool water_constellation_style_valid(water_constellation_style_t style);
uint16_t water_constellation_color(unsigned index, uint16_t fallback);

typedef struct {
    int x, y, width;
    bool visible;
} water_constellation_label_t;

void water_constellation_labels(const water_star_t stars[WATER_STAR_COUNT],
                                water_constellation_label_t labels[WATER_CONSTELLATION_COUNT]);
void water_constellation_draw_labels(const esp_gsp_canvas_surface_t *surface,
                                     const water_constellation_label_t labels[WATER_CONSTELLATION_COUNT]);
void water_constellation_draw_touch_name(const esp_gsp_canvas_surface_t *surface,
                                        int id, int x, int y, unsigned opacity);
int water_constellation_label_at(const water_constellation_label_t labels[WATER_CONSTELLATION_COUNT],
                                 int x, int y);

typedef enum {
    WATER_CONSTELLATION_CLOSED,
    WATER_CONSTELLATION_SETTINGS,
    WATER_CONSTELLATION_INFO,
} water_constellation_page_t;

typedef struct {
    water_constellation_page_t page;
    water_constellation_style_t draft;
    water_star_t diagram[WATER_STAR_COUNT];
    int selected;
    bool dirty;
} water_constellation_view_t;

void water_constellation_open_settings(water_constellation_view_t *view,
                                       water_constellation_style_t style);
void water_constellation_open_info(water_constellation_view_t *view, int selected,
                                   const water_star_t stars[WATER_STAR_COUNT],
                                   water_constellation_style_t style);
bool water_constellation_tap(water_constellation_view_t *view, int x, int y);
void water_constellation_draw(const water_constellation_view_t *view,
                              const esp_gsp_canvas_surface_t *surface);
