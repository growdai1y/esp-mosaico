// SPDX-License-Identifier: Apache-2.0
#include "water_region_ui.h"
#include "water_ui_draw.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    WIDTH = 480, HEIGHT = 480,


    COLOR_BG = 0x098c, COLOR_PANEL = 0x1190, COLOR_LINE = 0x33b8,
    COLOR_TEXT = 0xf75e, COLOR_MUTED = 0xaebc, COLOR_ACCENT = 0x4edd,

};

typedef struct { uint16_t code, rows[16]; } region_glyph_t;
#include "water_region_font.inc"
#include "water_latin_font.inc"

typedef esp_gsp_canvas_surface_t surface_t;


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
    if (code >= 0xa0 && code < 0x250) return latin_glyphs[code - 0xa0];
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

/* Scale existing multilingual masks to 24px without new font assets. */
static void sized_text(const surface_t *s, int x, int y, const char *value, int width, uint16_t color, int height)
{
    const int right = x + width;
    if (y + height <= s->y || y >= s->y + s->height) return;
    while (*value) {
        const unsigned code = next_char(&value);
        const int step = (advance(code) * height + 15) / 16;
        if (x + step > right) break;
        const uint16_t *rows = glyph_rows(code);
        if (rows) for (int row = 0; row < 16; ++row) {
            unsigned bits = rows[row];
            for (int col = 0; bits; ++col, bits >>= 1) if (bits & 1) {
                const int left = col * height / 16, top = row * height / 16;
                water_ui_fill(s, x + left, y + top, (col + 1) * height / 16 - left,
                              (row + 1) * height / 16 - top, color);
            }
        }
        x += step;
    }
}

static void large_text(const surface_t *s, int x, int y, const char *value, int width, uint16_t color)
{
    sized_text(s, x, y, value, width, color, 24);
}

static int large_width(const char *value)
{
    int width = 0;
    while (*value) width += (advance(next_char(&value)) * 3 + 1) / 2;
    return width;
}

