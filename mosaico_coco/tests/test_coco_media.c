#include <stdio.h>
#include <string.h>
#include "coco_media.h"
#define CHECK(x) do { if (!(x)) { printf("FAIL %d\n",__LINE__); return 1; } } while (0)
int main(void)
{
    const uint8_t input[] = {0,0, 0xe8,3, 0x18,0xfc};
    int16_t whole[12], chunks[12];
    coco_pcm_expand(input, 3, -1000, whole);
    coco_pcm_expand(input, 2, -1000, chunks);
    coco_pcm_expand(input+4, 1, -1000, chunks+8);
    CHECK(!memcmp(whole,chunks,sizeof(whole)));
    CHECK(whole[0]==0 && whole[1]==0 && whole[2]==500 && whole[3]==500);
    CHECK(whole[4]==1000 && whole[6]==0 && whole[8]==-1000 && whole[10]==-1000);
    uint8_t indices[]={0,1,1,0}; uint16_t colors[32]={0x1234,0xabcd};
    uint16_t pixels[16];
    coco_indexed_scale(indices,2,2,colors,pixels,4,4,8);
    CHECK(pixels[0]==0x1234 && pixels[1]==0x1234 && pixels[2]==0xabcd);
    CHECK(pixels[8]==0xabcd && pixels[10]==0x1234 && pixels[15]==0x1234);
    puts("PCM interpolation, chunk continuity and indexed scaling: PASS"); return 0;
}
