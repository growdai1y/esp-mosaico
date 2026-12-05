#include "water_clock_ui.h"
#include <stdio.h>
#include <stdlib.h>
#define CHECK(x) do { if (!(x)) {fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);exit(1);} } while(0)
int main(void) {
    water_clock_ui_t v={0};
    CHECK(water_clock_ui_slider_pointer(&v,240,425,true,true,100000,0));
    CHECK(water_clock_ui_slider_pointer(&v,400,425,true,false,100000,100));
    CHECK(water_clock_ui_slider_pointer(&v,400,425,false,false,100000,200));
    CHECK(v.previewing && v.held_offset>0 && !v.dragging);
    CHECK(water_clock_ui_display_seconds(&v,100000,200)>100000);
    CHECK(!water_clock_ui_slider_pointer(&v,240,410,true,true,100000,300));
    puts("PASS: enlarged time-rail touch band, drag/hold and outside rejection");
}
