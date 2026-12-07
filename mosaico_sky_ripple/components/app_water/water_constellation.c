// SPDX-License-Identifier: Apache-2.0
#include "water_constellation.h"

#include <stdlib.h>
#include <string.h>

#include "water_clock_ui.h"
#include "water_state.h"
#include "water_ui_draw.h"

enum {
    BG = 0x098c, PANEL = 0x1190, BORDER = 0x33b8,
    TEXT = 0xf75e, MUTED = 0xaebc, ACCENT = 0x4edd,
    CONTROL_LEFT = 167, CONTROL_STEP = 36, ROW_HEIGHT = 38,
    INFO_CX = 240, INFO_CY = 169, INFO_WIDTH = 354, INFO_HEIGHT = 230,
};

/* IAU names and original short descriptions. The figures use the app's star catalogue.
 * https://www.iau.org/IAU/Astronomy-FAQs/Constellations.aspx */
static const struct {
    const char *name, *title, *description[2];
} constellations[WATER_CONSTELLATION_COUNT] = {
    [WATER_CONSTELLATION_ORION] = {
        "ORION", "Orion", {"The Hunter", "Three bright stars form his belt."},
    },
    [WATER_CONSTELLATION_TAURUS] = {
        "TAURUS", "Taurus", {"The Bull", "Red Aldebaran marks the bull's eye."},
    },
    [WATER_CONSTELLATION_LEO] = {
        "LEO", "Leo", {"The Lion", "A curved line of stars traces its mane."},
    },
    [WATER_CONSTELLATION_SCORPIUS] = {
        "SCORPIUS", "Scorpius", {"The Scorpion, with its curved tail", "Red Antares glows at its heart."},
    },
    [WATER_CONSTELLATION_CYGNUS] = {
        "CYGNUS", "Cygnus", {"The Swan, wings spread in flight", "Deneb marks the tail of the Northern Cross."},
    },
    [WATER_CONSTELLATION_PEGASUS] = {
        "PEGASUS", "Pegasus", {"The Winged Horse", "Look for the stars of the Great Square."},
    },
};

static const uint16_t palette[WATER_STAR_COLOR_COUNT] = {
    0, 0xffff, 0x9edf, 0x7fda, 0xff65, 0xfdcd, 0xfbb7, 0xd5df,
};

const water_constellation_style_t water_constellation_defaults = {
    .star_size = 1, .line_width = 1,
};

bool water_constellation_style_valid(water_constellation_style_t style)
{
    return style.show_names <= 1 &&
           style.star_color < WATER_STAR_COLOR_COUNT && style.line_color < WATER_STAR_COLOR_COUNT &&
           style.star_size >= 1 && style.star_size <= WATER_STAR_SIZE_MAX &&
           style.line_width >= 1 && style.line_width <= WATER_STAR_LINE_WIDTH_MAX;
}

uint16_t water_constellation_color(unsigned index, uint16_t fallback)
{
    return index ? palette[index] : fallback;
}

static int limit(int value, int low, int high)
{
    return value < low ? low : value > high ? high : value;
}

void water_constellation_labels(const water_star_t stars[WATER_STAR_COUNT],
                                water_constellation_label_t labels[WATER_CONSTELLATION_COUNT])
{
    int x_sum[WATER_CONSTELLATION_COUNT] = {0}, y_sum[WATER_CONSTELLATION_COUNT] = {0};
    int counts[WATER_CONSTELLATION_COUNT] = {0};
    bool seen[WATER_CONSTELLATION_COUNT][WATER_STAR_COUNT] = {{false}};
    for (unsigned i = 0; i < water_star_link_count; ++i) {
        const water_star_link_t link = water_star_links[i];
        const unsigned members[] = {link.start, link.end};
        for (unsigned j = 0; j < sizeof(members) / sizeof(members[0]); ++j) {
            const unsigned index = members[j];
            const water_star_t star = stars[index];
            const unsigned id = link.constellation;
            if (!seen[id][index] && star.size) {
                seen[id][index] = true;
                x_sum[id] += star.x;
                y_sum[id] += star.y;
                ++counts[id];
            }
        }
    }
    memset(labels, 0, WATER_CONSTELLATION_COUNT * sizeof(*labels));
    for (int id = 0; id < WATER_CONSTELLATION_COUNT; ++id) {
        if (!counts[id]) continue;
        const int center_x = x_sum[id] / counts[id];
        const int width = (int)strlen(constellations[id].name) * WATER_LABEL_ADVANCE;
        const int left = limit(center_x - width / 2, 8, WATER_WIDTH - width - 8);
        const int top = limit(y_sum[id] / counts[id] - 24, 85, WATER_HORIZON_Y - 22);
        for (int y = top; y >= 85; y -= 20) {
            bool clear = true;
            for (int prev = 0; prev < id && clear; ++prev) {
                const water_constellation_label_t other = labels[prev];
                clear = !other.visible || y + 18 <= other.y || y >= other.y + 18 ||
                        left + width <= other.x || left >= other.x + other.width;
            }
            if (clear) {
                labels[id] = (water_constellation_label_t){left, y, width, true};
                break;
            }
        }
    }
}

