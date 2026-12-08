#include "coco_city.h"
#include "coco_sim_storage.h"
#include "sdkconfig.h"
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "nvs.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>

#define CITY_RESPONSE_LIMIT (48 * 1024)
#define WEATHER_RESPONSE_LIMIT 4096
#define WEATHER_REFRESH_MS (10 * 60 * 1000)
#define WEATHER_RETRY_MS (60 * 1000)

typedef struct {
    uint32_t id;
    char query[COCO_CITY_SIZE];
} city_query_t;

static coco_city_t saved_city = {.location = CONFIG_COCO_DEFAULT_LOCATION};
static SemaphoreHandle_t city_lock;
static QueueHandle_t requests;
static uint32_t search_counter, result_id;
static coco_city_results_t *results;
static TaskHandle_t weather_worker;
static uint32_t city_revision;
static coco_city_conditions_t conditions;
#if !CONFIG_COCO_SIM_CONSOLE
static nvs_handle_t settings;
static bool available;
#endif

static bool has_text(const char *value, size_t size)
{
    const char *end = memchr(value, 0, size);
    return end && end != value && !strpbrk(value, "\r\n\t");
}

static bool valid_city(const coco_city_t *city)
{
    return has_text(city->location, sizeof(city->location)) &&
           has_text(city->timezone, sizeof(city->timezone)) &&
           strspn(city->timezone, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_+/-") == strlen(city->timezone);
}

static bool valid_coordinates(double latitude, double longitude)
{
    return latitude >= -90 && latitude <= 90 && longitude >= -180 && longitude <= 180;
}

static const char *field(const cJSON *object, const char *key)
{
    cJSON *value = cJSON_GetObjectItemCaseSensitive(object, key);
    return cJSON_IsString(value) ? value->valuestring : "";
}

static cJSON *get_json(const char *url, size_t limit)
{
    const esp_http_client_config_t config = {
        .url = url, .method = HTTP_METHOD_GET, .timeout_ms = 12000,
        .crt_bundle_attach = esp_crt_bundle_attach, .disable_auto_redirect = true,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    char *body = NULL;
    cJSON *response = NULL;
    if (!http || esp_http_client_open(http, 0) != ESP_OK) goto done;
    int64_t length = esp_http_client_fetch_headers(http);
    int status = esp_http_client_get_status_code(http);
    if (status != 200 || length < 0 || length > limit) {
        ESP_LOGW("coco_city", "Open-Meteo response: HTTP %d, length %lld", status, (long long)length);
        goto done;
    }
    size_t capacity = length ? length : limit;
    body = heap_caps_malloc(capacity + 1, MALLOC_CAP_SPIRAM);
    if (!body) goto done;
    int read = esp_http_client_read_response(http, body, capacity);
    if (read < 0 || !esp_http_client_is_complete_data_received(http)) goto done;
    body[read] = 0;
    response = cJSON_Parse(body);
    if (!cJSON_IsObject(response) || cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(response, "error"))) {
        cJSON_Delete(response);
        response = NULL;
    }
done:
    if (http) esp_http_client_cleanup(http);
    free(body);
    return response;
}

static void search(const char *query, coco_city_results_t *result)
{
    result->count = 0;
    result->failed = true;
    if (time(NULL) < 1704067200 && esp_netif_sntp_sync_wait(pdMS_TO_TICKS(8000)) != ESP_OK) return;
    char encoded[3 * (COCO_CITY_SIZE - 1) + 1];
    char *out = encoded;
    bool localized = false;
    for (const unsigned char *p = (const unsigned char *)query; *p; ++p) {
        unsigned char c = *p;
        localized |= c >= 128;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.') *out++ = c;
        else { snprintf(out, 4, "%%%02X", c); out += 3; }
    }
    *out = 0;
    char url[sizeof(encoded) + 90];
    snprintf(url, sizeof(url), "https://geocoding-api.open-meteo.com/v1/search?count=%u&language=%s&name=%s",
             COCO_CITY_MATCHES, localized ? "ko" : "en", encoded);
    cJSON *response = get_json(url, CITY_RESPONSE_LIMIT);
    if (!response) return;
    result->failed = false;
    const cJSON *item, *matches = cJSON_GetObjectItemCaseSensitive(response, "results");
    cJSON_ArrayForEach(item, matches) {
        if (strncmp(field(item, "feature_code"), "PPL", 3)) continue;
        const char *name = field(item, "name"), *admin = field(item, "admin1");
        const char *country = field(item, "country"), *zone = field(item, "timezone");
        if (!*name || !*country || !*zone || strlen(zone) >= sizeof(result->items[0].timezone)) continue;
        if (!strcmp(name, admin) || !strcmp(country, admin)) admin = "";
        coco_city_t city = {0};
        int size = snprintf(city.location, sizeof(city.location), "%s%s%s, %s",
                            name, *admin ? ", " : "", admin, country);
        if (size < 0 || size >= sizeof(city.location)) continue;
        memcpy(city.timezone, zone, strlen(zone) + 1);
        const cJSON *latitude = cJSON_GetObjectItemCaseSensitive(item, "latitude");
        const cJSON *longitude = cJSON_GetObjectItemCaseSensitive(item, "longitude");
        if (!valid_city(&city) || !cJSON_IsNumber(latitude) || !cJSON_IsNumber(longitude) ||
            !valid_coordinates(latitude->valuedouble, longitude->valuedouble)) continue;
        city.latitude = latitude->valuedouble;
        city.longitude = longitude->valuedouble;
        city.has_coordinates = true;
        bool duplicate = false;
        for (size_t i = 0; i < result->count; ++i) {
            if (!strcmp(result->items[i].location, city.location) &&
                !strcmp(result->items[i].timezone, city.timezone)) { duplicate = true; break; }
        }
        if (!duplicate) result->items[result->count++] = city;
        if (result->count == COCO_CITY_MATCHES) break;
    }
    cJSON_Delete(response);
}

static bool resolve_coordinates(coco_city_t *city)
{
    if (city->has_coordinates) return true;
    if (!strcmp(city->location, "Hwaseong-si, Gyeonggi-do, South Korea") ||
        !strcmp(city->location, "화성시, 경기도, 대한민국") ||
        !strcmp(city->location, "경기도 화성시")) {
        city->latitude = 37.20682;
        city->longitude = 126.81690;
        strcpy(city->timezone, "Asia/Seoul");
        city->has_coordinates = true;
        return true;
    }
    char query[COCO_CITY_SIZE];
    size_t length = strcspn(city->location, ",");
    if (!length || length >= sizeof(query)) return false;
    memcpy(query, city->location, length);
    query[length] = 0;
    coco_city_results_t *matches = heap_caps_malloc(sizeof(*matches), MALLOC_CAP_SPIRAM);
    if (!matches) return false;
    search(query, matches);
    for (size_t i = 0; i < matches->count; ++i) {
        const coco_city_t *match = &matches->items[i];
        if (!strcmp(city->location, match->location) &&
            (!city->timezone[0] || !strcmp(city->timezone, match->timezone))) {
            *city = *match;
            break;
        }
    }
    free(matches);
    return city->has_coordinates;
}

static coco_weather_t weather_icon(int code)
{
    if (code == 0) return COCO_WEATHER_CLEAR;
    if ((code >= 1 && code <= 3) || code == 45 || code == 48) return COCO_WEATHER_CLOUDY;
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return COCO_WEATHER_SNOW;
    if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82) || code >= 95)
        return COCO_WEATHER_RAIN;
    return COCO_WEATHER_UNKNOWN;
}

