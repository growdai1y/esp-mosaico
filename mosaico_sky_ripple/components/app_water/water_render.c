// SPDX-License-Identifier: Apache-2.0
#include "water_state.h"

typedef struct {
    uint8_t r;
    uint8_t g;
    uint8_t b;
} rgb_t;

typedef struct {
    rgb_t sky_top;
    rgb_t sky_low;
    rgb_t water_top;
    rgb_t water_low;
    water_colors_t colors;
} palette_t;

static const palette_t palettes[] = {
    {  /* Night */
        {5, 11, 31}, {52, 69, 113}, {27, 46, 91}, {6, 15, 38},
        {0x326f, 0x847d, 0x2129, 0x84bf},
    },
    {  /* Sunset */
        {40, 24, 65}, {242, 104, 78}, {106, 55, 94}, {28, 22, 50},
        {0x9b4e, 0xed95, 0x526d, 0xfe13},
    },
    {  /* Clear day */
        {45, 106, 174}, {166, 220, 243}, {27, 111, 125}, {7, 31, 58},
        {0x4bd0, 0x8e7c, 0x2330, 0xb6fc},
    },
};

static const palette_t dawn_palette = {
    {34, 37, 75}, {245, 164, 106}, {103, 84, 110}, {24, 29, 52},
    {0xac0e, 0xfed5, 0x5b2e, 0xfef4},
};

enum {
    LIGHT_RADIUS = WATER_BODY_RADIUS,
    HORIZON = WATER_HORIZON_Y,
    DAY_MOON_OPACITY = 7,
};

typedef struct {
    uint16_t *pixels;
    size_t stride;
    int x;
    int y;
    int right;
    int bottom;
} clip_t;

static int min(int a, int b)
{
    return a < b ? a : b;
}

static int max(int a, int b)
{
    return a > b ? a : b;
}

static uint16_t rgb565(int r, int g, int b)
{
    return (uint16_t)(((r & 0xf8) << 8) | ((g & 0xfc) << 3) | (b >> 3));
}

static uint16_t gradient(rgb_t from, rgb_t to, int y, int height)
{
    const int r = from.r + (to.r - from.r) * y / height;
    const int g = from.g + (to.g - from.g) * y / height;
    const int b = from.b + (to.b - from.b) * y / height;
    return rgb565(r, g, b);
}

static int mix(int from, int to, int weight)
{
    return from + (to - from) * weight / WATER_LIGHT_TWILIGHT;
}

static rgb_t mix_rgb(rgb_t from, rgb_t to, int weight)
{
    return (rgb_t) {
        .r = mix(from.r, to.r, weight),
        .g = mix(from.g, to.g, weight),
        .b = mix(from.b, to.b, weight),
    };
}

static uint16_t mix_565(uint16_t from, uint16_t to, int weight)
{
    return (uint16_t)((mix(from >> 11, to >> 11, weight) << 11) |
                      (mix((from >> 5) & 63, (to >> 5) & 63, weight) << 5) |
                      mix(from & 31, to & 31, weight));
}