void water_constellation_draw_labels(const esp_gsp_canvas_surface_t *s,
                                     const water_constellation_label_t labels[WATER_CONSTELLATION_COUNT])
{
    for (int id = 0; id < WATER_CONSTELLATION_COUNT; ++id) {
        const water_constellation_label_t label = labels[id];
        if (label.visible) {
            water_clock_ui_draw_star_name(s, label.x, label.y, constellations[id].name,
                                          WATER_LABEL_OPACITY);
        }
    }
}

void water_constellation_draw_touch_name(const esp_gsp_canvas_surface_t *s,
                                        int id, int x, int y, unsigned opacity)
{
    const char *name = constellations[id].name;
    const int width = (int)strlen(name) * WATER_LABEL_ADVANCE;
    const int left = limit(x - width / 2, 8, WATER_WIDTH - width - 8);
    const int top = limit(y - 24, 85, WATER_HORIZON_Y - WATER_LABEL_HEIGHT);
    water_clock_ui_draw_star_name(s, left, top, name, opacity);
}

int water_constellation_label_at(const water_constellation_label_t labels[WATER_CONSTELLATION_COUNT],
                                 int x, int y)
{
    for (int id = 0; id < WATER_CONSTELLATION_COUNT; ++id) {
        const water_constellation_label_t label = labels[id];
        if (label.visible && x >= label.x && x < label.x + label.width &&
                y >= label.y && y < label.y + 18) return id;
    }
    return -1;
}

void water_constellation_open_settings(water_constellation_view_t *view,
                                       water_constellation_style_t style)
{
    view->page = WATER_CONSTELLATION_SETTINGS;
    view->draft = style;
    view->dirty = true;
}

void water_constellation_open_info(water_constellation_view_t *view, int selected,
                                   const water_star_t stars[WATER_STAR_COUNT],
                                   water_constellation_style_t style)
{
    view->selected = selected;
    view->draft = style;
    water_clock_constellation_diagram(selected, stars, view->diagram,
                                     INFO_CX, INFO_CY, INFO_WIDTH, INFO_HEIGHT);
    view->page = WATER_CONSTELLATION_INFO;
    view->dirty = true;
}

static const int row_y[] = {82, 142, 202, 262, 322};

bool water_constellation_tap(water_constellation_view_t *view, int x, int y)
{
    if (view->page == WATER_CONSTELLATION_INFO) {
        view->page = WATER_CONSTELLATION_CLOSED;
        return false;
    }
    if (y >= 404 && y < 458) {
        if (x >= 24 && x < 152) view->draft = water_constellation_defaults;
        if (x >= 176 && x < 304) view->page = WATER_CONSTELLATION_CLOSED;
        if (x >= 328 && x < 456) {
            view->page = WATER_CONSTELLATION_CLOSED;
            return true;
        }
    }
    const int column = (x - CONTROL_LEFT) / CONTROL_STEP;
    if (x >= CONTROL_LEFT && column < WATER_STAR_COLOR_COUNT) {
        const int offset = (x - CONTROL_LEFT) % CONTROL_STEP;
        if (offset < CONTROL_STEP - 3) {
            if (y >= row_y[1] && y < row_y[1] + ROW_HEIGHT) view->draft.star_color = column;
            if (y >= row_y[3] && y < row_y[3] + ROW_HEIGHT) view->draft.line_color = column;
            if (column < WATER_STAR_SIZE_MAX && y >= row_y[2] && y < row_y[2] + ROW_HEIGHT) {
                view->draft.star_size = column + 1;
            }
            if (column < WATER_STAR_LINE_WIDTH_MAX && y >= row_y[4] && y < row_y[4] + ROW_HEIGHT) {
                view->draft.line_width = column + 1;
            }
        }
    }
    if (x >= CONTROL_LEFT && x < CONTROL_LEFT + 78 && y >= row_y[0] && y < row_y[0] + ROW_HEIGHT) {
        view->draft.show_names = !view->draft.show_names;
    }
    view->dirty = true;
    return false;
}

static void centered(const esp_gsp_canvas_surface_t *s, int x, int y, const char *text, uint16_t ink)
{
    const int width = water_ui_text_width(text);
    water_ui_text(s, x - width / 2, y, text, width, ink);
}

static void box(const esp_gsp_canvas_surface_t *s, int x, int y, int width, int height,
                const char *label, bool selected)
{
    water_ui_fill(s, x, y, width, height, selected ? ACCENT : BORDER);
    water_ui_fill(s, x + 2, y + 2, width - 4, height - 4, selected ? 0x22d4 : PANEL);
    centered(s, x + width / 2, y + (height - 16) / 2, label, TEXT);
}

