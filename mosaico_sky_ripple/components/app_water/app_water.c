// SPDX-License-Identifier: Apache-2.0
#if !defined(ESP_PLATFORM) && !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "app_water.h"

#include <stdlib.h>
#include <time.h>
#ifdef ESP_PLATFORM
#include "esp_timer.h"
#elif defined(_WIN32)
#include <windows.h>
#endif

#define GSP_BUNDLE_ENABLE_RAW_IDS
#include "bundle_gsp.h"
#include "water_clock_ui.h"
#include "water_region_ui.h"
#include "water_state.h"

enum {
    /* Three 100 Hz FreeRTOS ticks avoid rounding 33 ms up to 40 ms. */
    FRAME_MS = 30,
    MAX_ELAPSED_MS = 67,
    PHYSICS_HZ = 60,
    PHYSICS_UNIT = 1000,
    STAR_INTERVAL_SECONDS = 5 * 60,
    STAR_PREVIEW_INTERVAL_SECONDS = 2 * 60,
    STAR_LABEL_HOLD_MS = 1600,
    STAR_LABEL_FADE_MS = 1000,
    CLOCK_START_TIMEOUT_MS = 12000,
    CLOCK_SAVE_MS = 15 * 60 * 1000,
    SPINNER_STEP_MS = 125,
    WEATHER_HOLD_MS = 650,
    WEATHER_HOLD_SLOP = 18,
};

typedef enum {
    WEATHER_PRESS_IDLE,
    WEATHER_PRESS_PENDING,
    WEATHER_PRESS_CANCELLED,
} weather_press_t;

struct app_water {
    esp_gsp_handle_t ui;
    void *timer;
    water_state_t water;
    uint64_t last_ms;
    int64_t last_clock_second;
    uint64_t next_clock_sync_ms;
    uint64_t next_clock_save_ms;
    uint64_t loading_started_ms;
    app_water_clock_options_t clock_options;
    bool clock_synced;
    bool loading;
    unsigned loading_phase;
    int64_t last_sky_slot;
    int64_t last_star_sample;
    water_clock_t clock;
    water_datetime_t clock_date;
    water_clock_ui_t clock_view;
    water_region_ui_t region_view;
    water_weather_ui_t weather_view;
    weather_press_t weather_press;
    uint64_t weather_pressed_ms;
    int weather_press_x, weather_press_y;
    app_water_weather_options_t region_options;
    water_location_t location;
    const water_region_t *region;
    uint64_t next_weather_poll_ms;
    water_weather_t weather;
    bool has_weather;
    bool has_manual_weather;
    water_weather_t manual_weather;
    const char *constellation_name;
    uint64_t constellation_selected_ms;
    int constellation_x, constellation_y;
    unsigned constellation_opacity;
    unsigned physics_credit;
    app_water_stats_t stats;
    int tilt;
    int last_x;
    int touch_tilt;
    int dirty_top;
    bool pressed;
    bool water_gesture;
    bool repaint_sky;
};

static uint64_t now_ms(void)
{
#ifdef ESP_PLATFORM
    return (uint64_t)(esp_timer_get_time() / 1000);
#elif defined(_WIN32)
    return GetTickCount64();
#else
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
#endif
}

static void save_clock(struct app_water *app, uint64_t now)
{
    if (app->clock_options.save_time) {
        app->clock_options.save_time(water_clock_unix_seconds(&app->clock, now));
        app->next_clock_save_ms = now + CLOCK_SAVE_MS;
    }
}

static app_water_time_status_t sync_clock(struct app_water *app, uint64_t now)
{
    int64_t unix_seconds;
    app_water_time_status_t status = APP_WATER_TIME_SYNCED;
    if (app->clock_options.read_time) {
        status = app->clock_options.read_time(&unix_seconds);
    } else {
        unix_seconds = (int64_t)time(NULL);
    }
    if (status == APP_WATER_TIME_SYNCED) {
        if (!water_clock_sync(&app->clock, unix_seconds, now)) {
            return APP_WATER_TIME_PENDING;
        }
        if (!app->clock_synced) {
            app->clock_synced = true;
            save_clock(app, now);
        }
    }
    return status;
}

