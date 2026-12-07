#include <assert.h>
#include <string.h>
#include "voice_home.h"
int main(void)
{
    char url[128];
    voice_home_profile_t p = {.version="1", .path="/v1/device", .auth="none", .mode="home", .transport="ws"};
    assert(voice_home_url(&p, 172,30,1,95,8765,url,sizeof(url)));
    assert(!strcmp(url,"ws://172.30.1.95:8765/v1/device"));
    assert(voice_home_url(&p,10,0,0,1,1,url,sizeof(url)));
    assert(voice_home_url(&p,192,168,255,1,65535,url,sizeof(url)));
    assert(!voice_home_url(&p,172,32,1,1,8765,url,sizeof(url)));
    assert(!voice_home_url(&p,172,15,1,1,8765,url,sizeof(url)));
    assert(!voice_home_url(&p,127,0,0,1,8765,url,sizeof(url)));
    assert(!voice_home_url(&p,8,8,8,8,8765,url,sizeof(url)));
    assert(!voice_home_url(&p,192,168,0,1,0,url,sizeof(url)));
    assert(!voice_home_url(&p,10,0,0,1,8765,url,8));
    p.auth="bearer"; assert(!voice_home_url(&p,10,0,0,1,8765,url,sizeof(url)));
    p.auth="none"; p.path="/v1/device?token=x"; assert(!voice_home_url(&p,10,0,0,1,8765,url,sizeof(url)));
    p.path="/v1/device"; p.version=NULL; assert(!voice_home_url(&p,10,0,0,1,8765,url,sizeof(url)));
    p.version="1"; p.transport="wss"; assert(!voice_home_url(&p,10,0,0,1,8765,url,sizeof(url)));
    p.transport="ws"; p.mode="public"; assert(!voice_home_url(&p,10,0,0,1,8765,url,sizeof(url)));
    return 0;
}
