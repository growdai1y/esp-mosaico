// SPDX-License-Identifier: Apache-2.0
#include "water_clock_ui.h"

#include <stdlib.h>

#include "water_state.h"

enum {
    SLIDER_LEFT = 27,
    SLIDER_RIGHT = 453,
    SLIDER_X = (SLIDER_LEFT + SLIDER_RIGHT) / 2,
    SLIDER_Y = 450,
    SLIDER_TRAVEL = SLIDER_RIGHT - SLIDER_X,
    PREVIEW_LIMIT = 12 * 3600,
    SLIDER_DRAG_THRESHOLD = 4,
    RETURN_MIN_MS = 150,
    RETURN_MAX_MS = 1500,
    RETURN_SCALE = 1024,
};

static const uint8_t glyphs[91][7] = {
    ['+'] = {0, 4, 4, 31, 4, 4, 0},
    ['-'] = {0, 0, 0, 31, 0, 0, 0},
    [':'] = {0, 4, 4, 0, 4, 4, 0},
    ['0'] = {14, 17, 19, 21, 25, 17, 14},
    ['1'] = {4, 12, 4, 4, 4, 4, 14},
    ['2'] = {14, 17, 1, 2, 4, 8, 31},
    ['3'] = {30, 1, 1, 14, 1, 1, 30},
    ['4'] = {2, 6, 10, 18, 31, 2, 2},
    ['5'] = {31, 16, 16, 30, 1, 1, 30},
    ['6'] = {14, 16, 16, 30, 17, 17, 14},
    ['7'] = {31, 1, 2, 4, 8, 8, 8},
    ['8'] = {14, 17, 17, 14, 17, 17, 14},
    ['9'] = {14, 17, 17, 15, 1, 1, 14},
    ['A'] = {14, 17, 17, 31, 17, 17, 17},
    ['C'] = {14, 17, 16, 16, 16, 17, 14},
    ['D'] = {30, 17, 17, 17, 17, 17, 30},
    ['E'] = {31, 16, 16, 30, 16, 16, 31},
    ['G'] = {14, 17, 16, 23, 17, 17, 14},
    ['H'] = {17, 17, 17, 31, 17, 17, 17},
    ['I'] = {14, 4, 4, 4, 4, 4, 14},
    ['K'] = {17, 18, 20, 24, 20, 18, 17},
    ['L'] = {16, 16, 16, 16, 16, 16, 31},
    ['M'] = {17, 27, 21, 21, 17, 17, 17},
    ['N'] = {17, 25, 21, 19, 17, 17, 17},
    ['O'] = {14, 17, 17, 17, 17, 17, 14},
    ['P'] = {30, 17, 17, 30, 16, 16, 16},
    ['R'] = {30, 17, 17, 30, 20, 18, 17},
    ['S'] = {15, 16, 16, 14, 1, 1, 30},
    ['T'] = {31, 4, 4, 4, 4, 4, 4},
    ['U'] = {17, 17, 17, 17, 17, 17, 14},
    ['Y'] = {17, 17, 10, 4, 4, 4, 4},
};

static bool inside(int value, int start, int size)
{
    return value >= start && value < start + size;
}

bool water_clock_ui_slider_pointer(water_clock_ui_t *view, int x, int y,
                                    bool pressed, bool new_press, int64_t live_seconds, uint64_t now_ms)
{
    const int bounded = x < SLIDER_LEFT ? SLIDER_LEFT : x > SLIDER_RIGHT ? SLIDER_RIGHT : x;
    if (!view->dragging) {
        if (!pressed || !new_press ||
                !inside(x, SLIDER_LEFT - 12, SLIDER_RIGHT - SLIDER_LEFT + 25) ||
                !inside(y, SLIDER_Y - 28, 49)) {
            return false;
        }
        view->dragging = true;
        view->moved = false;
        view->press_x = bounded;
        view->preview_origin = live_seconds;
    }
    if (!pressed) {
        view->dragging = false;
        if (!view->moved && view->previewing && !view->return_ms) {
            view->return_started_ms = now_ms;
            const unsigned duration = RETURN_MAX_MS * (unsigned)abs(view->held_offset) / PREVIEW_LIMIT;
            view->return_ms = duration > RETURN_MIN_MS ? duration : RETURN_MIN_MS;
        }
    } else if (view->moved || abs(bounded - view->press_x) >= SLIDER_DRAG_THRESHOLD) {
        const int delta = bounded - SLIDER_X;
        view->moved = true;
        view->return_ms = 0;
        view->held_offset = abs(delta) <= 2 ? 0 : delta * PREVIEW_LIMIT / SLIDER_TRAVEL;
        view->preview_seconds = view->preview_origin + view->held_offset;
        view->previewing = true;
    }
    return true;
}

int64_t water_clock_ui_display_seconds(water_clock_ui_t *view, int64_t live_seconds, uint64_t now_ms)
{
    if (view->return_ms) {
        const uint64_t elapsed = now_ms - view->return_started_ms;
        if (elapsed < view->return_ms) {
            const int t = (int)(elapsed * RETURN_SCALE / view->return_ms);
            const int t2 = t * t / RETURN_SCALE;
            const int remaining = RETURN_SCALE - t2 * (3 * RETURN_SCALE - 2 * t) / RETURN_SCALE;
            view->display_offset = view->held_offset * remaining / RETURN_SCALE;
            return live_seconds + (view->preview_seconds - live_seconds) * remaining / RETURN_SCALE;
        }
        view->return_ms = 0;
        view->previewing = false;
    }

    view->display_offset = view->previewing ? view->held_offset : 0;
    return view->previewing ? view->preview_seconds : live_seconds;
}

