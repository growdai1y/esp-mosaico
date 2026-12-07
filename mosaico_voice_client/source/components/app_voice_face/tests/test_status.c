#include "face_status.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void) {
 face_status_t s; face_status_init(&s);
 assert(!face_status_can_start(&s));
 assert(!strcmp(face_status_connection_text(&s),"CONNECTING WI-FI..."));
 assert(face_status_set_connection(&s,"__net_ready"));
 face_status_rendered(&s,true);
 assert(face_status_can_start(&s));
 face_status_set_stage(&s,"listening");
 assert(!strcmp(face_status_ptt_text(&s),"LISTENING - RELEASE TO SEND"));
 assert(!face_status_can_start(&s));
 face_status_set_stage(&s,"thinking");
 assert(!strcmp(face_status_ptt_text(&s),"THINKING..."));
 assert(!strcmp(face_status_connection_text(&s),"CONNECTED - READY"));
 face_status_set_stage(&s,"speaking");
 assert(!strcmp(face_status_ptt_text(&s),"SPEAKING..."));
 face_status_set_stage(&s,"complete"); face_status_rendered(&s,true); assert(face_status_can_start(&s));
 face_status_set_connection(&s,"__net_disconnected");
 assert(!face_status_can_start(&s));
 face_status_set_stage(&s,"complete");
 assert(!strcmp(face_status_ptt_text(&s),"CONNECTING..."));
 assert(!strcmp(face_status_connection_text(&s),"DISCONNECTED - RECONNECTING..."));
 face_status_set_connection(&s,"__net_searching");
 assert(!strcmp(face_status_connection_text(&s),"FINDING PC..."));
 face_status_set_connection(&s,"__net_connecting");
 assert(!strcmp(face_status_connection_text(&s),"CONNECTING TO SERVER..."));
 face_status_set_connection(&s,"__net_unconfigured");
 assert(!strcmp(face_status_connection_text(&s),"WI-FI SETUP REQUIRED"));
 assert(!face_status_set_connection(&s,"complete"));
 face_status_set_connection(&s,"__net_ready");
 const char *busy[]={"transcribing","thinking","synthesizing"};
 for(unsigned i=0;i<3;i++) { face_status_set_stage(&s,busy[i]); assert(!face_status_can_start(&s)); assert(!strcmp(face_status_ptt_text(&s),"THINKING...")); }
 face_status_set_stage(&s,"idle"); face_status_rendered(&s,true); assert(face_status_can_start(&s));
 assert(face_status_connection_color(&s)==0x65e5ac);
 face_status_set_stage(&s,"listening"); assert(face_status_ptt_color(&s)==0xa62d50);
 face_status_set_connection(&s,"__net_disconnected");
 face_status_set_connection(&s,"__net_ready");
 assert(s.dirty); assert(!face_status_can_start(&s));
 face_status_rendered(&s,false); assert(s.dirty); assert(!face_status_can_start(&s));
 face_status_rendered(&s,true); assert(!s.dirty); assert(face_status_can_start(&s));
 puts("Persistent connection, actual capture/busy feedback and start gate: PASS");
 return 0;
}
