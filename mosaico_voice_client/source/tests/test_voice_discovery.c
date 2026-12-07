#include <assert.h>
#include <string.h>
#include "voice_discovery.h"
struct mdns_search_once_s { int unused; };
static struct mdns_search_once_s search;
static bool done;
static unsigned queries, deletes, frees;
static mdns_result_t *answer;
esp_err_t mdns_init(void) { return ESP_OK; }
mdns_search_once_t *mdns_query_async_new(const char *name,const char *service,const char *proto,uint16_t type,uint32_t timeout,size_t limit,void *notify)
{ assert(!name && !strcmp(service,"_mosaico-voice") && !strcmp(proto,"_tcp") && type==12 && timeout==2000 && limit==4 && !notify); queries++; return &search; }
bool mdns_query_async_get_results(mdns_search_once_t *s,uint32_t timeout,mdns_result_t **out,uint8_t *count)
{ assert(s==&search && !timeout && !count); if(!done)return false; *out=answer; return true; }
esp_err_t mdns_query_async_delete(mdns_search_once_t *s) { assert(s==&search); deletes++; return ESP_OK; }
void mdns_query_results_free(mdns_result_t *r) { assert(r==answer); frees++; }
int main(void)
{
    mdns_txt_item_t txt[] = {{"version","1"},{"path","/v1/device"},{"auth","none"},{"mode","home"},{"transport","ws"},{"auth","bearer"}};
    uint8_t lengths[] = {1,10,4,4,2,6};
    /* IPv4 bytes are network order, independently of host CPU endianness. */
    mdns_ip_addr_t ip = {.addr={.type=ESP_IPADDR_TYPE_V4}};
    unsigned char raw[] = {172,30,1,95}; memcpy(&ip.addr.u_addr.ip4.addr,raw,4);
    mdns_result_t r = {.port=9001,.txt=txt,.txt_value_len=lengths,.txt_count=5,.addr=&ip};
    char url[96];
    assert(voice_discovery_url(&r,url,sizeof(url)));
    assert(!strcmp(url,"ws://172.30.1.95:9001/v1/device"));
    r.txt_count=6; assert(!voice_discovery_url(&r,url,sizeof(url)));
    r.txt_count=5; lengths[2]=5; assert(!voice_discovery_url(&r,url,sizeof(url)));
    lengths[2]=4; r.txt_count=4; assert(!voice_discovery_url(&r,url,sizeof(url)));
    r.txt_count=5; ip.addr.type=6; assert(!voice_discovery_url(&r,url,sizeof(url)));
    ip.addr.type=0; raw[0]=8; memcpy(&ip.addr.u_addr.ip4.addr,raw,4); assert(!voice_discovery_url(&r,url,sizeof(url)));
    raw[0]=172; memcpy(&ip.addr.u_addr.ip4.addr,raw,4);
    answer=&r;
    voice_discovery_t discovery={0};
    assert(!voice_discovery_poll(&discovery,false,false,false,1,0,url,sizeof(url)) && !queries);
    assert(!voice_discovery_poll(&discovery,true,false,false,1,0,url,sizeof(url)) && queries==1);
    assert(!voice_discovery_poll(&discovery,true,false,false,1,1000,url,sizeof(url)) && !deletes);
    done=true;
    /* A network/client replacement invalidates the in-flight result. */
    assert(!voice_discovery_poll(&discovery,true,false,false,2,2000000,url,sizeof(url)) && deletes==1 && frees==1);
    assert(!voice_discovery_poll(&discovery,true,false,false,2,4999999,url,sizeof(url)) && queries==1);
    assert(!voice_discovery_poll(&discovery,true,false,false,2,5000000,url,sizeof(url)) && queries==2);
    assert(voice_discovery_poll(&discovery,true,false,false,2,7000000,url,sizeof(url)));
    assert(!strcmp(url,"ws://172.30.1.95:9001/v1/device"));
    assert(deletes==2 && frees==2);
    /* Capture/inference/playback cannot be displaced by background discovery. */
    assert(!voice_discovery_poll(&discovery,true,true,true,2,30000000,url,sizeof(url)) && queries==2);
    assert(!voice_discovery_poll(&discovery,true,false,true,2,30000000,url,sizeof(url)) && queries==3);
    assert(voice_discovery_poll(&discovery,true,false,true,2,32000000,url,sizeof(url)));
    assert(!voice_discovery_poll(&discovery,true,false,true,2,46999999,url,sizeof(url)) && queries==3);
    assert(!voice_discovery_poll(&discovery,true,false,true,2,47000000,url,sizeof(url)) && queries==4);
    assert(!voice_discovery_poll(&discovery,false,false,true,2,49000000,url,sizeof(url)) && deletes==4 && frees==4);
    return 0;
}