static void update_palette(water_state_t *state, water_sky_t lighting)
{
    const int light = lighting.light;
    const bool day = light >= WATER_LIGHT_TWILIGHT;
    const int weight = light - day * WATER_LIGHT_TWILIGHT;
    const palette_t *twilight = lighting.dawn ? &dawn_palette : &palettes[1];
    const palette_t *from = day ? twilight : &palettes[0];
    const palette_t *to = day ? &palettes[2] : twilight;
    const water_weather_style_t weather = state->weather;
    const rgb_t cloud_top = day ? (rgb_t){76, 91, 113} : (rgb_t){24, 31, 48};
    const rgb_t cloud_low = day ? (rgb_t){155, 167, 178} : (rgb_t){77, 88, 104};
    const rgb_t haze = day ? (rgb_t){188, 201, 204} : (rgb_t){101, 115, 134};
    const int overcast = weather.clouds * 6;
    const rgb_t sky_top = mix_rgb(mix_rgb(from->sky_top, to->sky_top, weight), cloud_top, overcast);
    const rgb_t sky_low = mix_rgb(mix_rgb(mix_rgb(from->sky_low, to->sky_low, weight),
                                         cloud_low, overcast), haze, weather.fog * 6);
    const rgb_t sea = mix_rgb(from->water_top, to->water_top, weight);
    const rgb_t temperature_tint = weather.warmth > 0 ? (rgb_t){109, 142, 135} : (rgb_t){62, 105, 151};
    const rgb_t water_top = mix_rgb(sea, temperature_tint,
                                   weather.warmth > 0 ? weather.warmth : -weather.warmth);
    const rgb_t water_low = mix_rgb(from->water_low, to->water_low, weight);
    for (int y = 0; y < WATER_HEIGHT; ++y) {
        state->sky[y] = gradient(sky_top, sky_low, min(y, HORIZON + 63), HORIZON + 63);
        if (weather.fog && y >= HORIZON - 85 && y <= HORIZON + 40) {
            const int distance = y > HORIZON ? y - HORIZON : HORIZON - y;
            const int opacity = weather.fog * max(0, 80 - distance) / 16;
            state->sky[y] = mix_565(state->sky[y], rgb565(haze.r, haze.g, haze.b), opacity);
        }
        state->fill[y] = gradient(water_top, water_low, max(y - 170, 0), WATER_HEIGHT - 170);
    }
    state->colors = (water_colors_t) {
        .reflection = mix_565(from->colors.reflection, to->colors.reflection, weight),
        .foam = mix_565(from->colors.foam, to->colors.foam, weight),
        .tracer = mix_565(from->colors.tracer, to->colors.tracer, weight),
        .lit_tracer = mix_565(from->colors.lit_tracer, to->colors.lit_tracer, weight),
    };
}

bool water_state_set_weather(water_state_t *state, const water_weather_t *reading)
{
    water_weather_style_t style = {0};
    if (reading) {
        const unsigned code = reading->code;
        if (code == 45 || code == 48) {
            style.fog = code == 48 ? 3 : 2;
        } else if (code <= 3) {
            style.clouds = code;
        } else {
            style.clouds = code >= 95 ? 4 : 3;
            switch (code) {
            case 51: case 56: style.rain = 10; break;
            case 53: case 57: style.rain = 16; break;
            case 55: case 61: case 66: case 80: style.rain = 23; break;
            case 63: case 67: case 81: style.rain = 34; break;
            case 65: case 82: case 95: case 96: case 99: style.rain = 49; break;
            case 71: case 77: case 85: style.snow = 24; break;
            case 73: style.snow = 36; break;
            case 75: case 86: style.snow = 52; break;
            default: break;
            }
        }
        static const int8_t eastward[] = {0, -45, -64, -45, 0, 45, 64, 45, 0};
        const unsigned degrees = reading->wind_degrees % 360u;
        const unsigned sector = degrees / 45u;
        const int fraction = degrees % 45u;
        const int direction = eastward[sector] + (eastward[sector + 1] - eastward[sector]) * fraction / 45;
        style.wind = min(reading->wind_tenths, 350);
        style.wind_x = direction * style.wind / 128;
        style.warmth = min(9, max(-9, (reading->temperature_tenths - 150) / 28));
    }
    const water_weather_style_t previous = state->weather;
    if (style.clouds == previous.clouds && style.rain == previous.rain && style.snow == previous.snow &&
            style.fog == previous.fog && style.warmth == previous.warmth &&
            style.wind == previous.wind && style.wind_x == previous.wind_x) {
        return false;
    }
    state->weather = style;
    if (state->has_lighting) update_palette(state, state->lighting);
    return true;
}

static bool body_changed(water_body_t before, water_body_t after)
{
    return before.above_horizon != after.above_horizon ||
           (after.above_horizon &&
            (before.x != after.x || before.y != after.y || before.visibility != after.visibility));
}

