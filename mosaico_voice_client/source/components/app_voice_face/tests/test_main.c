#include "test_platform.h"
#include <string.h>
#include <stdio.h>
#include <setjmp.h>
int task_result,queue_fail_at,queue_calls,deleted,transport_starts,face_create_result;
int connection_calls,connection_failures;
int ptt_result,overwrite_calls;
char overwritten_stage[24];
unsigned volume_reported,requested_volume;
app_voice_volume_feedback_t volume_feedback;
int volume_set_result,volume_get_result;
char language_actual[8]="ko",language_reported[8];
int language_set_result;
bool language_closed;
app_voice_volume_feedback_t language_feedback;
uint8_t actual_volume;
int (*queue_receiver)(void*,void*,int);
#ifndef TEST_MAIN_SOURCE
#define TEST_MAIN_SOURCE "../../../main/main.c"
#endif
#include TEST_MAIN_SOURCE
static jmp_buf done;
static unsigned iterations;
static int retry_receive(void *queue,void *event,int timeout) {
 if(queue==application.settings_events) return 0;
 if(timeout) { if(++iterations==3) longjmp(done,1); return 0; }
 if(iterations==0) { face_event_t snapshot={0}; strcpy(snapshot.stage,"__net_ready"); memcpy(event,&snapshot,sizeof(snapshot)); return pdTRUE; }
 return 0;
}
static void reset(int task,int queue) { memset(&application,0,sizeof(application)); task_result=task; queue_fail_at=queue; queue_calls=deleted=transport_starts=0; }
int main(void) {
 reset(0,0); app_main(); assert(transport_starts==0); assert(deleted==3); assert(application.ui); assert(application.face);
 reset(1,2); app_main(); assert(transport_starts==0); assert(deleted==2); assert(application.ui);
 reset(1,3); app_main(); assert(transport_starts==0); assert(deleted==2);
 reset(1,0); face_create_result=-1; app_main(); assert(transport_starts==0); assert(queue_calls==0); face_create_result=0;
 reset(1,0); app_main(); assert(transport_starts==1); assert(deleted==0);
 ptt_result=-1; overwrite_calls=0; face_ptt(true,NULL);
 assert(overwrite_calls==1); assert(!strcmp(overwritten_stage,"error")); ptt_result=0;
 actual_volume=80; requested_volume=85; volume_set_result=-1;
 apply_settings(APP_VOICE_SETTINGS_UP); assert(actual_volume==80); assert(volume_reported==80); assert(volume_feedback==APP_VOICE_VOLUME_SAVE_FAILED);
 volume_set_result=0; apply_settings(APP_VOICE_SETTINGS_UP); assert(volume_reported==85); assert(volume_feedback==APP_VOICE_VOLUME_SAVED);
 actual_volume=55; volume_get_result=-1; apply_settings(APP_VOICE_SETTINGS_OPEN);
 assert(volume_reported==55); assert(volume_feedback==APP_VOICE_VOLUME_LOAD_FAILED); volume_get_result=0;
 requested_volume=1; language_set_result=-1; apply_settings(APP_VOICE_SETTINGS_LANG_1);
 assert(!strcmp(language_reported,"ko")); assert(language_feedback==APP_VOICE_VOLUME_SAVE_FAILED); assert(!language_closed);
 language_set_result=0; apply_settings(APP_VOICE_SETTINGS_LANG_1);
 assert(!strcmp(language_reported,"en")); assert(language_feedback==APP_VOICE_VOLUME_SAVED); assert(language_closed);
 connection_calls=0; connection_failures=1; iterations=0; queue_receiver=retry_receive;
 atomic_store(&application.hold_face,true);
 if(!setjmp(done)) face_worker(NULL);
 assert(connection_calls==2); queue_receiver=NULL;
 puts("Connection snapshot retries once after failure while animation held: PASS");
 puts("UI allocation/task failure preserves display and prevents transport startup: PASS"); return 0;
}
