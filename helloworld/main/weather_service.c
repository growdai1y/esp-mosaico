#include "weather_service.h"
#include "weather_platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static WeatherServiceState state;
static unsigned location_generation,query_generation;
static char query[96];
static bool search_pending,fetch_pending,save_pending,initialized;
static bool persistence_error;
static int64_t next_fetch,last_day;

bool weather_service_init(void)
{
    if(initialized)return true;
    if(!weather_platform_init())return false;
    memset(&state,0,sizeof state);state.weather.location=weather_default_location();
    WeatherLocation saved;
    if(weather_platform_load(&saved)&&weather_location_valid(&saved))state.weather.location=saved;
    location_generation=query_generation=0;query[0]=0;
    search_pending=save_pending=persistence_error=false;fetch_pending=true;next_fetch=0;last_day=-1;
    snprintf(state.status,sizeof state.status,"날씨 연결 중");
    initialized=true;
    if(!weather_platform_start(weather_service_step)){initialized=false;weather_platform_stop();return false;}
    return true;
}
void weather_service_shutdown(void)
{
    if(initialized){weather_platform_stop();initialized=false;}
}
void weather_service_get(WeatherServiceState *out)
{
    if(!initialized){memset(out,0,sizeof *out);out->weather.location=weather_default_location();snprintf(out->status,sizeof out->status,"날씨 초기화 실패");return;}
    weather_platform_lock();*out=state;weather_platform_unlock();
}
bool weather_service_search(const char *text)
{
    if(!initialized)return false;
    char url[1024];if(!weather_search_url(text,url,sizeof url))return false;
    weather_platform_lock();strcpy(query,text);++query_generation;
    search_pending=state.searching=true;state.candidate_count=0;++state.revision;
    snprintf(state.search_status,sizeof state.search_status,"지역 검색 중");
    weather_platform_unlock();return true;
}
bool weather_service_select(int index)
{
    if(!initialized)return false;
    weather_platform_lock();
    if(index<0||index>=state.candidate_count){weather_platform_unlock();return false;}
    WeatherLocation location=state.candidates[index];
    memset(&state.weather,0,sizeof state.weather);state.weather.location=location;
    ++location_generation;++state.revision;fetch_pending=save_pending=true;
    snprintf(state.status,sizeof state.status,"선택한 지역 연결 중");
    weather_platform_unlock();return true;
}
void weather_service_refresh(void)
{
    if(!initialized)return;
    weather_platform_lock();fetch_pending=true;weather_platform_unlock();
}
void weather_service_step(void)
{
    WeatherLocation location;char search[96];unsigned lg,qg;bool do_search,do_fetch,do_save;
    const int64_t now=weather_platform_now();
    weather_platform_lock();
    const int64_t day=(now+state.weather.location.utc_offset)/86400;
    do_search=search_pending;search_pending=false;
    do_fetch=fetch_pending||now>=next_fetch||day!=last_day;
    fetch_pending=false;do_save=save_pending;save_pending=false;
    location=state.weather.location;lg=location_generation;qg=query_generation;strcpy(search,query);
    if(do_fetch){state.fetching=true;last_day=day;next_fetch=now+60;}
    weather_platform_unlock();
    if(do_save){
        const bool saved=weather_platform_save(&location);
        weather_platform_lock();
        if(lg==location_generation){persistence_error=!saved;if(!saved){snprintf(state.status,sizeof state.status,"지역 저장 실패");++state.revision;}}
        weather_platform_unlock();
    }
    if(do_search){
        char url[1024];WeatherLocation candidates[WEATHER_CANDIDATES];
        /* GeoNames omits Dongtan: keep an exact, curated Korean default,
           rather than accidentally returning a same-named town overseas. */
        const bool dongtan=strcmp(search,"동탄")==0||strcmp(search,"Dongtan")==0||strcmp(search,"dongtan")==0;
        char *body=!dongtan&&weather_search_url(search,url,sizeof url)?weather_platform_http(url):NULL;
        const int count=dongtan?1:body?weather_parse_locations(body,candidates,WEATHER_CANDIDATES):-1;free(body);
        if(dongtan)candidates[0]=weather_default_location();
        weather_platform_lock();
        if(qg==query_generation){
            state.searching=false;state.candidate_count=count>0?count:0;
            if(count>0)memcpy(state.candidates,candidates,(size_t)count*sizeof *candidates);
            snprintf(state.search_status,sizeof state.search_status,"%s",count<0?weather_platform_connection():count==0?"검색 결과 없음":"지역을 선택하세요");++state.revision;
        }
        weather_platform_unlock();
    }
    if(do_fetch){
        char url[1024];weather_forecast_url(&location,url,sizeof url);
        char *body=weather_platform_http(url);WeatherSnapshot fresh={.location=location};
        const bool ok=body&&weather_parse_forecast(body,&fresh);free(body);
        weather_platform_lock();
        if(lg==location_generation){
            state.fetching=false;
            if(ok){
                fresh.fetched=weather_platform_now();state.weather=fresh;next_fetch=fresh.fetched+600;
                snprintf(state.status,sizeof state.status,"%s",persistence_error?"날씨 갱신 / 지역 저장 실패":"날씨 갱신 완료");
            }else snprintf(state.status,sizeof state.status,"%s",state.weather.valid?"갱신 실패 / 이전 날씨 유지":weather_platform_connection());
            ++state.revision;
        }
        weather_platform_unlock();
    }
}
