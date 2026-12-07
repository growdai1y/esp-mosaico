#pragma once
#define GSP_VOICE_BIND_FACE 0
#define TEXT_FN(name) static inline int name(void *ui,const char *s) { (void)ui;(void)s;return gsp_result; }
#define VALUE_FN(name) static inline int name(void *ui,unsigned value) { (void)ui;(void)value;return gsp_result; }
TEXT_FN(gsp_voice_connection_set_text)
TEXT_FN(gsp_voice_ptt_label_set_text)
TEXT_FN(gsp_voice_volume_label_set_text)
TEXT_FN(gsp_voice_volume_feedback_set_text)
VALUE_FN(gsp_voice_connection_indicator_set_color_rgb888)
VALUE_FN(gsp_voice_ptt_set_color_rgb888)
VALUE_FN(gsp_voice_settings_entry_set_color_rgb888)
VALUE_FN(gsp_voice_main_page_set_visible)
VALUE_FN(gsp_voice_settings_page_set_visible)

#define BOOL_FN(name) static inline int name(void *ui,bool value) { (void)ui;(void)value;return gsp_result; }
BOOL_FN(gsp_voice_language_page_set_visible)
TEXT_FN(gsp_voice_language_setting_set_text)
TEXT_FN(gsp_voice_language_page_count_set_text)
TEXT_FN(gsp_voice_language_feedback_set_text)
TEXT_FN(gsp_voice_language_0_set_text)
BOOL_FN(gsp_voice_language_slot_0_set_visible)
TEXT_FN(gsp_voice_language_1_set_text)
BOOL_FN(gsp_voice_language_slot_1_set_visible)
TEXT_FN(gsp_voice_language_2_set_text)
BOOL_FN(gsp_voice_language_slot_2_set_visible)
TEXT_FN(gsp_voice_language_3_set_text)
BOOL_FN(gsp_voice_language_slot_3_set_visible)
TEXT_FN(gsp_voice_language_4_set_text)
BOOL_FN(gsp_voice_language_slot_4_set_visible)
TEXT_FN(gsp_voice_language_5_set_text)
BOOL_FN(gsp_voice_language_slot_5_set_visible)