bool water_state_set_sky(water_state_t *state, water_sky_t lighting)
{
    const water_sky_t before = state->lighting;
    const bool twilight = lighting.light > 0 && lighting.light < WATER_LIGHT_DAY;
    const bool palette_changed = !state->has_lighting || lighting.light != before.light ||
                                 (twilight && lighting.dawn != before.dawn);
    if (palette_changed) {
        update_palette(state, lighting);
    }
    state->lighting = lighting;
    state->has_lighting = true;
    const bool moon_phase_changed = lighting.moon.above_horizon &&
        (lighting.moon_x != before.moon_x || lighting.moon_y != before.moon_y ||
         lighting.moon_z != before.moon_z);
    return palette_changed || body_changed(before.sun, lighting.sun) ||
           body_changed(before.moon, lighting.moon) || moon_phase_changed;
}

static void fill_span(uint16_t *out, int count, uint16_t color)
{
#if defined(__GNUC__)
    if (count >= 16) {
        typedef uint32_t rgb565_pair_t __attribute__((__may_alias__));
        if ((uintptr_t)out & sizeof(uint16_t)) {
            *out++ = color;
            --count;
        }
        const uint32_t pair = (uint32_t)color << 16 | color;
        rgb565_pair_t *words = (rgb565_pair_t *)out;
        /* Write eight identical pixels per loop with aligned 32-bit stores. */
        for (; count >= 8; count -= 8) {
            *words++ = pair;
            *words++ = pair;
            *words++ = pair;
            *words++ = pair;
        }
        out = (uint16_t *)words;
    }
#endif
    for (int i = 0; i < count; ++i) {
        out[i] = color;
    }
}

static void span(const clip_t *clip, int y, int left, int right, uint16_t color)
{
    left = max(clip->x, left);
    right = min(clip->right, right);
    if (left >= right || y < clip->y || y >= clip->bottom) {
        return;
    }
    uint16_t *out = clip->pixels + (size_t)(y - clip->y) * clip->stride + (left - clip->x);
    fill_span(out, right - left, color);
}

static void disk(const clip_t *clip, int cx, int cy, int radius, uint16_t color)
{
    for (int dy = -radius; dy <= radius; ++dy) {
        int dx = radius;
        while (dx * dx + dy * dy > radius * radius) {
            --dx;
        }
        span(clip, cy + dy, cx - dx, cx + dx + 1, color);
    }
}

static bool moon_lit(const water_sky_t *light, int x, int y)
{
    const int lateral = light->moon_x * x + light->moon_y * y;
    const int toward = light->moon_z;
    const int depth_sq = LIGHT_RADIUS * LIGHT_RADIUS - x*x - y*y;
    const int axial_sq = toward * toward * depth_sq;
    if (toward < 0) {
        return lateral > 0 && lateral * lateral > axial_sq;
    }
    return lateral >= 0 || lateral * lateral <= axial_sq;
}

static void celestial_disk(const water_state_t *state, const clip_t *clip,
                           water_body_t body, uint16_t color, bool moon, int opacity)
{
    const int cx = body.x;
    const int cy = body.y;
    const int first = max(-LIGHT_RADIUS, clip->y - cy);
    /* The far horizon hides the disk even when nearby water dips below it. */
    const int last = min(LIGHT_RADIUS, min(clip->bottom, HORIZON) - cy - 1);
    const bool full_moon = state->lighting.moon_z >= WATER_LIGHT_DAY - 1;
    for (int dy = first; dy <= last; ++dy) {
        const int y = cy + dy;
        int dx = LIGHT_RADIUS;
        while (dx * dx + dy * dy > LIGHT_RADIUS * LIGHT_RADIUS) {
            --dx;
        }
        const int left = max(clip->x, cx - dx);
        const int right = min(clip->right, cx + dx + 1);
        if (opacity == WATER_LIGHT_TWILIGHT && (!moon || full_moon) && y < state->surface_min) {
            span(clip, y, left, right, color);
        } else {
            uint16_t *row = clip->pixels + (size_t)(y - clip->y) * clip->stride;
            for (int x = left; x < right; ++x) {
                if (y < state->surface[x] && (!moon || full_moon || moon_lit(&state->lighting, x - cx, dy))) {
                    uint16_t *pixel = &row[x - clip->x];
                    *pixel = opacity == WATER_LIGHT_TWILIGHT ? color : mix_565(*pixel, color, opacity);
                }
            }
        }
    }
}

