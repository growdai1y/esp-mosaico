// SPDX-License-Identifier: Apache-2.0
#include "water_region_ui.h"
#include "water_ui_draw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    WIDTH = 480, HEIGHT = 480,
    MAP_X = 16, MAP_Y = 111, MAP_W = 448, MAP_H = 263,
    MAP_CX = 240, MAP_CY = 242,
    COLOR_BG = 0x098c, COLOR_PANEL = 0x1190, COLOR_LINE = 0x33b8,
    COLOR_TEXT = 0xf75e, COLOR_MUTED = 0xaebc, COLOR_ACCENT = 0x4edd,
    COLOR_WATER = 0x11b0, COLOR_LAND = 0x2317, COLOR_PIN = 0xff11,
};

typedef struct { uint16_t code, rows[16]; } region_glyph_t;
#include "water_region_font.inc"

typedef esp_gsp_canvas_surface_t surface_t;

static const int scale[] = {42, 78, 150, 285, 510};
static const char *const key_rows[] = {"qwertyuiop", "asdfghjkl", "zxcvbnm"};
static const uint16_t initial_jamo[] = {
    0x3131,0x3132,0x3134,0x3137,0x3138,0x3139,0x3141,0x3142,0x3143,0x3145,
    0x3146,0x3147,0x3148,0x3149,0x314a,0x314b,0x314c,0x314d,0x314e,
};

static int min_int(int a, int b) { return a < b ? a : b; }
static int max_int(int a, int b) { return a > b ? a : b; }

static bool in(int x, int y, int left, int top, int width, int height)
{
    return x >= left && x < left + width && y >= top && y < top + height;
}

static bool crop(const surface_t *source, surface_t *out, int x, int y, int w, int h)
{
    const int left = max_int(source->x, x), top = max_int(source->y, y);
    const int right = min_int(source->x + source->width, x + w);
    const int bottom = min_int(source->y + source->height, y + h);
    if (left >= right || top >= bottom) {
        return false;
    }
    *out = *source;
    out->x = left;
    out->y = top;
    out->width = right - left;
    out->height = bottom - top;
    out->pixels = (uint16_t *)((uint8_t *)source->pixels + (top - source->y) * source->stride_bytes) +
        left - source->x;
    return true;
}

void water_ui_fill(const surface_t *s, int x, int y, int w, int h, uint16_t color)
{
    surface_t box;
    if (crop(s, &box, x, y, w, h)) {
        for (int row = 0; row < box.height; ++row) {
            uint16_t *pixels = (uint16_t *)((uint8_t *)box.pixels + row * box.stride_bytes);
            for (int col = 0; col < box.width; ++col) {
                pixels[col] = color;
            }
        }
    }
}

static unsigned next_char(const char **text)
{
    const unsigned char *p = (const unsigned char *)*text;
    const unsigned lead = *p++;
    unsigned code = lead;
    if (lead >= 0xe0 && lead < 0xf0 && p[0] && p[1]) {
        code = ((lead & 15) << 12) | ((p[0] & 63) << 6) | (p[1] & 63);
        p += 2;
    } else if (lead >= 0xc0 && lead < 0xe0 && p[0]) {
        code = ((lead & 31) << 6) | (p[0] & 63);
        ++p;
    }
    *text = (const char *)p;
    return code;
}

static char *append_char(char *out, unsigned code)
{
    if (code < 128) {
        *out++ = (char)code;
    } else {
        *out++ = (char)(0xe0 | (code >> 12));
        *out++ = (char)(0x80 | ((code >> 6) & 63));
        *out++ = (char)(0x80 | (code & 63));
    }
    return out;
}

static int advance(unsigned code)
{
    return code < 127 ? 9 : code == 0xb0 ? 10 : 16;
}

int water_ui_text_width(const char *text)
{
    int width = 0;
    while (*text) {
        width += advance(next_char(&text));
    }
    return width;
}

static const uint16_t *glyph_rows(unsigned code)
{
    if (code >= HANGUL_FIRST && code <= HANGUL_LAST) {
        return hangul_glyphs[code - HANGUL_FIRST];
    }
    unsigned first = 0, limit = sizeof(glyphs) / sizeof(glyphs[0]);
    while (first < limit) {
        const unsigned mid = first + (limit - first) / 2;
        if (glyphs[mid].code < code) {
            first = mid + 1;
        } else {
            limit = mid;
        }
    }
    if (first < sizeof(glyphs) / sizeof(glyphs[0]) && glyphs[first].code == code) {
        return glyphs[first].rows;
    }
    return code == '?' ? NULL : glyph_rows('?');
}

