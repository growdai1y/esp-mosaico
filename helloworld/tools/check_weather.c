#include "weather.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#undef assert
#define assert(condition) do { if(!(condition)){fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#condition);exit(1);} } while(0)

static void check_places(void)
{
    const char *feature="{\"type\":\"FeatureCollection\",\"features\":[{\"type\":\"Feature\",\"geometry\":{\"type\":\"Point\",\"coordinates\":[127.09558,37.20036]},\"properties\":{\"name\":\"동탄역\",\"state\":\"경기도\",\"city\":\"화성시\",\"district\":\"오산동\",\"locality\":\"오산동\",\"street\":\"동탄역로\",\"housenumber\":\"지하151\",\"countrycode\":\"KR\"}}]}";
    WeatherLocation places[5];WeatherAddress address;
    assert(weather_parse_places(feature,places,5)==1);
    assert(strcmp(places[0].name,"동탄역")==0&&strcmp(places[0].area,"경기도 화성시 오산동")==0);
    assert(places[0].latitude==37.20036&&places[0].longitude==127.09558);
    assert(!places[0].timezone[0]&&places[0].utc_offset==0);
    assert(weather_parse_place_address(feature,&address));
    assert(strcmp(address.text,"경기도 화성시 오산동 동탄역로 지하151 동탄역")==0);
    assert(strcmp(address.name,"동탄역")==0&&strcmp(address.area,"경기도 화성시 오산동")==0);
    assert(weather_parse_places("{\"features\":[]}",places,5)==0);
    assert(!weather_parse_place_address("{\"features\":[]}",&address));
    assert(weather_parse_places("{}",places,5)==-1);
    assert(!weather_parse_place_address("{}",&address));
    assert(weather_parse_places("{\"features\":[{\"geometry\":{\"type\":\"Point\",\"coordinates\":[181,37]},\"properties\":{\"name\":\"bad\"}}]}",places,5)==0);
    assert(weather_parse_places("{\"features\":[{\"geometry\":{\"type\":\"Point\",\"coordinates\":[127,-91]},\"properties\":{\"name\":\"bad\"}}]}",places,5)==0);
    assert(weather_parse_places("{\"features\":[{\"geometry\":{\"type\":\"Point\",\"coordinates\":[\"127\",37]},\"properties\":{\"name\":\"bad\"}}]}",places,5)==0);
    assert(!weather_parse_place_address("{\"features\":[{\"properties\":{\"name\":null}}]}",&address));
    assert(!weather_parse_place_address("{\"features\":[{\"properties\":{\"name\":\"missing geometry\"}}]}",&address));
    assert(!weather_parse_place_address("{\"features\":[{\"geometry\":{\"type\":\"Point\",\"coordinates\":[200,37]},\"properties\":{\"name\":\"invalid coordinates\"}}]}",&address));
    char large[1400],name[700];size_t n=0;
    for(int i=0;i<200;++i){memcpy(name+n,"동",3);n+=3;}name[n]=0;
    snprintf(large,sizeof large,"{\"features\":[{\"geometry\":{\"type\":\"Point\",\"coordinates\":[127,37]},\"properties\":{\"name\":\"%s\"}}]}",name);
    assert(weather_parse_places(large,places,5)==1);
    assert(strlen(places[0].name)==93&&strlen(places[0].name)%3==0);
    assert(weather_parse_place_address(large,&address));
    assert(strlen(address.text)==381&&strlen(address.text)%3==0);
    char url[1024];
    assert(weather_places_search_url("동탄역 &서울",url,sizeof url));
    assert(strstr(url,"https://photon.komoot.io/api/?")&&strstr(url,"limit=5")&&strstr(url,"%26")&&strstr(url,"%EB"));
    assert(!weather_places_search_url(NULL,url,sizeof url)&&!weather_places_search_url("  ",url,sizeof url));
    assert(!weather_places_search_url("동탄역",url,8));
    assert(weather_places_reverse_url(37.20036,127.09558,url,sizeof url));
    assert(strstr(url,"https://photon.komoot.io/reverse?lat=37.200360&lon=127.095580&limit=1"));
    assert(!weather_places_reverse_url(NAN,0,url,sizeof url)&&!weather_places_reverse_url(0,181,url,sizeof url));
    assert(!weather_places_reverse_url(37,127,url,8));
}

