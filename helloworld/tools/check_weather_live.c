#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "weather_service.h"
#include <stdio.h>
int main(void)
{
    if(!weather_service_init())return 1;
    WeatherServiceState s={0};
    for(int i=0;i<200;++i){weather_service_get(&s);if(s.weather.valid)break;Sleep(100);}
    printf("Weather network check: valid=%d, observed=%lld, code=%d, wind=%.2fm/s, days=%d\n",s.weather.valid,(long long)s.weather.observed,s.weather.code,s.weather.wind_speed,s.weather.day_count);
    weather_service_shutdown();return s.weather.valid?0:1;
}