void water_ui_text(const surface_t *s, int x, int y, const char *value, int width, uint16_t color)
{
    const int right = x + width;
    if (y + 16 <= s->y || y >= s->y + s->height || right <= s->x || x >= s->x + s->width) {
        return;
    }
    while (*value && x < s->x + s->width) {
        const unsigned code = next_char(&value);
        const int step = advance(code);
        if (x + step > right) {
            break;
        }
        const uint16_t *rows = glyph_rows(code);
        if (rows && x + 16 > s->x) {
            for (int row = 0; row < 16; ++row) {
                unsigned bits = rows[row];
                for (int col = 0; bits; ++col, bits >>= 1) {
                    if (bits & 1) {
                        water_ui_fill(s, x + col, y + row, 1, 1, color);
                    }
                }
            }
        }
        x += step;
    }
}

static void centered(const surface_t *s, int x, int y, int w, const char *label, uint16_t color)
{
    const int offset = max_int(0, (w - water_ui_text_width(label)) / 2);
    water_ui_text(s, x + offset, y, label, w - offset, color);
}

static void button(const surface_t *s, int x, int y, int w, int h,
                   const char *label, uint16_t background, uint16_t foreground)
{
    water_ui_fill(s, x, y, w, h, background);
    centered(s, x, y + (h - 16) / 2, w, label, foreground);
}

static int key_index(const char *keys, char key)
{
    const char *at = key ? strchr(keys, key) : NULL;
    return at ? (int)(at - keys) : -1;
}

static int initial(char key) { return key_index("rRseEfaqQtTdwWczxvg", key); }
static int vowel(char key)
{
    static const char keys[] = {'k','o','i','O','j','p','u','P','h',0,0,0,'y','n',0,0,0,'b','m',0,'l'};
    for (int i = 0; i < (int)sizeof(keys); ++i) {
        if (key && key == keys[i]) return i;
    }
    return -1;
}

static int final(char key)
{
    for (int i = 1; i < 28; ++i) {
        static const char keys[28] = {
            0,'r','R',0,'s',0,0,'e','f',0,0,0,0,0,0,0,'a','q',0,'t','T','d','w','c','z','x','v','g',
        };
        if (key && key == keys[i]) {
            return i;
        }
    }
    return 0;
}

static int compound(char a, char b, const char *pairs, const uint8_t *values)
{
    for (int i = 0; pairs[i]; i += 2) {
        if (pairs[i] == a && pairs[i + 1] == b) {
            return values[i / 2];
        }
    }
    return 0;
}

static void compose(const char *keys, char *out)
{
    static const uint8_t vowels[] = {9, 10, 11, 14, 15, 16, 19};
    static const uint8_t finals[] = {3, 5, 6, 9, 10, 11, 12, 13, 14, 15, 18};
    while (*keys) {
        const int l = initial(*keys);
        const int v = vowel(*keys);
        if (l >= 0 && vowel(keys[1]) >= 0) {
            const int combined = compound(keys[1], keys[2], "hkhohlnjnpnlml", vowels);
            const int middle = combined ? combined : vowel(keys[1]);
            keys += combined ? 3 : 2;
            int ending = final(*keys);
            if (ending && vowel(keys[1]) < 0) {
                const int pair = compound(keys[0], keys[1], "rtswsgfrfafqftfxfvfgqt", finals);
                if (pair && vowel(keys[2]) < 0) {
                    ending = pair;
                    keys += 2;
                } else {
                    ++keys;
                }
            } else {
                ending = 0;
            }
            out = append_char(out, 0xac00 + (l * 21 + middle) * 28 + ending);
        } else {
            if (l >= 0) {
                out = append_char(out, initial_jamo[l]);
            } else if (v >= 0) {
                out = append_char(out, 0x314f + v);
            } else {
                *out++ = *keys;
            }
            ++keys;
        }
    }
    *out = 0;
}

static void update_results(water_region_ui_t *view)
{
    char query[sizeof(view->keys) * 3];
    compose(view->keys, query);
    for (unsigned i = 0; i < 3; ++i) {
        view->results[i] = NULL;
    }
    view->more_results = false;
    if (!query[0]) {
        return;
    }
    unsigned matched = 0, count = 0;
    for (unsigned i = 0; i < water_regions_count; ++i) {
        if (strstr(water_regions[i].name, query) && matched++ >= view->page * 3) {
            if (count == 3) {
                view->more_results = true;
                return;
            }
            view->results[count++] = &water_regions[i];
        }
    }
}