int main(void)
{
    check_places();
    WeatherSnapshot s={.valid=true,.location={.utc_offset=0},.day_count=1,
        .days={{.date=0,.sunrise=21600,.sunset=64800}},.cloud_cover=50,
        .wind_speed=5,.wind_direction=270};
    WeatherVisual v;
    weather_visual(&s,21600,&v);assert(v.sun_visible&&fabsf(v.sun_x-30)<0.01f&&fabsf(v.sun_y-240)<0.01f);
    weather_visual(&s,43200,&v);assert(v.sun_visible&&fabsf(v.sun_x-240)<0.01f&&fabsf(v.sun_y-30)<0.01f);
    weather_visual(&s,64799,&v);assert(v.sun_visible&&v.sun_x>449.9f&&v.sun_y<240);
    weather_visual(&s,64800,&v);assert(v.sun_visible&&!v.daylight&&fabsf(v.sun_y-WEATHER_HORIZON_Y)<0.01f);
    weather_visual(&s,64801,&v);assert(v.sun_visible&&v.sun_y>WEATHER_HORIZON_Y);
    weather_visual(&s,64800+3600,&v);assert(!v.sun_visible);
    weather_visual(&s,86400+43200,&v);assert(!v.sun_visible);
    assert(v.cloud_speed>0);
    s.wind_direction=90;weather_visual(&s,43200,&v);assert(v.cloud_speed<0);
    s.wind_direction=0;weather_visual(&s,43200,&v);assert(fabsf(v.cloud_speed)<0.001f);
    s.wind_speed=0;weather_visual(&s,43200,&v);assert(v.cloud_speed==0);
    s.code=63;weather_visual(&s,43200,&v);assert(v.rain&&v.rain_amount>0);
    s.code=73;weather_visual(&s,43200,&v);assert(v.snow&&!v.rain);
    s.valid=false;weather_visual(&s,43200,&v);assert(!v.sun_visible&&!v.rain&&!v.snow&&v.cloud_amount==0);
    s.valid=true;s.days[0].sunset=0;weather_visual(&s,43200,&v);assert(!v.sun_visible);

    char date[64],clock[64];
    assert(strcmp(weather_condition(1),"대체로 맑음")==0);
    assert(strcmp(weather_condition(63),"비")==0);
    assert(strcmp(weather_wind_name(270),"서풍")==0);
    assert(strcmp(weather_wind_name(204),"남서풍")==0);
    weather_clock(1795964400,32400,date,sizeof date,clock,sizeof clock); /* 2026-11-30 00:00 KST */
    assert(strcmp(date,"2026.11.30 (월)")==0&&strcmp(clock,"오전 12:00")==0);
    weather_clock(1796007600,32400,date,sizeof date,clock,sizeof clock);
    assert(strcmp(clock,"오후 12:00")==0);
    weather_clock(1796050800,32400,date,sizeof date,clock,sizeof clock);
    assert(strcmp(date,"2026.12.01 (화)")==0);
    WeatherSnapshot parsed={.location=weather_default_location()};
    const char *forecast="{\"utc_offset_seconds\":32400,\"timezone\":\"Asia/Seoul\","
        "\"current\":{\"time\":1796007600,\"weather_code\":3,\"cloud_cover\":88,\"precipitation\":0,"
        "\"wind_speed_10m\":4.5,\"wind_direction_10m\":270,\"temperature_2m\":-3.4},\"daily\":{\"time\":[1795964400],"
        "\"sunrise\":[1795989600],\"sunset\":[1796025600],\"moon_phase\":[0.71]}}";
    assert(weather_parse_forecast(forecast,&parsed)&&parsed.valid&&parsed.day_count==1);
    assert(parsed.cloud_cover==88&&parsed.location.utc_offset==32400);
    assert(parsed.temperature_valid&&fabsf(parsed.temperature_c+3.4f)<0.01f);
    assert(parsed.days[0].moon_phase_valid&&fabsf(parsed.days[0].moon_phase-0.71f)<0.0001f);
    WeatherSnapshot before=parsed;
    assert(!weather_parse_forecast("{\"current\":null}",&parsed));
    assert(memcmp(&before,&parsed,sizeof before)==0);
    assert(!weather_parse_forecast("{} trailing garbage",&parsed));
    WeatherLocation locations[5];
    assert(weather_parse_locations("{\"results\":[{\"name\":\"동탄\",\"admin1\":\"경기도\",\"latitude\":37.2,\"longitude\":127.1,\"timezone\":\"Asia/Seoul\"}]}",locations,5)==1);
    assert(strcmp(locations[0].name,"동탄")==0);
    assert(weather_parse_locations("{\"results\":[{\"name\":\"bad\",\"latitude\":999,\"longitude\":0}]}",locations,5)==0);
    assert(weather_parse_locations("{}",locations,5)==0);
    char url[1024];
    weather_forecast_url(&parsed.location,url,sizeof url);
    assert(strstr(url,"temperature_2m")&&strstr(url,"temperature_unit=celsius"));
    assert(weather_search_url("동탄 &서울",url,sizeof url));
    assert(strstr(url,"%26")&&strstr(url,"%20")&&strstr(url,"%EB"));
    assert(!weather_search_url("a",url,sizeof url));
    assert(!weather_search_url("동탄",url,8));
    puts("PASS: solar arc, night/midnight, wind, rain/snow, Korean clock, JSON validation and location escaping");
    return 0;
}