static void draw_settings(const water_constellation_view_t *view, const esp_gsp_canvas_surface_t *s)
{
    static const char *const labels[] = {"Names", "Star color", "Star size", "Line color", "Line width"};
    const water_constellation_style_t style = view->draft;
    centered(s, WATER_WIDTH / 2, 32, "Constellation settings", TEXT);
    for (unsigned row = 0; row < sizeof(row_y) / sizeof(row_y[0]); ++row) {
        water_ui_text(s, 24, row_y[row] + 11, labels[row], 137, TEXT);
    }
    box(s, CONTROL_LEFT, row_y[0], 78, ROW_HEIGHT, style.show_names ? "Show" : "Hide", style.show_names);
    for (unsigned i = 0; i < WATER_STAR_COLOR_COUNT; ++i) {
        const int x = CONTROL_LEFT + i * CONTROL_STEP;
        box(s, x, row_y[1], CONTROL_STEP - 3, ROW_HEIGHT, i ? "" : "Def", style.star_color == i);
        box(s, x, row_y[3], CONTROL_STEP - 3, ROW_HEIGHT, i ? "" : "Def", style.line_color == i);
        if (i) {
            water_ui_fill(s, x + 7, row_y[1] + 10, 19, 18, palette[i]);
            water_ui_fill(s, x + 7, row_y[3] + 10, 19, 18, palette[i]);
        }
    }
    for (int size = 1; size <= WATER_STAR_SIZE_MAX; ++size) {
        const char digit[] = {(char)('0' + size), '\0'};
        const int x = CONTROL_LEFT + (size - 1) * CONTROL_STEP;
        box(s, x, row_y[2], CONTROL_STEP - 3, ROW_HEIGHT, digit, style.star_size == size);
        box(s, x, row_y[4], CONTROL_STEP - 3, ROW_HEIGHT, digit, style.line_width == size);
    }
    box(s, 24, 404, 128, 54, "Reset", false);
    box(s, 176, 404, 128, 54, "Cancel", false);
    box(s, 328, 404, 128, 54, "Apply", true);
}

static void diagram_line(const esp_gsp_canvas_surface_t *s, water_star_t a, water_star_t b,
                          int width, uint16_t ink)
{
    const int dx = abs(b.x - a.x), dy = -abs(b.y - a.y);
    const int step_x = a.x < b.x ? 1 : -1, step_y = a.y < b.y ? 1 : -1;
    int error = dx + dy;
    while (true) {
        water_ui_fill(s, a.x - width / 2, a.y - width / 2, width, width, ink);
        if (a.x == b.x && a.y == b.y) break;
        const int twice = 2 * error;
        if (twice >= dy) { error += dy; a.x += step_x; }
        if (twice <= dx) { error += dx; a.y += step_y; }
    }
}

static void draw_info(const water_constellation_view_t *view, const esp_gsp_canvas_surface_t *s)
{
    const int id = view->selected;
    const uint16_t star_color = water_constellation_color(view->draft.star_color, 0xe73f);
    const uint16_t line_color = water_constellation_color(view->draft.line_color, 0x9ddb);
    water_ui_fill(s, 24, 28, 432, 282, 0x08ea);
    if (s->y < 310 && s->y + s->height > 28) {
        for (unsigned i = 0; i < water_star_link_count; ++i) {
            const water_star_link_t link = water_star_links[i];
            const water_star_t a = view->diagram[link.start], b = view->diagram[link.end];
            if (link.constellation == id && a.size && b.size) {
                diagram_line(s, a, b, view->draft.line_width + 1, line_color);
            }
        }
        for (unsigned i = 0; i < WATER_STAR_COUNT; ++i) {
            const water_star_t star = view->diagram[i];
            if (star.size) {
                const int radius = star.size + view->draft.star_size;
                for (int dy = -radius; dy <= radius; ++dy) {
                    int dx = radius;
                    while (dx * dx + dy * dy > radius * radius) --dx;
                    water_ui_fill(s, star.x - dx, star.y + dy, 2 * dx + 1, 1, star_color);
                }
            }
        }
    }
    centered(s, WATER_WIDTH / 2, 326, constellations[id].title, TEXT);
    centered(s, WATER_WIDTH / 2, 352, constellations[id].name, ACCENT);
    centered(s, WATER_WIDTH / 2, 381, constellations[id].description[0], TEXT);
    centered(s, WATER_WIDTH / 2, 405, constellations[id].description[1], TEXT);
    centered(s, WATER_WIDTH / 2, 448, "Tap anywhere to close", MUTED);
}

void water_constellation_draw(const water_constellation_view_t *view,
                              const esp_gsp_canvas_surface_t *s)
{
    water_ui_fill(s, 0, 0, WATER_WIDTH, WATER_HEIGHT, BG);
    if (view->page == WATER_CONSTELLATION_SETTINGS) draw_settings(view, s);
    else draw_info(view, s);
}
