#include "face_settings.h"
#include <string.h>
bool face_settings_ptt_enabled(const face_settings_t *s,bool ready) { return ready && !s->open; }
void face_settings_init(face_settings_t *s) { *s=(face_settings_t){.volume=80,.feedback=APP_VOICE_VOLUME_SAVED,.dirty=true}; }
void face_settings_volume(face_settings_t *s,unsigned actual,app_voice_volume_feedback_t feedback) { s->volume=actual>100 ? 100:actual; s->feedback=feedback; s->dirty=true; }
static const char *const language_codes[]={"ko","en","ja","auto","ar","bg","hr","cs","da","nl","et","fi","fr","de","el","hi","hu","id","it","lv","lt","pl","pt","ro","ru","sk","sl","es","sv","tr","uk","vi"};
static const char *const language_labels[]={"KOREAN","ENGLISH","JAPANESE","AUTO","ARABIC","BULGARIAN","CROATIAN","CZECH","DANISH","DUTCH","ESTONIAN","FINNISH","FRENCH","GERMAN","GREEK","HINDI","HUNGARIAN","INDONESIAN","ITALIAN","LATVIAN","LITHUANIAN","POLISH","PORTUGUESE","ROMANIAN","RUSSIAN","SLOVAK","SLOVENIAN","SPANISH","SWEDISH","TURKISH","UKRAINIAN","VIETNAMESE"};
const char *face_settings_language_code(unsigned i) { return i<FACE_LANGUAGE_COUNT ? language_codes[i]:NULL; }
const char *face_settings_language_label(unsigned i) { return i<FACE_LANGUAGE_COUNT ? language_labels[i]:""; }
bool face_settings_language(face_settings_t *s,const char *code,app_voice_volume_feedback_t feedback,bool close_picker) {
 if(!code) return false;
 for(unsigned i=0;i<FACE_LANGUAGE_COUNT;i++) if(!strcmp(code,language_codes[i])) {
  s->language_index=i; s->language_feedback=feedback; s->dirty=true;
  if(close_picker && feedback==APP_VOICE_VOLUME_SAVED) s->picker=false;
  return true;
 }
 return false;
}
bool face_settings_command(face_settings_t *s,app_voice_settings_command_t c,bool busy,unsigned *requested) {
 if(c==FACE_SETTINGS_OPEN) { if(busy || s->open) return false; s->open=true; s->picker=false; s->dirty=true; return true; }
 if(c==FACE_SETTINGS_BACK) { if(!s->open) return false; if(s->picker) s->picker=false; else s->open=false; s->dirty=true; return true; }
 if(!s->open || busy || !requested) return false;
 if(c==APP_VOICE_SETTINGS_LANGUAGE) { s->picker=true; s->language_page=s->language_index/FACE_LANGUAGE_PAGE_SIZE; s->dirty=true; return true; }
 if(s->picker) {
  if(c==APP_VOICE_SETTINGS_PREV) { if(s->language_page) s->language_page--; s->dirty=true; return true; }
  if(c==APP_VOICE_SETTINGS_NEXT) { if(s->language_page<(FACE_LANGUAGE_COUNT-1)/FACE_LANGUAGE_PAGE_SIZE) s->language_page++; s->dirty=true; return true; }
  if(c>=APP_VOICE_SETTINGS_LANG_0 && c<=APP_VOICE_SETTINGS_LANG_5) { *requested=s->language_page*FACE_LANGUAGE_PAGE_SIZE+(unsigned)(c-APP_VOICE_SETTINGS_LANG_0); return *requested<FACE_LANGUAGE_COUNT; }
  return false;
 }
 if(c==FACE_SETTINGS_DOWN) *requested=s->volume<5 ? 0:s->volume-5;
 else if(c==FACE_SETTINGS_UP) *requested=s->volume>95 ? 100:s->volume+5;
 else return false;
 return true;
}
static bool inside(int x,int y,int left,int top,int width,int height) { return x>=left && x<left+width && y>=top && y<top+height; }
app_voice_settings_command_t face_settings_hit(const face_settings_t *s,int x,int y,bool enabled) {
 if(!s->open) return enabled && inside(x,y,352,48,96,40) ? FACE_SETTINGS_OPEN:FACE_SETTINGS_NONE;
 if(inside(x,y,32,52,104,48)) return FACE_SETTINGS_BACK;
 if(s->picker) {
  if(inside(x,y,64,394,120,48)) return APP_VOICE_SETTINGS_PREV;
  if(inside(x,y,296,394,120,48)) return APP_VOICE_SETTINGS_NEXT;
  for(unsigned slot=0;slot<FACE_LANGUAGE_PAGE_SIZE;slot++) if(inside(x,y,32+(slot%2)*216,140+(slot/2)*64,200,52) && s->language_page*FACE_LANGUAGE_PAGE_SIZE+slot<FACE_LANGUAGE_COUNT) return (app_voice_settings_command_t)(APP_VOICE_SETTINGS_LANG_0+slot);
  return FACE_SETTINGS_NONE;
 }
 if(inside(x,y,64,112,352,44)) return APP_VOICE_SETTINGS_LANGUAGE;
 if(inside(x,y,64,264,144,88)) return FACE_SETTINGS_DOWN;
 if(inside(x,y,272,264,144,88)) return FACE_SETTINGS_UP;
 return FACE_SETTINGS_NONE;
}
