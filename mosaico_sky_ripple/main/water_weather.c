// SPDX-License-Identifier: Apache-2.0
#include "water_weather.h"
#include "esp_log.h"
#include "nvs.h"

#ifndef MOSAICO_ESP32SIM_WEATHER
#include "water_network_time.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define JSMN_STATIC
#define JSMN_STRICT
#include "vendor/jsmn/jsmn.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

enum {
    REFRESH_MS = 15 * 60 * 1000,
    RETRY_MS = 60 * 1000,
    STALE_MS = 30 * 60 * 1000,
    RESPONSE_CAPACITY = 2048,
};

static const char *const TAG = "water_weather";
static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t worker_handle;
static water_location_t selected;
static water_location_t cached_location;
static water_weather_t cached;
static int64_t updated_ms;
static unsigned generation;

typedef struct {
    char data[RESPONSE_CAPACITY];
    size_t length;
    bool overflow;
} response_t;

static bool equal(water_location_t a, water_location_t b)
{
    return a.lat == b.lat && a.lon == b.lon;
}

static int64_t mono_ms(void)
{
    return esp_timer_get_time() / 1000;
}

static esp_err_t receive(esp_http_client_event_t *event)
{
    if (event->event_id != HTTP_EVENT_ON_DATA) {
        return ESP_OK;
    }
    response_t *response = event->user_data;
    const size_t size = (size_t)event->data_len;
    if (size >= sizeof(response->data) - response->length) {
        response->overflow = true;
        return ESP_FAIL;
    }
    memcpy(response->data + response->length, event->data, size);
    response->length += size;
    response->data[response->length] = '\0';
    return ESP_OK;
}

static int field(const char *json, const jsmntok_t *tokens, int count, int object, const char *key)
{
    if (object < 0 || tokens[object].type != JSMN_OBJECT) {
        return -1;
    }
    const size_t length = strlen(key);
    for (int i = object + 1; i + 1 < count && tokens[i].start < tokens[object].end;) {
        const jsmntok_t *name = &tokens[i++];
        if (name->type != JSMN_STRING) {
            return -1;
        }
        if ((size_t)(name->end - name->start) == length && !memcmp(json + name->start, key, length)) {
            return i;
        }
        const int value_end = tokens[i++].end;
        while (i < count && tokens[i].start < value_end) {
            ++i;
        }
    }
    return -1;
}

static bool number(const char *json, const jsmntok_t *tokens, int count, int object,
                   const char *key, double min, double max, double *result)
{
    const int index = field(json, tokens, count, object, key);
    if (index < 0 || tokens[index].type != JSMN_PRIMITIVE) {
        return false;
    }
    char text[32];
    const size_t size = (size_t)(tokens[index].end - tokens[index].start);
    if (!size || size >= sizeof(text)) {
        return false;
    }
    memcpy(text, json + tokens[index].start, size);
    text[size] = '\0';
    char *end;
    const double value = strtod(text, &end);
    if (end != text + size || !isfinite(value) || value < min || value > max) {
        return false;
    }
    *result = value;
    return true;
}

static bool fetch(water_location_t location, water_weather_t *result)
{
    char url[288];
    snprintf(url, sizeof(url), CONFIG_WATER_WEATHER_ENDPOINT
             "?latitude=%.4f&longitude=%.4f&current=weather_code,temperature_2m,wind_speed_10m,wind_direction_10m"
             "&wind_speed_unit=ms",
             (double)location.lat / WATER_LOCATION_SCALE, (double)location.lon / WATER_LOCATION_SCALE);
    response_t response = {0};
    const esp_http_client_config_t config = {
        .url = url, .timeout_ms = 8000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .event_handler = receive, .user_data = &response,
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        return false;
    }
    const bool success = esp_http_client_perform(client) == ESP_OK &&
        esp_http_client_get_status_code(client) == 200 && !response.overflow;
    esp_http_client_cleanup(client);
    if (!success) {
        return false;
    }

    jsmn_parser parser;
    jsmntok_t tokens[96];
    jsmn_init(&parser);
    const int count = jsmn_parse(&parser, response.data, response.length, tokens,
                                 sizeof(tokens) / sizeof(tokens[0]));
    if (count <= 0) {
        return false;
    }
    const int current = field(response.data, tokens, count, 0, "current");
    double code, temperature, speed, direction;
    const bool valid = number(response.data, tokens, count, current, "weather_code", 0, 99, &code) &&
        number(response.data, tokens, count, current, "temperature_2m", -100, 100, &temperature) &&
        number(response.data, tokens, count, current, "wind_speed_10m", 0, 150, &speed) &&
        number(response.data, tokens, count, current, "wind_direction_10m", 0, 360, &direction);
    if (valid) {
        *result = (water_weather_t){
            .code = (uint8_t)code,
            .temperature_tenths = (int16_t)lround(10 * temperature),
            .wind_tenths = (uint16_t)lround(10 * speed),
            .wind_degrees = (uint16_t)lround(direction),
        };
    }
    return valid;
}