static bool fetch_conditions(const coco_city_t *city, coco_city_conditions_t *result)
{
    char zone[3 * sizeof(city->timezone)];
    char *out = zone;
    for (const char *p = city->timezone; *p; ++p) {
        if (*p == '+') {
            memcpy(out, "%2B", 3);
            out += 3;
        } else {
            *out++ = *p;
        }
    }
    *out = 0;
    char url[sizeof(zone) + 160];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%.5f&longitude=%.5f"
             "&current=temperature_2m,weather_code&timezone=%s&forecast_days=1",
             city->latitude, city->longitude, zone);
    cJSON *response = get_json(url, WEATHER_RESPONSE_LIMIT);
    if (!response) return false;
    const cJSON *offset = cJSON_GetObjectItemCaseSensitive(response, "utc_offset_seconds");
    const cJSON *current = cJSON_GetObjectItemCaseSensitive(response, "current");
    const cJSON *temperature = cJSON_GetObjectItemCaseSensitive(current, "temperature_2m");
    const cJSON *code = cJSON_GetObjectItemCaseSensitive(current, "weather_code");
    if (cJSON_IsNumber(offset) && offset->valueint >= -43200 && offset->valueint <= 50400) {
        result->has_time = true;
        result->utc_offset = offset->valueint;
        result->fetched_at = time(NULL);
        if (cJSON_IsNumber(code) && cJSON_IsNumber(temperature) &&
            temperature->valuedouble >= -100 && temperature->valuedouble <= 100) {
            result->temperature = (int)lround(temperature->valuedouble);
            result->weather = weather_icon(code->valueint);
        }
    }
    cJSON_Delete(response);
    return result->has_time;
}

