#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include "weather_map_platform.h"
#include <stdlib.h>
#include <string.h>
#ifndef WEATHER_MAP_CACHE_PATH
#define WEATHER_MAP_CACHE_PATH "weather-map-cache"
#endif

bool weather_map_platform_init(void)
{
    static bool ready;
    if(ready)return true;
    if(!CreateDirectoryA(WEATHER_MAP_CACHE_PATH,NULL)&&GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    ready=weather_map_cache_init(WEATHER_MAP_CACHE_PATH);return ready;
}
unsigned char *weather_map_platform_http(const char *url,size_t *size)
{
    if(size)*size=0;
    if(!url||!size||strncmp(url,"https://",8)||!weather_map_cache_can_write())return NULL;
    wchar_t wide[2048],host[256],path[1800],agent[192];
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url,-1,wide,2048)||
       !MultiByteToWideChar(CP_UTF8,0,WEATHER_MAP_USER_AGENT,-1,agent,192))return NULL;
    URL_COMPONENTS parts={.dwStructSize=sizeof parts,.lpszHostName=host,.dwHostNameLength=256,
        .lpszUrlPath=path,.dwUrlPathLength=1800};
    if(!WinHttpCrackUrl(wide,0,0,&parts)||parts.nScheme!=INTERNET_SCHEME_HTTPS)return NULL;
    HINTERNET session=WinHttpOpen(agent,WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,NULL,NULL,0);
    HINTERNET connection=NULL,request=NULL;unsigned char *body=NULL;bool ok=false;size_t used=0;
    if(!session)goto done;
    if(!WinHttpSetTimeouts(session,2000,2000,2000,2000))goto done;
    connection=WinHttpConnect(session,host,parts.nPort,0);if(!connection)goto done;
    request=WinHttpOpenRequest(connection,L"GET",path,NULL,NULL,NULL,WINHTTP_FLAG_SECURE);if(!request)goto done;
    /* No redirects: a provider must not silently downgrade HTTPS or change cache policy. */
    DWORD redirect=WINHTTP_OPTION_REDIRECT_POLICY_NEVER,retries=1;
    if(!WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&redirect,sizeof redirect)||
       !WinHttpSetOption(request,WINHTTP_OPTION_CONNECT_RETRIES,&retries,sizeof retries))goto done;
    const ULONGLONG started=GetTickCount64();
    if(!WinHttpSendRequest(request,NULL,0,NULL,0,0,0)||!WinHttpReceiveResponse(request,NULL))goto done;
    DWORD status=0,length=sizeof status;
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&status,&length,NULL)||status!=200)goto done;
    DWORD expected=0;length=sizeof expected;
    const bool has_length=WinHttpQueryHeaders(request,WINHTTP_QUERY_CONTENT_LENGTH|WINHTTP_QUERY_FLAG_NUMBER,NULL,&expected,&length,NULL)!=0;
    if(has_length&&(!expected||expected>WEATHER_MAP_PNG_MAX_BYTES))goto done;
    body=malloc(WEATHER_MAP_PNG_MAX_BYTES+1);if(!body)goto done;
    while(GetTickCount64()-started<10000){
        DWORD got=0;
        DWORD amount=(DWORD)(WEATHER_MAP_PNG_MAX_BYTES+1-used);if(amount>8192)amount=8192;
        if(!WinHttpReadData(request,body+used,amount,&got))goto done;
        if(!got){ok=used>0&&(!has_length||used==expected);break;}
        used+=got;if(used>WEATHER_MAP_PNG_MAX_BYTES)goto done;
    }
done:
    if(request)WinHttpCloseHandle(request);
    if(connection)WinHttpCloseHandle(connection);
    if(session)WinHttpCloseHandle(session);
    if(!ok){free(body);return NULL;}
    *size=used;return body;
}