static void constellation_line(const water_state_t *state, const clip_t *clip,
                               water_star_t start, water_star_t end, uint16_t tint, int brightness,
                               int edge_brightness)
{
    const int dx = max(start.x, end.x) - min(start.x, end.x);
    const int dy = min(start.y, end.y) - max(start.y, end.y);
    const bool edge = edge_brightness > 0;
    /* Place the shadow across the line so it never replaces its white center. */
    const int shadow_x = edge && -dy > dx;
    const int shadow_y = edge && !shadow_x;
    if (!start.size || !end.size || max(start.y, end.y) + shadow_y < clip->y ||
        min(start.y, end.y) >= clip->bottom || max(start.x, end.x) + shadow_x < clip->x ||
        min(start.x, end.x) >= clip->right) {
        return;
    }
    int x = start.x;
    int y = start.y;
    const int step_x = start.x < end.x ? 1 : -1;
    const int step_y = start.y < end.y ? 1 : -1;
    int error = dx + dy;
    for (;;) {
        const int edge_x = x + shadow_x;
        const int edge_y = y + shadow_y;
        if (edge && edge_x >= clip->x && edge_x < clip->right &&
            edge_y >= clip->y && edge_y < clip->bottom && edge_y < state->surface[edge_x]) {
            span(clip, edge_y, edge_x, edge_x + 1,
                 mix_565(state->sky[edge_y], 0x192a, edge_brightness));
        }
        if (x >= clip->x && x < clip->right && y >= clip->y && y < clip->bottom &&
            y < state->surface[x]) {
            span(clip, y, x, x + 1, mix_565(state->sky[y], tint, brightness));
        }
        if (x == end.x && y == end.y) {
            break;
        }
        const int twice = 2 * error;
        if (twice >= dy) {
            error += dy;
            x += step_x;
        }
        if (twice <= dx) {
            error += dx;
            y += step_y;
        }
    }
}

static void draw_stars(const water_state_t *state, const clip_t *clip, int light)
{
    if (clip->y >= HORIZON) {
        return;
    }
    const int darkness = max(0, WATER_LIGHT_TWILIGHT / 2 - light);
    const int daylight = min(light, WATER_LIGHT_TWILIGHT);
    const uint16_t line_tint = mix_565(0x9ddb, 0xf7ff, daylight);
    const int clarity = WATER_LIGHT_TWILIGHT - state->weather.clouds * 5 - state->weather.fog * 5;
    const int line_brightness = max(1, (5 + daylight / 4) * clarity / WATER_LIGHT_TWILIGHT);
    const int edge_brightness = daylight * clarity / (8 * WATER_LIGHT_TWILIGHT);
    for (unsigned i = 0; i < water_star_link_count; ++i) {
        const water_star_link_t link = water_star_links[i];
        constellation_line(state, clip, state->stars[link.start], state->stars[link.end],
                           line_tint, line_brightness, edge_brightness);
    }
    for (unsigned i = 0; i < WATER_STAR_COUNT; ++i) {
        const water_star_t star = state->stars[i];
        const int x = star.x;
        const int y = star.y;
        if (!star.size || y < clip->y || y >= clip->bottom || y >= state->surface[x]) {
            continue;
        }
        const int brightness = max(4 + star.size + daylight / 8, darkness * (star.size + 1) / 3);
        const uint16_t color = mix_565(state->sky[y], 0xe73f, max(1, brightness * clarity / WATER_LIGHT_TWILIGHT));
        span(clip, y, x, x + 1, color);
        const bool wide = star.size == 3 || (star.size == 2 && daylight == WATER_LIGHT_TWILIGHT);
        if (wide && x + 1 < WATER_WIDTH && y < state->surface[x + 1]) {
            span(clip, y, x + 1, x + 2, color);
        }
    }
}

