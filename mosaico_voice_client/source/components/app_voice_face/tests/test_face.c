#include "face_model.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#undef assert
#define assert(c) do { if(!(c)) { fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#c); exit(1); } } while(0)
int main(void) {
    face_model_t m;
    face_model_init(&m, 0);
    assert(strcmp(face_model_id(&m), "idle") == 0);
    face_model_update(&m,"thinking","curious","gaze",1000,100);
    assert(strcmp(face_model_id(&m), "thinking") == 0);
    unsigned first = m.frame;
    face_model_tick(&m,300);
    assert(m.frame != first);
    unsigned current = m.frame;
    face_model_update(&m,"thinking","curious","gaze",1000,300);
    assert(m.frame == current);
    face_model_tick(&m,1101);
    assert(strcmp(face_model_id(&m),"thinking") == 0);
    face_model_tick(&m,1300);
    assert(strcmp(face_model_id(&m),"idle") == 0);
    face_model_select(&m,"happy",0,2000);
    face_model_tick(&m,20000);
    assert(strcmp(face_model_id(&m),"idle") == 0);
    face_model_select(&m,"happy",1000,20000);
    assert(strcmp(face_model_id(&m),"idle") == 0); /* duplicate once does not replay */
    face_model_select(&m,"help",0,20001);
    face_model_tick(&m,40000);
    assert(strcmp(face_model_id(&m),"help") == 0);
    face_model_select(&m,"does-not-exist",0,40001);
    assert(strcmp(face_model_id(&m),"idle") == 0);
    assert(face_asset_count == 30);
    for(unsigned i=0;i<face_asset_count;i++) {
        const face_asset_t *a=&face_assets[i];
        assert(a->count > 1);
        for(unsigned j=0;j<a->count;j++) {
            assert(a->frames[j].duration_ms > 0);
            assert(a->frames[j].rows[240] <= face_pixels_size);
        }
    }
    puts("face animation, TTL, fallback and asset bounds: PASS");
}