static void weather_task(void *unused)
{
    (void)unused;
    coco_city_t city = {0};
    uint32_t revision = 0;
    for (;;) {
        xSemaphoreTake(city_lock, portMAX_DELAY);
        if (revision != city_revision) {
            city = saved_city;
            revision = city_revision;
        }
        xSemaphoreGive(city_lock);
        if (time(NULL) < 1704067200) {
            ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(1000));
            continue;
        }
        coco_city_conditions_t result = {0};
        bool fetched = resolve_coordinates(&city) && fetch_conditions(&city, &result);
        if (fetched) {
            xSemaphoreTake(city_lock, portMAX_DELAY);
            if (revision == city_revision) conditions = result;
            xSemaphoreGive(city_lock);
            ESP_LOGI("coco_city", "Local conditions updated: %s", city.timezone);
        } else {
            ESP_LOGW("coco_city", "Local conditions unavailable; will retry");
        }
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(fetched ? WEATHER_REFRESH_MS : WEATHER_RETRY_MS));
    }
}

static void search_task(void *buffer)
{
    coco_city_results_t *reply = buffer;
    city_query_t request;
    while (xQueueReceive(requests, &request, portMAX_DELAY) == pdPASS) {
        search(request.query, reply);
        xSemaphoreTake(city_lock, portMAX_DELAY);
        *results = *reply;
        result_id = request.id;
        xSemaphoreGive(city_lock);
    }
    vTaskDelete(NULL);
}

void coco_city_init(void)
{
    city_lock = xSemaphoreCreateMutex();
    if (!city_lock) return;
    coco_city_t city = {0};
    size_t size = sizeof(city);
#if CONFIG_COCO_SIM_CONSOLE
    bool loaded = coco_sim_storage_read("city", "device", &city, sizeof(city), &size);
#else
    available = nvs_open("coco_globals", NVS_READWRITE, &settings) == ESP_OK;
    bool loaded = available && nvs_get_blob(settings, "city_choice", &city, &size) == ESP_OK;
    if (!loaded && available) {
        size = sizeof(city.location);
        loaded = nvs_get_str(settings, "city", city.location, &size) == ESP_OK;
    }
#endif
    if (loaded && (((size == sizeof(city) || size == offsetof(coco_city_t, latitude)) && valid_city(&city)) ||
                   (size <= COCO_CITY_SIZE && has_text(city.location, size)))) {
        xSemaphoreTake(city_lock, portMAX_DELAY);
        saved_city = city;
        xSemaphoreGive(city_lock);
    }
    city_revision = 1;
    results = heap_caps_calloc(1, sizeof(*results), MALLOC_CAP_SPIRAM);
    coco_city_results_t *worker = heap_caps_calloc(1, sizeof(*worker), MALLOC_CAP_SPIRAM);
    requests = xQueueCreate(1, sizeof(city_query_t));
    if (!requests || !results || !worker || xTaskCreate(search_task, "coco_city", 8192, worker, 3, NULL) != pdPASS) {
        if (requests) vQueueDelete(requests);
        requests = NULL;
        free(results);
        free(worker);
    }
}

void coco_city_conditions_start(void)
{
    if (city_lock && !weather_worker &&
        xTaskCreate(weather_task, "coco_weather", 8192, NULL, 3, &weather_worker) != pdPASS) {
        ESP_LOGW("coco_city", "Could not start local weather");
    }
}

void coco_city_conditions_read(coco_city_conditions_t *out)
{
    *out = (coco_city_conditions_t){0};
    if (!city_lock) return;
    xSemaphoreTake(city_lock, portMAX_DELAY);
    *out = conditions;
    xSemaphoreGive(city_lock);
}

void coco_city_read(coco_city_t *city)
{
    if (city_lock) xSemaphoreTake(city_lock, portMAX_DELAY);
    *city = saved_city;
    if (city_lock) xSemaphoreGive(city_lock);
}

bool coco_city_save(const coco_city_t *city)
{
    if (!city_lock || !valid_city(city) || !city->has_coordinates ||
        !valid_coordinates(city->latitude, city->longitude)) return false;
#if CONFIG_COCO_SIM_CONSOLE
    if (!coco_sim_storage_write("city", "device", city, sizeof(*city))) return false;
#else
    if (!available || nvs_set_blob(settings, "city_choice", city, sizeof(*city)) != ESP_OK ||
        nvs_commit(settings) != ESP_OK) return false;
#endif
    xSemaphoreTake(city_lock, portMAX_DELAY);
    saved_city = *city;
    ++city_revision;
    conditions = (coco_city_conditions_t){0};
    xSemaphoreGive(city_lock);
    if (weather_worker) xTaskNotifyGive(weather_worker);
    return true;
}

uint32_t coco_city_search(const char *query)
{
    if (!requests || !query || strlen(query) >= COCO_CITY_SIZE || !*query) return 0;
    city_query_t request = {.id = ++search_counter};
    if (!request.id) request.id = ++search_counter;
    strcpy(request.query, query);
    return xQueueOverwrite(requests, &request) == pdPASS ? request.id : 0;
}

bool coco_city_search_result(uint32_t id, coco_city_results_t *out)
{
    if (!requests || !id) return false;
    xSemaphoreTake(city_lock, portMAX_DELAY);
    bool ready = result_id == id;
    if (ready) *out = *results;
    xSemaphoreGive(city_lock);
    return ready;
}