static bool wait_for_clock(struct app_water *app, esp_gsp_handle_t ui, uint64_t now)
{
    const app_water_time_status_t status = sync_clock(app, now);
    const uint64_t elapsed = now - app->loading_started_ms;
    if (status != APP_WATER_TIME_PENDING || elapsed >= CLOCK_START_TIMEOUT_MS) {
        if (status != APP_WATER_TIME_SYNCED) {
            app->clock.started_ms = now;
        }
        app->loading = false;
        app->repaint_sky = true;
        app->next_clock_sync_ms = now + 1000;
        return false;
    }
    const unsigned phase = (unsigned)(elapsed / SPINNER_STEP_MS) & 7u;
    if (phase != app->loading_phase) {
        const unsigned previous = app->loading_phase;
        app->loading_phase = phase;
        const gsp_rect_t dirty = {
            .x1 = WATER_LOADING_SPINNER_X,
            .y1 = WATER_LOADING_SPINNER_Y,
            .x2 = WATER_LOADING_SPINNER_X + WATER_LOADING_SPINNER_SIZE,
            .y2 = WATER_LOADING_SPINNER_Y + WATER_LOADING_SPINNER_SIZE,
        };
        const esp_gsp_err_t err = esp_gsp_canvas_invalidate_dirty(ui, GSP_WATER_BIND_LIQUID, dirty);
        if (err != ESP_GSP_OK) {
            app->loading_phase = previous;
            app->stats.last_error = err;
        }
    }
    return true;
}

static void update_clock(struct app_water *app, uint64_t now)
{
    if (!app->clock.manual && now >= app->next_clock_sync_ms) {
        app->next_clock_sync_ms = now + 1000;
        sync_clock(app, now);
    }
    if (app->next_clock_save_ms && now >= app->next_clock_save_ms) {
        save_clock(app, now);
    }
    const int64_t seconds = water_clock_ui_display_seconds(&app->clock_view,
                                                          water_clock_now(&app->clock, now), now);
    const bool previewing = app->clock_view.previewing;
    const int64_t previous_second = app->last_clock_second;
    if (seconds == previous_second) {
        return;
    }
    const water_datetime_t date = water_clock_date(seconds);
    const water_datetime_t previous = app->clock_date;
    const bool minute_changed = date.minute != previous.minute || date.hour != previous.hour ||
                                date.day != previous.day || date.month != previous.month ||
                                date.year != previous.year;
    app->last_clock_second = seconds;
    app->clock_date = date;
    const int64_t sky_slot = seconds / 30;
    bool sky_changed = false;
    const int light = app->water.lighting.light;
    /* Use the one-second clock near rise/set, and the slower cadence elsewhere. */
    const bool near_solar_horizon = light >= WATER_LIGHT_TWILIGHT - 3 &&
                                    light <= WATER_LIGHT_TWILIGHT + 3;
    if (sky_slot != app->last_sky_slot || near_solar_horizon) {
        app->last_sky_slot = sky_slot;
        sky_changed = water_state_set_sky(&app->water, water_clock_sky(seconds, app->location));
        app->stats.light_changes += sky_changed;
    }
    const int interval = previewing ? STAR_PREVIEW_INTERVAL_SECONDS : STAR_INTERVAL_SECONDS;
    const int64_t sample = seconds - seconds % interval;
    const bool clock_jump = !previewing && previous_second != INT64_MIN &&
        (seconds < previous_second || seconds - previous_second > 2);
    if (sample != app->last_star_sample || clock_jump) {
        water_clock_stars(seconds, app->location, app->water.stars);
        app->last_star_sample = sample;
        sky_changed = true;
    }
    app->repaint_sky |= sky_changed || minute_changed;
}

static void update_constellation_label(struct app_water *app, uint64_t now)
{
    unsigned opacity = 0;
    if (app->constellation_name) {
        const uint64_t age = now - app->constellation_selected_ms;
        if (age < STAR_LABEL_HOLD_MS) {
            opacity = WATER_LABEL_OPACITY;
        } else if (age < STAR_LABEL_HOLD_MS + STAR_LABEL_FADE_MS) {
            const unsigned remaining = (unsigned)(STAR_LABEL_HOLD_MS + STAR_LABEL_FADE_MS - age);
            opacity = (remaining * WATER_LABEL_OPACITY + STAR_LABEL_FADE_MS - 1) / STAR_LABEL_FADE_MS;
        } else {
            app->constellation_name = NULL;
        }
    }
    app->repaint_sky |= opacity != app->constellation_opacity;
    app->constellation_opacity = opacity;
}

static void update_weather(struct app_water *app, uint64_t now)
{
    if (!app->region_options.read || now < app->next_weather_poll_ms) {
        return;
    }
    app->next_weather_poll_ms = now + 1000;
    water_weather_t weather = {0};
    const bool valid = app->region_options.read(app->location, &weather);
    const bool changed = valid != app->has_weather || (valid &&
        (weather.code != app->weather.code || weather.temperature_tenths != app->weather.temperature_tenths ||
         weather.wind_tenths != app->weather.wind_tenths || weather.wind_degrees != app->weather.wind_degrees));
    app->repaint_sky |= changed && !app->has_manual_weather;
    app->has_weather = valid;
    app->weather = weather;
    if (changed && !app->has_manual_weather) {
        water_state_set_weather(&app->water, valid ? &weather : NULL);
    }
}

