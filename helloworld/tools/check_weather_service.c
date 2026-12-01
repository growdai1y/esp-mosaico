#include "weather_service.h"
#include "weather_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
static int64_t now=1796007600;
static int requests,saves;
static bool fail,replace,save_fail;
static WeatherLocation saved;
bool weather_platform_init(void){return true;}
bool weather_platform_start(void (*step)(void)){(void)step;return true;}
void weather_platform_stop(void){}
void weather_platform_lock(void){}
void weather_platform_unlock(void){}
int64_t weather_platform_now(void){return now;}
const char *weather_platform_connection(void){return "연결됨";}
bool weather_platform_load(WeatherLocation *l){if(!saves)return false;*l=saved;return true;}
bool weather_platform_save(const WeatherLocation *l){if(save_fail)return false;saved=*l;++saves;return true;}
char *weather_platform_http(const char *url)
{
    ++requests;if(fail)return NULL;
    if(replace){replace=false;assert(weather_service_select(0));}
    const char *body=strstr(url,"geocoding")?
        "{\"results\":[{\"name\":\"서울\",\"latitude\":37.56,\"longitude\":126.97,\"timezone\":\"Asia/Seoul\"}]}":
        "{\"utc_offset_seconds\":32400,\"timezone\":\"Asia/Seoul\",\"current\":{\"time\":1796007600,\"weather_code\":0,\"cloud_cover\":0,\"precipitation\":0,\"wind_speed_10m\":1,\"wind_direction_10m\":90},"
        "\"daily\":{\"time\":[1795964400],\"sunrise\":[1795989600],\"sunset\":[1796025600]}}";
    char *copy=malloc(strlen(body)+1);strcpy(copy,body);return copy;
}
int main(void)
{
    assert(weather_service_init());weather_service_step();
    WeatherServiceState state;weather_service_get(&state);
    assert(state.weather.valid&&!state.weather.temperature_valid&&requests==1);
    now+=1;weather_service_step();assert(requests==1);
    now+=600;fail=true;weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&requests==2); /* retain last good weather */
    weather_service_step();assert(requests==2); /* retry is bounded */
    now+=60;fail=false;weather_service_step();assert(requests==3);
    assert(weather_service_search("서울"));weather_service_step();weather_service_get(&state);
    assert(state.candidate_count==1&&!state.searching);
    replace=true;weather_service_refresh();weather_service_step();weather_service_get(&state);
    assert(strcmp(state.weather.location.name,"서울")==0&&!state.weather.valid);
    weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&saves==1);
    const int previous=requests;now=1796050801;weather_service_step();assert(requests==previous+1);
    weather_service_shutdown();assert(weather_service_init());weather_service_get(&state);
    assert(strcmp(state.weather.location.name,"서울")==0);
    save_fail=true;
    assert(weather_service_search("서울"));weather_service_step();assert(weather_service_select(0));
    weather_service_step();weather_service_get(&state);
    if(!strstr(state.status,"저장 실패")){fprintf(stderr,"FAIL: saving a region failed but status reports success\n");weather_service_shutdown();return 1;}
    weather_service_shutdown();
    puts("PASS: background refresh, retry, stale data, region race rejection, persistence and midnight");return 0;
}