static int map_x(const water_region_ui_t *view, int lon)
{
    return MAP_CX + (lon - view->center.lon) * scale[view->zoom] * 4 / (5 * WATER_LOCATION_SCALE);
}

static int map_y(const water_region_ui_t *view, int lat)
{
    return MAP_CY - (lat - view->center.lat) * scale[view->zoom] / WATER_LOCATION_SCALE;
}

static water_location_t from_screen(const water_region_ui_t *view, int x, int y)
{
    return (water_location_t){
        view->center.lat - (y - MAP_CY) * WATER_LOCATION_SCALE / scale[view->zoom],
        view->center.lon + (x - MAP_CX) * (5 * WATER_LOCATION_SCALE) / (4 * scale[view->zoom]),
    };
}

static int line_code(const surface_t *s, int x, int y)
{
    return (x < s->x ? 1 : x >= s->x + s->width ? 2 : 0) |
           (y < s->y ? 4 : y >= s->y + s->height ? 8 : 0);
}

static void line(const surface_t *s, int x1, int y1, int x2, int y2, uint16_t color)
{
    for (;;) {
        const int a = line_code(s, x1, y1), b = line_code(s, x2, y2);
        if (a & b) {
            return;
        }
        if (!(a | b)) {
            break;
        }
        const int code = a ? a : b;
        int x, y;
        if (code & 12) {
            y = code & 4 ? s->y : s->y + s->height - 1;
            x = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
        } else {
            x = code & 1 ? s->x : s->x + s->width - 1;
            y = y1 + (y2 - y1) * (x - x1) / (x2 - x1);
        }
        if (a) {
            x1 = x; y1 = y;
        } else {
            x2 = x; y2 = y;
        }
    }
    const int dx = abs(x2 - x1), dy = -abs(y2 - y1);
    const int sx = x1 < x2 ? 1 : -1, sy = y1 < y2 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        uint16_t *row = (uint16_t *)((uint8_t *)s->pixels + (y1 - s->y) * s->stride_bytes);
        row[x1 - s->x] = color;
        if (x1 == x2 && y1 == y2) {
            return;
        }
        const int doubled = err * 2;
        if (doubled >= dy) { err += dy; x1 += sx; }
        if (doubled <= dx) { err += dx; y1 += sy; }
    }
}

static void draw_ring(const water_region_ui_t *view, const surface_t *s, const water_region_ring_t *ring)
{
    const int left = map_x(view, 1240000 + 10 * ring->west);
    const int right = map_x(view, 1240000 + 10 * ring->east);
    const int top = map_y(view, 320000 + 10 * ring->north);
    const int bottom = map_y(view, 320000 + 10 * ring->south);
    if (right < s->x || left >= s->x + s->width || bottom < s->y || top >= s->y + s->height) {
        return;
    }
    const water_region_point_t *points = water_region_points + ring->start;
    for (int y = max_int(top, s->y); y < min_int(bottom, s->y + s->height); ++y) {
        int hits[96];
        unsigned count = 0;
        int y1 = map_y(view, 320000 + points[ring->count - 1].lat * 10);
        for (unsigned i = 0, j = ring->count - 1; i < ring->count; j = i++) {
            const int y2 = map_y(view, 320000 + points[i].lat * 10);
            if ((y1 > y) != (y2 > y) && count < sizeof(hits) / sizeof(hits[0])) {
                const int x1 = map_x(view, 1240000 + points[j].lon * 10);
                const int x2 = map_x(view, 1240000 + points[i].lon * 10);
                const int at = x1 + (x2 - x1) * (y - y1) / (y2 - y1);
                unsigned k = count++;
                while (k && hits[k-1] > at) {
                    hits[k] = hits[k-1];
                    --k;
                }
                hits[k] = at;
            }
            y1 = y2;
        }
        for (unsigned i = 1; i < count; i += 2) {
            water_ui_fill(s, hits[i-1], y, hits[i] - hits[i-1], 1, COLOR_LAND);
        }
    }
}

static void outline(const water_region_ui_t *view, const surface_t *s, const water_region_ring_t *ring)
{
    const int left = map_x(view, 1240000 + 10 * ring->west);
    const int right = map_x(view, 1240000 + 10 * ring->east);
    const int top = map_y(view, 320000 + 10 * ring->north);
    const int bottom = map_y(view, 320000 + 10 * ring->south);
    if (right < s->x || left >= s->x + s->width || bottom < s->y || top >= s->y + s->height) {
        return;
    }
    const water_region_point_t *points = water_region_points + ring->start;
    int last_x = map_x(view, 1240000 + points[ring->count - 1].lon * 10);
    int last_y = map_y(view, 320000 + points[ring->count - 1].lat * 10);
    for (unsigned i = 0; i < ring->count; ++i) {
        const int x = map_x(view, 1240000 + points[i].lon * 10);
        const int y = map_y(view, 320000 + points[i].lat * 10);
        line(s, last_x, last_y, x, y, COLOR_LINE);
        last_x = x;
        last_y = y;
    }
}

