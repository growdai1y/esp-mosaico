#include "water_state.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
static water_state_t state;
static uint16_t pixels[480*480],reference[480*480];
int main(void) {
    for(int y=0;y<480;++y) state.sky[y]=0x08a5;
    state.constellation_style=water_constellation_defaults;
    state.lighting.sun=(water_body_t){.x=-300,.y=-300};
    state.lighting.moon_z=-64;
    /* Catalogue Orion endpoints: Betelgeuse0, Meissa7. */
    state.stars[0]=(water_star_t){120,160,3};
    state.stars[7]=(water_star_t){200,160,2};
    state.lighting.light=64;
    water_draw_fixed_sky(&state,pixels,480,0,0,480,480);
    CHECK(pixels[160*480+120]==0x08a5);
    CHECK(pixels[160*480+160]==0x08a5);
    state.lighting.light=0;
    water_draw_fixed_sky(&state,pixels,480,0,0,480,480);
    CHECK(pixels[159*480+120]!=0x08a5); /* Main star is larger than one pixel. */
    CHECK(pixels[160*480+160]!=0x08a5); /* Subtle guide remains at night. */
    memcpy(reference,pixels,sizeof pixels);
    for(int y=0;y<480;y+=8) water_draw_fixed_sky(&state,pixels+y*480,480,0,y,480,8);
    CHECK(!memcmp(reference,pixels,sizeof pixels));
    puts("PASS: no daytime stars/lines, larger night stars, night guides and band repaint");
}