static void sky_details(const water_state_t *state, const clip_t *clip)
{
    const water_sky_t light = state->lighting;
    draw_stars(state, clip, light.light);
    const int clarity = WATER_LIGHT_TWILIGHT - state->weather.clouds * 5 - state->weather.fog * 5;
    if (light.moon.above_horizon && light.moon_z > -WATER_LIGHT_DAY + 1) {
        const int opacity = WATER_LIGHT_TWILIGHT -
            (WATER_LIGHT_TWILIGHT - DAY_MOON_OPACITY) * light.light / WATER_LIGHT_DAY;
        celestial_disk(state, clip, light.moon, 0xdedf, true, max(1, opacity * clarity / WATER_LIGHT_TWILIGHT));
    }
    if (light.sun.above_horizon) {
        const uint16_t low_sun = light.dawn ? 0xfed0 : 0xfd8b;
        const uint16_t sun_color = mix_565(low_sun, 0xff32, max(0, light.light - WATER_LIGHT_TWILIGHT));
        celestial_disk(state, clip, light.sun, sun_color, false, clarity);
    }
}

static void water_row(const water_state_t *state, const clip_t *clip,
                      int y, uint16_t base)
{
    int x = clip->x;
    while (x < clip->right) {
        while (x < clip->right && y < state->surface[x]) {
            ++x;
        }
        const int start = x;
        while (x < clip->right && y >= state->surface[x]) {
            ++x;
        }
        span(clip, y, start, x, base);
    }
}

static const int8_t reflection_wave[256] = {
      0,   2,   3,   5,   6,   8,   9,  11,  12,  14,  16,  17,  19,  20,  22,  23,
     24,  26,  27,  29,  30,  32,  33,  34,  36,  37,  38,  39,  41,  42,  43,  44,
     45,  46,  47,  48,  49,  50,  51,  52,  53,  54,  55,  56,  56,  57,  58,  59,
     59,  60,  60,  61,  61,  62,  62,  62,  63,  63,  63,  64,  64,  64,  64,  64,
     64,  64,  64,  64,  64,  64,  63,  63,  63,  62,  62,  62,  61,  61,  60,  60,
     59,  59,  58,  57,  56,  56,  55,  54,  53,  52,  51,  50,  49,  48,  47,  46,
     45,  44,  43,  42,  41,  39,  38,  37,  36,  34,  33,  32,  30,  29,  27,  26,
     24,  23,  22,  20,  19,  17,  16,  14,  12,  11,   9,   8,   6,   5,   3,   2,
      0,  -2,  -3,  -5,  -6,  -8,  -9, -11, -12, -14, -16, -17, -19, -20, -22, -23,
    -24, -26, -27, -29, -30, -32, -33, -34, -36, -37, -38, -39, -41, -42, -43, -44,
    -45, -46, -47, -48, -49, -50, -51, -52, -53, -54, -55, -56, -56, -57, -58, -59,
    -59, -60, -60, -61, -61, -62, -62, -62, -63, -63, -63, -64, -64, -64, -64, -64,
    -64, -64, -64, -64, -64, -64, -63, -63, -63, -62, -62, -62, -61, -61, -60, -60,
    -59, -59, -58, -57, -56, -56, -55, -54, -53, -52, -51, -50, -49, -48, -47, -46,
    -45, -44, -43, -42, -41, -39, -38, -37, -36, -34, -33, -32, -30, -29, -27, -26,
    -24, -23, -22, -20, -19, -17, -16, -14, -12, -11,  -9,  -8,  -6,  -5,  -3,  -2,
};

static void reflection_band(const water_state_t *state, const clip_t *clip,
                            int y, int left, int right, uint16_t color)
{
    left = max(left, clip->x);
    right = min(right, clip->right);
    if (left >= right) {
        return;
    }
    if (y >= state->surface_max) {
        span(clip, y, left, right, color);
    } else {
        water_row(state, &(clip_t){
            .pixels = clip->pixels + (left - clip->x),
            .stride = clip->stride, .x = left, .y = clip->y,
            .right = right, .bottom = clip->bottom,
        }, y, color);
    }
}

