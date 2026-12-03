#include "weather_map_service.h"
#include "weather_map_platform.h"
#include "weather_platform.h"
#include "lodepng.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef WEATHER_MAP_TILE_URL
#define WEATHER_MAP_TILE_URL "https://tile.openstreetmap.org/%d/%d/%d.png"
#endif
enum { TILE_SLOTS=9, FRAME_W=480, FRAME_H=480 };
typedef struct {
    int z,x,y;
    bool used,failed,full;
    int64_t retry;
    uint16_t *pixels;
} Tile;
static Tile tiles[TILE_SLOTS];
static unsigned generation,session_generation;
static bool active,platform_ready,have_view,storage_error;
static double view_x,view_y;
static int view_zoom;

static int wrapped(int x,int span){x%=span;return x<0?x+span:x;}
static void clear_tiles(void)
{
    for(int i=0;i<TILE_SLOTS;++i)free(tiles[i].pixels);
    memset(tiles,0,sizeof tiles);
}
void weather_map_service_open(const WeatherLocation *location)
{
    if(!location)return;
    weather_platform_lock();clear_tiles();++generation;++session_generation;
    active=true;have_view=false;storage_error=false;weather_platform_unlock();
    WeatherMap map;weather_map_init(&map,location->latitude,location->longitude);weather_map_service_view(&map);
}
void weather_map_service_close(void)
{
    weather_platform_lock();active=false;have_view=false;++generation;clear_tiles();weather_platform_unlock();
}
void weather_map_service_view(const WeatherMap *map)
{
    if(!map||map->zoom<WEATHER_MAP_ZOOM_MIN||map->zoom>WEATHER_MAP_ZOOM_MAX||!isfinite(map->x)||!isfinite(map->y))return;
    weather_platform_lock();
    if(!active||(have_view&&view_x==map->x&&view_y==map->y&&view_zoom==map->zoom)){weather_platform_unlock();return;}
    ++generation;have_view=true;view_x=map->x;view_y=map->y;view_zoom=map->zoom;
    Tile next[TILE_SLOTS]={0};int count=0;
    const int span=1<<map->zoom;
    const int left=(int)floor(map->x-WEATHER_MAP_W/2),top=(int)floor(map->y-WEATHER_MAP_H/2);
    const int x0=(int)floor(left/256.0),x1=(int)floor((left+WEATHER_MAP_W-1)/256.0);
    const int y0=(int)floor(top/256.0),y1=(int)floor((top+WEATHER_MAP_H-1)/256.0);
    for(int y=y0;y<=y1;++y)for(int x=x0;x<=x1;++x){
        if(y<0||y>=span||count>=TILE_SLOTS)continue;
        Tile *t=&next[count++];t->used=true;t->z=map->zoom;t->x=wrapped(x,span);t->y=y;
        for(int i=0;i<TILE_SLOTS;++i)if(tiles[i].used&&tiles[i].z==t->z&&tiles[i].x==t->x&&tiles[i].y==t->y){
            *t=tiles[i];tiles[i].pixels=NULL;break;
        }
    }
    clear_tiles();memcpy(tiles,next,sizeof tiles);weather_platform_unlock();
}
static uint16_t *decode_tile(const unsigned char *png,size_t size)
{
    if(!png||size<33||size>WEATHER_MAP_PNG_MAX_BYTES)return NULL;
    LodePNGState decoder;lodepng_state_init(&decoder);
    decoder.decoder.zlibsettings.max_output_size=1048576;
    decoder.info_raw.colortype=LCT_RGB;decoder.info_raw.bitdepth=8;
    unsigned w=0,h=0;
    unsigned error=lodepng_inspect(&w,&h,&decoder,png,size);
    unsigned char *rgb=NULL;uint16_t *pixels=NULL;
    if(!error&&w==256&&h==256){
        error=lodepng_decode(&rgb,&w,&h,&decoder,png,size);
        if(!error&&w==256&&h==256){
            pixels=malloc(256u*256u*sizeof *pixels);
            if(pixels)for(size_t i=0;i<256u*256u;++i)
                pixels[i]=(uint16_t)(((rgb[3*i]&248u)<<8)|((rgb[3*i+1]&252u)<<3)|(rgb[3*i+2]>>3));
        }
    }
    free(rgb);lodepng_state_cleanup(&decoder);return pixels;
}
void weather_map_service_step(void)
{
    Tile request={0};unsigned selected_generation,selected_session;int slot=-1;bool network_allowed;
    const int64_t now=weather_platform_now();
    weather_platform_lock();
    if(active)for(int i=0;i<TILE_SLOTS;++i)if(tiles[i].used&&!tiles[i].pixels&&now>=tiles[i].retry){slot=i;request=tiles[i];break;}
    selected_generation=generation;selected_session=session_generation;network_allowed=!storage_error;weather_platform_unlock();
    if(slot<0)return;
    if(!platform_ready)platform_ready=weather_map_platform_init();
    bool full=false,downloaded=false;size_t size=0;unsigned char *png=NULL;uint16_t *pixels=NULL;
    if(platform_ready){
        png=weather_map_cache_read(request.z,request.x,request.y,&size);pixels=decode_tile(png,size);
        if(!pixels){
            free(png);png=NULL;
            full=!weather_map_cache_can_write();
            char url[256];const int length=snprintf(url,sizeof url,WEATHER_MAP_TILE_URL,request.z,request.x,request.y);
            if(network_allowed&&!full&&length>0&&(size_t)length<sizeof url&&strncmp(url,"https://",8)==0){
                png=weather_map_platform_http(url,&size);pixels=decode_tile(png,size);downloaded=pixels!=NULL;
            }
        }
    }
    /* Cache every valid download, including responses whose view was closed or
       moved while HTTP ran. Only pixel installation depends on the view. */
    const bool write_error=downloaded&&!weather_map_cache_write(request.z,request.x,request.y,png,size);
    if(write_error){free(pixels);pixels=NULL;}
    free(png);
    weather_platform_lock();
    if(write_error&&session_generation==selected_session)storage_error=true;
    if(active&&generation==selected_generation){
        tiles[slot].pixels=pixels;pixels=NULL;
        tiles[slot].failed=tiles[slot].pixels==NULL;tiles[slot].full=full;
        tiles[slot].retry=weather_platform_now()+5;
    }
    weather_platform_unlock();free(pixels);
}
void weather_map_service_render(const WeatherMap *map,uint16_t *frame)
{
    if(!map||!frame||map->zoom<WEATHER_MAP_ZOOM_MIN||map->zoom>WEATHER_MAP_ZOOM_MAX||!isfinite(map->x)||!isfinite(map->y))return;
    const int left=(int)floor(map->x-WEATHER_MAP_W/2),top=(int)floor(map->y-WEATHER_MAP_H/2),span=1<<map->zoom;
    weather_platform_lock();
    for(int dy=0;dy<WEATHER_MAP_H&&dy+WEATHER_MAP_Y<FRAME_H;++dy){
        const int wy=top+dy,ty=(int)floor(wy/256.0);
        int dx=0;
        while(dx<WEATHER_MAP_W&&dx+WEATHER_MAP_X<FRAME_W){
            const int wx=left+dx,tx=(int)floor(wx/256.0),sx=wx-tx*256,sy=wy-ty*256;
            int width=256-sx;if(width>WEATHER_MAP_W-dx)width=WEATHER_MAP_W-dx;
            const uint16_t *source=NULL;
            if(active&&ty>=0&&ty<span)for(int i=0;i<TILE_SLOTS;++i)
                if(tiles[i].used&&tiles[i].pixels&&tiles[i].z==map->zoom&&tiles[i].x==wrapped(tx,span)&&tiles[i].y==ty){source=tiles[i].pixels+sy*256+sx;break;}
            uint16_t *target=frame+(dy+WEATHER_MAP_Y)*FRAME_W+dx+WEATHER_MAP_X;
            if(source)memcpy(target,source,(size_t)width*sizeof *target);
            else for(int i=0;i<width;++i)target[i]=(((dx+i)/16+dy/16)&1)?0x2965:0x2104;
            dx+=width;
        }
    }
    weather_platform_unlock();
}
void weather_map_service_status(char *out,size_t size)
{
    if(!out||!size)return;
    weather_platform_lock();bool pending=false,failed=false,full=false;
    for(int i=0;i<TILE_SLOTS;++i)if(tiles[i].used){pending|=tiles[i].pixels==NULL;failed|=tiles[i].failed;full|=tiles[i].full;}
    snprintf(out,size,"%s",!active?"지도 닫힘":storage_error?"지도 캐시 저장 실패":full?"지도 캐시 가득 참":failed?"지도 로드 실패 / 재시도":pending?"지도 불러오는 중":"지도 로드 완료");
    weather_platform_unlock();
}
