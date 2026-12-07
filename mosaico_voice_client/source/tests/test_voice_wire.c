// SPDX-License-Identifier: Apache-2.0
#include <assert.h>
#include <string.h>
#include "voice_wire.h"
int main(void)
{
    uint8_t a[16] = {1}, b[16] = {2}, raw[688] = {0};
    voice_wire_encode(raw, 1, a, b, 0x12345678, 3, 640);
    assert(raw[0] == 1 && raw[1] == 1 && raw[36] == 0x78 && raw[39] == 0x12);
    assert(voice_wire_valid(raw, sizeof(raw), 2, a, b, 3) == 0);
    raw[1] = 2;
    assert(voice_wire_valid(raw, sizeof(raw), 2, a, b, 3) == 1);
    raw[40] = 4; assert(!voice_wire_valid(raw, sizeof(raw), 2, a, b, 3));
    raw[40] = 3; raw[44] = 0; raw[45] = 0; assert(!voice_wire_valid(raw, sizeof(raw), 2, a, b, 3));
    assert(voice_uuid_parse("00112233-4455-6677-8899-aabbccddeeff", a));
    assert(a[0] == 0 && a[15] == 255); assert(!voice_uuid_parse("bogus", a));
    return 0;
}
