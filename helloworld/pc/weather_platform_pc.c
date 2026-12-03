#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include "weather_platform.h"
#include <stdlib.h>
#include <stdio.h>
#include <time.h>
static CRITICAL_SECTION mutex;
static HANDLE thread,stop_event;
static void (*iteration)(void);
static DWORD WINAPI work(LPVOID unused)
{
    (void)unused;
    do{iteration();}while(WaitForSingleObject(stop_event,200)==WAIT_TIMEOUT);
    return 0;
}
bool weather_platform_init(void){InitializeCriticalSection(&mutex);return true;}
bool weather_platform_start(void (*step)(void))
{
    iteration=step;stop_event=CreateEventW(NULL,TRUE,FALSE,NULL);
    if(!stop_event)return false;
    thread=CreateThread(NULL,0,work,NULL,0,NULL);return thread!=NULL;
}
void weather_platform_stop(void)
{
    if(stop_event)SetEvent(stop_event);
    if(thread){WaitForSingleObject(thread,INFINITE);CloseHandle(thread);thread=NULL;}
    if(stop_event){CloseHandle(stop_event);stop_event=NULL;}
    DeleteCriticalSection(&mutex);
}
void weather_platform_lock(void){EnterCriticalSection(&mutex);}
void weather_platform_unlock(void){LeaveCriticalSection(&mutex);}
int64_t weather_platform_now(void){return (int64_t)time(NULL);}
bool weather_platform_online(void){return true;}
unsigned weather_platform_connection_revision(void){return 0;}
const char *weather_platform_connection(void){return "날씨 연결 실패 / 다시 시도 중";}
char *weather_platform_http(const char *url)
{
    wchar_t wide[2048],host[256],path[1800];
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,url,-1,wide,2048))return NULL;
    URL_COMPONENTS parts={.dwStructSize=sizeof parts,.lpszHostName=host,.dwHostNameLength=256,.lpszUrlPath=path,.dwUrlPathLength=1800};
    if(!WinHttpCrackUrl(wide,0,0,&parts)||parts.nScheme!=INTERNET_SCHEME_HTTPS)return NULL;
    HINTERNET session=WinHttpOpen(L"Mosaico-Weather/1.0 (+https://github.com/growdai1y/esp-mosaico)",WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,NULL,NULL,0);
    HINTERNET connection=NULL,request=NULL;char *body=NULL;bool ok=false;size_t used=0;
    if(!session)goto done;
    WinHttpSetTimeouts(session,5000,5000,5000,5000);
    connection=WinHttpConnect(session,host,parts.nPort,0);if(!connection)goto done;
    request=WinHttpOpenRequest(connection,L"GET",path,NULL,NULL,NULL,WINHTTP_FLAG_SECURE);if(!request)goto done;
    if(!WinHttpSendRequest(request,NULL,0,NULL,0,0,0)||!WinHttpReceiveResponse(request,NULL))goto done;
    DWORD status=0,size=sizeof status;
    if(!WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&status,&size,NULL)||status!=200)goto done;
    body=malloc(65536);if(!body)goto done;
    const ULONGLONG started=GetTickCount64();
    while(GetTickCount64()-started<15000&&WaitForSingleObject(stop_event,0)==WAIT_TIMEOUT){
        DWORD got=0;if(!WinHttpReadData(request,body+used,(DWORD)(65535-used),&got))goto done;
        if(!got){body[used]=0;ok=true;break;}
        used+=got;if(used>=65535)goto done;
    }
done:
    if(request)WinHttpCloseHandle(request);if(connection)WinHttpCloseHandle(connection);if(session)WinHttpCloseHandle(session);
    if(!ok){free(body);body=NULL;}return body;
}
bool weather_platform_load(WeatherLocation *location)
{
    FILE *f=fopen(WEATHER_LOCATION_PATH,"rb");if(!f)return false;
    unsigned magic=0;const bool ok=fread(&magic,1,sizeof magic,f)==sizeof magic&&magic==0x57544831&&fread(location,1,sizeof *location,f)==sizeof *location;
    fclose(f);return ok&&weather_location_valid(location);
}
bool weather_platform_save(const WeatherLocation *location)
{
    FILE *f=fopen(WEATHER_LOCATION_PATH ".tmp","wb");if(!f)return false;
    const unsigned magic=0x57544831;bool ok=fwrite(&magic,1,sizeof magic,f)==sizeof magic&&fwrite(location,1,sizeof *location,f)==sizeof *location;
    if(fclose(f)!=0)ok=false;
    return ok&&MoveFileExA(WEATHER_LOCATION_PATH ".tmp",WEATHER_LOCATION_PATH,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH);
}
