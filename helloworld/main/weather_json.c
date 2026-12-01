#include "weather.h"
#include "cJSON.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static bool number(const cJSON *o,const char *key,double lo,double hi,double *out)
{
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);
    if(!cJSON_IsNumber(v)||!isfinite(v->valuedouble)||v->valuedouble<lo||v->valuedouble>hi)return false;
    *out=v->valuedouble;return true;
}
static bool string(const cJSON *o,const char *key,char *out,size_t size)
{
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(o,key);
    if(!cJSON_IsString(v)||strlen(v->valuestring)>=size)return false;
    strcpy(out,v->valuestring);return true;
}
bool weather_parse_forecast(const char *json,WeatherSnapshot *out)
{
    cJSON *root=cJSON_ParseWithOpts(json,NULL,true);
    if(!root)return false;
    WeatherSnapshot s={.location=out->location};double n;
    const cJSON *c=cJSON_GetObjectItemCaseSensitive(root,"current"),*d=cJSON_GetObjectItemCaseSensitive(root,"daily");
    bool ok=number(root,"utc_offset_seconds",-43200,50400,&n);
    if(ok)s.location.utc_offset=(int)n;
    ok=ok&&string(root,"timezone",s.location.timezone,sizeof s.location.timezone);
    ok=ok&&number(c,"time",1577836800,4102444800.0,&n);if(ok)s.observed=(int64_t)n;
    ok=ok&&number(c,"weather_code",0,99,&n);if(ok)s.code=(int)n;
    ok=ok&&number(c,"cloud_cover",0,100,&n);if(ok)s.cloud_cover=(int)n;
    ok=ok&&number(c,"precipitation",0,1000,&n);if(ok)s.precipitation=(float)n;
    ok=ok&&number(c,"wind_speed_10m",0,150,&n);if(ok)s.wind_speed=(float)n;
    ok=ok&&number(c,"wind_direction_10m",0,360,&n);if(ok)s.wind_direction=(float)n;
    s.temperature_valid=number(c,"temperature_2m",-100,80,&n);
    if(s.temperature_valid)s.temperature_c=(float)n;
    const cJSON *dates=cJSON_GetObjectItemCaseSensitive(d,"time"),*rises=cJSON_GetObjectItemCaseSensitive(d,"sunrise"),*sets=cJSON_GetObjectItemCaseSensitive(d,"sunset");
    const cJSON *phases=cJSON_GetObjectItemCaseSensitive(d,"moon_phase");
    const int count=cJSON_GetArraySize(dates);
    ok=ok&&cJSON_IsArray(dates)&&cJSON_IsArray(rises)&&cJSON_IsArray(sets)&&count>0&&
        cJSON_GetArraySize(rises)==count&&cJSON_GetArraySize(sets)==count;
    for(int i=0;ok&&i<count&&i<WEATHER_DAYS;++i){
        const cJSON *date=cJSON_GetArrayItem(dates,i),*rise=cJSON_GetArrayItem(rises,i),*set=cJSON_GetArrayItem(sets,i);
        ok=cJSON_IsNumber(date)&&date->valuedouble>=1577836800&&date->valuedouble<=4102444800.0;
        if(!ok)break;
        s.days[i].date=(int64_t)date->valuedouble;
        const cJSON *phase=cJSON_GetArrayItem(phases,i);
        if(cJSON_IsNumber(phase)&&isfinite(phase->valuedouble)&&phase->valuedouble>=0&&phase->valuedouble<=1){
            s.days[i].moon_phase_valid=true;s.days[i].moon_phase=(float)phase->valuedouble;
        }
        /* Null solar events are legitimate at polar latitudes. */
        if(cJSON_IsNumber(rise)&&cJSON_IsNumber(set)&&rise->valuedouble>=1577836800&&
           set->valuedouble>rise->valuedouble&&set->valuedouble<=4102444800.0){
            s.days[i].sunrise=(int64_t)rise->valuedouble;s.days[i].sunset=(int64_t)set->valuedouble;
        }else if(!cJSON_IsNull(rise)||!cJSON_IsNull(set))ok=false;
        ++s.day_count;
    }
    cJSON_Delete(root);
    if(!ok)return false;
    s.valid=true;*out=s;return true;
}
int weather_parse_locations(const char *json,WeatherLocation *out,int capacity)
{
    cJSON *root=cJSON_ParseWithOpts(json,NULL,true);if(!root)return -1;
    const cJSON *results=cJSON_GetObjectItemCaseSensitive(root,"results");int count=0;
    const cJSON *item;
    cJSON_ArrayForEach(item,results){
        WeatherLocation l={.utc_offset=32400};double n;
        if(count>=capacity)break;
        if(!string(item,"name",l.name,sizeof l.name))continue;
        if(!number(item,"latitude",-90,90,&n))continue;
        l.latitude=n;
        if(!number(item,"longitude",-180,180,&n))continue;
        l.longitude=n;
        string(item,"admin1",l.area,sizeof l.area);
        string(item,"timezone",l.timezone,sizeof l.timezone);
        if(weather_location_valid(&l))out[count++]=l;
    }
    cJSON_Delete(root);return count;
}
