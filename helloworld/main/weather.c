#include "weather.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

WeatherLocation weather_default_location(void)
{
    return (WeatherLocation){.name="동탄",.area="경기도 화성시",.timezone="Asia/Seoul",
        .latitude=37.20036,.longitude=127.09558,.utc_offset=32400};
}
const char *weather_condition(int code)
{
    if(code==0)return "맑음";
    if(code==1)return "대체로 맑음";
    if(code==2)return "구름 조금";
    if(code==3)return "흐림";
    if(code==45||code==48)return "안개";
    if(code>=51&&code<=57)return "이슬비";
    if(code>=61&&code<=67)return "비";
    if((code>=71&&code<=77)||code==85||code==86)return "눈";
    if(code>=80&&code<=82)return "소나기";
    if(code>=95&&code<=99)return "뇌우";
    return "날씨 확인 중";
}
const char *weather_wind_name(float direction)
{
    static const char *const names[]={"북풍","북동풍","동풍","남동풍","남풍","남서풍","서풍","북서풍"};
    if(!isfinite(direction))return "--";
    float d=fmodf(direction,360);if(d<0)d+=360;
    return names[(int)((d+22.5f)/45)%8];
}
bool weather_location_valid(const WeatherLocation *l)
{
    return l&&l->name[0]&&memchr(l->name,0,sizeof l->name)&&
        memchr(l->area,0,sizeof l->area)&&memchr(l->timezone,0,sizeof l->timezone)&&
        isfinite(l->latitude)&&isfinite(l->longitude)&&fabs(l->latitude)<=90&&fabs(l->longitude)<=180&&
        l->utc_offset>=-43200&&l->utc_offset<=50400;
}
static const WeatherDay *local_day(const WeatherSnapshot *s,int64_t now)
{
    if(!s->valid)return NULL;
    for(int i=0;i<s->day_count&&i<WEATHER_DAYS;++i){
        const WeatherDay *d=&s->days[i];
        if((d->date+s->location.utc_offset)/86400==(now+s->location.utc_offset)/86400&&
           d->sunrise>0&&d->sunset>d->sunrise)return d;
    }
    return NULL;
}
WeatherCaptionMode weather_caption_mode(const WeatherSnapshot *s,int64_t now)
{
    const WeatherDay *day=local_day(s,now);
    if(!day||(now>=day->sunrise&&now<day->sunset))return WEATHER_CAPTIONS_CONFIGURED;
    const int seconds=(int)((now+s->location.utc_offset)%86400);
    if(seconds>=21*3600||seconds<4*3600)return WEATHER_CAPTIONS_SLEEP;
    if(now<day->sunrise)return WEATHER_CAPTIONS_DAWN;
    return WEATHER_CAPTIONS_EVENING;
}
const char *weather_caption_text(WeatherCaptionMode mode)
{
    switch(mode){
    case WEATHER_CAPTIONS_EVENING:return "행복한 저녁!!";
    case WEATHER_CAPTIONS_SLEEP:return "꿀잠 자는 밤!!";
    case WEATHER_CAPTIONS_DAWN:return "오늘 하루도 Good!!";
    default:return NULL;
    }
}
void weather_sky_colors(const WeatherSnapshot *s,int64_t now,uint8_t top[3],uint8_t horizon[3])
{
    memset(top,0,3);memset(horizon,0,3);
    const WeatherDay *d=local_day(s,now);
    if(!d||now<d->sunrise||now>=d->sunset)return;
    const float progress=(float)((double)(now-d->sunrise)/(d->sunset-d->sunrise));
    static const struct {float p;uint8_t top[3],horizon[3];} stops[]={
        {0,{0,0,0},{0,0,0}},
        {0.045f,{12,15,35},{125,49,35}},
        {0.18f,{15,52,89},{73,117,139}},
        {0.40f,{16,57,100},{73,136,168}},
        {0.62f,{18,64,107},{84,146,175}},
        {0.82f,{30,38,67},{142,82,52}},
        {0.955f,{20,14,35},{137,47,28}},
        {1,{0,0,0},{0,0,0}}
    };
    for(unsigned i=1;i<sizeof stops/sizeof *stops;++i){
        if(progress>stops[i].p)continue;
        float t=(progress-stops[i-1].p)/(stops[i].p-stops[i-1].p);t=t*t*(3-2*t);
        for(int c=0;c<3;++c){
            top[c]=(uint8_t)(stops[i-1].top[c]+t*(stops[i].top[c]-stops[i-1].top[c])+0.5f);
            horizon[c]=(uint8_t)(stops[i-1].horizon[c]+t*(stops[i].horizon[c]-stops[i-1].horizon[c])+0.5f);
        }
        break;
    }
}
static bool celestial_position(int64_t now,int64_t rise,int64_t set,int radius,float *x,float *y)
{
    if(rise<=0||set<=rise)return false;
    const double progress=(double)(now-rise)/(double)(set-rise);
    /* Extend the same arc a short way below the horizon at both ends. */
    if(progress< -0.1||progress>1.1)return false;
    const double angle=3.141592653589793*progress;
    *x=240-210*(float)cos(angle);
    *y=WEATHER_HORIZON_Y-210*(float)sin(angle);
    return *y-radius<WEATHER_HORIZON_Y;
}