static void reflection(const water_state_t *state, const clip_t *clip,
                       const water_colors_t *colors, water_body_t source, bool moonlight)
{
    const int visibility = source.visibility;
    if (!visibility) {
        return;
    }
    const unsigned steps = state->steps;
    /* At 60 Hz the long ripples take 3.4 s in sunlight and 5.7 s in moonlight. */
    const unsigned drift = moonlight ? steps * 3u / 4u : steps + steps / 4u;
    const unsigned shimmer = moonlight ? steps * 5u / 8u : steps * 7u / 8u;
    const int waterline = state->surface[source.x];
    const int anchor = source.x + (waterline - HORIZON) / 8;
    const int first = max(clip->y, waterline + 1);
    for (int y = first; y < clip->bottom; ++y) {
        const int depth = max(0, y - HORIZON);
        const int swell = reflection_wave[((unsigned)y * 5u - drift) & 255u];
        const int glimmer = reflection_wave[((unsigned)y * 9u + shimmer + 47u) & 255u];
        const int center = anchor + (swell * 3 + glimmer * 2) * (depth + 52) / 4096;
        const int half = 7 + depth / 11 + glimmer * (depth + 40) / 2048;
        const int wash = max(2, 10 + swell / 16 - depth / 44);
        const int glint = max(wash, 13 + glimmer / 5 + swell / 12 - depth / 26);
        const int wash_weight = (wash * visibility + 32) / WATER_LIGHT_DAY;
        const int glint_weight = (glint * visibility + 32) / WATER_LIGHT_DAY;
        const uint16_t base = state->fill[y];
        if (wash_weight) {
            reflection_band(state, clip, y, center - half, center + half,
                            mix_565(base, colors->reflection, wash_weight));
        }
        if (glint_weight > wash_weight) {
            const int inside = max(1, half * (6 + glimmer / 32) / 10);
            const int glint_center = center + (half - inside) * glimmer / 128;
            reflection_band(state, clip, y, glint_center - inside, glint_center + inside,
                            mix_565(base, colors->reflection, glint_weight));
        }
    }
}

static void droplets(const water_state_t *state, const clip_t *clip,
                     const water_colors_t *colors, water_body_t source)
{
    const int source_x = source.x;
    const int glow = source.visibility / 2;
    const uint16_t lit_tracer = mix_565(colors->tracer, colors->lit_tracer, glow);
    const uint16_t lit_spray = mix_565(colors->foam, colors->lit_tracer, glow);
    const unsigned first_band = (unsigned)max(0, clip->y - 2) / WATER_BAND_ROWS;
    const unsigned last_band = (unsigned)(clip->bottom - 1) / WATER_BAND_ROWS;
    for (unsigned band = first_band; band <= last_band; ++band) {
        for (unsigned i = state->tracer_band[band]; i != WATER_TRACERS;
                i = state->tracer_next[i]) {
            const water_tracer_t *tracer = &state->tracers[i];
            const int x = (int)(tracer->x / WATER_FIXED);
            const int y = state->tracer_y[i];
            const int reach = 13 + (y - state->surface[x]) / 9;
            const int offset = x - source_x;
            const uint16_t color = offset > -reach && offset < reach
                                   ? lit_tracer : colors->tracer;
            span(clip, y, x, x + tracer->size, color);
            if (tracer->size == 3) {
                span(clip, y + 1, x + 1, x + 2, color);
            }
        }
    }
    for (unsigned i = 0; i < WATER_SPRAY; ++i) {
        const water_drop_t *drop = &state->spray[i];
        const int x = drop->x / WATER_FIXED;
        const int y = drop->y / WATER_FIXED;
        if (drop->life && y + drop->size >= clip->y && y - drop->size < clip->bottom) {
            const int offset = x - source_x;
            disk(clip, x, y, drop->size, offset > -65 && offset < 65
                 ? lit_spray : colors->foam);
        }
    }
}

static int weather_x(int x)
{
    const int wrapped = x % WATER_WIDTH;
    return wrapped < 0 ? wrapped + WATER_WIDTH : wrapped;
}

typedef struct {
    int8_t x, y;
    uint8_t radius_x, radius_y;
} cloud_lobe_t;

