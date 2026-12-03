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

static const char *property(const cJSON *object,const char *key)
{
    const cJSON *v=cJSON_GetObjectItemCaseSensitive(object,key);
    return cJSON_IsString(v)&&v->valuestring[0]?v->valuestring:NULL;
}
static void utf8_copy(char *out,size_t capacity,const char *text)
{
    if(!capacity)return;
    size_t n=strlen(text);if(n>=capacity)n=capacity-1;
    /* A cut immediately before a continuation byte splits its code point. */
    while(n&&((unsigned char)text[n]&0xc0)==0x80)--n;
    memcpy(out,text,n);out[n]=0;
}
static void join_properties(const cJSON *properties,const char *const *keys,int count,char *out,size_t capacity)
{
    const char *used[10];int used_count=0;out[0]=0;
    for(int i=0;i<count;++i){
        const char *value=property(properties,keys[i]);if(!value)continue;
        bool duplicate=false;
        for(int j=0;j<used_count;++j)if(strcmp(value,used[j])==0)duplicate=true;
        if(duplicate)continue;
        used[used_count++]=value;
        size_t n=strlen(out);if(n+1>=capacity)break;
        const bool separator=n>0;if(separator)out[n++]=' ';
        utf8_copy(out+n,capacity-n,value);
        if(!out[n]&&separator)out[n-1]=0;
    }
}
static bool parse_properties(const cJSON *properties,WeatherAddress *address)
{
    if(!cJSON_IsObject(properties))return false;
    static const char *const keys[]={"state","county","city","district","locality","street","housenumber","name"};
    WeatherAddress parsed={0};
    join_properties(properties,keys,8,parsed.text,sizeof parsed.text);
    join_properties(properties,keys,5,parsed.area,sizeof parsed.area);
    const char *name=property(properties,"name");
    if(!name)name=property(properties,"street");
    if(!name)name=property(properties,"city");
    if(!name)name=property(properties,"locality");
    if(!name)name=property(properties,"state");
    if(name)utf8_copy(parsed.name,sizeof parsed.name,name);
    if(!parsed.text[0]||!parsed.name[0])return false;
    *address=parsed;return true;
}
static bool place_coordinates(const cJSON *feature,double *latitude,double *longitude)
{
    const cJSON *geometry=cJSON_GetObjectItemCaseSensitive(feature,"geometry");
    const char *type=property(geometry,"type");
    const cJSON *coordinates=cJSON_GetObjectItemCaseSensitive(geometry,"coordinates");
    if(!type||strcmp(type,"Point")||!cJSON_IsArray(coordinates)||cJSON_GetArraySize(coordinates)<2)return false;
    const cJSON *lon=cJSON_GetArrayItem(coordinates,0),*lat=cJSON_GetArrayItem(coordinates,1);
    if(!cJSON_IsNumber(lon)||!cJSON_IsNumber(lat)||!isfinite(lon->valuedouble)||!isfinite(lat->valuedouble)||
       fabs(lon->valuedouble)>180||fabs(lat->valuedouble)>90)return false;
    *latitude=lat->valuedouble;*longitude=lon->valuedouble;return true;
}
int weather_parse_places(const char *json,WeatherLocation *out,int capacity)
{
    if(!json||!out||capacity<0)return -1;
    cJSON *root=cJSON_ParseWithOpts(json,NULL,true);if(!root)return -1;
    const cJSON *features=cJSON_GetObjectItemCaseSensitive(root,"features");
    if(!cJSON_IsArray(features)){cJSON_Delete(root);return -1;}
    int count=0;const cJSON *feature;
    cJSON_ArrayForEach(feature,features){
        if(count>=capacity)break;
        WeatherLocation location={0};
        if(!place_coordinates(feature,&location.latitude,&location.longitude))continue;
        WeatherAddress address;
        if(!parse_properties(cJSON_GetObjectItemCaseSensitive(feature,"properties"),&address))continue;
        strcpy(location.name,address.name);strcpy(location.area,address.area);
        out[count++]=location;
    }
    cJSON_Delete(root);return count;
}
bool weather_parse_place_address(const char *json,WeatherAddress *address)
{
    if(!json||!address)return false;
    cJSON *root=cJSON_ParseWithOpts(json,NULL,true);if(!root)return false;
    const cJSON *features=cJSON_GetObjectItemCaseSensitive(root,"features");
    const cJSON *first=cJSON_IsArray(features)?cJSON_GetArrayItem(features,0):NULL;
    double latitude,longitude;
    const bool ok=place_coordinates(first,&latitude,&longitude)&&parse_properties(cJSON_GetObjectItemCaseSensitive(first,"properties"),address);
    cJSON_Delete(root);return ok;
}
