#include <assert.h>
#include <stdio.h>
#include "../app_voice_face.c"
int gsp_result,ptt_calls,settings_calls,gsp_flush_failures,observer_result;
bool pointer_registered,flush_without_pointer;
static bool settings_accept=true;
static app_voice_settings_command_t last_command;
static void ptt(bool down,void *ctx) { (void)down;(void)ctx;ptt_calls++; }
static bool settings(app_voice_settings_command_t command,void *ctx) { (void)ctx;settings_calls++;last_command=command;return settings_accept; }
int main(void) {
 app_voice_face_handle_t f=NULL;
 gsp_flush_failures=1;
 assert(app_voice_face_create((void*)1,&f)==0);
 assert(f && pointer_registered && !flush_without_pointer);
 assert(f->status.dirty && !atomic_load(&f->can_start) && !atomic_load(&f->can_settings));
 assert(app_voice_face_tick(f,0)==0); assert(!f->status.dirty);
 assert(atomic_load(&f->controls_enabled) && atomic_load(&f->can_settings));
 app_voice_face_destroy(&f);
 gsp_result=ESP_GSP_ERR_INVALID_ARG;
 assert(app_voice_face_create((void*)1,&f)==ESP_GSP_ERR_INVALID_ARG); assert(f);
 gsp_result=0; app_voice_face_destroy(&f);
 gsp_result=ESP_GSP_ERR_TIMEOUT;
 assert(app_voice_face_create((void*)1,&f)==0); assert(f->status.dirty);
 gsp_result=0; assert(app_voice_face_tick(f,0)==0); app_voice_face_destroy(&f);
 observer_result=ESP_GSP_ERR_INVALID_ARG;
 assert(app_voice_face_create((void*)1,&f)==ESP_GSP_ERR_INVALID_ARG);
 observer_result=0; app_voice_face_destroy(&f);
 assert(app_voice_face_create((void*)1,&f)==0);
 puts("Initial setter/flush timeout defers safely; genuine binding/observer errors remain fatal: PASS");
 app_voice_face_set_ptt_callback(f,ptt,NULL); app_voice_face_set_settings_callback(f,settings,NULL);
 assert(app_voice_face_set_connection(f,"__net_ready")==0);
 pointer(f->ui,100,420,true,f); pointer(f->ui,100,420,false,f);
 pointer(f->ui,400,68,true,f); pointer(f->ui,400,68,false,f);
 assert(ptt_calls==2); assert(settings_calls==0); assert(!atomic_load(&f->can_start));
 app_voice_face_update(f,"error","concerned","",3000,10);
 assert(atomic_load(&f->can_start)); assert(atomic_load(&f->can_settings));
 pointer(f->ui,100,420,true,f); pointer(f->ui,100,420,false,f);
 app_voice_face_update(f,"thinking","neutral","",0,11);
 assert(!atomic_load(&f->ptt_pending)); assert(!atomic_load(&f->can_settings));
 app_voice_face_update(f,"speaking","neutral","",0,12);
 app_voice_face_update(f,"idle","happy","",0,13);
 assert(atomic_load(&f->can_start)); assert(atomic_load(&f->can_settings));
 gsp_result=-1; unsigned requested=0;
 assert(app_voice_face_settings_command(f,APP_VOICE_SETTINGS_OPEN,&requested));
 app_voice_face_set_volume(f,50,APP_VOICE_VOLUME_SAVED);
 assert(f->settings.open && f->settings.volume==50 && f->settings.dirty);
 app_voice_face_tick(f,19); assert(f->settings.dirty); assert(!atomic_load(&f->settings_open));
 gsp_result=0; app_voice_face_tick(f,20);
 assert(atomic_load(&f->settings_open)); assert(!atomic_load(&f->can_start));
 assert(app_voice_face_settings_command(f,APP_VOICE_SETTINGS_UP,&requested)); assert(requested==55);
 assert(app_voice_face_settings_command(f,APP_VOICE_SETTINGS_BACK,&requested)); app_voice_face_tick(f,30); assert(atomic_load(&f->can_start));
 assert(app_voice_face_settings_command(f,APP_VOICE_SETTINGS_OPEN,&requested));
 assert(app_voice_face_settings_command(f,APP_VOICE_SETTINGS_LANGUAGE,&requested)); app_voice_face_tick(f,40);
 settings_calls=0;
 pointer(f->ui,356,418,true,f); pointer(f->ui,356,418,false,f);
 app_voice_face_set_connection(f,"__net_ready");
 assert(!atomic_load(&f->controls_enabled));
 pointer(f->ui,132,166,true,f); pointer(f->ui,132,166,false,f);
 assert(settings_calls==1); assert(last_command==APP_VOICE_SETTINGS_NEXT);
 assert(app_voice_face_settings_command(f,last_command,&requested)); app_voice_face_tick(f,50);
 assert(f->settings.language_page==1); assert(atomic_load(&f->controls_enabled));
 settings_accept=false;
 pointer(f->ui,356,418,true,f); pointer(f->ui,356,418,false,f);
 app_voice_face_tick(f,60); assert(atomic_load(&f->controls_enabled));
 app_voice_face_destroy(&f);
 puts("Pending PTT gates settings; accepted OPEN survives failed render and loads actual volume: PASS");
 return 0;
}