static const water_weather_t *active_weather(const struct app_water *app)
{
    if (app->has_manual_weather) return &app->manual_weather;
    return app->has_weather ? &app->weather : NULL;
}

static bool in_weather_header(int x, int y)
{
    return x >= WATER_REGION_BUTTON_LEFT && x < WATER_REGION_BUTTON_RIGHT &&
           y >= WATER_REGION_BUTTON_TOP && y < WATER_REGION_BUTTON_BOTTOM;
}

static void open_weather_settings(struct app_water *app)
{
    app->weather_press = WEATHER_PRESS_IDLE;
    water_weather_ui_open(&app->weather_view, active_weather(app));
}

static void draw(const esp_gsp_canvas_surface_t *surface, void *ctx)
{
    struct app_water *app = ctx;
    if (app->loading) {
        water_clock_ui_draw_loading(surface, app->loading_phase);
        return;
    }
    if (app->weather_view.open) {
        water_weather_ui_draw(&app->weather_view, surface);
        return;
    }
    if (app->region_view.open) {
        water_region_ui_draw(&app->region_view, surface);
        return;
    }
    water_draw(&app->water, surface->pixels, surface->stride_bytes / sizeof(uint16_t),
               surface->x, surface->y, surface->width, surface->height);
    if (app->constellation_name && app->constellation_opacity) {
        water_clock_ui_draw_star_name(surface, app->constellation_name, app->constellation_x,
                                       app->constellation_y, app->constellation_opacity);
    }
    water_clock_ui_draw(&app->clock_view, surface);
    water_region_ui_draw_home(app->clock_date, app->region, active_weather(app),
                              app->has_manual_weather, surface);
}

static void frame(esp_gsp_handle_t ui, void *ctx)
{
    struct app_water *app = ctx;
    const uint64_t now = now_ms();
    const uint64_t elapsed = now - app->last_ms;
    app->last_ms = now;
    if (app->loading && wait_for_clock(app, ui, now)) {
        return;
    }
    update_clock(app, now);
    update_weather(app, now);
    if (app->weather_press == WEATHER_PRESS_PENDING && now - app->weather_pressed_ms >= WEATHER_HOLD_MS) {
        open_weather_settings(app);
    }
    if (app->weather_view.open || app->region_view.open) {
        bool *dirty = app->weather_view.open ? &app->weather_view.dirty : &app->region_view.dirty;
        if (*dirty) {
            const gsp_rect_t full = {0, 0, WATER_WIDTH, WATER_HEIGHT};
            const esp_gsp_err_t err = esp_gsp_canvas_invalidate_dirty(ui, GSP_WATER_BIND_LIQUID, full);
            *dirty = err != ESP_GSP_OK;
            if (err != ESP_GSP_OK) {
                app->stats.last_error = err;
            }
        }
        return;
    }
    update_constellation_label(app, now);
    app->physics_credit += (unsigned)(elapsed > MAX_ELAPSED_MS ? MAX_ELAPSED_MS : elapsed) * PHYSICS_HZ;
#ifdef ESP_PLATFORM
    const int tilt = __atomic_load_n(&app->tilt, __ATOMIC_RELAXED);
#else
    const int tilt = app->tilt;
#endif
    const unsigned previous_weather_frame = app->water.steps / WATER_WEATHER_STEPS_PER_FRAME;
    while (app->physics_credit >= PHYSICS_UNIT) {
        water_state_step(&app->water, tilt + app->touch_tilt);
        app->physics_credit -= PHYSICS_UNIT;
    }
    if (!app->water_gesture) {
        app->touch_tilt = app->touch_tilt * 7 / 8;
    }
    const int next_top = water_state_prepare_frame(&app->water);
    /* Erase the pixels occupied by shorter waves or spray in the old frame. */
    int dirty_top = app->dirty_top < next_top ? app->dirty_top : next_top;
    const water_weather_style_t weather = app->water.weather;
    if ((weather.clouds || weather.rain || weather.snow) &&
            app->water.steps / WATER_WEATHER_STEPS_PER_FRAME != previous_weather_frame &&
            dirty_top > WATER_WEATHER_TOP) {
        dirty_top = WATER_WEATHER_TOP;
    }
    const gsp_rect_t dirty = {0, app->repaint_sky ? 0 : dirty_top, WATER_WIDTH, WATER_HEIGHT};
    const esp_gsp_err_t err = esp_gsp_canvas_invalidate_dirty(ui, GSP_WATER_BIND_LIQUID, dirty);
    if (err == ESP_GSP_OK) {
        app->dirty_top = next_top;
        app->repaint_sky = false;
        ++app->stats.frames;
    } else {
        app->stats.last_error = err;
    }
}

