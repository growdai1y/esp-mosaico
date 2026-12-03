#pragma once
#include "weather.h"
bool weather_platform_init(void);
bool weather_platform_start(void (*step)(void));
void weather_platform_stop(void);
void weather_platform_lock(void);
void weather_platform_unlock(void);
int64_t weather_platform_now(void);
bool weather_platform_online(void);
unsigned weather_platform_connection_revision(void);
/* Returned body belongs to caller and is freed with free(). */
char *weather_platform_http(const char *url);
bool weather_platform_load(WeatherLocation *location);
bool weather_platform_save(const WeatherLocation *location);
const char *weather_platform_connection(void);
