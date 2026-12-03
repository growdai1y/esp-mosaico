// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "water_clock.h"
#include "esp_gsp.h"

typedef struct {
    water_datetime_t draft;
    int64_t preview_seconds;
    int64_t preview_origin;
    uint64_t return_started_ms;
    unsigned return_ms;
    int held_offset;
    int display_offset;
    int press_x;
    bool open;
    bool dragging;
    bool moved;
    bool previewing;
} water_clock_ui_t;

enum { WATER_LABEL_OPACITY = 16 };

void water_clock_ui_draw_star_name(const esp_gsp_canvas_surface_t *surface,
                                   const char *name, int x, int y, unsigned opacity);

enum {
    WATER_LOADING_SPINNER_X = 216,
    WATER_LOADING_SPINNER_Y = 184,
    WATER_LOADING_SPINNER_SIZE = 48,
};

void water_clock_ui_draw_loading(const esp_gsp_canvas_surface_t *surface, unsigned phase);
/* Returns true when the input changes the settings view or applies the clock. */
bool water_clock_ui_tap(water_clock_ui_t *view, water_clock_t *clock, uint64_t now_ms,
                        int x, int y, bool *time_applied);
/* Drag to hold a preview time. Tap the rail to resume the running clock. */
bool water_clock_ui_slider_pointer(water_clock_ui_t *view, int x, int y,
                                    bool pressed, bool new_press, int64_t live_seconds, uint64_t now_ms);
int64_t water_clock_ui_display_seconds(water_clock_ui_t *view, int64_t live_seconds, uint64_t now_ms);
void water_clock_ui_draw(const water_clock_ui_t *view,
                         const esp_gsp_canvas_surface_t *surface);
