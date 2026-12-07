#pragma once
#include <stdbool.h>
#include "include/app_voice_settings.h"
#define FACE_SETTINGS_NONE APP_VOICE_SETTINGS_NONE
#define FACE_SETTINGS_OPEN APP_VOICE_SETTINGS_OPEN
#define FACE_SETTINGS_BACK APP_VOICE_SETTINGS_BACK
#define FACE_SETTINGS_DOWN APP_VOICE_SETTINGS_DOWN
#define FACE_SETTINGS_UP APP_VOICE_SETTINGS_UP
typedef struct { bool open, dirty, picker, command_failed; unsigned volume, language_page, language_index; app_voice_volume_feedback_t language_feedback; app_voice_volume_feedback_t feedback; } face_settings_t;
bool face_settings_ptt_enabled(const face_settings_t *s,bool ready);
void face_settings_init(face_settings_t *s);
bool face_settings_command(face_settings_t *s,app_voice_settings_command_t command,bool busy,unsigned *requested);
void face_settings_volume(face_settings_t *s,unsigned actual,app_voice_volume_feedback_t feedback);
app_voice_settings_command_t face_settings_hit(const face_settings_t *s,int x,int y,bool entry_enabled);

#define FACE_LANGUAGE_COUNT 32u
#define FACE_LANGUAGE_PAGE_SIZE 6u
const char *face_settings_language_code(unsigned index);
const char *face_settings_language_label(unsigned index);
bool face_settings_language(face_settings_t *s,const char *code,app_voice_volume_feedback_t feedback,bool close_picker);
