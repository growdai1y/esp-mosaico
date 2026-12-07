// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <string.h>
#include "voice_frame.h"
int main(void)
{
    voice_frame_t f = {0}; unsigned char b[16] = {0};
    assert(voice_frame_feed(&f, b, 16, 1, 0, 4, 0, "ab", 2) == 0);
    assert(voice_frame_feed(&f, b, 16, 1, 0, 4, 2, "cd", 2) == 0);
    assert(voice_frame_feed(&f, b, 16, 0, 1, 2, 0, "ef", 2) == 1);
    assert(f.kind == 1 && f.size == 6 && !memcmp(b, "abcdef", 6));
    assert(voice_frame_feed(&f, b, 16, 0, 1, 1, 0, "x", 1) == -1);
    f = (voice_frame_t) {
        0
    };
    assert(voice_frame_feed(&f, b, 16, 2, 0, 2, 0, "ab", 2) == 0);
    assert(voice_frame_feed(&f, b, 16, 1, 1, 2, 0, "cd", 2) == -1);
    f = (voice_frame_t) {
        0
    };
    assert(voice_frame_feed(&f, b, 16, 2, 1, 17, 0, "ab", 2) == -1);
    return 0;
}
