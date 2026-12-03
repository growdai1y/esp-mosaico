#pragma once
#include <stdbool.h>
#include <stddef.h>

#define WEATHER_MAP_PNG_MAX_BYTES 262144u
#define WEATHER_MAP_USER_AGENT "Mosaico-WeatherMap/1.0 (+https://github.com/growdai1y/esp-mosaico)"
#define WEATHER_MAP_CACHE_RETENTION_SECONDS (7 * 24 * 60 * 60)
#ifndef WEATHER_MAP_CACHE_CAPACITY
#define WEATHER_MAP_CACHE_CAPACITY (6u * 1024u * 1024u)
#endif

/* Worker-only APIs. Returned buffers belong to the caller (free()).
   Failures always set *size to zero. Initialization is idempotent. */
bool weather_map_platform_init(void);
unsigned char *weather_map_platform_http(const char *url, size_t *size);
unsigned char *weather_map_cache_read(int z, int x, int y, size_t *size);
bool weather_map_cache_write(int z, int x, int y, const unsigned char *data, size_t size);
bool weather_map_cache_can_write(void);

/* Platform adapter supplies an existing, dedicated cache directory. */
bool weather_map_cache_init(const char *path);