static void on_touch(esp_gsp_handle_t ui, int32_t x, int32_t y, bool pressed, void *ctx)
{
    (void)ui;
    struct app_water *app = ctx;
    const uint64_t now = now_ms();
    if (app->loading) {
        app->pressed = pressed;
        return;
    }
    const bool new_press = pressed && !app->pressed;
    if (app->weather_view.open) {
        const water_weather_edit_t action = water_weather_ui_pointer(&app->weather_view,
                                                                      x, y, pressed, new_press);
        if (action == WATER_WEATHER_EDIT_APPLY) {
            app->manual_weather = app->weather_view.draft;
            app->has_manual_weather = true;
        } else if (action == WATER_WEATHER_EDIT_LIVE) {
            app->has_manual_weather = false;
            app->next_weather_poll_ms = 0;
            update_weather(app, now);
        }
        if (action != WATER_WEATHER_EDIT_NONE) {
            water_state_set_weather(&app->water, active_weather(app));
        }
        if (!app->weather_view.open) app->repaint_sky = true;
        app->pressed = pressed;
        return;
    }
    if (app->region_view.open) {
        water_location_t selected;
        if (water_region_ui_pointer(&app->region_view, x, y, pressed, new_press, &selected)) {
            if (selected.lat != app->location.lat || selected.lon != app->location.lon) {
                app->location = selected;
                app->region = app->region_view.region;
                app->has_weather = false;
                if (!app->has_manual_weather) water_state_set_weather(&app->water, NULL);
                app->last_clock_second = INT64_MIN;
                app->last_sky_slot = INT64_MIN;
                app->last_star_sample = INT64_MIN;
                app->next_weather_poll_ms = 0;
                if (app->region_options.select) {
                    app->region_options.select(selected);
                }
            }
        }
        if (!app->region_view.open) {
            app->repaint_sky = true;
        }
        app->pressed = pressed;
        return;
    }
    if (app->weather_press != WEATHER_PRESS_IDLE) {
        if (pressed) {
            if (!in_weather_header(x, y) ||
                    abs(x - app->weather_press_x) + abs(y - app->weather_press_y) > WEATHER_HOLD_SLOP) {
                app->weather_press = WEATHER_PRESS_CANCELLED;
            }
        } else {
            if (app->weather_press == WEATHER_PRESS_PENDING) {
                if (now - app->weather_pressed_ms >= WEATHER_HOLD_MS) open_weather_settings(app);
                else water_region_ui_open(&app->region_view, app->location);
            }
            app->weather_press = WEATHER_PRESS_IDLE;
        }
        app->pressed = pressed;
        return;
    }
    if (new_press && !app->clock_view.open && !app->clock_view.dragging && in_weather_header(x, y)) {
        app->weather_press = WEATHER_PRESS_PENDING;
        app->weather_pressed_ms = now;
        app->weather_press_x = x;
        app->weather_press_y = y;
        app->constellation_name = NULL;
        app->water_gesture = false;
        app->pressed = true;
        return;
    }
    if (water_clock_ui_slider_pointer(&app->clock_view, x, y, pressed, new_press,
                                      water_clock_now(&app->clock, now), now)) {
        app->stats.inputs += new_press;
        app->constellation_name = NULL;
        app->pressed = pressed;
        return;
    }
    if (new_press && x >= 0 && x < WATER_WIDTH && y >= 0 && y < WATER_HEIGHT) {
        ++app->stats.inputs;
        const bool settings_was_open = app->clock_view.open;
        bool time_applied;
        if (water_clock_ui_tap(&app->clock_view, &app->clock, now, x, y, &time_applied)) {
            if (time_applied) {
                save_clock(app, now);
            }
            update_clock(app, now);
            app->constellation_name = NULL;
            app->repaint_sky = true;
        } else if (!app->clock_view.open && y < app->water.surface[x]) {
            const char *name = water_clock_constellation_at(app->water.stars, x, y);
            if (name) {
                app->constellation_name = name;
                app->constellation_selected_ms = now;
                app->constellation_x = x;
                app->constellation_y = y;
                app->constellation_opacity = WATER_LABEL_OPACITY;
                app->repaint_sky = true;
                app->pressed = true;
                app->water_gesture = false;
                return;
            }
        }
        app->water_gesture = !settings_was_open && !app->clock_view.open && y >= WATER_SKY_ROWS;
        app->last_x = x;
        if (app->water_gesture) {
            water_state_disturb(&app->water, x, 800, true);
        }
    } else if (pressed && app->water_gesture && x >= 0 && x < WATER_WIDTH) {
        const int dx = x - app->last_x;
        if (dx >= 5 || dx <= -5) {
            const int distance = dx < 0 ? -dx : dx;
            water_state_disturb(&app->water, x, 150 + distance * 8, distance >= 22);
            app->touch_tilt = dx * 18;
            app->last_x = x;
        }
    }
    app->pressed = pressed;
    if (!pressed) {
        app->water_gesture = false;
    }
}

