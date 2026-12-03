#include "weather_service.h"
#include "weather_platform.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#undef assert
#define assert(condition) do { if(!(condition)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#condition);exit(1);} } while(0)
static int64_t now=1796007600;
static int requests,saves;
static int reverse_requests,place_requests,forecast_requests;
static bool online=true,replace_reverse,reverse_fail;
static bool reconnect_during_http;
static unsigned connection_revision;
static const char *reverse_body;
static bool fail,replace,save_fail,replace_coordinates;
static WeatherLocation saved;
static char last_url[1024],last_forecast_url[1024],last_reverse_url[1024];
bool weather_platform_init(void){return true;}
bool weather_platform_online(void){return online;}
unsigned weather_platform_connection_revision(void){return connection_revision;}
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
    ++requests;snprintf(last_url,sizeof last_url,"%s",url);
    const bool reverse=strstr(url,"/reverse?")!=NULL,places=strstr(url,"/api/?")!=NULL;
    if(reverse){++reverse_requests;snprintf(last_reverse_url,sizeof last_reverse_url,"%s",url);}
    else if(places)++place_requests;
    else if(strstr(url,"/forecast?")){++forecast_requests;snprintf(last_forecast_url,sizeof last_forecast_url,"%s",url);}
    if(fail||(reverse&&reverse_fail))return NULL;
    if(reconnect_during_http){reconnect_during_http=false;online=false;online=true;++connection_revision;}
    if(replace){replace=false;assert(weather_service_select(0));}
    if(replace_coordinates){replace_coordinates=false;assert(weather_service_select_coordinates(-33.8688,151.2093));}
    if(reverse&&replace_reverse){replace_reverse=false;assert(weather_service_select_coordinates(-33.8688,151.2093));}
    const char *body=reverse&&reverse_body?reverse_body:reverse||places?
        "{\"type\":\"FeatureCollection\",\"features\":[{\"type\":\"Feature\",\"geometry\":{\"type\":\"Point\",\"coordinates\":[127.095,37.2]},\"properties\":{\"name\":\"동탄역\",\"state\":\"경기도\",\"city\":\"화성시\",\"street\":\"동탄역로\",\"housenumber\":\"지하151\",\"countrycode\":\"KR\"}}]}":strstr(url,"geocoding")?
        "{\"results\":[{\"name\":\"서울\",\"latitude\":37.56,\"longitude\":126.97,\"timezone\":\"Asia/Seoul\"}]}":
        "{\"utc_offset_seconds\":32400,\"timezone\":\"Asia/Seoul\",\"current\":{\"time\":1796007600,\"weather_code\":0,\"cloud_cover\":0,\"precipitation\":0,\"wind_speed_10m\":1,\"wind_direction_10m\":90},"
        "\"daily\":{\"time\":[1795964400],\"sunrise\":[1795989600],\"sunset\":[1796025600]}}";
    char *copy=malloc(strlen(body)+1);strcpy(copy,body);return copy;
}
static void check_reverse_success(void)
{
    fail=false;save_fail=false;now+=10;
    assert(weather_service_init());
    assert(weather_service_select_coordinates(37.20036,127.09558));
    weather_service_step();
    WeatherServiceState state;weather_service_get(&state);
    assert(state.weather.valid);
    assert(strcmp(state.weather.location.name,"동탄역")==0);
    assert(reverse_requests>0);
    assert(state.weather.location.latitude==37.20036&&state.weather.location.longitude==127.09558);
    assert(strcmp(state.weather.location.timezone,"Asia/Seoul")==0&&state.weather.location.utc_offset==32400);
    assert(strcmp(state.address,"경기도 화성시 동탄역로 지하151 동탄역")==0&&!state.locating);
    weather_service_step();assert(strcmp(saved.name,"동탄역")==0&&saved.latitude==37.20036);
    weather_service_shutdown();
}
static void check_places_and_address_queue(void)
{
    fail=save_fail=reverse_fail=replace_reverse=false;online=true;reverse_body=NULL;now+=10;
    assert(weather_service_init());
    assert(weather_service_search_places("동탄역"));weather_service_step();
    WeatherServiceState state;weather_service_get(&state);
    assert(state.candidate_count==1&&!state.searching&&place_requests>0);
    assert(strcmp(state.candidates[0].name,"동탄역")==0&&!state.candidates[0].timezone[0]);
    const int searched_reverse=reverse_requests;
    assert(weather_service_select(0));weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&state.locating&&!state.address[0]);
    assert(reverse_requests==searched_reverse); /* Shared Photon request pacing. */
    ++now;weather_service_step();weather_service_get(&state);
    assert(state.address[0]&&!state.locating&&reverse_requests==searched_reverse+1);
    const int cached=reverse_requests;
    assert(weather_service_select_coordinates(37.200001,127.095001));weather_service_step();
    weather_service_get(&state);assert(state.address[0]&&!state.locating&&reverse_requests==cached);
    assert(state.weather.location.latitude==37.200001&&state.weather.location.longitude==127.095001);
    assert(weather_service_select_coordinates(35,129));weather_service_step();weather_service_get(&state);
    assert(!state.address[0]&&state.locating&&reverse_requests==cached);
    assert(weather_service_select_coordinates(36,128));
    assert(weather_service_select_coordinates(34,126));
    ++now;weather_service_step();weather_service_get(&state);
    assert(reverse_requests==cached+1&&strstr(last_reverse_url,"lat=34.000000&lon=126.000000"));
    assert(state.weather.valid&&state.address[0]&&state.weather.location.latitude==34);
    ++now;replace_reverse=true;
    assert(weather_service_select_coordinates(33,125));weather_service_step();weather_service_get(&state);
    assert(state.weather.location.latitude==-33.8688&&!state.weather.valid&&!state.address[0]&&state.locating);
    ++now;weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&state.weather.location.latitude==-33.8688&&state.address[0]);
    /* Only successful addresses are cached, and address failure never hides weather. */
    const char *bad[]={"not json","{\"features\":[]}","{\"features\":[{\"properties\":{}}]}"};
    for(int i=0;i<3;++i){
        ++now;reverse_body=bad[i];assert(weather_service_select_coordinates(30+i,120));
        weather_service_step();weather_service_get(&state);
        assert(state.weather.valid&&!state.address[0]&&!state.locating&&state.address_status[0]);
    }
    reverse_body=NULL;++now;reverse_fail=true;
    assert(weather_service_select_coordinates(39,119));weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&!state.address[0]&&!state.locating);
    const int failed=reverse_requests;
    reverse_fail=false;++now;weather_service_refresh();weather_service_step();assert(reverse_requests==failed);
    assert(weather_service_select_coordinates(39,119));weather_service_step();weather_service_get(&state);
    assert(state.address[0]&&reverse_requests==failed+1);
    /* A bounded cache evicts old entries rather than growing with map clicks. */
    for(int i=0;i<9;++i){++now;assert(weather_service_select_coordinates(10+i,100));weather_service_step();}
    const int full=reverse_requests;++now;
    assert(weather_service_select_coordinates(37.2,127.095));weather_service_step();assert(reverse_requests==full+1);
    weather_service_shutdown();
}
static void check_connectivity(void)
{
    online=true;fail=false;now+=10;assert(weather_service_init());weather_service_step();
    const int fetched=forecast_requests;now+=599;weather_service_step();assert(forecast_requests==fetched);
    ++now;weather_service_step();assert(forecast_requests==fetched+1);
    online=false;weather_service_step();const int disconnected=requests;
    now+=1200;weather_service_refresh();assert(weather_service_search_places("동탄역"));
    assert(weather_service_select_coordinates(37.2,127.095));weather_service_step();
    WeatherServiceState state;weather_service_get(&state);
    assert(requests==disconnected&&state.searching&&state.locating);
    online=true;weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&!state.searching&&state.candidate_count==1);
    ++now;weather_service_step();weather_service_get(&state);assert(state.address[0]&&!state.locating);
    online=false;weather_service_step();weather_service_get(&state);assert(state.weather.valid);
    const int before=requests;++now;online=true;weather_service_step();assert(requests==before+1);
    weather_service_shutdown();online=true;
}
static void check_reconnect_during_http(void)
{
    online=true;fail=false;now+=10;assert(weather_service_init());weather_service_step();
    const int before=forecast_requests;
    ++now;reconnect_during_http=true;assert(weather_service_search("서울"));weather_service_step();
    assert(forecast_requests==before);
    weather_service_step();assert(forecast_requests==before+1);
    weather_service_step();assert(forecast_requests==before+1);
    weather_service_shutdown();
}
static void check_explicit_address_resolution(void)
{
    weather_service_resolve_address(); /* Safe before initialization. */
    saves=0;online=true;fail=reverse_fail=false;now+=10;
    const int before=reverse_requests;
    assert(weather_service_init());weather_service_step();
    WeatherServiceState state;weather_service_get(&state);
    assert(state.weather.valid&&!state.address[0]&&!state.locating&&reverse_requests==before);
    const int io=requests;const unsigned revision=state.revision;
    weather_service_resolve_address();weather_service_get(&state);
    assert(state.locating&&state.revision==revision+1&&requests==io);
    weather_service_resolve_address();weather_service_get(&state);assert(state.revision==revision+1);
    weather_service_step();weather_service_get(&state);
    assert(state.address[0]&&!state.locating&&reverse_requests==before+1);
    const unsigned resolved_revision=state.revision;
    weather_service_resolve_address();weather_service_get(&state);
    assert(state.revision==resolved_revision&&state.address[0]&&!state.locating);
    weather_service_step();assert(reverse_requests==before+1);
    assert(weather_service_select_coordinates(37.20036,127.09558));
    weather_service_resolve_address();weather_service_step();weather_service_get(&state);
    assert(state.address[0]&&!state.locating&&reverse_requests==before+1);
    weather_service_step();weather_service_shutdown();
    /* A restored location waits for a user action, then retains that action offline. */
    online=false;assert(weather_service_init());weather_service_step();weather_service_get(&state);
    assert(!state.address[0]&&!state.locating);
    const int disconnected=requests;weather_service_resolve_address();weather_service_step();weather_service_get(&state);
    assert(state.locating&&requests==disconnected);
    reverse_fail=true;online=true;weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&!state.address[0]&&!state.locating&&state.address_status[0]);
    online=false;weather_service_resolve_address();weather_service_step();weather_service_get(&state);
    assert(state.locating&&!state.address[0]);
    ++now;reverse_fail=false;online=true;weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&state.address[0]&&!state.locating);
    assert(state.weather.location.latitude==37.20036&&state.weather.location.longitude==127.09558);
    weather_service_shutdown();
}
static void check_coordinates(void)
{
    WeatherServiceState state,before;
    save_fail=false;fail=true;
    assert(weather_service_init());
    const int previous_requests=requests,previous_saves=saves;
    assert(weather_service_select_coordinates(40.7128,-74.006));
    weather_service_get(&state);
    assert(!state.weather.valid&&state.weather.location.latitude==40.7128&&state.weather.location.longitude==-74.006);
    assert(strcmp(state.weather.location.name,"지도 선택")==0);
    assert(strstr(state.weather.location.area,"40.7128")&&strstr(state.weather.location.area,"-74.0060"));
    assert(!state.weather.location.timezone[0]&&state.weather.location.utc_offset==0);
    assert(requests==previous_requests&&saves==previous_saves); /* UI call never performs I/O. */
    before=state;
    const double invalid[][2]={{NAN,0},{0,NAN},{INFINITY,0},{0,-INFINITY},{90.001,0},{-90.001,0},{0,180.001},{0,-180.001}};
    for(size_t i=0;i<sizeof invalid/sizeof *invalid;++i){
        assert(!weather_service_select_coordinates(invalid[i][0],invalid[i][1]));
        weather_service_get(&state);assert(memcmp(&state,&before,sizeof state)==0);
    }
    weather_service_step();weather_service_get(&state);
    assert(!state.weather.valid&&!state.weather.location.timezone[0]);
    assert(strstr(last_forecast_url,"latitude=40.712800&longitude=-74.006000"));
    assert(saves==previous_saves+1&&saved.latitude==40.7128&&saved.longitude==-74.006&&!saved.timezone[0]&&saved.utc_offset==0);
    weather_service_shutdown();assert(weather_service_init());weather_service_get(&state);
    assert(state.weather.location.latitude==40.7128&&!state.weather.location.timezone[0]);
    fail=false;weather_service_step();weather_service_get(&state);
    assert(state.weather.valid&&strcmp(state.weather.location.timezone,"Asia/Seoul")==0&&state.weather.location.utc_offset==32400);
    weather_service_step(); /* Flush metadata queued by the successful forecast. */
    assert(saves==previous_saves+2&&strcmp(saved.timezone,"Asia/Seoul")==0&&saved.utc_offset==32400);
    weather_service_refresh();weather_service_step();weather_service_step();assert(saves==previous_saves+2);
    weather_service_shutdown();assert(weather_service_init());weather_service_get(&state);
    assert(state.weather.location.latitude==40.7128&&strcmp(state.weather.location.timezone,"Asia/Seoul")==0&&state.weather.location.utc_offset==32400);
    weather_service_refresh();replace_coordinates=true;weather_service_step();weather_service_get(&state);
    assert(!state.weather.valid&&state.weather.location.latitude==-33.8688&&!state.weather.location.timezone[0]);
    fail=true;weather_service_step();
    assert(saved.latitude==-33.8688&&saved.longitude==151.2093&&!saved.timezone[0]);
    /* Inclusive geographic bounds are accepted. */
    assert(weather_service_select_coordinates(90,180));
    assert(weather_service_select_coordinates(-90,-180));
    weather_service_shutdown();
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
    check_coordinates();
    check_reverse_success();
    check_places_and_address_queue();
    check_connectivity();
    check_reconnect_during_http();
    check_explicit_address_resolution();
    puts("PASS: background refresh, retry, stale data, region/coordinate race rejection, coordinate validation, persistence, timezone recovery and midnight");return 0;
}
