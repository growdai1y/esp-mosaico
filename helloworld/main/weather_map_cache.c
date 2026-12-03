#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "weather_map_platform.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#endif

static char root[384];
static bool ready;
enum { HEADER_SIZE=16 };
static bool key_valid(int z,int x,int y)
{return z>=0&&z<=20&&x>=0&&y>=0&&x<(1<<z)&&y<(1<<z);}
static bool tile_path(char *out,size_t capacity,int z,int x,int y)
{
    if(!ready||!key_valid(z,x,y))return false;
    const int n=snprintf(out,capacity,"%s/%d_%d_%d.tile",root,z,x,y);
    return n>0&&(size_t)n<capacity;
}
static uint32_t checksum(const unsigned char *data,size_t size)
{
    uint32_t hash=2166136261u;
    for(size_t i=0;i<size;i++)hash=(hash^data[i])*16777619u;
    return hash;
}
static void put32(unsigned char *p,uint32_t v)
{for(int i=0;i<4;i++)p[i]=(unsigned char)(v>>(8*i));}
static uint32_t get32(const unsigned char *p)
{return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
static bool expired(const struct stat *info)
{
    const time_t now=time(NULL);
    /* With no synchronized clock, retain all files and forbid new downloads. */
    return now>=1577836800&&info->st_mtime>=1577836800&&
        info->st_mtime<=now-WEATHER_MAP_CACHE_RETENTION_SECONDS;
}
bool weather_map_cache_init(const char *path)
{
    if(!path||!path[0]||strlen(path)>=sizeof root)return false;
    if(ready)return strcmp(root,path)==0;
#ifdef _WIN32
    struct stat info;
    if(stat(path,&info)!=0||!(info.st_mode&S_IFDIR))return false;
#else
    /* SPIFFS has a virtual mount directory, with no stat-able root inode. */
    DIR *directory=opendir(path);if(!directory)return false;
    closedir(directory);
#endif
    strcpy(root,path);ready=true;return true;
}
unsigned char *weather_map_cache_read(int z,int x,int y,size_t *size)
{
    if(size)*size=0;
    char path[448];struct stat info;
    if(!size||!tile_path(path,sizeof path,z,x,y)||stat(path,&info)!=0)return NULL;
    if(expired(&info)){remove(path);return NULL;}
    FILE *file=fopen(path,"rb");if(!file)return NULL;
    unsigned char header[HEADER_SIZE],*data=NULL;bool ok=false;
    if(fread(header,1,sizeof header,file)!=sizeof header||memcmp(header,"MAP1",4))goto done;
    const uint32_t length=get32(header+4);
    if(!length||length>WEATHER_MAP_PNG_MAX_BYTES||get32(header+12)!=0||
       info.st_size!=(long)(HEADER_SIZE+length))goto done;
    data=malloc(length);if(!data)goto done;
    if(fread(data,1,length,file)!=length||fgetc(file)!=EOF||ferror(file)||
       checksum(data,length)!=get32(header+8))goto done;
    *size=length;ok=true;
done:
    fclose(file);
    if(!ok){free(data);data=NULL;remove(path);}
    return data;
}
static bool count_entry(const char *name,size_t *used)
{
    int z,x,y,n=0;
    if(sscanf(name,"%d_%d_%d.tile%n",&z,&x,&y,&n)!=3||!n||!key_valid(z,x,y))return true;
    char path[448];struct stat info;
    if(!tile_path(path,sizeof path,z,x,y))return false;
    if(!strcmp(name+n,".tmp")){
        char temporary[456];snprintf(temporary,sizeof temporary,"%s.tmp",path);
        return remove(temporary)==0;
    }
    if(name[n])return true;
    if(stat(path,&info)!=0)return false;
    if(expired(&info)&&remove(path)==0)return true;
    FILE *file=fopen(path,"rb");if(!file)return false;
    unsigned char header[HEADER_SIZE];
    bool valid=fread(header,1,sizeof header,file)==sizeof header&&!memcmp(header,"MAP1",4);
    fclose(file);
    if(valid){const uint32_t length=get32(header+4);
        valid=length>0&&length<=WEATHER_MAP_PNG_MAX_BYTES&&get32(header+12)==0&&
            info.st_size==(long)(HEADER_SIZE+length);}
    if(!valid&&remove(path)==0)return true;
    if(info.st_size<0||(size_t)info.st_size>SIZE_MAX-*used)return false;
    *used+=(size_t)info.st_size;return true;
}
bool weather_map_cache_can_write(void)
{
    if(!ready||time(NULL)<1577836800)return false;
    size_t used=0;bool ok=true;
#ifdef _WIN32
    char pattern[448];snprintf(pattern,sizeof pattern,"%s/*",root);
    WIN32_FIND_DATAA entry;HANDLE search=FindFirstFileA(pattern,&entry);
    if(search==INVALID_HANDLE_VALUE)return false;
    do{if(!(entry.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)&&!count_entry(entry.cFileName,&used))ok=false;}
    while(FindNextFileA(search,&entry));
    if(GetLastError()!=ERROR_NO_MORE_FILES)ok=false;
    FindClose(search);
#else
    DIR *directory=opendir(root);if(!directory)return false;
    struct dirent *entry;
    while((entry=readdir(directory))!=NULL)if(!count_entry(entry->d_name,&used))ok=false;
    closedir(directory);
#endif
    const size_t reserve=WEATHER_MAP_PNG_MAX_BYTES+HEADER_SIZE;
    return ok&&used<=WEATHER_MAP_CACHE_CAPACITY&&reserve<=WEATHER_MAP_CACHE_CAPACITY-used;
}
bool weather_map_cache_write(int z,int x,int y,const unsigned char *data,size_t size)
{
    char path[448],temporary[456];
    if(!data||!size||size>WEATHER_MAP_PNG_MAX_BYTES||!tile_path(path,sizeof path,z,x,y))return false;
    size_t old_size;unsigned char *old=weather_map_cache_read(z,x,y,&old_size);
    if(old){free(old);return true;}
    if(!weather_map_cache_can_write())return false;
    snprintf(temporary,sizeof temporary,"%s.tmp",path);
    FILE *file=fopen(temporary,"wb");if(!file)return false;
    unsigned char header[HEADER_SIZE]={0};memcpy(header,"MAP1",4);
    put32(header+4,(uint32_t)size);put32(header+8,checksum(data,size));
    bool ok=fwrite(header,1,sizeof header,file)==sizeof header&&fwrite(data,1,size,file)==size;
    if(fclose(file)!=0)ok=false;
    if(ok)ok=rename(temporary,path)==0;
    if(!ok)remove(temporary);
    return ok;
}
