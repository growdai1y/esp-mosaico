#pragma once
#include "weather.h"
typedef struct {
    WeatherSnapshot weather;
    WeatherLocation candidates[WEATHER_CANDIDATES];
    int candidate_count;
    bool searching, fetching;
    unsigned revision;
    char status[96], search_status[96];
} WeatherServiceState;
bool weather_service_init(void);
void weather_service_shutdown(void);
void weather_service_get(WeatherServiceState *out);
bool weather_service_search(const char *query);
bool weather_service_select(int index);
void weather_service_refresh(void);
/* Background worker iteration; separately callable for deterministic checks. */
void weather_service_step(void);