esp_gsp_err_t app_water_create(esp_gsp_handle_t ui, const app_water_clock_options_t *clock_options,
                               const app_water_weather_options_t *weather_options, app_water_handle_t *out)
{
    if (!out || !ui) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out = NULL;
    struct app_water *app = calloc(1, sizeof(*app));
    if (!app) {
        return ESP_GSP_ERR_NO_MEM;
    }
    app->ui = ui;
    if (weather_options) {
        app->region_options = *weather_options;
        app->location = weather_options->location;
    } else {
        app->location = WATER_DEFAULT_LOCATION;
    }
    app->region = water_region_at(app->location);
    water_state_init(&app->water);
    app->last_ms = now_ms();
    app->dirty_top = WATER_SKY_ROWS;
    app->last_clock_second = INT64_MIN;
    app->last_sky_slot = INT64_MIN;
    app->last_star_sample = INT64_MIN;
    const water_datetime_t default_time = {.year = 2027, .month = 1, .day = 1, .hour = 12};
    water_clock_set(&app->clock, default_time, app->last_ms);
    app->clock.manual = false;
    if (clock_options) {
        app->clock_options = *clock_options;
        if (water_clock_sync(&app->clock, clock_options->saved_unix_seconds, app->last_ms) &&
                app->clock_options.save_time) {
            app->next_clock_save_ms = app->last_ms + CLOCK_SAVE_MS;
        }
        app->loading = clock_options->read_time != NULL;
        app->loading_started_ms = app->last_ms;
    }
    if (!app->loading) {
        update_clock(app, app->last_ms);
    }
    app->timer = esp_gsp_timer_create(ui, FRAME_MS, frame, app);
    if (!app->timer) {
        free(app);
        return ESP_GSP_ERR_NO_MEM;
    }
    esp_gsp_err_t err = esp_gsp_set_pointer_observer(ui, on_touch, app);
    if (err == ESP_GSP_OK) {
        err = esp_gsp_canvas_set_draw_cb(ui, GSP_WATER_BIND_LIQUID, draw, app);
        if (err != ESP_GSP_OK) {
            esp_gsp_set_pointer_observer(ui, NULL, NULL);
        }
    }
    if (err != ESP_GSP_OK) {
        esp_gsp_timer_delete(ui, app->timer);
        free(app);
        return err;
    }
    *out = app;
    return ESP_GSP_OK;
}

void app_water_set_tilt(app_water_handle_t app, int tilt_per_mille)
{
#ifdef ESP_PLATFORM
    __atomic_store_n(&app->tilt, tilt_per_mille, __ATOMIC_RELAXED);
#else
    app->tilt = tilt_per_mille;
#endif
}

app_water_stats_t app_water_stats(app_water_handle_t app)
{
    app_water_stats_t stats = app->stats;
    stats.physics_steps = app->water.steps;
    return stats;
}

esp_gsp_err_t app_water_destroy(app_water_handle_t *handle)
{
    if (!handle || !*handle) {
        return ESP_GSP_OK;
    }
    struct app_water *app = *handle;
    esp_gsp_err_t err = esp_gsp_set_pointer_observer(app->ui, NULL, NULL);
    if (err == ESP_GSP_OK && app->timer) {
        err = esp_gsp_timer_delete(app->ui, app->timer);
        if (err == ESP_GSP_OK) {
            app->timer = NULL;
        }
    }
#ifdef ESP_PLATFORM
    if (err == ESP_GSP_OK) {
        err = esp_gsp_canvas_stop(app->ui, GSP_WATER_BIND_LIQUID);
    }
    if (err == ESP_GSP_OK) {
        err = esp_gsp_flush(app->ui, 1000);
    }
#endif
    if (err == ESP_GSP_OK) {
        free(app);
        *handle = NULL;
    }
    return err;
}
