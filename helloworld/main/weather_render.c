#include "weather_render.h"
#include "water_settings.h"
#include <math.h>
#include <string.h>
#include <stdio.h>
static uint16_t rgb(unsigned r,unsigned g,unsigned b){return (uint16_t)(((r>>3)<<11)|((g>>2)<<5)|(b>>3));}
static void pixel(uint16_t *f,int x,int y,uint16_t c){if((unsigned)x<480&&(unsigned)y<480)f[y*480+x]=c;}
static void disc(uint16_t *f,int x,int y,int rx,int ry,int bottom,uint16_t c)
{
    for(int dy=-ry;dy<=ry&&y+dy<bottom;++dy){
        const int span=(int)(rx*sqrtf(fmaxf(0,1-(float)(dy*dy)/(ry*ry))));
        for(int dx=-span;dx<=span;++dx)pixel(f,x+dx,y+dy,c);
    }
}
static void gradient(uint16_t *frame,const WeatherSnapshot *s,int64_t now)
{
    uint8_t top[3],horizon[3];weather_sky_colors(s,now,top,horizon);
    if(!(top[0]|top[1]|top[2]|horizon[0]|horizon[1]|horizon[2]))return;
    float daylight=0;
    for(int i=0;i<s->day_count&&i<WEATHER_DAYS;++i){
        const WeatherDay *d=&s->days[i];
        if(now<d->sunrise||now>=d->sunset)continue;
        daylight=fminf(1,(float)fmin((double)(now-d->sunrise),(double)(d->sunset-now))/1800);
        daylight=daylight*daylight*(3-2*daylight);break;
    }
    /* A broad horizon blend connects the sky to a subdued underwater palette.
       Row colours are shared by every pixel, keeping the device cost small. */
    for(int y=0;y<480;++y){
        const float depth=fmaxf(0,fminf(1,(y-WEATHER_HORIZON_Y)/239.0f));
        const float warm=fmaxf(0,1-depth*3);
        const float warmth=horizon[0]>horizon[2]?0.18f*warm*warm:0;
        const float near[3]={16,59,86},bottom[3]={6,20,38};
        float water[3];
        for(int k=0;k<3;++k)water[k]=(near[k]+depth*(bottom[k]-near[k]))*daylight+warmth*horizon[k];
        float blend=fmaxf(0,fminf(1,(y-205)/80.0f));
        blend=blend*blend*(3-2*blend);
        const float sky_t=fminf(1,y/205.0f);
        unsigned c[3];
        for(int k=0;k<3;++k){
            const float sky=top[k]+sky_t*(horizon[k]-top[k]);
            c[k]=(unsigned)(sky+(water[k]-sky)*blend+0.5f);
        }
        const uint16_t a=rgb(c[0],c[1],c[2]);
        const uint16_t b=rgb(c[0]+(c[0]>0&&c[0]<252?3:0),c[1]+(c[1]>0&&c[1]<253?2:0),c[2]+(c[2]>0&&c[2]<252?3:0));
        for(int x=0;x<480;++x)frame[y*480+x]=((x^y)&1)?a:b;
    }
}
static void moon(uint16_t *frame,const WeatherVisual *v)
{
    const int cx=(int)(v->moon_x+0.5f),cy=(int)(v->moon_y+0.5f),radius=WEATHER_MOON_RADIUS;
    const float phase=v->moon_phase>=1?0:v->moon_phase;
    const float terminator=cosf(phase*6.283185307f);
    const bool waxing=phase<=0.5f;
    for(int dy=-radius;dy<=radius&&cy+dy<WEATHER_HORIZON_Y;++dy){
        const float extent=sqrtf((float)(radius*radius-dy*dy));
        for(int dx=-(int)extent;dx<=(int)extent;++dx){
            const bool lit=phase>0.002f&&(waxing?dx>=terminator*extent:dx<=-terminator*extent);
            uint16_t color=rgb(11,18,29);
            if(lit){
                const bool crater=(dx+6)*(dx+6)+(dy-4)*(dy-4)<10||(dx-5)*(dx-5)+(dy+6)*(dy+6)<6;
                color=crater?rgb(207,207,191):rgb(241,238,216);
            }
            pixel(frame,cx+dx,cy+dy,color);
        }
    }
}
void weather_render_sky(uint16_t *frame,const WeatherSnapshot *s,int64_t now,double elapsed)
{
    memset(frame,0,480*480*sizeof *frame);WeatherVisual v;weather_visual(s,now,&v);
    gradient(frame,s,now);
    /* Lowest content layer: precipitation is covered by sun, clouds and water. */
    const int drops=(int)(v.rain_amount*105);
    const double tick=fmod(elapsed,3600.0);
    for(int i=0;i<drops;++i){
        const float y=(float)fmod(i*73+tick*(v.snow?32:260),510)-15;
        float x=(float)fmod(i*137+tick*v.cloud_speed,540);if(x<0)x+=540;x-=30;
        if(v.snow)disc(frame,(int)x,(int)y,2,2,480,rgb(180,200,220));
        else for(int j=0;j<12;++j)pixel(frame,(int)(x+j*(0.35f+v.cloud_speed/150)),(int)y+j,rgb(48,80,109));
    }
    if(v.sun_visible){
        const int cx=(int)(v.sun_x+0.5f),cy=(int)(v.sun_y+0.5f);
        disc(frame,cx,cy,WEATHER_SUN_RADIUS,WEATHER_SUN_RADIUS,WEATHER_HORIZON_Y,rgb(255,204,70));
        const float phase=(float)fmod(elapsed*0.34,6.2831853);
        for(int i=0;i<8;++i){const float a=phase+i*0.78539816f;
            const float sn=sinf(a),cs=cosf(a);
            for(int r=25;r<WEATHER_SUN_RAY_EXTENT;++r)for(int w=-1;w<=1;++w){
                const int y=cy+(int)(sn*r+cs*w);
                if(y<WEATHER_HORIZON_Y)pixel(frame,cx+(int)(cs*r-sn*w),y,rgb(255,185,65));
            }
        }
    }
    if(v.moon_visible)moon(frame,&v);
    const int clouds=v.cloud_amount<0.1f?0:1+(int)(v.cloud_amount*6);
    for(int i=0;i<clouds;++i){
        double pos=fmod(i*103+tick*v.cloud_speed,650);if(pos<0)pos+=650;
        const int x=(int)pos-80,y=65+(i%3)*47;
        const unsigned shade=v.daylight?(v.rain?100:170):(v.rain?48:68);
        const uint16_t color=rgb(shade,shade+8,shade+18);
        disc(frame,x,y,35,14,480,color);disc(frame,x-19,y-7,18,15,480,color);disc(frame,x+4,y-16,24,23,480,color);disc(frame,x+28,y-4,22,17,480,color);
    }
}
void weather_render_clock(uint16_t *frame,const WeatherSnapshot *s,int64_t now)
{
    if(!s->valid&&!s->location.timezone[0])return;
    char date[64],clock[64];weather_clock(now,s->location.utc_offset,date,sizeof date,clock,sizeof clock);
    water_text_draw(frame,16,11,156,date,16,0xbdf7);
    water_text_draw(frame,16,31,156,clock,17,0xffff);
}
void weather_render_info(uint16_t *frame,const WeatherSnapshot *s)
{
    char conditions[80],wind[64],location[200];
    if(s->valid&&s->temperature_valid)snprintf(conditions,sizeof conditions,"%s  %.1f℃",weather_condition(s->code),s->temperature_c);
    else snprintf(conditions,sizeof conditions,"%s",s->valid?weather_condition(s->code):"날씨 확인 중");
    if(s->valid)snprintf(wind,sizeof wind,"%.1f m/s %s",s->wind_speed,s->wind_speed<0.1f?"무풍":weather_wind_name(s->wind_direction));
    else snprintf(wind,sizeof wind,"풍속 / 풍향 --");
    snprintf(location,sizeof location,"%s %s",s->location.area,s->location.name);
    water_text_draw_right(frame,480-16,11,194,conditions,16,0xffff);
    water_text_draw_right(frame,480-16,31,194,wind,15,0xbdf7);
    water_text_draw_right(frame,480-16,50,194,location,15,0xbdf7);
}
