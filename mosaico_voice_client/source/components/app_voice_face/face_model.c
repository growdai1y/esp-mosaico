#include "face_model.h"
#include <string.h>
static int eq(const char *a, const char *b) { return a && b && strcmp(a,b)==0; }
static const face_asset_t *find(const char *id) {
    for(unsigned i=0;i<face_asset_count;i++) if(eq(id,face_assets[i].id)) return &face_assets[i];
    return &face_assets[0];
}
static void start(face_model_t *m, const face_asset_t *asset, uint64_t now) {
    m->asset=asset; m->frame=0; m->started_ms=now;
}
void face_model_init(face_model_t *m, uint64_t now) {
    memset(m,0,sizeof(*m)); m->base=find("idle"); m->selected=m->base; start(m,m->base,now);
}
void face_model_select(face_model_t *m,const char *id,uint32_t ttl,uint64_t now) {
    const face_asset_t *a=find(id);
    if(m->selected!=a) start(m,a,now);
    m->selected=a;
    m->expires_ms=ttl ? now+ttl : 0;
}
void face_model_update(face_model_t *m,const char *stage,const char *expression,const char *animation,uint32_t ttl,uint64_t now) {
    const char *id="idle", *base="idle";
    if(eq(stage,"listening")) base="listening";
    else if(eq(stage,"thinking") || eq(stage,"transcribing")) base="thinking";
    else if(eq(stage,"speaking")) base="speaking";
    else if(eq(stage,"complete")) base="complete";
    else if(eq(stage,"error")) base="error";
    id=base;
    if(eq(stage,"speaking") || eq(stage,"responding") || eq(stage,"idle")) {
        if(eq(expression,"attentive")) id="focus";
        else if(eq(expression,"curious")) id="curious";
        else if(eq(expression,"warm")) id="affection";
        else if(eq(expression,"happy")) id="happy";
        else if(eq(expression,"concerned")) id="worried";
        else if(eq(expression,"neutral")) id=base;
        else id="idle";
    }
    m->base=find(base);
    const char *key=animation ? animation : "";
    if(strncmp(m->animation,key,sizeof(m->animation))!=0) {
        start(m,find(id),now);
        strncpy(m->animation,key,sizeof(m->animation)-1);
        m->animation[sizeof(m->animation)-1]=0;
    }
    face_model_select(m,id,ttl,now);
}
void face_model_tick(face_model_t *m,uint64_t now) {
    if(m->expires_ms && now>=m->expires_ms) {
        m->expires_ms=0; m->base=find("idle"); m->selected=m->base; start(m,m->base,now); return;
    }
    uint64_t elapsed=now>=m->started_ms ? now-m->started_ms : 0;
    uint32_t total=0;
    for(unsigned i=0;i<m->asset->count;i++) total+=m->asset->frames[i].duration_ms;
    if(elapsed>=total) {
        if(m->asset->mode==FACE_LOOP) elapsed%=total;
        else if(m->asset->mode==FACE_HOLD) { m->frame=m->asset->count-1; return; }
        else { const face_asset_t *base=m->base; if(base==m->asset) base=find("idle"); start(m,base,now); return; }
    }
    unsigned frame=0;
    while(frame+1<m->asset->count && elapsed>=m->asset->frames[frame].duration_ms) elapsed-=m->asset->frames[frame++].duration_ms;
    m->frame=frame;
}
const char *face_model_id(const face_model_t *m) { return m->asset->id; }
