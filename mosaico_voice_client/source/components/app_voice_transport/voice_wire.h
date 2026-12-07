// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
static inline uint32_t voice_le32(const uint8_t *p)
{
    return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void voice_put32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}
static inline int voice_uuid_parse(const char *s, uint8_t out[16])
{
    if (!s || strlen(s) != 36) {
        return 0;
    }
    int j = 0, hi = -1;
    for (int i = 0; i < 36; i++) {
        if (i == 8 || i == 13 || i == 18 || i == 23) {
            if (s[i] != '-') {
                return 0;
            } continue;
        }
        int c = s[i], n = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (n < 0) {
            return 0;
        }
        if (hi < 0) {
            hi = n;
        } else {
            out[j++] = (hi << 4) | n;
            hi = -1;
        }
    }
    return j == 16;
}
static inline void voice_wire_encode(uint8_t *p, uint8_t kind, const uint8_t *s, const uint8_t *t, uint32_t seq, uint32_t idx, uint32_t size)
{
    p[0] = 1; p[1] = kind; p[2] = p[3] = 0; memcpy(p + 4, s, 16); memcpy(p + 20, t, 16); voice_put32(p + 36, seq); voice_put32(p + 40, idx); voice_put32(p + 44, size);
}
static inline int voice_wire_valid(const uint8_t *p, size_t len, uint8_t kind, const uint8_t *s, const uint8_t *t, uint32_t idx)
{
    if (len < 48) {
        return 0;
    }
    uint32_t n = voice_le32(p + 44);
    return p[0] == 1 && p[1] == kind && !p[2] && !p[3] && n && n <= 4096 && !(n & 1) && len == 48 + n && voice_le32(p + 40) == idx && !memcmp(p + 4, s, 16) && !memcmp(p + 20, t, 16);
}
