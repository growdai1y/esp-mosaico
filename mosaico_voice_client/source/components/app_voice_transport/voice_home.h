#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
typedef struct {
    const char *version, *path, *auth, *mode, *transport;
} voice_home_profile_t;
static inline bool voice_home_url(const voice_home_profile_t *p, unsigned a, unsigned b,
                                 unsigned c, unsigned d, unsigned port, char *url, size_t size)
{
    if (!p || !url || !p->version || !p->path || !p->auth || !p->mode || !p->transport ||
        strcmp(p->version,"1") || strcmp(p->path,"/v1/device") || strcmp(p->auth,"none") ||
        strcmp(p->mode,"home") || strcmp(p->transport,"ws") || !port || port > 65535 ||
        a > 255 || b > 255 || c > 255 || d > 255 ||
        !(a == 10 || (a == 172 && b >= 16 && b <= 31) || (a == 192 && b == 168))) return false;
    int n = snprintf(url,size,"ws://%u.%u.%u.%u:%u/v1/device",a,b,c,d,port);
    return n > 0 && (size_t)n < size;
}