static void clouds(const water_state_t *state, const clip_t *clip)
{
    if (!state->weather.clouds || clip->y >= 214 || clip->bottom <= WATER_WEATHER_TOP) return;
    static const uint8_t profile[] = {64, 64, 63, 62, 60, 58, 55, 52, 48, 42, 35, 26, 6};
    static const struct {
        uint16_t x;
        uint8_t y, pace, count;
        cloud_lobe_t lobes[4];
    } shapes[] = {
        {53, 116, 5, 4, {{-46, 6, 28, 8}, {-20, -1, 29, 14}, {10, -13, 27, 21}, {39, 2, 34, 11}}},
        {260,  96, 9, 3, {{-37, 0, 42, 7}, {8, -4, 53, 10}, {60, 1, 29, 6}}},
        {411, 151, 6, 4, {{-52, 1, 46, 15}, {-19, -10, 39, 23}, {24, -5, 38, 18}, {62, 6, 39, 10}}},
        {165, 168, 7, 4, {{-50, 3, 38, 13}, {-20, -5, 30, 17}, {14, -15, 34, 22}, {45, 0, 41, 13}}},
        {318, 185, 4, 3, {{-44, -2, 56, 9}, {1, -8, 53, 15}, {53, -1, 47, 11}}},
    };
    const int tick = state->steps / WATER_WEATHER_STEPS_PER_FRAME;
    const int wind = (tick % (WATER_WIDTH * 768)) * state->weather.wind_x / 768;
    const bool storm = state->weather.clouds == 4;
    const bool day = state->lighting.light > WATER_LIGHT_TWILIGHT;
    const uint16_t body = storm ? (day ? 0x6371 : 0x3190) : (day ? 0xc67a : 0x4a75);
    const int count = state->weather.clouds + 1;
    for (int i = 0; i < count; ++i) {
        const int cx = weather_x(shapes[i].x + tick / shapes[i].pace + wind * (2 + i % 3));
        const int cy = shapes[i].y + (storm ? 6 : 0);
        for (int row = max(clip->y, max(WATER_WEATHER_TOP, cy - 37));
                row < min(clip->bottom, cy + 23); ++row) {
            int left = WATER_WIDTH, right = -WATER_WIDTH;
            int opacity = 0;
            for (int j = 0; j < shapes[i].count; ++j) {
                const cloud_lobe_t lobe = shapes[i].lobes[j];
                const int shifted = row - cy - lobe.y;
                const int distance = shifted < 0 ? -shifted : shifted;
                if (distance > lobe.radius_y) continue;
                const int shape = profile[distance * 12 / lobe.radius_y];
                const int width = lobe.radius_x * shape / 64;
                left = min(left, lobe.x - width);
                right = max(right, lobe.x + width);
                opacity = max(opacity, shape * (storm ? 23 : 18) / 64);
            }
            if (left >= right) continue;
            const uint16_t base = state->sky[row];
            const uint16_t rim = mix_565(base, body, opacity / 3);
            const uint16_t middle = mix_565(base, body, opacity * 2 / 3);
            const uint16_t core = mix_565(base, body, opacity);
            for (int wrap = -WATER_WIDTH; wrap <= WATER_WIDTH; wrap += WATER_WIDTH) {
                const int x = cx + wrap;
                span(clip, row, x + left - 8, x + right + 9, rim);
                span(clip, row, x + left, x + right + 1, middle);
                span(clip, row, x + left + 8, x + right - 7, core);
            }
        }
    }
}

static void rain_ring(const water_state_t *state, const clip_t *clip, int x, int y, int age)
{
    const int radius = 2 + age * 2;
    const uint16_t color = mix_565(state->fill[y], 0xc6bc, 14 - age * 2);
    span(clip, y, x - radius, x - radius + 2, color);
    span(clip, y, x + radius - 1, x + radius + 1, color);
    span(clip, y - 1, x - radius / 2, x + radius / 2 + 1, color);
    span(clip, y + 1, x - radius / 2, x + radius / 2 + 1, color);
}