static void draw_map(const water_region_ui_t *view, const surface_t *s)
{
    surface_t map;
    if (!crop(s, &map, MAP_X, MAP_Y, MAP_W, MAP_H)) {
        return;
    }
    water_ui_fill(&map, MAP_X, MAP_Y, MAP_W, MAP_H, COLOR_WATER);
    for (unsigned i = 0; i < water_region_rings_count; ++i) {
        draw_ring(view, &map, &water_region_rings[i]);
    }
    for (unsigned i = 0; i < water_region_rings_count; ++i) {
        outline(view, &map, &water_region_rings[i]);
    }
    const int x = map_x(view, view->pin.lon), y = map_y(view, view->pin.lat);
    for (int i = 0; i < 16; ++i) {
        const int half = min_int(i + 1, (15 - i) * 2);
        water_ui_fill(&map, x - half, y - 15 + i, 2 * half + 1, 1, COLOR_PIN);
    }
    button(&map, 416, 123, 36, 34, "+", COLOR_BG, COLOR_TEXT);
    button(&map, 416, 160, 36, 34, "-", COLOR_BG, COLOR_TEXT);
}

static char shifted(char key, bool use_shift)
{
    return use_shift && strchr("qwertop", key) ? (char)(key - 'a' + 'A') : key;
}

static void draw_keyboard(const water_region_ui_t *view, const surface_t *s)
{
    for (unsigned i = 0; i < 3; ++i) {
        if (view->results[i]) {
            button(s, 16, 110 + 39 * i, 448, 35, view->results[i]->name, COLOR_PANEL, COLOR_TEXT);
        }
    }
    if (view->keys[0] && !view->results[0]) {
        centered(s, 16, 147, 448, "검색 결과 없음", COLOR_MUTED);
    }
    button(s, 16, 228, 86, 32, "이전", COLOR_PANEL, view->page ? COLOR_TEXT : COLOR_MUTED);
    button(s, 378, 228, 86, 32, "다음", COLOR_PANEL, view->more_results ? COLOR_TEXT : COLOR_MUTED);
    for (unsigned row = 0; row < 3; ++row) {
        const int offset = 16 + 22 * (10 - (int)strlen(key_rows[row]));
        for (unsigned col = 0; key_rows[row][col]; ++col) {
            char name[5] = {0};
            char key[2] = {shifted(key_rows[row][col], view->shifted), 0};
            compose(key, name);
            button(s, offset + 45 * col, 271 + 46 * row, 41, 42, name, COLOR_PANEL, COLOR_TEXT);
        }
    }
    button(s, 16, 425, 91, 40, "쌍자음", view->shifted ? COLOR_LINE : COLOR_PANEL, COLOR_TEXT);
    button(s, 111, 425, 116, 40, "공백", COLOR_PANEL, COLOR_TEXT);
    button(s, 231, 425, 112, 40, "지우기", COLOR_PANEL, COLOR_TEXT);
    button(s, 347, 425, 117, 40, "완료", COLOR_ACCENT, COLOR_BG);
}

void water_region_ui_open(water_region_ui_t *view, water_location_t current)
{
    *view = (water_region_ui_t){
        .center = {358000, 1276500}, .pin = current, .region = water_region_at(current),
        .open = true, .dirty = true,
    };
}

