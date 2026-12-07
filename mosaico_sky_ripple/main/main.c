// SPDX-License-Identifier: Apache-2.0
#include "app_display.h"
#include "app_water.h"
#include "bsp/imu.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <math.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "nvs_flash.h"
#include "ui_bundle.h"
#include "water_network_time.h"
#include "water_weather.h"
#include "water_gravity.h"
#include "water_places.h"

static const char *TAG = "mosaico_sky_ripple";

typedef struct {
    app_water_handle_t controller;
    esp_gsp_err_t result;
    app_water_clock_options_t clock_options;
    app_water_weather_options_t weather_options;
} water_start_t;

static void prepare_water(esp_gsp_handle_t ui, void *ctx)
{
    water_start_t *start = ctx;
    start->result = app_water_create(ui, &start->clock_options, &start->weather_options, &start->controller);
}

static void sample_tilt(void *ctx)
{
    app_water_handle_t app = ctx;
    water_gravity_t gravity = {0};
    int64_t previous = esp_timer_get_time();
    int64_t next_log = previous;
    TickType_t wake = xTaskGetTickCount();
    while (true) {
        float x, y, z;
        const int64_t now = esp_timer_get_time();
        const float seconds = (now - previous) * 0.000001f;
        previous = now;
        if (bsp_imu_get_accel(&x, &y, &z) == ESP_OK) {
            float gx = NAN, gy = NAN, gz = NAN;
            if (bsp_imu_get_gyro(&gx, &gy, &gz) != ESP_OK) {
                gx = gy = gz = NAN;
            }
            const bool valid = water_gravity_sample(&gravity, x, y, z, gx, gy, gz, seconds);
            int screen_x, screen_y;
            water_gravity_screen(&gravity, &screen_x, &screen_y);
            app_water_set_gravity(app, valid ? screen_x : 0, valid ? screen_y : 0);
            if (now >= next_log) {
                ESP_LOGI(TAG, "IMU accel_g=(%.3f,%.3f,%.3f) gyro_dps=(%.1f,%.1f,%.1f) down=(%.3f,%.3f,%.3f) screen_mg=(%d,%d) valid=%d",
                         (double)x, (double)y, (double)z, (double)gx, (double)gy, (double)gz,
                         (double)gravity.x, (double)gravity.y, (double)gravity.z, screen_x, screen_y, valid);
                next_log = now + 2000000;
            }
        } else {
            gravity.ready = false;
            app_water_set_gravity(app, 0, 0);
        }
        vTaskDelayUntil(&wake, pdMS_TO_TICKS(20));
    }
}

static bool start_tilt(app_water_handle_t controller)
{
    if (bsp_imu_init() != ESP_OK) {
        return false;
    }
    if (bsp_imu_start(NULL) == ESP_OK &&
            xTaskCreate(sample_tilt, "water_imu", 3072, controller, 3, NULL) == pdPASS) {
        return true;
    }
    ESP_ERROR_CHECK_WITHOUT_ABORT(bsp_imu_deinit());
    return false;
}

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    iris_ota_support_start();

    esp_gsp_config_t config;
    const esp_err_t ui_err = ui_bundle_open(&config);
    esp_gsp_esp_lcd_config_t display;
    if (ui_err != ESP_OK || app_display_init(&display) != ESP_OK) {
        ESP_LOGE(TAG, "Unable to initialize water UI");
        return;
    }
    esp_gsp_handle_t ui;
    water_start_t start = {
        .result = ESP_GSP_ERR_INVALID_STATE,
        .weather_options = {
            .location = water_weather_load(),
            .select = water_weather_select,
            .read = water_weather_read,
#ifdef MOSAICO_ESP32SIM_WEATHER
            .sample = true,
#endif
        },
        .clock_options = {
            .read_time = water_network_time_status,
        },
    };
    start.weather_options.city = water_places_load();
    start.weather_options.location = start.weather_options.city.location;
    start.weather_options.select_city = water_places_select;
    start.weather_options.search = water_places_search;
    start.weather_options.search_read = water_places_read;
    ESP_ERROR_CHECK(iris_screen_mirror_init());
    ESP_ERROR_CHECK(esp_gsp_esp_lcd_start_prepared(&config, &display, prepare_water, &start, &ui));
    if (start.result != ESP_GSP_OK) {
        ESP_LOGE(TAG, "Unable to start water controller (%d)", start.result);
        return;
    }
    ESP_ERROR_CHECK(iris_screen_mirror_attach(ui));
    if (start_tilt(start.controller)) {
        ESP_LOGI(TAG, "Tilt input ready");
    } else {
        ESP_LOGW(TAG, "IMU unavailable");
    }
    ESP_LOGI(TAG, "Water animation ready");
    water_network_time_start();
    water_weather_start(start.weather_options.location);
    water_places_start();
}
