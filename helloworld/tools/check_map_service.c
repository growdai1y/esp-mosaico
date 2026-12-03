#include "weather_map_service.h"
#include "weather_map_platform.h"
#include "lodepng.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char *fixture;
static size_t fixture_size;
static int calls,writes,locks;
static int64_t now=1796007600;
static bool writable=true,cache_hit,write_fail;
static enum { GOOD, BAD, TRUNCATED, TOO_LARGE, WRONG_DIMENSIONS, STALE } mode;
static WeatherMap map;
static uint16_t frame[480*480];
void weather_platform_lock(void){assert(!locks);++locks;}
void weather_platform_unlock(void){assert(locks==1);--locks;}
int64_t weather_platform_now(void){return now;}
bool weather_map_platform_init(void){assert(!locks);return true;}
bool weather_map_cache_can_write(void){assert(!locks);return writable;}
static unsigned char *copy_fixture(size_t *size)
{
    *size=fixture_size;unsigned char *p=malloc(*size);assert(p);memcpy(p,fixture,*size);return p;
}
unsigned char *weather_map_cache_read(int z,int x,int y,size_t *size)
{
    assert(!locks&&z==3&&x>=0&&x<8&&y>=0&&y<8);
    *size=0;return cache_hit?copy_fixture(size):NULL;
}
bool weather_map_cache_write(int z,int x,int y,const unsigned char *data,size_t size)
{
    assert(!locks&&z==3&&x>=0&&x<8&&y>=0&&y<8&&data&&size==fixture_size);
    ++writes;return !write_fail;
}
static void open_map(void)
{
    WeatherLocation location={.latitude=0,.longitude=0};
    weather_map_service_close();weather_map_service_open(&location);
    weather_map_init(&map,0,0);map.zoom=3;map.x=map.y=1152;
    weather_map_service_view(&map);
}
unsigned char *weather_map_platform_http(const char *url,size_t *size)
{
    assert(!locks&&strstr(url,"https://")==url);++calls;
    if(mode==STALE){open_map();map.x=map.y=400;weather_map_service_view(&map);}
    unsigned char *p=copy_fixture(size);
    if(mode==BAD)memset(p,0,*size);
    if(mode==TRUNCATED)*size=40;
    if(mode==TOO_LARGE){free(p);*size=WEATHER_MAP_PNG_MAX_BYTES+1;p=calloc(*size,1);}
    if(mode==WRONG_DIMENSIONS){p[19]=1;lodepng_chunk_generate_crc(p+8);}
    return p;
}
static void render(void)
{
    for(size_t i=0;i<480*480;++i)frame[i]=0x1234;
    weather_map_service_render(&map,frame);
    assert(frame[0]==0x1234&&frame[WEATHER_MAP_Y*480+WEATHER_MAP_X-1]==0x1234);
    assert(frame[(WEATHER_MAP_Y+WEATHER_MAP_H)*480+WEATHER_MAP_X]==0x1234);
}
int main(int argc,char **argv)
{
#ifdef _WIN32
    _set_error_mode(_OUT_TO_STDERR);
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
#endif
    const char *path=argc>1?argv[1]:"helloworld/tools/fixtures/map-tile.png";
    FILE *f=fopen(path,"rb");assert(f);fseek(f,0,SEEK_END);fixture_size=(size_t)ftell(f);rewind(f);
    fixture=malloc(fixture_size);assert(fixture&&fread(fixture,1,fixture_size,f)==fixture_size);fclose(f);
    open_map();render();assert(frame[WEATHER_MAP_Y*480+WEATHER_MAP_X]!=0xf800);
    assert(calls==0);for(int i=0;i<9;++i)weather_map_service_step();
    render();
    for(int y=WEATHER_MAP_Y;y<WEATHER_MAP_Y+WEATHER_MAP_H;++y)
        for(int x=WEATHER_MAP_X;x<WEATHER_MAP_X+WEATHER_MAP_W;++x)assert(frame[y*480+x]==0xf800);
    assert(calls==9&&writes==9);
    char status[96];weather_map_service_status(status,sizeof status);assert(strstr(status,"완료"));
    ++map.x;weather_map_service_view(&map);weather_map_service_step();assert(calls==9); /* reuse visible tiles */
    for(int bad=BAD;bad<=WRONG_DIMENSIONS;++bad){
        mode=bad;open_map();const int previous=calls;
        weather_map_service_step();render();assert(frame[WEATHER_MAP_Y*480+WEATHER_MAP_X]!=0xf800);
        weather_map_service_status(status,sizeof status);assert(strstr(status,"실패"));
        /* Each failed visible tile retries only after its own delay. */
        for(int i=0;i<8;++i)weather_map_service_step();assert(calls==previous+9);
        now+=4;weather_map_service_step();assert(calls==previous+9);
        ++now;weather_map_service_step();assert(calls==previous+10);
    }
    mode=GOOD;writable=false;open_map();const int previous=calls;
    weather_map_service_step();assert(calls==previous);weather_map_service_status(status,sizeof status);assert(strstr(status,"캐시"));
    cache_hit=true;open_map();for(int i=0;i<9;++i)weather_map_service_step();render();
    assert(frame[WEATHER_MAP_Y*480+WEATHER_MAP_X]==0xf800&&calls==previous);
    cache_hit=false;writable=true;mode=STALE;open_map();const int before_stale=writes;
    weather_map_service_step();render();assert(writes==before_stale+1); /* Download remains reusable even after navigation. */
    for(int y=WEATHER_MAP_Y;y<WEATHER_MAP_Y+WEATHER_MAP_H;++y)
        for(int x=WEATHER_MAP_X;x<WEATHER_MAP_X+WEATHER_MAP_W;++x)assert(frame[y*480+x]!=0xf800);
    mode=GOOD;write_fail=true;open_map();weather_map_service_step();const int after_write_failure=calls;
    weather_map_service_step();assert(calls==after_write_failure); /* Storage failure inhibits the entire session. */
    weather_map_service_status(status,sizeof status);assert(strcmp(status,"지도 캐시 저장 실패")==0);
    render();assert(frame[WEATHER_MAP_Y*480+WEATHER_MAP_X]!=0xf800);
    ++map.x;weather_map_service_view(&map);now+=10;weather_map_service_step();assert(calls==after_write_failure);
    cache_hit=true;now+=5;for(int i=0;i<9;++i)weather_map_service_step();render();
    assert(frame[WEATHER_MAP_Y*480+WEATHER_MAP_X]==0xf800&&calls==after_write_failure); /* Existing cache remains usable. */
    cache_hit=false;write_fail=false;open_map();weather_map_service_step();assert(calls==after_write_failure+1);
    weather_map_service_close();const int closed=calls;weather_map_service_step();assert(calls==closed);
    free(fixture);puts("PASS: visible tiles, clipped RGB565 render, reuse, bounded PNG decode, delayed retry, cache-full and stale response rejection");return 0;
}