static uint16_t blend(uint16_t background, uint16_t color, unsigned opacity)
{
    const unsigned inverse = WATER_LABEL_OPACITY - opacity;
    const unsigned red = ((background >> 11) * inverse + (color >> 11) * opacity) / WATER_LABEL_OPACITY;
    const unsigned green = (((background >> 5) & 63) * inverse + ((color >> 5) & 63) * opacity) /
                           WATER_LABEL_OPACITY;
    const unsigned blue = ((background & 31) * inverse + (color & 31) * opacity) / WATER_LABEL_OPACITY;
    return (uint16_t)((red << 11) | (green << 5) | blue);
}

static void fill_opacity(const esp_gsp_canvas_surface_t *s, int x, int y, int w, int h,
                         uint16_t color, unsigned opacity)
{
    const int right = x + w < s->x + s->width ? x + w : s->x + s->width;
    const int bottom = y + h < s->y + s->height ? y + h : s->y + s->height;
    const size_t stride = s->stride_bytes / sizeof(uint16_t);
    x = x > s->x ? x : s->x;
    y = y > s->y ? y : s->y;
    for (int row = y; row < bottom; ++row) {
        uint16_t *out = (uint16_t *)s->pixels + (size_t)(row - s->y) * stride;
        for (int col = x; col < right; ++col) {
            const int index = col - s->x;
            out[index] = opacity == WATER_LABEL_OPACITY ? color : blend(out[index], color, opacity);
        }
    }
}

static void fill(const esp_gsp_canvas_surface_t *s, int x, int y, int w, int h, uint16_t color)
{
    fill_opacity(s, x, y, w, h, color, WATER_LABEL_OPACITY);
}

static void text_opacity(const esp_gsp_canvas_surface_t *s, int x, int y, const char *value,
                         uint16_t color, unsigned opacity)
{
    if (y >= s->y + s->height || y + 14 <= s->y) {
        return;
    }
    for (; *value; ++value, x += WATER_LABEL_ADVANCE) {
        const uint8_t *glyph = glyphs[(unsigned char)*value];
        for (int row = 0; row < 7; ++row) {
            for (int col = 0; col < 5; ++col) {
                if (glyph[row] & (16 >> col)) {
                    fill_opacity(s, x + 2 * col, y + 2 * row, 2, 2, color, opacity);
                }
            }
        }
    }
}

static void text(const esp_gsp_canvas_surface_t *s, int x, int y, const char *value, uint16_t color)
{
    text_opacity(s, x, y, value, color, WATER_LABEL_OPACITY);
}

void water_clock_ui_draw_star_name(const esp_gsp_canvas_surface_t *surface,
                                   int x, int y, const char *name, unsigned opacity)
{
    text_opacity(surface, x + 1, y + 1, name, 0x08a5, opacity);
    text_opacity(surface, x, y, name, 0xe73f, opacity);
}

void water_clock_ui_draw_loading(const esp_gsp_canvas_surface_t *surface, unsigned phase)
{
    static const uint8_t x[] = {21, 34, 40, 34, 21, 8, 2, 8};
    static const uint8_t y[] = {2, 8, 21, 34, 40, 34, 21, 8};
    static const uint16_t shades[] = {
        0xe73f, 0xa63b, 0x7557, 0x4492, 0x33ce, 0x33ce, 0x33ce, 0x33ce,
    };

    fill(surface, 0, 0, WATER_WIDTH, WATER_HEIGHT, 0x0909);
    for (unsigned i = 0; i < 8; ++i) {
        fill(surface, WATER_LOADING_SPINNER_X + x[i], WATER_LOADING_SPINNER_Y + y[i],
             6, 6, shades[(phase - i) & 7u]);
    }
    text(surface, 168, 256, "SYNCING TIME", 0xe73f);
}


static void draw_slider(const esp_gsp_canvas_surface_t *surface, int offset)
{
    if (surface->y > SLIDER_Y + 13 || surface->y + surface->height <= SLIDER_Y - 13) {
        return;
    }
    const int thumb = SLIDER_X + offset * SLIDER_TRAVEL / PREVIEW_LIMIT;
    const int start = thumb < SLIDER_X ? thumb : SLIDER_X;
    const int end = thumb > SLIDER_X ? thumb : SLIDER_X;
    fill(surface, SLIDER_LEFT - 2, SLIDER_Y - 5, SLIDER_RIGHT - SLIDER_LEFT + 5, 11, 0x08a5);
    fill(surface, SLIDER_LEFT, SLIDER_Y - 3, SLIDER_RIGHT - SLIDER_LEFT + 1, 7, 0x53b0);
    fill(surface, SLIDER_X - 1, SLIDER_Y - 10, 3, 21, 0x85b7);
    fill(surface, start, SLIDER_Y - 3, end - start, 7, 0x85b7);
    fill(surface, thumb - 11, SLIDER_Y - 12, 23, 25, 0x18e8);
    fill(surface, thumb - 8, SLIDER_Y - 9, 17, 19, 0xc6de);
}

void water_clock_ui_draw(const water_clock_ui_t *view,
                         const esp_gsp_canvas_surface_t *surface)
{
    draw_slider(surface, view->display_offset);
}