void weather_visual(const WeatherSnapshot *s,int64_t now,WeatherVisual *v)
{
    memset(v,0,sizeof *v);
    if(!s->valid)return;
    v->cloud_amount=fmaxf(0,fminf(1,s->cloud_cover/100.0f));
    v->cloud_speed=-sinf(s->wind_direction*0.01745329252f)*fminf(30,s->wind_speed)*3;
    v->snow=(s->code>=71&&s->code<=77)||s->code==85||s->code==86;
    v->rain=!v->snow&&((s->code>=51&&s->code<=67)||(s->code>=80&&s->code<=82)||s->code>=95||s->precipitation>0);
    if(v->rain||v->snow)v->rain_amount=fminf(1,0.2f+s->precipitation/6);
    const WeatherDay *d=local_day(s,now);
    if(!d)return;
    v->daylight=now>=d->sunrise&&now<d->sunset;
    v->sun_visible=celestial_position(now,d->sunrise,d->sunset,WEATHER_SUN_RAY_EXTENT,&v->sun_x,&v->sun_y);
    if(!d->moon_phase_valid)return;
    v->moon_phase=d->moon_phase;
    for(int i=0;i+1<s->day_count&&i+1<WEATHER_DAYS;++i){
        if(&s->days[i]!=d||!s->days[i+1].moon_phase_valid)continue;
        float delta=s->days[i+1].moon_phase-d->moon_phase;
        if(delta<0)delta+=1;
        v->moon_phase=fmodf(d->moon_phase+delta*(float)((double)(now-d->date)/86400),1);
        break;
    }
    for(int i=0;i+1<s->day_count&&i+1<WEATHER_DAYS;++i){
        const WeatherDay *before=&s->days[i],*after=&s->days[i+1];
        if(celestial_position(now,before->sunset,after->sunrise,WEATHER_MOON_RADIUS,&v->moon_x,&v->moon_y)){
            v->moon_visible=true;
            return;
        }
    }
}
void weather_clock(int64_t now,int offset,char *date,size_t ds,char *clock,size_t cs)
{
    const time_t shifted=(time_t)(now+offset);
    struct tm t={0};
#ifdef _WIN32
    const bool ok=gmtime_s(&t,&shifted)==0;
#else
    const bool ok=gmtime_r(&shifted,&t)!=NULL;
#endif
    if(!ok||now<1577836800){snprintf(date,ds,"날짜 확인 중");snprintf(clock,cs,"시간 동기화 중");return;}
    static const char *const weekdays[]={"일","월","화","수","목","금","토"};
    snprintf(date,ds,"%04d.%02d.%02d (%s)",t.tm_year+1900,t.tm_mon+1,t.tm_mday,weekdays[t.tm_wday]);
    snprintf(clock,cs,"%s %d:%02d",t.tm_hour<12?"오전":"오후",t.tm_hour%12?t.tm_hour%12:12,t.tm_min);
}
void weather_forecast_url(const WeatherLocation *l,char *url,size_t capacity)
{
    snprintf(url,capacity,"https://api.open-meteo.com/v1/forecast?latitude=%.6f&longitude=%.6f"
        "&current=weather_code,cloud_cover,precipitation,wind_speed_10m,wind_direction_10m,temperature_2m"
        "&daily=sunrise,sunset,moon_phase&timezone=auto&timeformat=unixtime&wind_speed_unit=ms"
        "&temperature_unit=celsius&past_days=1&forecast_days=3",l->latitude,l->longitude);
}
bool weather_search_url(const char *query,char *url,size_t capacity)
{
    const size_t n=strlen(query);
    if(n<2||n>=96)return false;
    const char *prefix="https://geocoding-api.open-meteo.com/v1/search?count=5&language=ko&countryCode=KR&name=";
    const size_t base=strlen(prefix);
    if(capacity<base+n*3+1)return false;
    memcpy(url,prefix,base);size_t j=base;
    const char hex[]="0123456789ABCDEF";
    for(size_t i=0;i<n;++i){
        const unsigned c=(unsigned char)query[i];
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')url[j++]=(char)c;
        else{url[j++]='%';url[j++]=hex[c>>4];url[j++]=hex[c&15];}
    }
    url[j]=0;return true;
}

/* Override for a private Photon deployment without changing app code. */
#ifndef WEATHER_PLACES_BASE_URL
#define WEATHER_PLACES_BASE_URL "https://photon.komoot.io"
#endif
bool weather_places_search_url(const char *query,char *url,size_t capacity)
{
    if(!query||!url||!capacity)return false;
    const size_t n=strlen(query);bool visible=false;
    if(n<2||n>=96)return false;
    for(size_t i=0;i<n;++i)if((unsigned char)query[i]>' ')visible=true;
    if(!visible)return false;
    const char *prefix=WEATHER_PLACES_BASE_URL "/api/?limit=5&q=";
    const size_t base=strlen(prefix);
    if(capacity<base+n*3+1)return false;
    memcpy(url,prefix,base);size_t j=base;const char hex[]="0123456789ABCDEF";
    for(size_t i=0;i<n;++i){
        const unsigned c=(unsigned char)query[i];
        if((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'||c=='.'||c=='~')url[j++]=(char)c;
        else{url[j++]='%';url[j++]=hex[c>>4];url[j++]=hex[c&15];}
    }
    url[j]=0;return true;
}
bool weather_places_reverse_url(double latitude,double longitude,char *url,size_t capacity)
{
    if(!url||!capacity||!isfinite(latitude)||!isfinite(longitude)||fabs(latitude)>90||fabs(longitude)>180)return false;
    const int n=snprintf(url,capacity,WEATHER_PLACES_BASE_URL "/reverse?lat=%.6f&lon=%.6f&limit=1",latitude,longitude);
    return n>=0&&(size_t)n<capacity;
}