static void keyboard_press(water_region_ui_t *view, int x, int y)
{
    if (in(x, y, 16, 110, 448, 117)) {
        const unsigned index = (unsigned)(y - 110) / 39;
        const water_region_t *region = view->results[index];
        if (region) {
            view->region = region;
            view->pin = view->center = region->center;
            view->keyboard = false;
            view->zoom = 2;
        }
        return;
    }
    if (in(x, y, 16, 228, 86, 32) && view->page) {
        --view->page;
        update_results(view);
        return;
    }
    if (in(x, y, 378, 228, 86, 32) && view->more_results) {
        ++view->page;
        update_results(view);
        return;
    }
    const size_t used = strlen(view->keys);
    char key = 0;
    for (unsigned row = 0; row < 3; ++row) {
        const int length = (int)strlen(key_rows[row]);
        const int offset = 16 + 22 * (10 - (int)length);
        if (in(x, y, offset, 271 + 46 * row, 45 * length, 42)) {
            key = shifted(key_rows[row][(x - offset) / 45], view->shifted);
            view->shifted = false;
            break;
        }
    }
    if (in(x, y, 16, 425, 91, 40)) {
        view->shifted = !view->shifted;
    } else if (in(x, y, 111, 425, 116, 40)) {
        key = ' ';
    } else if (in(x, y, 231, 425, 112, 40) && used) {
        view->keys[used - 1] = 0;
    } else if (in(x, y, 347, 425, 117, 40)) {
        view->keyboard = false;
    }
    if (key && used + 1 < sizeof(view->keys)) {
        view->keys[used] = key;
        view->keys[used + 1] = 0;
    }
    view->page = 0;
    update_results(view);
}

bool water_region_ui_pointer(water_region_ui_t *view, int x, int y, bool pressed,
                             bool new_press, water_location_t *applied)
{
    if (view->dragging) {
        if (pressed) {
            const int dx = x - view->start_x, dy = y - view->start_y;
            if (x >= 0 && y >= 0 && (view->moved || abs(dx) + abs(dy) >= 6)) {
                const water_location_t offset = from_screen(view, MAP_CX - dx, MAP_CY - dy);
                view->center.lat = view->drag_origin.lat + offset.lat - view->center.lat;
                view->center.lon = view->drag_origin.lon + offset.lon - view->center.lon;
                water_location_clamp(&view->center);
                view->moved = view->dirty = true;
            }
        } else {
            if (!view->moved) {
                view->pin = from_screen(view, view->start_x, view->start_y);
                const bool domestic = view->pin.lat >= WATER_LAT_MIN && view->pin.lat <= WATER_LAT_MAX &&
                    view->pin.lon >= WATER_LON_MIN && view->pin.lon <= WATER_LON_MAX;
                view->region = domestic ? water_region_at(view->pin) : NULL;
                view->dirty = true;
            }
            view->dragging = false;
        }
        return false;
    }
    if (!new_press) {
        return false;
    }
    view->dirty = true;
    if (in(x, y, 16, 14, 48, 38)) {
        if (view->keyboard) {
            view->keyboard = false;
        } else {
            view->open = false;
        }
    } else if (in(x, y, 16, 62, 448, 41)) {
        view->keyboard = true;
        update_results(view);
    } else if (view->keyboard) {
        keyboard_press(view, x, y);
    } else if (in(x, y, 416, 123, 36, 34)) {
        view->zoom = min_int((int)view->zoom + 1, (int)(sizeof(scale) / sizeof(scale[0])) - 1);
    } else if (in(x, y, 416, 160, 36, 34)) {
        view->zoom = max_int((int)view->zoom - 1, 0);
    } else if (in(x, y, MAP_X, MAP_Y, MAP_W, MAP_H)) {
        view->start_x = x;
        view->start_y = y;
        view->drag_origin = view->center;
        view->dragging = true;
        view->moved = false;
    } else if (in(x, y, 342, 421, 122, 44) && view->region) {
        *applied = view->pin;
        view->open = false;
        return true;
    }
    return false;
}

void water_region_ui_draw(const water_region_ui_t *view, const surface_t *s)
{
    water_ui_fill(s, 0, 0, WIDTH, HEIGHT, COLOR_BG);
    button(s, 16, 14, 48, 38, "<", COLOR_PANEL, COLOR_TEXT);
    water_ui_text(s, 80, 24, "지역 설정", 220, COLOR_TEXT);
    water_ui_fill(s, 16, 62, 448, 41, COLOR_PANEL);
    char query[sizeof(view->keys) * 3];
    compose(view->keys, query);
    water_ui_text(s, 28, 75, query[0] ? query : "지명 입력", 325, query[0] ? COLOR_TEXT : COLOR_MUTED);
    water_ui_text(s, 412, 75, "검색", 41, COLOR_ACCENT);
    if (view->keyboard) {
        draw_keyboard(view, s);
        return;
    }
    draw_map(view, s);
    water_ui_text(s, 17, 385, view->region ? view->region->name : "국내 육지 선택", 310, COLOR_TEXT);
    if (view->region) {
        char coord[48];
        snprintf(coord, sizeof(coord), "%.3f N  %.3f E",
                 (double)view->pin.lat / WATER_LOCATION_SCALE, (double)view->pin.lon / WATER_LOCATION_SCALE);
        water_ui_text(s, 17, 413, coord, 304, COLOR_MUTED);
    }
    water_ui_text(s, 17, 450, "SGIS / StatGarten    Open-Meteo", 300, COLOR_MUTED);
    button(s, 342, 421, 122, 44, "적용", view->region ? COLOR_ACCENT : COLOR_PANEL,
           view->region ? COLOR_BG : COLOR_MUTED);
}

