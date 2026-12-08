#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <time.h>

#define COCO_CITY_SIZE 128
#define COCO_CITY_MATCHES 20

typedef struct {
    char location[192];
    char timezone[64];
    double latitude, longitude;
    bool has_coordinates;
} coco_city_t;

typedef enum {
    COCO_WEATHER_UNKNOWN, COCO_WEATHER_CLEAR, COCO_WEATHER_CLOUDY,
    COCO_WEATHER_RAIN, COCO_WEATHER_SNOW
} coco_weather_t;

typedef struct {
    bool has_time;
    int utc_offset;
    time_t fetched_at;
    int temperature;
    coco_weather_t weather;
} coco_city_conditions_t;

typedef struct {
    bool failed;
    size_t count;
    coco_city_t items[COCO_CITY_MATCHES];
} coco_city_results_t;

void coco_city_init(void);
void coco_city_read(coco_city_t *city);
void coco_city_conditions_start(void);
void coco_city_conditions_read(coco_city_conditions_t *out);
bool coco_city_save(const coco_city_t *city);
uint32_t coco_city_search(const char *query);
bool coco_city_search_result(uint32_t id, coco_city_results_t *out);
