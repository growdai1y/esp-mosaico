#pragma once
#include "weather.h"
typedef struct {
    WeatherSnapshot weather;
    WeatherLocation candidates[WEATHER_CANDIDATES];
    int candidate_count;
    bool searching, fetching, locating;
    unsigned revision;
    char status[96], search_status[96];
    char address[384], address_status[96];
} WeatherServiceState;
bool weather_service_init(void);
void weather_service_shutdown(void);
void weather_service_get(WeatherServiceState *out);
bool weather_service_search(const char *query);
/* Explicit place-name search, including landmarks and street addresses. */
bool weather_service_search_places(const char *query);
bool weather_service_select(int index);
/* Empty location.timezone denotes an unconfirmed local clock until forecast. */
bool weather_service_select_coordinates(double latitude,double longitude);
void weather_service_refresh(void);
/* Explicit map opening can resolve a restored location without moving it. */
void weather_service_resolve_address(void);
/* Background worker iteration; separately callable for deterministic checks. */
void weather_service_step(void);