static const struct {
    uint8_t code;
    const char *label;
} weather_choices[] = {
    {0, "맑음"}, {1, "대체로 맑음"}, {2, "부분적으로 흐림"}, {3, "흐림"},
    {45, "안개"}, {48, "착빙 안개"},
    {51, "약한 이슬비"}, {53, "이슬비"}, {55, "강한 이슬비"},
    {56, "약한 어는 이슬비"}, {57, "강한 어는 이슬비"},
    {61, "약한 비"}, {63, "비"}, {65, "강한 비"},
    {66, "약한 어는 비"}, {67, "강한 어는 비"},
    {71, "약한 눈"}, {73, "눈"}, {75, "강한 눈"}, {77, "싸락눈"},
    {80, "약한 소나기"}, {81, "소나기"}, {82, "강한 소나기"},
    {85, "약한 소낙눈"}, {86, "강한 소낙눈"},
    {95, "뇌우"}, {96, "뇌우와 약한 우박"}, {99, "뇌우와 강한 우박"},
};

enum {
    WEATHER_CONDITION, WEATHER_TEMPERATURE, WEATHER_SPEED, WEATHER_DIRECTION, WEATHER_FIELDS,
    WEATHER_CHOICES = sizeof(weather_choices) / sizeof(weather_choices[0]),
    WEATHER_ROW_TOP = 61, WEATHER_ROW_STEP = 76, WEATHER_ROW_HEIGHT = 68,
    WEATHER_SLIDER_LEFT = 82, WEATHER_SLIDER_RIGHT = 398,
    WEATHER_TILE_LEFT = 16, WEATHER_TILE_RIGHT = 464,
    WEATHER_ARROW_WIDTH = 48,
    WEATHER_APPLY_Y = 379, WEATHER_LIVE_Y = 431, WEATHER_ACTION_H = 40,
};

static const struct {
    const char *label;
    int minimum, maximum, slider_step, button_step;
} weather_fields[WEATHER_FIELDS] = {
    [WEATHER_CONDITION] = {"날씨 종류", 0, WEATHER_CHOICES - 1, 1, 1},
    [WEATHER_TEMPERATURE] = {"기온", -400, 450, 5, 5},
    [WEATHER_SPEED] = {"풍속", 0, 350, 5, 5},
    [WEATHER_DIRECTION] = {"풍향", 0, 359, 5, 1},
};

static const char *wind_direction(unsigned degrees)
{
    static const char *const directions[] = {"북", "북동", "동", "남동", "남", "남서", "서", "북서"};
    return directions[((degrees + 22u) / 45u) % 8u];
}

static int weather_choice_index(uint8_t code)
{
    for (int i = 0; i < WEATHER_CHOICES; ++i) {
        if (weather_choices[i].code == code) return i;
    }
    return 0;
}

static int weather_field_value(const water_weather_t *weather, int field)
{
    switch (field) {
    case WEATHER_CONDITION: return weather_choice_index(weather->code);
    case WEATHER_TEMPERATURE: return weather->temperature_tenths;
    case WEATHER_SPEED: return weather->wind_tenths;
    default: return weather->wind_degrees;
    }
}

static void weather_field_set(water_weather_t *weather, int field, int value)
{
    switch (field) {
    case WEATHER_CONDITION: weather->code = weather_choices[value].code; break;
    case WEATHER_TEMPERATURE: weather->temperature_tenths = value; break;
    case WEATHER_SPEED: weather->wind_tenths = value; break;
    default: weather->wind_degrees = value; break;
    }
}

static void weather_slider_set(water_weather_ui_t *view, int field, int x)
{
    const int length = WEATHER_SLIDER_RIGHT - WEATHER_SLIDER_LEFT;
    const int position = max_int(0, min_int(length, x - WEATHER_SLIDER_LEFT));
    const int minimum = weather_fields[field].minimum;
    const int range = weather_fields[field].maximum - minimum;
    const int step = weather_fields[field].slider_step;
    const int value = min_int(weather_fields[field].maximum,
                             minimum + (position * range + length * step / 2) / (length * step) * step);
    if (value != weather_field_value(&view->draft, field)) {
        weather_field_set(&view->draft, field, value);
        view->dirty = true;
    }
}

