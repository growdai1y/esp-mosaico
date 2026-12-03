#include "weather_service.h"
#include "weather_platform.h"
#ifdef WEATHER_MAP_ENABLED
#include "weather_map_service.h"
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static WeatherServiceState state;
static unsigned location_generation,query_generation;
static unsigned connection_revision;
static char query[96];
static bool search_pending,fetch_pending,save_pending,initialized,reverse_pending;
static bool persistence_error,query_places,candidates_places,was_online;
static int64_t next_fetch,last_day,next_geocode;
static bool geocode_started;
enum { ADDRESS_CACHE_CAPACITY=8 };
static struct { bool valid;int64_t latitude,longitude;WeatherAddress address; } address_cache[ADDRESS_CACHE_CAPACITY];
static unsigned address_cache_next;

bool weather_service_init(void)
{
    if(initialized)return true;
    if(!weather_platform_init())return false;
    memset(&state,0,sizeof state);state.weather.location=weather_default_location();
    WeatherLocation saved;
    if(weather_platform_load(&saved)&&weather_location_valid(&saved))state.weather.location=saved;
    location_generation=query_generation=0;query[0]=0;
    search_pending=save_pending=persistence_error=false;fetch_pending=true;next_fetch=0;last_day=-1;
    reverse_pending=query_places=candidates_places=was_online=geocode_started=false;
    next_geocode=0;address_cache_next=0;memset(address_cache,0,sizeof address_cache);
    connection_revision=weather_platform_connection_revision();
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
static bool search_start(const char *text,bool places)
{
    if(!initialized||!text)return false;
    char url[1024];if(!(places?weather_places_search_url(text,url,sizeof url):weather_search_url(text,url,sizeof url)))return false;
    weather_platform_lock();strcpy(query,text);++query_generation;
    query_places=places;
    search_pending=state.searching=true;state.candidate_count=0;++state.revision;
    snprintf(state.search_status,sizeof state.search_status,"지역 검색 중");
    weather_platform_unlock();return true;
}
bool weather_service_search(const char *text){return search_start(text,false);}
bool weather_service_search_places(const char *text){return search_start(text,true);}
/* Caller holds the service lock; no network or disk I/O occurs on UI calls. */
static void select_location(WeatherLocation location,bool reverse)
{
    memset(&state.weather,0,sizeof state.weather);state.weather.location=location;
    ++location_generation;++state.revision;fetch_pending=save_pending=true;
    reverse_pending=state.locating=reverse;state.address[0]=0;
    snprintf(state.address_status,sizeof state.address_status,"%s",reverse?"인근 주소 확인 중":"");
    snprintf(state.status,sizeof state.status,"선택한 지역 연결 중");
}
bool weather_service_select(int index)
{
    if(!initialized)return false;
    weather_platform_lock();
    if(index<0||index>=state.candidate_count){weather_platform_unlock();return false;}
    select_location(state.candidates[index],candidates_places);
    weather_platform_unlock();return true;
}
bool weather_service_select_coordinates(double latitude,double longitude)
{
    if(!initialized||!isfinite(latitude)||!isfinite(longitude)||
       latitude < -90||latitude > 90||longitude < -180||longitude > 180)return false;
    WeatherLocation location={.latitude=latitude,.longitude=longitude};
    snprintf(location.name,sizeof location.name,"지도 선택");
    snprintf(location.area,sizeof location.area,"%.4f, %.4f",latitude,longitude);
    weather_platform_lock();
    select_location(location,true);
    weather_platform_unlock();return true;
}
void weather_service_refresh(void)
{
    if(!initialized)return;
    weather_platform_lock();fetch_pending=true;weather_platform_unlock();
}
void weather_service_resolve_address(void)
{
    if(!initialized)return;
    weather_platform_lock();
    if(!state.address[0]&&!reverse_pending){
        reverse_pending=state.locating=true;
        snprintf(state.address_status,sizeof state.address_status,"인근 주소 확인 중");
        ++state.revision;
    }
    weather_platform_unlock();
}
static void apply_address(const WeatherAddress *address)
{
    strcpy(state.address,address->text);state.locating=false;
    snprintf(state.address_status,sizeof state.address_status,"인근 주소 확인 완료");
    if(strcmp(state.weather.location.name,address->name)||strcmp(state.weather.location.area,address->area)){
        strcpy(state.weather.location.name,address->name);strcpy(state.weather.location.area,address->area);
        save_pending=true;
    }
    ++state.revision;
}
static void locate_selected(const WeatherLocation *location,unsigned generation)
{
    const int64_t latitude=(int64_t)llround(location->latitude*100000),longitude=(int64_t)llround(location->longitude*100000);
    weather_platform_lock();
    if(generation!=location_generation||!reverse_pending){weather_platform_unlock();return;}
    for(int i=0;i<ADDRESS_CACHE_CAPACITY;++i){
        if(address_cache[i].valid&&address_cache[i].latitude==latitude&&address_cache[i].longitude==longitude){
            reverse_pending=false;apply_address(&address_cache[i].address);weather_platform_unlock();return;
        }
    }
    const int64_t now=weather_platform_now();
    if(!weather_platform_online()||(geocode_started&&now<next_geocode)){weather_platform_unlock();return;}
    reverse_pending=false;geocode_started=true;next_geocode=now+1;
    weather_platform_unlock();
    char url[1024];WeatherAddress address;
    char *body=weather_places_reverse_url(location->latitude,location->longitude,url,sizeof url)?weather_platform_http(url):NULL;
    const bool ok=body&&weather_parse_place_address(body,&address);free(body);
    weather_platform_lock();
    if(ok){
        const unsigned slot=address_cache_next++%ADDRESS_CACHE_CAPACITY;
        address_cache[slot].valid=true;address_cache[slot].latitude=latitude;address_cache[slot].longitude=longitude;
        address_cache[slot].address=address;
    }
    if(generation==location_generation){
        if(ok)apply_address(&address);
        else{state.locating=false;snprintf(state.address_status,sizeof state.address_status,"인근 주소를 확인할 수 없어요");++state.revision;}
    }
    weather_platform_unlock();
}
void weather_service_step(void)
{
    WeatherLocation location;char search[96];unsigned lg,qg;bool do_search,do_fetch,do_save,places;
    const int64_t now=weather_platform_now();
    const bool online=weather_platform_online();
    const unsigned current_connection_revision=weather_platform_connection_revision();
    weather_platform_lock();
    const int64_t day=(now+state.weather.location.utc_offset)/86400;
    places=query_places;
    do_search=online&&search_pending&&(!places||!geocode_started||now>=next_geocode);
    if(do_search){search_pending=false;if(places){geocode_started=true;next_geocode=now+1;}}
    do_fetch=online&&(fetch_pending||!was_online||current_connection_revision!=connection_revision||now>=next_fetch||day!=last_day);
    if(do_fetch)fetch_pending=false;
    do_save=save_pending;save_pending=false;
    location=state.weather.location;lg=location_generation;qg=query_generation;strcpy(search,query);
    if(do_fetch){state.fetching=true;last_day=day;next_fetch=now+60;}
    if(!online){
        state.fetching=false;
        if(!state.weather.valid&&strcmp(state.status,weather_platform_connection())){
            snprintf(state.status,sizeof state.status,"%s",weather_platform_connection());++state.revision;
        }
    }
    was_online=online;
    connection_revision=current_connection_revision;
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
        const bool dongtan=!places&&(strcmp(search,"동탄")==0||strcmp(search,"Dongtan")==0||strcmp(search,"dongtan")==0);
        char *body=!dongtan&&(places?weather_places_search_url(search,url,sizeof url):weather_search_url(search,url,sizeof url))?weather_platform_http(url):NULL;
        const int count=dongtan?1:body?(places?weather_parse_places(body,candidates,WEATHER_CANDIDATES):weather_parse_locations(body,candidates,WEATHER_CANDIDATES)):-1;free(body);
        if(dongtan)candidates[0]=weather_default_location();
        weather_platform_lock();
        if(qg==query_generation){
            state.searching=false;state.candidate_count=count>0?count:0;
            candidates_places=places;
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
                /* Preserve coordinates before HTTP; save confirmed clock metadata
                   on the next worker iteration, including after network recovery. */
                if(strcmp(location.timezone,fresh.location.timezone)!=0||location.utc_offset!=fresh.location.utc_offset)
                    save_pending=true;
                fresh.fetched=weather_platform_now();state.weather=fresh;next_fetch=fresh.fetched+600;
                last_day=(fresh.fetched+fresh.location.utc_offset)/86400;
                snprintf(state.status,sizeof state.status,"%s",persistence_error?"날씨 갱신 / 지역 저장 실패":"날씨 갱신 완료");
            }else snprintf(state.status,sizeof state.status,"%s",state.weather.valid?"갱신 실패 / 이전 날씨 유지":weather_platform_connection());
            ++state.revision;
        }
        weather_platform_unlock();
    }
    /* Forecast is committed first: a slow or failed address lookup cannot
       prevent the selected coordinates' weather from becoming visible. */
    if(online)locate_selected(&location,lg);
#ifdef WEATHER_MAP_ENABLED
    weather_map_service_step();
#endif
}
