#pragma once
#include <stdatomic.h>
#include <stdbool.h>
typedef enum {
    VOICE_NET_UNCONFIGURED, VOICE_NET_WIFI_CONNECTING, VOICE_NET_SEARCHING,
    VOICE_NET_CONNECTING, VOICE_NET_READY, VOICE_NET_DISCONNECTED
} voice_connection_phase_t;
typedef struct { atomic_int phase; } voice_connection_t;
static inline void voice_connection_set(voice_connection_t *c, voice_connection_phase_t phase)
{ atomic_store(&c->phase,phase); }
static inline bool voice_connection_ready(const voice_connection_t *c)
{ return atomic_load(&c->phase)==VOICE_NET_READY; }
static inline bool voice_connection_handshake(voice_connection_t *c, bool wifi, bool changed, bool valid)
{
    if (!wifi || changed || !valid) return false;
    int expected=VOICE_NET_CONNECTING;
    return atomic_compare_exchange_strong(&c->phase,&expected,VOICE_NET_READY);
}
static inline const char *voice_connection_stage(const voice_connection_t *c)
{
    switch (atomic_load(&c->phase)) {
    case VOICE_NET_WIFI_CONNECTING: return "__net_wifi_connecting";
    case VOICE_NET_SEARCHING: return "__net_searching";
    case VOICE_NET_CONNECTING: return "__net_connecting";
    case VOICE_NET_READY: return "__net_ready";
    case VOICE_NET_DISCONNECTED: return "__net_disconnected";
    default: return "__net_unconfigured";
    }
}