void water_weather_ui_open(water_weather_ui_t *view, const water_weather_t *current)
{
    *view = (water_weather_ui_t){
        .draft = current ? *current : (water_weather_t){.temperature_tenths = 200},
        .active_slider = -1,
        .open = true,
        .dirty = true,
    };
    view->draft.code = weather_choices[weather_choice_index(view->draft.code)].code;
    view->draft.wind_degrees %= 360;
    view->draft.temperature_tenths = max_int(weather_fields[WEATHER_TEMPERATURE].minimum,
        min_int(weather_fields[WEATHER_TEMPERATURE].maximum, view->draft.temperature_tenths));
    view->draft.wind_tenths = min_int(weather_fields[WEATHER_SPEED].maximum, view->draft.wind_tenths);
}

water_weather_edit_t water_weather_ui_pointer(water_weather_ui_t *view, int x, int y,
                                             bool pressed, bool new_press)
{
    if (!pressed) {
        view->active_slider = -1;
        return WATER_WEATHER_EDIT_NONE;
    }
    if (view->active_slider >= 0) {
        if (x >= 0) weather_slider_set(view, view->active_slider, x);
        return WATER_WEATHER_EDIT_NONE;
    }
    if (!new_press) return WATER_WEATHER_EDIT_NONE;
    if (in(x, y, 16, 14, 48, 38)) {
        view->open = false;
        return WATER_WEATHER_EDIT_NONE;
    }
    if (in(x, y, 16, WEATHER_APPLY_Y, 448, WEATHER_ACTION_H)) {
        view->open = false;
        return WATER_WEATHER_EDIT_APPLY;
    }
    if (in(x, y, 16, WEATHER_LIVE_Y, 448, WEATHER_ACTION_H)) {
        view->open = false;
        return WATER_WEATHER_EDIT_LIVE;
    }
    for (int field = 0; field < WEATHER_FIELDS; ++field) {
        const int top = WEATHER_ROW_TOP + field * WEATHER_ROW_STEP;
        if (!in(x, y, WEATHER_TILE_LEFT, top + 28, 448, WEATHER_ROW_HEIGHT - 28)) continue;
        const int minimum = weather_fields[field].minimum, maximum = weather_fields[field].maximum;
        int value = weather_field_value(&view->draft, field);
        if (x < WEATHER_TILE_LEFT + WEATHER_ARROW_WIDTH ||
                x >= WEATHER_TILE_RIGHT - WEATHER_ARROW_WIDTH) {
            const int step = weather_fields[field].button_step;
            value += x < WEATHER_TILE_LEFT + WEATHER_ARROW_WIDTH ? -step : step;
            if (field == WEATHER_CONDITION || field == WEATHER_DIRECTION) {
                if (value < minimum) value = maximum;
                else if (value > maximum) value = minimum;
            }
            value = max_int(minimum, min_int(maximum, value));
            weather_field_set(&view->draft, field, value);
            view->dirty = true;
        } else {
            view->active_slider = field;
            weather_slider_set(view, field, x);
        }
        break;
    }
    return WATER_WEATHER_EDIT_NONE;
}