static void run(void *unused)
{
    (void)unused;
    unsigned last_generation = 0;
    int64_t due = 0;
    bool connected = false;
    for (;;) {
        const bool online = water_network_ready();
        portENTER_CRITICAL(&lock);
        const water_location_t location = selected;
        const unsigned request = generation;
        portEXIT_CRITICAL(&lock);
        if ((online && !connected) || request != last_generation) {
            due = 0;
        }
        connected = online;
        last_generation = request;
        if (online && mono_ms() >= due) {
            water_weather_t result;
            const bool success = fetch(location, &result);
            const int64_t now = mono_ms();
            if (success) {
                portENTER_CRITICAL(&lock);
                const bool current = request == generation;
                if (current) {
                    cached = result;
                    cached_location = location;
                    updated_ms = now;
                }
                portEXIT_CRITICAL(&lock);
                if (current) {
                    ESP_LOGI(TAG, "Weather updated");
                }
            }
            due = now + (success ? REFRESH_MS : RETRY_MS);
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
    }
}

#else
static const char *const TAG = "water_weather";
#endif

static const char *const NAMESPACE = "water_weather";
static const char *const LOCATION_KEY = "location";

water_location_t water_weather_load(void)
{
    water_location_t result = {375665, 1269780};
    water_location_t saved;
    size_t size = sizeof(saved);
    nvs_handle_t nvs;
    if (nvs_open(NAMESPACE, NVS_READONLY, &nvs) == ESP_OK) {
        if (nvs_get_blob(nvs, LOCATION_KEY, &saved, &size) == ESP_OK && size == sizeof(saved) &&
                saved.lat >= -900000 && saved.lat <= 900000 &&
                saved.lon >= -1800000 && saved.lon <= 1800000) {
            result = saved;
        }
        nvs_close(nvs);
    }
    return result;
}

void water_weather_start(water_location_t location)
{
#ifdef MOSAICO_ESP32SIM_WEATHER
    (void)location;
    ESP_LOGI(TAG, "Using built-in sample weather");
#else
    portENTER_CRITICAL(&lock);
    selected = location;
    portEXIT_CRITICAL(&lock);
    if (xTaskCreate(run, "water_weather", 8192, NULL, 2, &worker_handle) != pdPASS) {
        ESP_LOGW(TAG, "Unable to start the weather task");
    }
#endif
}

void water_weather_select(water_location_t location)
{
#ifndef MOSAICO_ESP32SIM_WEATHER
    portENTER_CRITICAL(&lock);
    selected = location;
    updated_ms = 0;
    ++generation;
    portEXIT_CRITICAL(&lock);
#endif
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NAMESPACE, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, LOCATION_KEY, &location, sizeof(location));
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Unable to save the selected region (%s)", esp_err_to_name(err));
    } else {
#ifdef MOSAICO_ESP32SIM_WEATHER
        ESP_LOGI(TAG, "Weather region saved %ld %ld", (long)location.lat, (long)location.lon);
#else
        ESP_LOGI(TAG, "Weather region saved");
#endif
    }
#ifndef MOSAICO_ESP32SIM_WEATHER
    if (worker_handle) {
        xTaskNotifyGive(worker_handle);
    }
#endif
}

bool water_weather_read(water_location_t location, water_weather_t *out)
{
#ifdef MOSAICO_ESP32SIM_WEATHER
    (void)location;
    *out = (water_weather_t){
        .code = 2,
        .temperature_tenths = 185,
        .wind_tenths = 32,
        .wind_degrees = 270,
    };
    return true;
#else
    if (!water_network_ready()) {
        return false;
    }
    const int64_t now = mono_ms();
    portENTER_CRITICAL(&lock);
    const bool available = updated_ms && now - updated_ms < STALE_MS && equal(location, cached_location);
    if (available) {
        *out = cached;
    }
    portEXIT_CRITICAL(&lock);
    return available;
#endif
}
