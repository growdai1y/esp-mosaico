#include "face_settings.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
 face_settings_t s; face_settings_init(&s);
 assert(!s.open); assert(s.volume==80); assert(face_settings_ptt_enabled(&s,true));
 assert(!face_settings_command(&s,FACE_SETTINGS_OPEN,true,0));
 assert(face_settings_command(&s,FACE_SETTINGS_OPEN,false,0)); assert(s.open); assert(!face_settings_ptt_enabled(&s,true));
 unsigned requested=0;
 assert(face_settings_command(&s,FACE_SETTINGS_UP,false,&requested)); assert(requested==85); assert(s.volume==80);
 face_settings_volume(&s,100,APP_VOICE_VOLUME_SAVED);
 assert(face_settings_command(&s,FACE_SETTINGS_UP,false,&requested)); assert(requested==100);
 face_settings_volume(&s,0,APP_VOICE_VOLUME_SAVED);
 assert(face_settings_command(&s,FACE_SETTINGS_DOWN,false,&requested)); assert(requested==0);
 assert(!face_settings_command(&s,FACE_SETTINGS_UP,true,&requested));
 assert(face_settings_command(&s,FACE_SETTINGS_BACK,true,0)); assert(!s.open); assert(face_settings_ptt_enabled(&s,true)); assert(!face_settings_ptt_enabled(&s,false));
 assert(!face_settings_command(&s,FACE_SETTINGS_DOWN,false,&requested));
 assert(face_settings_hit(&s,370,60,true)==FACE_SETTINGS_OPEN);
 assert(face_settings_hit(&s,370,60,false)==FACE_SETTINGS_NONE);
 s.open=true; assert(face_settings_hit(&s,120,300,false)==FACE_SETTINGS_DOWN);
 assert(face_settings_hit(&s,350,300,false)==FACE_SETTINGS_UP);
 assert(face_settings_hit(&s,70,70,false)==FACE_SETTINGS_BACK);
 s.open=true; unsigned selected=99;
 assert(face_settings_command(&s,APP_VOICE_SETTINGS_LANGUAGE,false,&selected)); assert(s.picker);
 assert(face_settings_command(&s,APP_VOICE_SETTINGS_LANG_0,false,&selected)); assert(selected==0);
 assert(!strcmp(face_settings_language_code(selected),"ko"));
 for(unsigned i=0;i<9;i++) face_settings_command(&s,APP_VOICE_SETTINGS_NEXT,false,&selected);
 assert(s.language_page==5);
 assert(!face_settings_command(&s,APP_VOICE_SETTINGS_LANG_5,false,&selected));
 assert(face_settings_command(&s,APP_VOICE_SETTINGS_BACK,false,&selected)); assert(!s.picker && s.open);
 assert(!face_settings_ptt_enabled(&s,true));
 for(unsigned i=0;i<FACE_LANGUAGE_COUNT;i++) {
  assert(face_settings_language_code(i));
  for(unsigned j=i+1;j<FACE_LANGUAGE_COUNT;j++) assert(strcmp(face_settings_language_code(i),face_settings_language_code(j)));
 }
 assert(!face_settings_language_code(FACE_LANGUAGE_COUNT));
 assert(face_settings_language(&s,"ko",APP_VOICE_VOLUME_SAVE_FAILED,true)); assert(s.language_index==0);
 puts("Settings navigation, busy gate, applied volume and bounds: PASS");
 return 0;
}
