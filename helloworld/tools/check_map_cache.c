#include "weather_map_platform.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#include <sys/utime.h>
#define make_dir(p) _mkdir(p)
#define touch_time _utime
#define time_buffer _utimbuf
#else
#include <sys/stat.h>
#include <utime.h>
#define make_dir(p) mkdir(p,0700)
#define touch_time utime
#define time_buffer utimbuf
#endif
static void test_setup(void)
{
#ifdef _WIN32
    _set_abort_behavior(0,_WRITE_ABORT_MSG|_CALL_REPORTFAULT);
    _set_error_mode(_OUT_TO_STDERR);
#endif
}
#ifndef WEATHER_MAP_CACHE_PATH
#define WEATHER_MAP_CACHE_PATH "map-cache-check"
#endif
static void path_for(char *out, int x)
{ snprintf(out,512,"%s/8_%d_0.tile",WEATHER_MAP_CACHE_PATH,x); }
#ifdef WEATHER_MAP_HTTP_CHECK
int main(int argc,char **argv)
{
    test_setup();
    assert(weather_map_platform_init());
    assert(weather_map_platform_init());
    size_t size=123;
    assert(!weather_map_platform_http("http://tile.openstreetmap.org/0/0/0.png",&size)&&size==0);
    assert(!weather_map_platform_http(NULL,&size)&&size==0);
    assert(!weather_map_platform_http("https://tile.openstreetmap.org/0/0/0.png",NULL));
    if(argc>1){
        unsigned char *png=weather_map_platform_http(argv[1],&size);
        assert(png&&size>=8&&size<=WEATHER_MAP_PNG_MAX_BYTES&&!memcmp(png,"\x89PNG\r\n\x1a\n",8));
        printf("downloaded %zu PNG bytes\n",size);free(png);
    }
    puts("map HTTP checks passed");return 0;
}
#else
int main(void)
{
    test_setup();
    char path[512];
    make_dir(WEATHER_MAP_CACHE_PATH);
    for(int x=0;x<256;x++){path_for(path,x);remove(path);}
    assert(weather_map_cache_init(WEATHER_MAP_CACHE_PATH));
    assert(weather_map_cache_init(WEATHER_MAP_CACHE_PATH));
    size_t size=123;
    assert(!weather_map_cache_read(8,0,0,&size)&&size==0);
    const unsigned char bytes[]={0,1,0,255,7};
    assert(weather_map_cache_write(8,0,0,bytes,sizeof bytes));
    unsigned char *loaded=weather_map_cache_read(8,0,0,&size);
    assert(loaded&&size==sizeof bytes&&!memcmp(loaded,bytes,size));free(loaded);
    assert(!weather_map_cache_write(8,-1,0,bytes,sizeof bytes));
    assert(!weather_map_cache_write(8,256,0,bytes,sizeof bytes));
    assert(!weather_map_cache_write(8,0,0,bytes,0));
    assert(!weather_map_cache_write(8,0,0,bytes,WEATHER_MAP_PNG_MAX_BYTES+1));
    /* Truncated and corrupt cache entries must never be returned as valid data. */
    path_for(path,0);FILE *f=fopen(path,"wb");assert(f);fwrite("bad",1,3,f);fclose(f);
    size=123;assert(!weather_map_cache_read(8,0,0,&size)&&size==0);
    assert(weather_map_cache_write(8,0,0,bytes,sizeof bytes));
    f=fopen(path,"r+b");assert(f);fseek(f,-1,SEEK_END);fputc(99,f);fclose(f);
    assert(!weather_map_cache_read(8,0,0,&size));
    /* Fill the real cache with recent tiles; retaining them takes priority over downloads. */
    unsigned char *tile=malloc(WEATHER_MAP_PNG_MAX_BYTES);assert(tile);
    memset(tile,42,WEATHER_MAP_PNG_MAX_BYTES);
    int count=0;
    while(weather_map_cache_can_write()&&count<256){
        assert(weather_map_cache_write(8,count++,0,tile,WEATHER_MAP_PNG_MAX_BYTES));
    }
    assert(count>0&&count<256&&!weather_map_cache_can_write());
    assert(!weather_map_cache_write(8,count,0,bytes,sizeof bytes));
    path_for(path,count-1);f=fopen(path,"wb");assert(f);fwrite("bad",1,3,f);fclose(f);
    assert(weather_map_cache_can_write());
    assert(weather_map_cache_write(8,count-1,0,tile,WEATHER_MAP_PNG_MAX_BYTES));
    assert(!weather_map_cache_can_write());
    loaded=weather_map_cache_read(8,0,0,&size);
    assert(loaded&&size==WEATHER_MAP_PNG_MAX_BYTES&&loaded[size-1]==42);free(loaded);
    /* Expired files may be reclaimed, while a newer tile must remain readable. */
    struct time_buffer old;old.actime=old.modtime=time(NULL)-8*24*60*60;
    for(int x=1;x<count;x++){path_for(path,x);assert(touch_time(path,&old)==0);}
    if(count==1){path_for(path,0);assert(touch_time(path,&old)==0);}
    assert(weather_map_cache_can_write());
    if(count>1){loaded=weather_map_cache_read(8,0,0,&size);assert(loaded);free(loaded);}
    assert(weather_map_cache_write(8,count,0,bytes,sizeof bytes));
    path_for(path,count);assert(touch_time(path,&old)==0);
    size=123;assert(!weather_map_cache_read(8,count,0,&size)&&size==0);
    free(tile);
    for(int x=0;x<256;x++){path_for(path,x);remove(path);}
    puts("map cache checks passed");return 0;
}
#endif
