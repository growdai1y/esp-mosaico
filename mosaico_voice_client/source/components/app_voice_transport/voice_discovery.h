#pragma once
#include "mdns.h"
#include "voice_home.h"
typedef struct {
    mdns_search_once_t *search;
    unsigned generation;
    int64_t next_query;
    bool ready;
} voice_discovery_t;
/* Single worker owner. Poll without waiting; caller invalidates results with
   its connection generation and applies a returned URL after comparing it. */
bool voice_discovery_poll(voice_discovery_t *d, bool enabled, bool active, bool connected,
                          unsigned generation, int64_t now, char *url, size_t size);
/* Reject duplicate required TXT keys and embedded NUL/trailing bytes. */
static inline const char *voice_discovery_txt(const mdns_result_t *r, const char *key)
{
    const char *found = NULL;
    for (size_t i = 0; i < r->txt_count; ++i) {
        if (!r->txt[i].key || strcmp(r->txt[i].key, key)) continue;
        if (found || !r->txt[i].value || !r->txt_value_len || strlen(r->txt[i].value) != r->txt_value_len[i]) return NULL;
        found = r->txt[i].value;
    }
    return found;
}
static inline bool voice_discovery_url(const mdns_result_t *r, char *url, size_t size)
{
    if (!r || (r->txt_count && !r->txt)) return false;
    voice_home_profile_t profile = {.version=voice_discovery_txt(r,"version"), .path=voice_discovery_txt(r,"path"),
        .auth=voice_discovery_txt(r,"auth"), .mode=voice_discovery_txt(r,"mode"), .transport=voice_discovery_txt(r,"transport")};
    for (mdns_ip_addr_t *ip = r->addr; ip; ip = ip->next) {
        if (ip->addr.type != ESP_IPADDR_TYPE_V4) continue;
        const unsigned char *v4 = (const unsigned char *)&ip->addr.u_addr.ip4.addr;
        if (voice_home_url(&profile,v4[0],v4[1],v4[2],v4[3],r->port,url,size)) return true;
    }
    return false;
}
