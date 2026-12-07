#include <assert.h>
#include <string.h>
#include "voice_connection.h"
int main(void)
{
    voice_connection_t c={0};
    voice_connection_set(&c,VOICE_NET_WIFI_CONNECTING);
    assert(!voice_connection_ready(&c));
    voice_connection_set(&c,VOICE_NET_CONNECTING);
    assert(!voice_connection_handshake(&c,true,false,false));
    assert(!voice_connection_ready(&c));
    assert(voice_connection_handshake(&c,true,false,true));
    assert(voice_connection_ready(&c) && !strcmp(voice_connection_stage(&c),"__net_ready"));
    voice_connection_set(&c,VOICE_NET_DISCONNECTED);
    assert(!voice_connection_ready(&c));
    assert(!voice_connection_handshake(&c,false,false,true));
    assert(!voice_connection_handshake(&c,true,true,true));
    assert(!strcmp(voice_connection_stage(&c),"__net_disconnected"));
    voice_connection_set(&c,VOICE_NET_UNCONFIGURED);
    assert(!voice_connection_ready(&c) && !strcmp(voice_connection_stage(&c),"__net_unconfigured"));
    return 0;
}
