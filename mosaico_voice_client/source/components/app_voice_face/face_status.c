#include "face_status.h"
#include <string.h>
enum { UNCONFIGURED, WIFI, SEARCHING, CONNECTING, READY, DISCONNECTED };
enum { IDLE, LISTENING, THINKING, SPEAKING };
void face_status_init(face_status_t *s) { s->connection=WIFI; s->activity=IDLE; s->dirty=true; }
bool face_status_set_connection(face_status_t *s,const char *stage) {
 static const char *const stages[]={"__net_unconfigured","__net_wifi_connecting","__net_searching","__net_connecting","__net_ready","__net_disconnected"};
 if(!stage) return false;
 for(unsigned i=0;i<6;i++) if(!strcmp(stage,stages[i])) { if(s->connection!=i) s->activity=IDLE; s->connection=i; s->dirty=true; return true; }
 return false;
}
void face_status_set_stage(face_status_t *s,const char *stage) {
 if(!stage) return;
 s->dirty=true;
 if(!strcmp(stage,"listening")) s->activity=LISTENING;
 else if(!strcmp(stage,"transcribing") || !strcmp(stage,"thinking") || !strcmp(stage,"synthesizing")) s->activity=THINKING;
 else if(!strcmp(stage,"speaking")) s->activity=SPEAKING;
 else if(!strcmp(stage,"complete") || !strcmp(stage,"idle") || !strcmp(stage,"ready") || !strcmp(stage,"error") || !strcmp(stage,"cancelled")) s->activity=IDLE;
}
void face_status_rendered(face_status_t *s,bool success) { s->dirty=!success; }
bool face_status_busy(const face_status_t *s) { return s->activity!=IDLE; }
bool face_status_can_start(const face_status_t *s) { return !s->dirty && s->connection==READY && s->activity==IDLE; }
const char *face_status_connection_text(const face_status_t *s) {
 static const char *const labels[]={"WI-FI SETUP REQUIRED","CONNECTING WI-FI...","FINDING PC...","CONNECTING TO SERVER...","CONNECTED - READY","DISCONNECTED - RECONNECTING..."}; return labels[s->connection];
}
const char *face_status_ptt_text(const face_status_t *s) {
 static const char *const labels[]={"HOLD TO TALK","LISTENING - RELEASE TO SEND","THINKING...","SPEAKING..."};
 return s->connection==READY ? labels[s->activity] : "CONNECTING...";
}
uint32_t face_status_connection_color(const face_status_t *s) { return s->connection==READY ? 0x65e5ac : s->connection==UNCONFIGURED || s->connection==DISCONNECTED ? 0xffa77a : 0xf3d477; }
uint32_t face_status_ptt_color(const face_status_t *s) { return s->connection!=READY ? 0x20272c : s->activity==LISTENING ? 0xa62d50 : s->activity==THINKING ? 0x615020 : s->activity==SPEAKING ? 0x235b73 : 0x253239; }
