#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WEATHER_DAYS 4
#define WEATHER_CANDIDATES 5
enum { WEATHER_HORIZON_Y=240, WEATHER_SUN_RADIUS=18, WEATHER_MOON_RADIUS=18, WEATHER_SUN_RAY_EXTENT=32 };
typedef struct {
    char name[96], area[96], timezone[64];
    double latitude, longitude;
    int utc_offset;
} WeatherLocation;
typedef struct {
    char text[384], name[96], area[96];
} WeatherAddress;
typedef struct {
    int64_t date, sunrise, sunset;
    bool moon_phase_valid;
    float moon_phase;
} WeatherDay;
typedef struct {
    bool valid,temperature_valid;
    WeatherLocation location;
    int64_t observed, fetched;
    int code, cloud_cover;
    float precipitation, wind_speed, wind_direction,temperature_c;
    int day_count;
    WeatherDay days[WEATHER_DAYS];
} WeatherSnapshot;
typedef struct {
    bool daylight, sun_visible, moon_visible, rain, snow;
    float sun_x, sun_y, cloud_speed, cloud_amount, rain_amount;
    float moon_x, moon_y, moon_phase;
} WeatherVisual;
typedef enum { WEATHER_CAPTIONS_CONFIGURED, WEATHER_CAPTIONS_EVENING,
    WEATHER_CAPTIONS_SLEEP, WEATHER_CAPTIONS_DAWN } WeatherCaptionMode;

WeatherLocation weather_default_location(void);
void weather_visual(const WeatherSnapshot *s,int64_t now,WeatherVisual *v);
void weather_clock(int64_t now,int offset,char *date,size_t date_size,char *clock,size_t clock_size);
bool weather_parse_forecast(const char *json,WeatherSnapshot *s);
int weather_parse_locations(const char *json,WeatherLocation *out,int capacity);
bool weather_location_valid(const WeatherLocation *location);
void weather_forecast_url(const WeatherLocation *location,char *url,size_t capacity);
bool weather_search_url(const char *query,char *url,size_t capacity);
bool weather_places_search_url(const char *query,char *url,size_t capacity);
bool weather_places_reverse_url(double latitude,double longitude,char *url,size_t capacity);
int weather_parse_places(const char *json,WeatherLocation *out,int capacity);
bool weather_parse_place_address(const char *json,WeatherAddress *address);
const char *weather_condition(int code);
const char *weather_wind_name(float direction);
WeatherCaptionMode weather_caption_mode(const WeatherSnapshot *s,int64_t now);
const char *weather_caption_text(WeatherCaptionMode mode);
void weather_sky_colors(const WeatherSnapshot *s,int64_t now,uint8_t top[3],uint8_t horizon[3]);