void water_weather_ui_draw(const water_weather_ui_t *view, bool sample, const surface_t *s)
{
    water_ui_fill(s, 0, 0, WIDTH, HEIGHT, COLOR_BG);
    button(s, 16, 14, 48, 38, "<", COLOR_PANEL, COLOR_TEXT);
    water_ui_text(s, 80, 24, "날씨 설정", 330, COLOR_TEXT);
    for (int field = 0; field < WEATHER_FIELDS; ++field) {
        const int top = WEATHER_ROW_TOP + field * WEATHER_ROW_STEP;
        const int value = weather_field_value(&view->draft, field);
        const int minimum = weather_fields[field].minimum;
        const int range = weather_fields[field].maximum - minimum;
        char label[64];
        switch (field) {
        case WEATHER_CONDITION: snprintf(label, sizeof(label), "%s", weather_choices[value].label); break;
        case WEATHER_TEMPERATURE: snprintf(label, sizeof(label), "%s%d.%d°C", value < 0 ? "-" : "",
                         abs(value) / 10, abs(value) % 10); break;
        case WEATHER_SPEED: snprintf(label, sizeof(label), "%d.%d m/s", value / 10, value % 10); break;
        default: snprintf(label, sizeof(label), "%d° (%s)", value, wind_direction(value)); break;
        }
        water_ui_fill(s, WEATHER_TILE_LEFT, top, 448, WEATHER_ROW_HEIGHT, COLOR_PANEL);
        water_ui_text(s, 29, top + 7, weather_fields[field].label, 145, COLOR_MUTED);
        const int value_width = water_ui_text_width(label);
        water_ui_text(s, 452 - value_width, top + 7, label, value_width, COLOR_TEXT);
        button(s, WEATHER_TILE_LEFT, top + 28, WEATHER_ARROW_WIDTH, 40,
               field == WEATHER_CONDITION ? "<" : "-", COLOR_LINE, COLOR_TEXT);
        button(s, WEATHER_TILE_RIGHT - WEATHER_ARROW_WIDTH, top + 28, WEATHER_ARROW_WIDTH, 40,
               field == WEATHER_CONDITION ? ">" : "+", COLOR_LINE, COLOR_TEXT);
        const int slider_width = WEATHER_SLIDER_RIGHT - WEATHER_SLIDER_LEFT;
        const int thumb = WEATHER_SLIDER_LEFT + (value - minimum) * slider_width / range;
        water_ui_fill(s, WEATHER_SLIDER_LEFT, top + 47, slider_width + 1, 3, COLOR_LINE);
        water_ui_fill(s, WEATHER_SLIDER_LEFT, top + 47, thumb - WEATHER_SLIDER_LEFT + 1, 3, COLOR_ACCENT);
        water_ui_fill(s, thumb - 4, top + 41, 9, 15, COLOR_TEXT);
    }
    button(s, 16, WEATHER_APPLY_Y, 448, WEATHER_ACTION_H, "적용", COLOR_ACCENT, COLOR_BG);
    button(s, 16, WEATHER_LIVE_Y, 448, WEATHER_ACTION_H,
           sample ? "예시 날씨로 복귀" : "실시간 날씨로 복귀", COLOR_PANEL, COLOR_TEXT);
}

static const char *weather_name(unsigned code)
{
    if (code == 0) return "맑음";
    if (code < 3) return "구름";
    if (code == 3) return "흐림";
    if (code < 50) return "안개";
    if (code < 60) return "이슬비";
    if (code < 70) return "비";
    if (code < 80 || (code >= 85 && code <= 86)) return "눈";
    if (code < 90) return "소나기";
    return "뇌우";
}

static void header_text(const surface_t *s, int anchor, int y, bool align_right, const char *label)
{
    const int width = water_ui_text_width(label);
    const int x = align_right ? anchor - width : anchor;
    water_ui_text(s, x + 1, y + 1, label, width, 0x08a5);
    water_ui_text(s, x, y, label, width, COLOR_TEXT);
}

void water_region_ui_draw_home(water_datetime_t date, const water_region_t *region,
                               const water_weather_t *weather, bool manual, bool sample, const surface_t *s)
{
    enum { LEFT = 26, RIGHT = 455, FIRST_Y = 19, SECOND_Y = 39, THIRD_Y = 59 };
    if (s->y >= THIRD_Y + 17 || s->y + s->height <= FIRST_Y) {
        return;
    }

    header_text(s, RIGHT, FIRST_Y, true, region ? region->name : "지역 선택");
    char line[64];
    if (s->y < SECOND_Y + 17) {
        snprintf(line, sizeof(line), "%04d-%02d-%02d", date.year, date.month, date.day);
        header_text(s, LEFT, FIRST_Y, false, line);
        const int hour = date.hour % 12;
        snprintf(line, sizeof(line), "%02d:%02d %s", hour ? hour : 12, date.minute, date.hour < 12 ? "오전" : "오후");
        header_text(s, LEFT, SECOND_Y, false, line);
    }

    if (weather && s->y + s->height > SECOND_Y) {
        const int temperature = weather->temperature_tenths;
        const char *condition = manual ? weather_choices[weather_choice_index(weather->code)].label
                                       : weather_name(weather->code);
        snprintf(line, sizeof(line), "%s (%s%d.%d°C)%s", condition,
                 temperature < 0 ? "-" : "", abs(temperature) / 10, abs(temperature) % 10,
                 manual ? " 수동" : sample ? " 예시" : "");
        header_text(s, RIGHT, SECOND_Y, true, line);

        const char *wind = weather->wind_tenths ? wind_direction(weather->wind_degrees) : "고요";
        snprintf(line, sizeof(line), "%u.%u m/s (%s)", weather->wind_tenths / 10u, weather->wind_tenths % 10u, wind);
        header_text(s, RIGHT, THIRD_Y, true, line);
    }
}
