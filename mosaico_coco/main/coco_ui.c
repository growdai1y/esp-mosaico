#include "coco_ui.h"
#include "coco_store.h"
#include "coco_keyboard.h"
#include "coco_settings.h"
#include "nvs.h"
#include "mbedtls/platform_util.h"
#include "mochi.h"
#include <string.h>
#include <stdatomic.h>
extern const lv_font_t coco_large_font;
extern const lv_font_t coco_hangul_font;
static lv_obj_t *settings, *mic_button, *mic_icon, *question, *answer, *status;
static lv_obj_t *settings_tabs;
static lv_obj_t *setup_notice;
static lv_obj_t *scale_label, *volume_label, *mic_text;
static atomic_int volume = 50;
static bool error_latched;
static lv_obj_t *mic_drawing;
static lv_obj_t *text_button, *editor, *input, *keyboard, *editor_hint;
static coco_text_event_t text_callback;
static esp_err_t (*reset_key_callback)(void);
static lv_obj_t *reset_key_label;
static bool reset_key_armed;
static lv_obj_t *key_panel, *key_value;
static void close_key_view(lv_event_t *event)
{
    (void)event;
    char *text = (char *)lv_label_get_text(key_value);
    mbedtls_platform_zeroize(text, strlen(text));
    lv_obj_delete(key_panel); key_panel = key_value = NULL;
}
static int scale = 100;
static lv_obj_t *label(lv_obj_t *parent, const char *text)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, &coco_hangul_font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(0xeee8df), 0);
    lv_label_set_text(obj, text);
    return obj;
}
static lv_obj_t *button(lv_obj_t *parent, const char *symbol, int x, int y, int size)
{
    lv_obj_t *obj = lv_button_create(parent);
    lv_obj_set_pos(obj, x, y); lv_obj_set_size(obj, size, size);
    lv_obj_set_style_radius(obj, size / 2, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(0x252525), 0);
    lv_obj_set_style_shadow_width(obj, 0, 0);
    lv_obj_t *icon = label(obj, symbol);
    lv_obj_set_style_text_font(icon, &lv_font_montserrat_14, 0);
    lv_obj_update_layout(icon);
    lv_obj_set_style_transform_pivot_x(icon, lv_obj_get_width(icon) / 2, 0);
    lv_obj_set_style_transform_pivot_y(icon, lv_obj_get_height(icon) / 2, 0);
    lv_obj_set_style_transform_scale(icon, 512, 0);
    lv_obj_center(icon);
    return obj;
}
static lv_obj_t *mic_shape(lv_obj_t *parent, int x, int y, int w, int h, int radius)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(obj, x, y); lv_obj_set_size(obj, w, h);
    lv_obj_set_style_bg_color(obj, lv_color_white(), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(obj, radius, 0);
    return obj;
}
static void draw_microphone(void)
{
    mic_drawing = lv_obj_create(mic_button);
    lv_obj_remove_style_all(mic_drawing);
    lv_obj_remove_flag(mic_drawing, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_size(mic_drawing, 36, 40);
    lv_obj_align(mic_drawing, LV_ALIGN_LEFT_MID, 0, 0);
    mic_shape(mic_drawing, 13, 1, 10, 23, 5);
    lv_obj_t *arc = lv_arc_create(mic_drawing);
    lv_obj_set_pos(arc, 7, 10); lv_obj_set_size(arc, 22, 23);
    lv_arc_set_bg_angles(arc, 0, 180);
    lv_obj_set_style_arc_width(arc, 3, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, lv_color_white(), LV_PART_MAIN);
    lv_obj_set_style_arc_opa(arc, LV_OPA_TRANSP, LV_PART_INDICATOR);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    mic_shape(mic_drawing, 17, 31, 3, 6, 0);
    mic_shape(mic_drawing, 11, 36, 15, 3, 1);
}
static void open_settings(lv_event_t *event)
{
    (void)event;
    lv_obj_remove_flag(settings, LV_OBJ_FLAG_HIDDEN);
}
static void close_settings(lv_event_t *event)
{
    (void)event;
    reset_key_armed = false;
    lv_label_set_text(reset_key_label, "Delete OpenAI key");
    lv_obj_add_flag(settings, LV_OBJ_FLAG_HIDDEN);
}
static void reset_key_event(lv_event_t *event)
{
    (void)event;
    if (!reset_key_armed) {
        reset_key_armed = true;
        lv_label_set_text(reset_key_label, "Tap again to delete");
        return;
    }
    reset_key_armed = false;
    esp_err_t err = reset_key_callback();
    if (err == ESP_OK) {
        lv_label_set_text(reset_key_label, "Key deleted. Set up via USB");
        coco_ui_setup_notice("OpenAI key deleted.\nSet up via USB, then restart Coco.");
    } else {
        lv_label_set_text(reset_key_label, "Busy or failed. Try again later");
    }
}
static void show_key_event(lv_event_t *event)
{
    (void)event;
    if (key_panel) return;
    char *key = lv_malloc(COCO_API_KEY_MAX + 1);
    if (!key) return;
    esp_err_t err = coco_settings_key_read(key, COCO_API_KEY_MAX + 1);
    key_panel = lv_obj_create(lv_screen_active());
    lv_obj_set_pos(key_panel, 0, 0); lv_obj_set_size(key_panel, 480, 480);
    lv_obj_set_style_bg_color(key_panel, lv_color_hex(0x101010), 0);
    lv_obj_set_style_bg_opa(key_panel, LV_OPA_COVER, 0);
    lv_obj_set_style_pad_all(key_panel, 0, 0);
    lv_obj_set_style_radius(key_panel, 0, 0);
    lv_obj_remove_flag(key_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = label(key_panel, "Saved OpenAI key");
    lv_obj_set_style_text_font(title, &coco_large_font, 0); lv_obj_set_pos(title, 16, 18);
    lv_obj_t *close = button(key_panel, LV_SYMBOL_CLOSE, 420, 8, 48);
    lv_obj_add_event_cb(close, close_key_view, LV_EVENT_CLICKED, NULL);
    lv_obj_t *content = lv_obj_create(key_panel);
    lv_obj_set_pos(content, 12, 72); lv_obj_set_size(content, 456, 396);
    lv_obj_set_style_bg_color(content, lv_color_hex(0x101010), 0);
    lv_obj_set_style_pad_all(content, 12, 0);
    key_value = label(content, err == ESP_OK ? key : err == ESP_ERR_NVS_NOT_FOUND ? "No saved key." : "Could not read the key.");
    lv_obj_set_style_text_font(key_value, &coco_large_font, 0);
    lv_obj_set_width(key_value, 428);
    lv_label_set_long_mode(key_value, LV_LABEL_LONG_MODE_WRAP);
    mbedtls_platform_zeroize(key, COCO_API_KEY_MAX + 1); lv_free(key);
}
static void slider_event(lv_event_t *event)
{
    lv_obj_t *slider = lv_event_get_target_obj(event);
    int value = lv_slider_get_value(slider);
    if (lv_event_get_user_data(event)) {
        atomic_store(&volume, value);
        lv_label_set_text_fmt(volume_label, "Volume  %d%%", value);
    } else {
        scale = value; mochi_set_scale(scale);
        lv_label_set_text_fmt(scale_label, "Character size  %d%%", scale);
    }
    coco_store_preferences(scale, atomic_load(&volume));
}
static void slider(lv_obj_t *parent, int y, int min, int max, int value, void *kind)
{
    lv_obj_t *obj = lv_slider_create(parent);
    lv_obj_set_pos(obj, 20, y); lv_obj_set_size(obj, 360, 18);
    lv_slider_set_range(obj, min, max); lv_slider_set_value(obj, value, LV_ANIM_OFF);
    lv_obj_add_event_cb(obj, slider_event, LV_EVENT_VALUE_CHANGED, kind);
}
static void history_text(const char *q, const char *a, const char *sources)
{
    lv_label_set_text_fmt(question, "Question\n%s", q[0] ? q : "No conversation yet.");
    lv_label_set_text_fmt(answer, "Answer\n%s%s%s", a, sources && sources[0] ? "\n\nSources\n" : "", sources ? sources : "");
}
static void editor_open(lv_event_t *event)
{
    (void)event;
    if (!text_callback(NULL)) return;
    coco_keyboard_commit(); mochi_pause();
    lv_label_set_text(editor_hint, "Enter a message");
    lv_obj_remove_flag(editor, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(input, LV_STATE_FOCUSED);
}
static void editor_event(lv_event_t *event)
{
    coco_keyboard_commit();
    if (lv_event_get_code(event) == LV_EVENT_CANCEL) {
        text_callback(""); lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN); return;
    }
    const char *text = lv_textarea_get_text(input);
    if (!text[0]) return;
    if (strlen(text) > 1024) {
        lv_label_set_text(editor_hint, "Message is too long"); return;
    }
    if (!text_callback(text)) {
        lv_label_set_text(editor_hint, "Check your connection"); return;
    }
    lv_textarea_set_text(input, "");
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
}
static void editor_close(lv_event_t *event)
{
    (void)event;
    coco_keyboard_commit(); text_callback("");
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
}
void coco_ui_create(lv_obj_t *root, coco_mic_event_t microphone, coco_text_event_t text_input,
                    esp_err_t (*reset_key)(void))
{
    text_callback = text_input;
    reset_key_callback = reset_key;
    const coco_saved_t *saved = coco_store_init();
    scale = saved->scale; atomic_store(&volume, saved->volume);
    mochi_create(root); mochi_set_scale(scale);
    lv_obj_t *gear = button(root, LV_SYMBOL_SETTINGS, 416, 16, 48);
    lv_obj_add_event_cb(gear, open_settings, LV_EVENT_CLICKED, NULL);
    mic_button = button(root, LV_SYMBOL_AUDIO, 136, 398, 68);
    lv_obj_set_size(mic_button, 288, 68);
    lv_obj_set_style_radius(mic_button, 20, 0);
    lv_obj_set_style_pad_all(mic_button, 12, 0);
    mic_icon = lv_obj_get_child(mic_button, 0);
    lv_obj_align(mic_icon, LV_ALIGN_LEFT_MID, 11, 0);
    mic_text = label(mic_button, "");
    // 288px box - 24px padding - 36px icon region = 228px caption region.
    lv_obj_set_width(mic_text, 228);
    lv_obj_align(mic_text, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_set_style_text_align(mic_text, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_remove_flag(mic_text, LV_OBJ_FLAG_CLICKABLE);
    draw_microphone();
    lv_obj_add_flag(mic_button, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(mic_button, microphone, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(mic_button, microphone, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(mic_button, microphone, LV_EVENT_PRESS_LOST, NULL);
    text_button = button(root, LV_SYMBOL_EDIT, 56, 398, 68);
    lv_obj_set_style_radius(text_button, 20, 0);
    lv_obj_add_event_cb(text_button, editor_open, LV_EVENT_CLICKED, NULL);
    settings = lv_obj_create(root);
    lv_obj_set_pos(settings, 0, 0); lv_obj_set_size(settings, 480, 480);
    lv_obj_set_style_radius(settings, 0, 0); lv_obj_set_style_border_width(settings, 0, 0);
    lv_obj_set_style_pad_all(settings, 0, 0);
    lv_obj_set_style_bg_color(settings, lv_color_hex(0x101010), 0);
    lv_obj_remove_flag(settings, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *title = label(settings, "Settings"); lv_obj_set_pos(title, 24, 22);
    lv_obj_t *back = button(settings, LV_SYMBOL_CLOSE, 416, 12, 48);
    lv_obj_add_event_cb(back, close_settings, LV_EVENT_CLICKED, NULL);
    lv_obj_t *tabs = lv_tabview_create(settings);
    settings_tabs = tabs;
    lv_obj_set_pos(tabs, 0, 72); lv_obj_set_size(tabs, 480, 408);
    lv_tabview_set_tab_bar_size(tabs, 46);
    lv_obj_t *preferences = lv_tabview_add_tab(tabs, "Settings");
    lv_obj_t *history = lv_tabview_add_tab(tabs, "History");
    lv_obj_set_style_bg_color(preferences, lv_color_hex(0x101010), 0);
    lv_obj_set_style_bg_opa(preferences, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(history, lv_color_hex(0x101010), 0);
    lv_obj_set_style_bg_opa(history, LV_OPA_COVER, 0);
    scale_label = label(preferences, ""); lv_obj_set_pos(scale_label, 20, 24);
    lv_label_set_text_fmt(scale_label, "Character size  %d%%", scale);
    slider(preferences, 86, 50, 150, scale, NULL);
    volume_label = label(preferences, ""); lv_obj_set_pos(volume_label, 20, 144);
    lv_label_set_text_fmt(volume_label, "Volume  %d%%", atomic_load(&volume));
    slider(preferences, 214, 0, 100, atomic_load(&volume), (void *)1);
    lv_obj_t *reset_button = lv_button_create(preferences);
    lv_obj_set_pos(reset_button, 20, 334); lv_obj_set_size(reset_button, 400, 56);
    lv_obj_set_style_bg_color(reset_button, lv_color_hex(0x713535), 0);
    lv_obj_set_style_shadow_width(reset_button, 0, 0);
    reset_key_label = label(reset_button, "Delete OpenAI key");
    lv_obj_set_style_text_font(reset_key_label, &coco_large_font, 0);
    lv_obj_center(reset_key_label);
    lv_obj_add_event_cb(reset_button, reset_key_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *view_key = lv_button_create(preferences);
    lv_obj_set_pos(view_key, 20, 260); lv_obj_set_size(view_key, 400, 56);
    lv_obj_t *view_label = label(view_key, "View OpenAI key");
    lv_obj_set_style_text_font(view_label, &coco_large_font, 0); lv_obj_center(view_label);
    lv_obj_add_event_cb(view_key, show_key_event, LV_EVENT_CLICKED, NULL);
    lv_obj_set_flex_flow(history, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_row(history, 24, 0);
    question = label(history, ""); answer = label(history, ""); status = label(history, "");
    lv_obj_set_width(question, lv_pct(100)); lv_obj_set_width(answer, lv_pct(100));
    lv_obj_set_width(status, lv_pct(100));
    lv_label_set_long_mode(question, LV_LABEL_LONG_MODE_WRAP);
    lv_label_set_long_mode(answer, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_set_style_text_font(title, &coco_large_font, 0);
    lv_obj_set_style_text_font(lv_tabview_get_tab_bar(tabs), &coco_large_font, 0);
    lv_obj_set_style_text_font(scale_label, &coco_large_font, 0);
    lv_obj_set_style_text_font(volume_label, &coco_large_font, 0);
    lv_obj_set_style_text_font(question, &coco_large_font, 0);
    lv_obj_set_style_text_font(answer, &coco_large_font, 0);
    lv_obj_set_style_text_font(status, &coco_large_font, 0);
    history_text(saved->question, saved->answer, saved->sources);
    lv_obj_add_flag(settings, LV_OBJ_FLAG_HIDDEN);
    editor = lv_obj_create(root);
    lv_obj_set_pos(editor, 0, 0); lv_obj_set_size(editor, 480, 480);
    lv_obj_set_style_radius(editor, 0, 0); lv_obj_set_style_border_width(editor, 0, 0);
    lv_obj_set_style_pad_all(editor, 0, 0);
    lv_obj_set_style_bg_color(editor, lv_color_hex(0x101010), 0);
    lv_obj_remove_flag(editor, LV_OBJ_FLAG_SCROLLABLE);
    editor_hint = label(editor, "Enter a message"); lv_obj_set_pos(editor_hint, 16, 18);
    lv_obj_set_style_text_font(editor_hint, &coco_large_font, 0);
    lv_obj_t *close = button(editor, LV_SYMBOL_CLOSE, 420, 8, 48);
    lv_obj_add_event_cb(close, editor_close, LV_EVENT_CLICKED, NULL);
    input = lv_textarea_create(editor);
    lv_obj_set_pos(input, 12, 66); lv_obj_set_size(input, 456, 102);
    lv_obj_set_style_text_font(input, &coco_large_font, 0);
    lv_textarea_set_max_length(input, 1024);
    keyboard = coco_keyboard_create(editor, input);
    lv_obj_set_align(keyboard, LV_ALIGN_TOP_LEFT);
    lv_obj_set_pos(keyboard, 0, 180); lv_obj_set_size(keyboard, 480, 300);
    lv_obj_add_event_cb(keyboard, editor_event, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keyboard, editor_event, LV_EVENT_CANCEL, NULL);
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
    coco_ui_state("offline", NULL);
}
void coco_ui_state(const char *expression, const char *error)
{
    if (error) error_latched = true;
    else if (!strcmp(expression, "listening") || !strcmp(expression, "focus") ||
             !strcmp(expression, "complete")) error_latched = false;
    bool recording = !strcmp(expression, "listening");
    bool sending = !strcmp(expression, "focus") || !strcmp(expression, "thinking");
    bool playing = !strcmp(expression, "speaking");
    bool offline = !strcmp(expression, "offline");
    lv_label_set_text(mic_icon, recording ? LV_SYMBOL_BULLET : sending ? LV_SYMBOL_UPLOAD :
                      playing ? LV_SYMBOL_VOLUME_MAX : "");
    lv_label_set_text(mic_text, recording ? "Recording..." : sending ? "Sending..." :
                      playing ? "Answering..." : "Hold to talk");
    if (recording || sending || playing) lv_obj_add_flag(mic_drawing, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(mic_drawing, LV_OBJ_FLAG_HIDDEN);
    lv_obj_set_style_bg_color(mic_button, lv_color_hex(recording ? 0x9e3333 : playing ? 0x246949 : 0x252525), 0);
    /* Keep release events enabled while recording; reject new turns in main. */
    if (sending || playing || offline) lv_obj_add_state(mic_button, LV_STATE_DISABLED);
    else lv_obj_remove_state(mic_button, LV_STATE_DISABLED);
    if (sending || playing || recording) lv_obj_add_state(text_button, LV_STATE_DISABLED);
    else lv_obj_remove_state(text_button, LV_STATE_DISABLED);
    if (error) lv_label_set_text(status, error);
    else if (playing) lv_label_set_text(status, "AI voice response");
    else if (!strcmp(expression, "listening") || !strcmp(expression, "complete")) lv_label_set_text(status, "");
    mochi_show(error_latched ? "error" : offline ? "idle" : expression);
}
void coco_ui_setup_notice(const char *message)
{
    coco_ui_state("offline", NULL);
    lv_obj_add_state(text_button, LV_STATE_DISABLED);
    lv_label_set_text(mic_text, "Set up via USB");
    if (!setup_notice) {
        setup_notice = lv_label_create(lv_screen_active());
        lv_obj_set_pos(setup_notice, 24, 330);
        lv_obj_set_width(setup_notice, 432);
        lv_obj_set_style_text_font(setup_notice, &coco_hangul_font, 0);
        lv_obj_set_style_text_align(setup_notice, LV_TEXT_ALIGN_CENTER, 0);
        lv_obj_set_style_bg_color(setup_notice, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(setup_notice, LV_OPA_COVER, 0);
        lv_label_set_long_mode(setup_notice, LV_LABEL_LONG_MODE_WRAP);
    }
    lv_label_set_text(setup_notice, message);
    // Keep the existing settings button above this notice if Settings is opened.
    lv_obj_move_to_index(setup_notice, 1);
}
void coco_ui_reply(const coco_openai_reply_t *reply)
{
    coco_store_reply(reply);
    history_text(reply->question ? reply->question : "", reply->text, reply->sources);
}
int coco_ui_volume(void) { return atomic_load(&volume); }
void coco_ui_failure(const char *q, const char *a, const char *reason)
{
    size_t answer_bytes = a ? strlen(a) : 0;
    if (answer_bytes > 7600) {
        answer_bytes = 7600;
        while (((unsigned char)a[answer_bytes] & 0xc0) == 0x80) --answer_bytes;
    }
    size_t capacity = answer_bytes + strlen(reason) + 32;
    char *message = lv_malloc(capacity);
    if (message) {
        lv_snprintf(message, capacity, "%.*s%sError details\n%s", (int)answer_bytes, a ? a : "", answer_bytes ? "\n\n" : "", reason);
        coco_openai_reply_t entry = {.question = (char *)(q ? q : "Voice question"), .text = message};
        coco_ui_reply(&entry);
        lv_free(message);
    }
    coco_ui_state("error", reason);
}
void coco_ui_show_history(void)
{
    lv_tabview_set_active(settings_tabs, 1, LV_ANIM_OFF);
    lv_obj_remove_flag(settings, LV_OBJ_FLAG_HIDDEN);
}
