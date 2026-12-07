// SPDX-License-Identifier: Apache-2.0
#include "voice_discovery.h"
bool voice_discovery_poll(voice_discovery_t *d, bool enabled, bool active, bool connected,
                          unsigned generation, int64_t now, char *url, size_t size)
{
    if (d->search) {
        mdns_result_t *results = NULL;
        if (!mdns_query_async_get_results(d->search, 0, &results, NULL)) return false;
        bool found = false;
        if (enabled && !active && d->generation == generation) {
            for (mdns_result_t *r = results; r; r = r->next) {
                if (voice_discovery_url(r,url,size)) { found = true; break; }
            }
        }
        mdns_query_results_free(results);
        mdns_query_async_delete(d->search); d->search = NULL;
        d->next_query = now + (connected ? 15000000 : 3000000);
        return found;
    }
    if (!enabled || active || now < d->next_query) return false;
    if (!d->ready) {
        if (mdns_init() != ESP_OK) { d->next_query = now + 3000000; return false; }
        d->ready = true;
    }
    d->search = mdns_query_async_new(NULL,"_mosaico-voice","_tcp",MDNS_TYPE_PTR,2000,4,NULL);
    d->generation = generation;
    d->next_query = now + 3000000;
    return false;
}