static void precipitation(const water_state_t *state, const clip_t *clip)
{
    const bool snow = state->weather.snow > 0;
    const int count = snow ? state->weather.snow : state->weather.rain;
    const unsigned tick = state->steps / WATER_WEATHER_STEPS_PER_FRAME;
    for (int i = 0; i < count; ++i) {
        const unsigned seed = (unsigned)(i + 1) * 2654435761u;
        const int rate = snow ? 2 + (int)(seed & 1u) : 12 + (int)(seed & 7u);
        const int travel = snow ? HORIZON - WATER_WEATHER_TOP + 28 : WATER_HEIGHT - WATER_WEATHER_TOP - 36;
        const unsigned age = (tick + (seed >> 18)) % (travel / rate);
        const unsigned cycle = (tick + (seed >> 18)) / (travel / rate);
        const int y = WATER_WEATHER_TOP + (int)age * rate;
        const int side = state->weather.wind_x * (y - WATER_WEATHER_TOP) / (snow ? 145 : 530);
        const int wobble = snow ? reflection_wave[(age * 7u + i * 19u) & 255u] / 8 : 0;
        const int x = weather_x((int)((seed / 977u + cycle * 43u) % WATER_WIDTH) + side + wobble);
        const int waterline = state->surface[x];
        if (y >= waterline) {
            const int since = (y - waterline) / rate;
            if (!snow && i % 3 == 0 && since < 5) {
                const int impact_x = weather_x(x - state->weather.wind_x * (y - waterline) / 530);
                rain_ring(state, clip, impact_x, min(waterline + 5 + i % 13, WATER_HEIGHT - 2), since);
            }
        } else if (snow) {
            const bool large = i % 3 == 0;
            const uint16_t color = mix_565(state->sky[y], 0xefbf, large ? 26 : 19);
            span(clip, y, x, x + 2 + large, color);
            if (large) span(clip, y + 1, x + 1, x + 2, color);
        } else {
            const int length = 7 + (i % 6) + state->weather.rain / 10;
            for (int dy = 0; dy < length && y - dy >= WATER_WEATHER_TOP; ++dy) {
                const int px = x - state->weather.wind_x * dy / 530;
                const uint16_t color = mix_565(state->sky[y - dy], 0xc6de, 19 - dy / 2);
                span(clip, y - dy, px, px + 1, color);
            }
        }
    }
}

void water_draw(const water_state_t *state, uint16_t *pixels, size_t stride,
                int x, int y, int w, int h)
{
    if (w <= 0 || h <= 0 || x < 0 || y < 0 || x + w > WATER_WIDTH || y + h > WATER_HEIGHT) {
        return;
    }
    const clip_t clip = {pixels, stride, x, y, x + w, y + h};
    const water_colors_t *colors = &state->colors;
    water_body_t sun = state->lighting.sun;
    water_body_t moon = state->lighting.moon;
    /* Keep reflected sunlight close to the water colors. */
    const int clarity = WATER_LIGHT_TWILIGHT - state->weather.clouds * 5 - state->weather.fog * 6;
    sun.visibility = (sun.visibility + 1) * clarity / (2 * WATER_LIGHT_TWILIGHT);
    moon.visibility = moon.visibility * clarity / WATER_LIGHT_TWILIGHT;
    if (state->lighting.moon_z <= -WATER_LIGHT_DAY + 1) {
        moon.visibility = 0;
    }
    const water_body_t source = sun.visibility >= moon.visibility ? sun : moon;
    for (int row = y; row < clip.bottom; ++row) {
        const bool water_only = row >= state->surface_max;
        span(&clip, row, x, clip.right, water_only ? state->fill[row] : state->sky[row]);
        if (!water_only && row >= state->surface_min) {
            water_row(state, &clip, row, state->fill[row]);
        }
    }
    clouds(state, &clip);
    sky_details(state, &clip);
    if (clip.bottom <= WATER_SKY_ROWS) {
        precipitation(state, &clip);
        return;
    }
    reflection(state, &clip, colors, moon, true);
    reflection(state, &clip, colors, sun, false);
    if (clip.bottom > state->surface_min && clip.y <= state->surface_max) {
        for (int column = x; column < clip.right; ++column) {
            const int row = state->surface[column];
            span(&clip, row, column, column + 1, colors->foam);
        }
    }
    droplets(state, &clip, colors, source);
    precipitation(state, &clip);
}
