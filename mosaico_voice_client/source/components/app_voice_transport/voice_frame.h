// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
typedef struct {
    size_t size, offset;
    uint8_t kind;
    bool active;
} voice_frame_t;
/* Assemble one logical WebSocket message across frame and transport fragments.
   Caller clears state after disconnect. Complete data remains until next start. */
static inline int voice_frame_feed(voice_frame_t *f, uint8_t *out, size_t cap,
                                   uint8_t op, bool fin, int len, int offset, const void *data, int size)
{
    if (len < 0 || offset < 0 || size < 0 || offset > len || size > len - offset) {
        return -1;
    }
    if (offset == 0) {
        if (op == 1 || op == 2) {
            if (f->active) {
                return -1;
            } f->active = true;
            f->kind = op;
            f->size = 0;
        } else if (op != 0 || !f->active) {
            return -1;
        }
        f->offset = 0;
        if ((size_t)len > cap - f->size) {
            return -1;
        }
    }
    if (!f->active || (size_t)offset != f->offset || f->size + (size_t)size > cap) {
        return -1;
    }
    memcpy(out + f->size, data, size); f->size += size; f->offset += size;
    if (f->offset == (size_t)len && fin) {
        f->active = false;
        return 1;
    }
    return 0;
}
