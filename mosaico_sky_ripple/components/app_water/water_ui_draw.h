// SPDX-License-Identifier: Apache-2.0
#pragma once

#include "esp_gsp.h"

void water_ui_fill(const esp_gsp_canvas_surface_t *s, int x, int y, int w, int h, uint16_t color);
void water_ui_text(const esp_gsp_canvas_surface_t *s, int x, int y, const char *value,
                   int width, uint16_t color);
int water_ui_text_width(const char *text);
