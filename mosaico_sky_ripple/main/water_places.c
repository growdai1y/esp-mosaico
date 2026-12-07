// SPDX-License-Identifier: Apache-2.0
#include "water_places.h"
#include "water_places_parse.h"
#include "water_weather.h"
#include "water_network_time.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "nvs.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static portMUX_TYPE lock = portMUX_INITIALIZER_UNLOCKED;
static TaskHandle_t worker;
static bool launching, pending;
static unsigned serial;
static char query[WATER_CITY_QUERY_BYTES];
static water_city_search_t state;
static const char *TAG = "water_places";
static const water_city_t seoul = {.location = {375665, 1269780}, .name = "Seoul", .country = "South Korea", .admin = "Seoul", .timezone = "Asia/Seoul"};
typedef struct {
    uint32_t version;
    water_city_t city;
} saved_t;
typedef struct {
    size_t length;
    bool overflow;
    char data[16384];
} response_t;
static esp_err_t receive(esp_http_client_event_t *e)
{
    if (e->event_id != HTTP_EVENT_ON_DATA) {
        return ESP_OK;
    }
    response_t *r = e->user_data;
    if (e->data_len < 0 || (size_t)e->data_len >= sizeof r->data - r->length) {
        r->overflow = true;
        return ESP_FAIL;
    }
    memcpy(r->data + r->length, e->data, (size_t)e->data_len);
    r->length += (size_t)e->data_len;
    r->data[r->length] = 0;
    return ESP_OK;
}
static bool fetch(const char *text, water_city_search_t *result)
{
    char url[512];
    if (!water_places_url(text, url, sizeof url)) {
        return false;
    }
    response_t *response = calloc(1, sizeof * response);
    if (!response) {
        return false;
    }
    esp_http_client_config_t config = {.url = url, .timeout_ms = 8000, .crt_bundle_attach = esp_crt_bundle_attach, .event_handler = receive, .user_data = response};
    esp_http_client_handle_t client = esp_http_client_init(&config);
    bool ok = false;
    if (client) {
        ok = esp_http_client_perform(client) == ESP_OK && esp_http_client_get_status_code(client) == 200 && !response->overflow;
        esp_http_client_cleanup(client);
        if (ok) {
            ok = water_places_parse(response->data, response->length, result);
        }
    }
    free(response);
    return ok;
}
static void run(void *unused)
{
    (void)unused;
    for (;;) {
        char text[WATER_CITY_QUERY_BYTES];
        unsigned ticket, request;
        bool do_search;
        portENTER_CRITICAL(&lock);
        do_search = pending;
        ticket = serial;
        request = state.request;
        memcpy(text, query, sizeof text);
        portEXIT_CRITICAL(&lock);
        if (do_search) {
            water_city_search_t result = {.request = request};
            bool online = water_network_ready();
            if (!online) {
                result.state = WATER_SEARCH_OFFLINE;
            } else {
                result.state = fetch(text, &result) ? WATER_SEARCH_READY : WATER_SEARCH_ERROR;
            }
            portENTER_CRITICAL(&lock);
            if (water_places_accept(ticket, serial)) {
                state = result;/* Offline work remains pending until Wi-Fi returns. */pending = !online;
            }
            portEXIT_CRITICAL(&lock);
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(500));
    }
}
void water_places_start(void)
{
    portENTER_CRITICAL(&lock);
    bool create = !worker && !launching;
    if (create) {
        launching = true;
    }
    portEXIT_CRITICAL(&lock);
    if (!create) {
        return;
    }
    TaskHandle_t created = NULL;
    BaseType_t ok = xTaskCreate(run, "water_places", 24576, NULL, 2, &created);
    portENTER_CRITICAL(&lock);
    launching = false;
    if (ok == pdPASS) {
        worker = created;
    } else {
        state.state = WATER_SEARCH_ERROR;
    }
    portEXIT_CRITICAL(&lock);
    if (ok != pdPASS) {
        ESP_LOGW(TAG, "Unable to start city search task");
    }
}
void water_places_search(const char *utf8, unsigned request)
{
    size_t length = utf8 ? strlen(utf8) : 0;
    char url[512];
    bool valid = length < WATER_CITY_QUERY_BYTES && water_places_url(utf8, url, sizeof url);
    portENTER_CRITICAL(&lock);
    ++serial;
    memset(&state, 0, sizeof state);
    state.request = request;
    pending = valid;
    query[0] = 0;
    if (valid) {
        memcpy(query, utf8, length + 1);
        state.state = WATER_SEARCH_BUSY;
    } else {
        state.state = length ? WATER_SEARCH_ERROR : WATER_SEARCH_IDLE;
    }
    TaskHandle_t task = worker;
    portEXIT_CRITICAL(&lock);
    water_places_start();
    if (task) {
        xTaskNotifyGive(task);
    }
}
void water_places_read(water_city_search_t *out)
{
    if (!out) {
        return;
    }
    portENTER_CRITICAL(&lock);
    *out = state;
    portEXIT_CRITICAL(&lock);
}
static void save(const water_city_t *city)
{
    saved_t saved = {.version = 1, .city = *city};
    nvs_handle_t nvs;
    esp_err_t err = nvs_open("water_weather", NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_blob(nvs, "city_v1", &saved, sizeof saved);
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Unable to persist city (%s)", esp_err_to_name(err));
    }
}
water_city_t water_places_load(void)
{
    saved_t saved;
    size_t size = sizeof saved;
    nvs_handle_t nvs;
    if (nvs_open("water_weather", NVS_READONLY, &nvs) == ESP_OK) {
        bool valid = nvs_get_blob(nvs, "city_v1", &saved, &size) == ESP_OK && size == sizeof saved && saved.version == 1 && water_places_valid(&saved.city);
        nvs_close(nvs);
        if (valid) {
            return saved.city;
        }
    }
    water_location_t old = water_weather_load();
    water_city_t result = seoul;
    if (old.lat != seoul.location.lat || old.lon != seoul.location.lon) {
        result.location = old;
        snprintf(result.name, sizeof result.name, "Saved location");
        result.country[0] = 0;
        result.admin[0] = 0;/* Old persisted locations were Korean regions. */snprintf(result.timezone, sizeof result.timezone, "Asia/Seoul");
    }
    save(&result);
    return result;
}
void water_places_select(const water_city_t *city)
{
    if (!water_places_valid(city)) {
        return;
    }
    save(city);
    water_weather_select(city->location);
}