static void large_button(const water_region_ui_t *view, const surface_t *s,
                         int x, int y, int w, int h, const char *label, uint16_t bg, uint16_t fg)
{
    if (view && view->pressing && in(view->pressed_x, view->pressed_y, x, y, w, h)) bg = COLOR_LINE;
    water_ui_fill(s, x, y, w, h, bg);
    const int offset = max_int(8, (w - large_width(label)) / 2);
    large_text(s, x + offset, y + (h - 24) / 2, label, w - offset - 4, fg);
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

void water_region_ui_query(const water_region_ui_t *view, char out[WATER_CITY_QUERY_BYTES])
{
    char composed[sizeof(view->keys) * 3];
    compose(view->keys, composed);
    size_t prefix = strlen(view->text);
    if (prefix >= WATER_CITY_QUERY_BYTES) prefix = WATER_CITY_QUERY_BYTES - 1;
    memcpy(out, view->text, prefix);
    size_t tail = strlen(composed);
    const size_t room = WATER_CITY_QUERY_BYTES - 1 - prefix;
    if (tail > room) {
        tail = room;
        while (tail && ((unsigned char)composed[tail] & 0xc0) == 0x80) --tail;
    }
    memcpy(out + prefix, composed, tail);
    out[prefix + tail] = 0;
}

static void commit_composition(water_region_ui_t *view)
{
    char query[WATER_CITY_QUERY_BYTES];
    water_region_ui_query(view, query);
    memcpy(view->text, query, strlen(query) + 1);
    view->keys[0] = 0;
}

static void changed_query(water_region_ui_t *view)
{
    ++view->request;
    view->response = (water_city_search_t){.request = view->request};
    view->submit = false;
    view->page = 0;
    view->dirty = true;
}

static void backspace_composition(water_region_ui_t *view)
{
    const size_t used = strlen(view->keys);
    char before[sizeof(view->keys) * 3];
    compose(view->keys, before);
    size_t prefix = strlen(before);
    if (prefix) {
        --prefix;
        while (prefix && ((unsigned char)before[prefix] & 0xc0) == 0x80) --prefix;
    }
    /* Preserve completed syllables when deleting from the last one: deleting
     * the vowel in Seoul-si must leave Seoul + consonant, not merge its final. */
    for (size_t split = 1; prefix && split < used; ++split) {
        char keys[sizeof(view->keys)], text[sizeof(before)];
        memcpy(keys, view->keys, split);
        keys[split] = 0;
        compose(keys, text);
        if (strlen(text) == prefix && !memcmp(text, before, prefix)) {
            const size_t committed = strlen(view->text);
            if (committed + prefix < sizeof(view->text)) {
                memcpy(view->text + committed, before, prefix);
                view->text[committed + prefix] = 0;
                memmove(view->keys, view->keys + split, used - split);
                view->keys[used - split - 1] = 0;
                return;
            }
        }
    }
    view->keys[used - 1] = 0;
}

void water_region_ui_open(water_region_ui_t *view, const water_city_t *current)
{
    /* Keep request IDs increasing across close/reopen, so late replies cannot
     * replace a new search with a previous visit's results. */
    const unsigned next = view->request + 1;
    *view = (water_region_ui_t){.current = *current, .open = true, .dirty = true, .request = next};
}

void water_region_ui_poll(water_region_ui_t *view, const app_water_weather_options_t *options)
{
    if (!view->open) return;
    if (view->submit) {
        char query[WATER_CITY_QUERY_BYTES];
        water_region_ui_query(view, query);
        view->submit = false;
        if (options->search) options->search(query, view->request);
        else {
            view->response.state = WATER_SEARCH_OFFLINE;
            view->dirty = true;
        }
    }
    if (options->search_read && (view->response.state == WATER_SEARCH_BUSY ||
                                 view->response.state == WATER_SEARCH_OFFLINE)) {
        water_city_search_t result;
        options->search_read(&result);
        if (result.request == view->request && result.state != WATER_SEARCH_BUSY &&
                result.state != WATER_SEARCH_IDLE) {
            if (result.count > WATER_CITY_RESULTS) result.count = WATER_CITY_RESULTS;
            if (memcmp(&view->response, &result, sizeof(result))) {
                view->response = result;
                view->dirty = true;
            }
        }
    }
}

bool water_region_ui_pointer(water_region_ui_t *view, int x, int y, bool pressed,
                             bool new_press, water_city_t *applied)
{
    if (view->pressing != pressed) view->dirty = true;
    view->pressing = pressed;
    if (pressed) { view->pressed_x = x; view->pressed_y = y; }
    if (!pressed || !new_press) return false;
    view->dirty = true;
    if (in(x, y, 24, 14, 64, 56)) {
        if (view->results) {
            view->results = false;
            changed_query(view); /* Late replies must not replace the next edit. */
        } else view->open = false;
        return false;
    }
    if (view->results) {
        if (view->response.state == WATER_SEARCH_READY && in(x, y, 16, 150, 448, 224)) {
            const unsigned row = (unsigned)(y - 150) / 116;
            const unsigned index = view->page * 2 + row;
            if (row < 2 && (y - 150) % 116 < 104 && index < view->response.count) {
                *applied = view->response.cities[index];
                view->open = false;
                return true;
            }
        }
        if (in(x, y, 24, 394, 136, 60) && view->page) --view->page;
        if (in(x, y, 320, 394, 136, 60) && (view->page + 1) * 2 < view->response.count) ++view->page;
        return false;
    }
    if (in(x, y, 24, 390, 62, 60)) {
        commit_composition(view);
        view->korean = !view->korean;
        view->shifted = false;
        return false;
    }
    if (in(x, y, 90, 390, 65, 60)) { view->shifted = !view->shifted; return false; }
    if (in(x, y, 350, 390, 106, 60)) {
        char query[WATER_CITY_QUERY_BYTES];
        water_region_ui_query(view, query);
        bool nonspace = false;
        for (const char *p = query; *p; ++p) nonspace |= *p != ' ';
        if (nonspace) {
            ++view->request;
            view->response = (water_city_search_t){.request = view->request, .state = WATER_SEARCH_BUSY};
            view->submit = true;
            view->results = true;
            view->page = 0;
        }
        return false;
    }
    if (in(x, y, 255, 390, 90, 60)) {
        const size_t keys = strlen(view->keys);
        if (keys) backspace_composition(view);
        else {
            size_t used = strlen(view->text);
            if (used) {
                --used;
                while (used && ((unsigned char)view->text[used] & 0xc0) == 0x80) --used;
                view->text[used] = 0;
            }
        }
        changed_query(view);
        return false;
    }
    char key = in(x, y, 160, 390, 90, 60) ? ' ' : 0;
    for (unsigned row = 0; row < 3; ++row) {
        const int length = (int)strlen(key_rows[row]);
        const int offset = 16 + 22 * (10 - length);
        if (in(x, y, offset, 200 + 62 * row, 45 * length, 56)) {
            key = key_rows[row][(x - offset) / 45];
            if (view->shifted && (!view->korean || strchr("qwertop", key))) key -= 'a' - 'A';
            view->shifted = false;
            break;
        }
    }
    if (key) {
        char query[WATER_CITY_QUERY_BYTES];
        water_region_ui_query(view, query);
        /* Reserve up to a full UTF-8 syllable when adding a Korean key. */
        if (strlen(query) + 4 >= sizeof(view->text)) return false;
        char *target = view->korean ? view->keys : view->text;
        const size_t capacity = view->korean ? sizeof(view->keys) : sizeof(view->text);
        const size_t used = strlen(target);
        if (used + 1 < capacity) { target[used] = key; target[used + 1] = 0; }
        changed_query(view);
    }
    return false;
}

void water_region_ui_draw(const water_region_ui_t *view, const surface_t *s)
{
    water_ui_fill(s, 0, 0, WIDTH, HEIGHT, COLOR_BG);
    large_button(view, s, 24, 14, 64, 56, "<", COLOR_PANEL, COLOR_TEXT);
    large_text(s, 108, 30, view->results ? "Choose city" : "Search city", 340, COLOR_TEXT);
    char query[WATER_CITY_QUERY_BYTES];
    water_region_ui_query(view, query);
    water_ui_fill(s, 16, 84, 448, 56, COLOR_PANEL);
    large_text(s, 30, 100, query[0] ? query : "Enter a city name", 420,
               query[0] ? COLOR_TEXT : COLOR_MUTED);
    if (view->results) {
        const char *status = "Searching...";
        if (view->response.state == WATER_SEARCH_OFFLINE) status = "Connect Wi-Fi to search";
        else if (view->response.state == WATER_SEARCH_ERROR) status = "Search failed. Go back.";
        else if (view->response.state == WATER_SEARCH_READY && !view->response.count) status = "No cities found.";
        if (view->response.state == WATER_SEARCH_READY && view->response.count) {
            for (unsigned row = 0; row < 2; ++row) {
                const unsigned index = view->page * 2 + row;
                if (index >= view->response.count) break;
                const water_city_t *city = &view->response.cities[index];
                const int top = 150 + row * 116;
                water_ui_fill(s, 16, top, 448, 104, COLOR_PANEL);
                large_text(s, 30, top + 12, city->name, 416, COLOR_TEXT);
                water_ui_text(s, 30, top + 47, city->admin, 416, COLOR_MUTED);
                water_ui_text(s, 30, top + 74, city->country, 416, COLOR_TEXT);
            }
        } else large_text(s, 30, 208, status, 420, COLOR_TEXT);
        large_button(view, s, 24, 394, 136, 60, "Prev", COLOR_PANEL,
                     view->page ? COLOR_TEXT : COLOR_MUTED);
        large_button(view, s, 320, 394, 136, 60, "Next", COLOR_PANEL,
                     (view->page + 1) * 2 < view->response.count ? COLOR_TEXT : COLOR_MUTED);
        char page[24];
        snprintf(page, sizeof(page), "%u / %u", view->page + 1,
                 view->response.count ? (view->response.count + 1) / 2 : 1);
        centered(s, 164, 417, 152, page, COLOR_TEXT);
        centered(s, 80, 458, 320, "GeoNames / Open-Meteo", COLOR_MUTED);
        return;
    }
    centered(s, 16, 161, 448, "Type in English or Korean", COLOR_MUTED);
    for (unsigned row = 0; row < 3; ++row) {
        const int offset = 16 + 22 * (10 - (int)strlen(key_rows[row]));
        for (unsigned col = 0; key_rows[row][col]; ++col) {
            char key = key_rows[row][col];
            if (view->shifted && (!view->korean || strchr("qwertop", key))) key -= 'a' - 'A';
            char input[2] = {key, 0}, label[5] = {0};
            if (view->korean) compose(input, label); else memcpy(label, input, sizeof(input));
            large_button(view, s, offset + 45 * col, 200 + 62 * row, 44, 56,
                         label, COLOR_PANEL, COLOR_TEXT);
        }
    }
    large_button(view, s, 24, 390, 62, 60, view->korean ? "KO" : "EN", COLOR_LINE, COLOR_TEXT);
    /* Shift is a short familiar arrow so all labels fit their touch targets. */
    large_button(view, s, 90, 390, 65, 60, "^", view->shifted ? COLOR_LINE : COLOR_PANEL, COLOR_TEXT);
    large_button(view, s, 160, 390, 90, 60, "Space", COLOR_PANEL, COLOR_TEXT);
    large_button(view, s, 255, 390, 90, 60, "Del", COLOR_PANEL, COLOR_TEXT);
    large_button(view, s, 350, 390, 106, 60, "Search", COLOR_ACCENT, COLOR_BG);
}
static const struct {
    uint8_t code;
    const char *label;
} weather_choices[] = {
    {0, "Clear"}, {1, "Mostly clear"}, {2, "Partly cloudy"}, {3, "Overcast"},
    {45, "Fog"}, {48, "Icy fog"},
    {51, "Light drizzle"}, {53, "Drizzle"}, {55, "Heavy drizzle"},
    {56, "Light freezing drizzle"}, {57, "Freezing drizzle"},
    {61, "Light rain"}, {63, "Rain"}, {65, "Heavy rain"},
    {66, "Light freezing rain"}, {67, "Freezing rain"},
    {71, "Light snow"}, {73, "Snow"}, {75, "Heavy snow"}, {77, "Snow grains"},
    {80, "Light showers"}, {81, "Showers"}, {82, "Heavy showers"},
    {85, "Light snow showers"}, {86, "Snow showers"},
    {95, "Thunderstorm"}, {96, "Thunderstorm, hail"}, {99, "Heavy thunderstorm"},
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
    [WEATHER_CONDITION] = {"Condition", 0, WEATHER_CHOICES - 1, 1, 1},
    [WEATHER_TEMPERATURE] = {"Temperature", -400, 450, 5, 5},
    [WEATHER_SPEED] = {"Wind speed", 0, 350, 5, 5},
    [WEATHER_DIRECTION] = {"Wind direction", 0, 359, 5, 1},
};

static const char *wind_direction(unsigned degrees)
{
    static const char *const directions[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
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
    if (in(x, y, 24, 14, 56, 38)) {
        view->open = false;
        return WATER_WEATHER_EDIT_NONE;
    }
    if (in(x, y, 32, WEATHER_APPLY_Y, 416, WEATHER_ACTION_H)) {
        view->open = false;
        return WATER_WEATHER_EDIT_APPLY;
    }
    if (in(x, y, 32, WEATHER_LIVE_Y, 416, WEATHER_ACTION_H)) {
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
    large_button(NULL, s, 24, 14, 56, 38, "<", COLOR_PANEL, COLOR_TEXT);
    large_text(s, 96, 21, "Weather settings", 360, COLOR_TEXT);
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
        const int value_width = min_int(264, large_width(label));
        large_text(s, 452 - value_width, top + 3, label, value_width, COLOR_TEXT);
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
    large_button(NULL, s, 32, WEATHER_APPLY_Y, 416, WEATHER_ACTION_H, "Apply", COLOR_ACCENT, COLOR_BG);
    large_button(NULL, s, 32, WEATHER_LIVE_Y, 416, WEATHER_ACTION_H,
           sample ? "Use sample weather" : "Use live weather", COLOR_PANEL, COLOR_TEXT);
}

static const char *weather_name(unsigned code)
{
    if (code == 0) return "Clear";
    if (code < 3) return "Cloudy";
    if (code == 3) return "Overcast";
    if (code < 50) return "Fog";
    if (code < 60) return "Drizzle";
    if (code < 70) return "Rain";
    if (code < 80 || (code >= 85 && code <= 86)) return "Snow";
    if (code < 90) return "Showers";
    return "Thunderstorm";
}

/* A one-pixel shadow follows glyphs; no panel darkens the underlying sky. */
static void home_label(const surface_t *s, int x, int y, const char *text, int width, int height)
{
    sized_text(s, x + 1, y + 2, text, width, 0x0001, height);
    sized_text(s, x, y, text, width, COLOR_TEXT, height);
}

void water_region_ui_draw_home(water_datetime_t date, const water_city_t *city, int32_t utc_offset,
                               const water_weather_t *weather, bool manual, bool sample, const surface_t *s)
{
    (void)utc_offset;
    if (s->y < 84) {
        home_label(s, 26, 22, city ? city->name : "Select city", 224, 24);
        char stamp[24];
        static const int month_offsets[] = {0,3,2,5,0,3,5,1,4,6,2,4};
        static const char *const weekdays[] = {"SUN","MON","TUE","WED","THU","FRI","SAT"};
        const int year = date.year - (date.month < 3);
        const int weekday = (year + year/4 - year/100 + year/400 +
                             month_offsets[date.month - 1] + date.day) % 7;
        snprintf(stamp, sizeof(stamp), "%02d-%02d-%02d(%s)", date.year % 100,
                 date.month, date.day, weekdays[weekday]);
        const int date_width = water_ui_text_width(stamp);
        home_label(s, 454 - date_width, 18, stamp, date_width, 16);
        snprintf(stamp, sizeof(stamp), "%02d:%02d", date.hour, date.minute);
        home_label(s, 364, 44, stamp, 90, 32);
    }
    if (weather && s->y < 428 && s->y + s->height > 350) {
        const int temperature = weather->temperature_tenths;
        char line[96];
        snprintf(line, sizeof(line), "%s (%s%d.%d\302\260C)", weather_name(weather->code), temperature < 0 ? "-" : "",
                 abs(temperature) / 10, abs(temperature) % 10);
        home_label(s, 26, 359, line, 428, 28);
        snprintf(line, sizeof(line), "%u.%u m/s (%s)%s", weather->wind_tenths / 10u,
                 weather->wind_tenths % 10u, wind_direction(weather->wind_degrees),
                 manual ? " Manual" : sample ? " Sample" : "");
        home_label(s, 26, 400, line, 428, 24);
    }
}
