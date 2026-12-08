#include "coco_ui.h"
#include "coco_chat.h"
#include "coco_city.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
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
static bool editing_city;
static lv_obj_t *city_value;
static lv_obj_t *voice_language_dropdown;
static lv_obj_t *local_time_label, *temperature_label;
static lv_obj_t *weather_icons[COCO_WEATHER_SNOW + 1];
static lv_obj_t *city_search_button;
static lv_obj_t *city_results, *city_result_list;
static coco_city_results_t city_matches;
static uint32_t city_query;
static char *message_draft;
static lv_obj_t *key_panel, *key_value;
static lv_obj_t *chat_button, *chat_panel, *chat_list, *chat_badge, *chat_status;
static lv_obj_t *chat_clear_button;
static coco_chat_message_t *chat_snapshot;
static atomic_bool chat_visible;
static uint32_t chat_revision;
static time_t chat_day;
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

static lv_obj_t *weather_shape(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *shape = mic_shape(parent, x, y, w, h, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_color(shape, lv_color_hex(color), 0);
    return shape;
}

static void draw_weather_icons(lv_obj_t *parent)
{
    for (int kind = COCO_WEATHER_CLEAR; kind <= COCO_WEATHER_SNOW; ++kind) {
        lv_obj_t *icon = lv_obj_create(parent);
        lv_obj_remove_style_all(icon);
        lv_obj_remove_flag(icon, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_size(icon, 23, 23);
        lv_obj_set_pos(icon, 150, 5);
        lv_obj_add_flag(icon, LV_OBJ_FLAG_HIDDEN);
        weather_icons[kind] = icon;
        if (kind == COCO_WEATHER_CLEAR) {
            weather_shape(icon, 5, 5, 13, 13, 0xf4c76b);
            weather_shape(icon, 10, 0, 3, 3, 0xf4c76b);
            weather_shape(icon, 10, 20, 3, 3, 0xf4c76b);
            weather_shape(icon, 0, 10, 3, 3, 0xf4c76b);
            weather_shape(icon, 20, 10, 3, 3, 0xf4c76b);
            continue;
        }
        uint32_t cloud = 0xd3dce2;
        int y = kind == COCO_WEATHER_CLOUDY ? 4 : 0;
        weather_shape(icon, 5, y + 1, 12, 12, cloud);
        weather_shape(icon, 1, y + 7, 21, 8, cloud);
        if (kind == COCO_WEATHER_RAIN) {
            weather_shape(icon, 6, 16, 3, 6, 0x77bdf2);
            weather_shape(icon, 14, 16, 3, 6, 0x77bdf2);
        } else if (kind == COCO_WEATHER_SNOW) {
            weather_shape(icon, 5, 17, 4, 4, 0xf4f9ff);
            weather_shape(icon, 14, 18, 4, 4, 0xf4f9ff);
        }
    }
}

static void refresh_local_conditions(lv_timer_t *timer)
{
    (void)timer;
    coco_city_conditions_t current;
    coco_city_conditions_read(&current);
    time_t now = time(NULL);
    char stamp[20] = "---------- --:--";
    if (current.has_time && now >= 1704067200) {
        time_t local = now + current.utc_offset;
        struct tm date;
        if (gmtime_r(&local, &date)) strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M", &date);
    }
    if (strcmp(stamp, lv_label_get_text(local_time_label))) lv_label_set_text(local_time_label, stamp);
    // Hide old weather during an extended outage. The clock still uses the last known offset.
    coco_weather_t weather = now - current.fetched_at <= 30 * 60 ? current.weather : COCO_WEATHER_UNKNOWN;
    char temperature[16] = "--";
    if (weather) snprintf(temperature, sizeof(temperature), "%d°C", current.temperature);
    if (strcmp(temperature, lv_label_get_text(temperature_label))) lv_label_set_text(temperature_label, temperature);
    for (int kind = COCO_WEATHER_CLEAR; kind <= COCO_WEATHER_SNOW; ++kind) {
        if (kind == (int)weather) lv_obj_remove_flag(weather_icons[kind], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(weather_icons[kind], LV_OBJ_FLAG_HIDDEN);
    }
}

static void create_local_conditions(lv_obj_t *root)
{
    lv_obj_t *row = lv_obj_create(root);
    lv_obj_remove_style_all(row);
    lv_obj_remove_flag(row, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(row, 184, 24);
    lv_obj_set_size(row, 220, 32);
    lv_obj_set_style_bg_color(row, lv_color_hex(0x252525), 0);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(row, 12, 0);
    local_time_label = label(row, "---------- --:--");
    lv_obj_set_style_text_font(local_time_label, &lv_font_montserrat_14, 0);
    lv_obj_align(local_time_label, LV_ALIGN_LEFT_MID, 10, 0);
    draw_weather_icons(row);
    temperature_label = label(row, "--");
    lv_obj_set_style_text_font(temperature_label, &lv_font_montserrat_14, 0);
    lv_obj_align(temperature_label, LV_ALIGN_RIGHT_MID, -10, 0);
    lv_timer_create(refresh_local_conditions, 1000, NULL);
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
    coco_city_t city;
    coco_city_read(&city);
    lv_label_set_text(city_value, city.location);
    lv_dropdown_set_selected(voice_language_dropdown, coco_store_voice_language());
    (void)event;
    lv_obj_remove_flag(settings, LV_OBJ_FLAG_HIDDEN);
#if CONFIG_COCO_SIM_CONSOLE
    ESP_LOGI("coco_ui", "Coco settings: open");
#endif
}
static void voice_language_changed(lv_event_t *event)
{
    lv_obj_t *dropdown = lv_event_get_target(event);
    if (!coco_store_set_voice_language(lv_dropdown_get_selected(dropdown))) {
        lv_dropdown_set_selected(dropdown, coco_store_voice_language());
    }
}
static void close_settings(lv_event_t *event)
{
    (void)event;
    reset_key_armed = false;
    lv_label_set_text(reset_key_label, "Delete OpenAI key");
    lv_obj_add_flag(settings, LV_OBJ_FLAG_HIDDEN);
#if CONFIG_COCO_SIM_CONSOLE
    ESP_LOGI("coco_ui", "Coco settings: closed");
#endif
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
bool coco_ui_chat_open(void) { return atomic_load(&chat_visible); }

void coco_ui_chat_status(const char *message)
{
    lv_label_set_text(chat_status, message ? message : "");
}

static void chat_refresh(lv_timer_t *timer)
{
    (void)timer;
    if (!coco_chat_is_configured()) {
        lv_obj_add_flag(chat_button, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    lv_obj_remove_flag(chat_button, LV_OBJ_FLAG_HIDDEN);
    uint32_t revision = coco_chat_revision();
    time_t day = (time(NULL) + 9 * 3600) / 86400;
    unsigned unread = coco_chat_unread();
    if (unread) {
        lv_label_set_text_fmt(chat_badge, "%u", unread);
        lv_obj_remove_flag(chat_badge, LV_OBJ_FLAG_HIDDEN);
    } else lv_obj_add_flag(chat_badge, LV_OBJ_FLAG_HIDDEN);
    if (!coco_ui_chat_open() || (revision == chat_revision && day == chat_day)) return;
    chat_revision = revision;
    chat_day = day;
    lv_obj_clean(chat_list);
    size_t count = chat_snapshot ? coco_chat_snapshot(chat_snapshot) : 0;
    if (count) lv_obj_remove_state(chat_clear_button, LV_STATE_DISABLED);
    else lv_obj_add_state(chat_clear_button, LV_STATE_DISABLED);
    if (!count) label(chat_list, "No messages today or yesterday.");
    for (size_t i = 0; i < count; ++i) {
        coco_chat_message_t *entry = &chat_snapshot[i];
        time_t local = entry->date + 9 * 3600;
        struct tm timestamp;
        gmtime_r(&local, &timestamp);
        char clock_text[17];
        strftime(clock_text, sizeof(clock_text), "%Y-%m-%d %H:%M", &timestamp);
        lv_obj_t *row = lv_obj_create(chat_list);
        lv_obj_set_size(row, lv_pct(100), LV_SIZE_CONTENT);
        lv_obj_set_style_bg_opa(row, LV_OPA_TRANSP, 0);
        lv_obj_set_style_border_width(row, 0, 0);
        lv_obj_set_style_pad_all(row, 0, 0);
        lv_obj_remove_flag(row, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
        lv_obj_set_flex_align(row, entry->outgoing ? LV_FLEX_ALIGN_START : LV_FLEX_ALIGN_END,
                             LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
        lv_obj_t *bubble = label(row, "");
        lv_obj_set_style_max_width(bubble, lv_pct(80), 0);
        lv_label_set_long_mode(bubble, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_set_style_bg_color(bubble, lv_color_hex(entry->outgoing ? 0x194b61 : 0x252525), 0);
        lv_obj_set_style_bg_opa(bubble, LV_OPA_COVER, 0);
        lv_obj_set_style_radius(bubble, 12, 0);
        lv_obj_set_style_pad_all(bubble, 10, 0);
        lv_label_set_text_fmt(bubble, "%s %s\n%s", coco_chat_display_name(entry->outgoing), clock_text, entry->text);
    }
    if (count) lv_obj_scroll_to_view(lv_obj_get_child(chat_list, -1), LV_ANIM_OFF);
}

static void cancel_chat_clear(lv_event_t *event)
{
    lv_msgbox_close(lv_event_get_user_data(event));
}

static void confirm_chat_clear(lv_event_t *event)
{
    lv_msgbox_close(lv_event_get_user_data(event));
    esp_err_t result = coco_chat_clear();
    if (result == ESP_OK) {
        mbedtls_platform_zeroize(chat_snapshot, COCO_CHAT_CAPACITY * sizeof(*chat_snapshot));
        chat_refresh(NULL);
    }
    coco_ui_chat_status(result == ESP_OK ? "Chat cleared." : "Could not clear chat. Try again.");
}

static void open_chat_clear(lv_event_t *event)
{
    (void)event;
    lv_obj_t *dialog = lv_msgbox_create(NULL);
    if (!dialog) return;
    lv_obj_set_width(dialog, 396);
    lv_obj_set_style_bg_color(dialog, lv_color_hex(0x252525), 0);
    lv_obj_set_style_border_color(dialog, lv_color_hex(0x444444), 0);
    lv_obj_set_style_bg_color(lv_obj_get_parent(dialog), lv_color_black(), 0);
    lv_obj_set_style_bg_opa(lv_obj_get_parent(dialog), LV_OPA_60, 0);
    lv_obj_t *title = lv_msgbox_add_title(dialog, "Clear chat?");
    lv_obj_set_style_bg_color(lv_msgbox_get_header(dialog), lv_color_hex(0x252525), 0);
    lv_obj_set_style_text_font(title, &coco_large_font, 0);
    lv_obj_set_style_text_color(title, lv_color_hex(0xeee8df), 0);
    lv_obj_t *body = lv_msgbox_add_text(dialog, "Remove all messages saved on Coco. Telegram keeps its copy.");
    lv_obj_set_style_text_font(body, &coco_hangul_font, 0);
    lv_obj_set_style_text_color(body, lv_color_hex(0xeee8df), 0);
    lv_obj_t *cancel = lv_msgbox_add_footer_button(dialog, "Cancel");
    lv_obj_t *clear = lv_msgbox_add_footer_button(dialog, "Clear chat");
    lv_obj_set_size(cancel, 130, 44);
    lv_obj_set_size(clear, 130, 44);
    lv_obj_set_style_height(lv_msgbox_get_footer(dialog), 56, 0);
    lv_obj_set_style_bg_color(cancel, lv_color_hex(0x3b3b3b), 0);
    lv_obj_set_style_bg_color(clear, lv_color_hex(0x8e3440), 0);
    lv_obj_add_event_cb(cancel, cancel_chat_clear, LV_EVENT_CLICKED, dialog);
    lv_obj_add_event_cb(clear, confirm_chat_clear, LV_EVENT_CLICKED, dialog);
}

static void switch_chat(lv_event_t *event)
{
    bool open = lv_event_get_user_data(event) != NULL;
    atomic_store(&chat_visible, open);
    coco_chat_set_open(open);
    lv_obj_t *parent = open ? chat_panel : lv_screen_active();
    lv_obj_set_parent(text_button, parent);
    lv_obj_set_parent(mic_button, parent);
    lv_obj_set_pos(text_button, 56, 398);
    lv_obj_set_pos(mic_button, 136, 398);
    if (open) {
        chat_revision = UINT32_MAX;
        lv_obj_remove_flag(chat_panel, LV_OBJ_FLAG_HIDDEN);
        coco_ui_chat_status(NULL);
        chat_refresh(NULL);
        mochi_pause();
    } else {
        lv_obj_add_flag(chat_panel, LV_OBJ_FLAG_HIDDEN);
        // Keep the editor and settings above the reparented controls.
        lv_obj_move_foreground(settings);
        lv_obj_move_foreground(editor);
        if (!lv_obj_has_state(mic_button, LV_STATE_DISABLED)) mochi_show("idle");
    }
}
static void show_editor(const char *hint)
{
    coco_keyboard_commit(); mochi_pause();
    lv_label_set_text(editor_hint, hint);
    lv_obj_remove_flag(editor, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_state(input, LV_STATE_FOCUSED);
#if CONFIG_COCO_SIM_CONSOLE
    ESP_LOGI("coco_ui", "Coco editor: open");
#endif
}

static void editor_open(lv_event_t *event)
{
    (void)event;
    if (text_callback(NULL)) show_editor(coco_ui_chat_open() ? "Chat message" : "Enter a message");
}

static void city_editor_open(lv_event_t *event)
{
    (void)event;
    if (!text_callback(NULL)) return;
    message_draft = lv_strdup(lv_textarea_get_text(input));
    if (!message_draft) { text_callback(""); return; }
    editing_city = true;
    coco_city_t city;
    coco_city_read(&city);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, COCO_CITY_SIZE - 1);
    lv_textarea_set_text(input, "");
    lv_textarea_set_placeholder_text(input, city.location);
    lv_obj_remove_flag(city_search_button, LV_OBJ_FLAG_HIDDEN);
    show_editor("Search for a city");
}
static void editor_hide(void)
{
    if (editing_city) {
        editing_city = false;
        lv_obj_add_flag(city_search_button, LV_OBJ_FLAG_HIDDEN);
        lv_textarea_set_one_line(input, false);
        lv_textarea_set_max_length(input, 1024);
        lv_textarea_set_placeholder_text(input, "");
        lv_textarea_set_text(input, message_draft);
        lv_free(message_draft);
        message_draft = NULL;
    }
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
#if CONFIG_COCO_SIM_CONSOLE
    ESP_LOGI("coco_ui", "Coco editor: closed");
#endif
}

static void city_results_back(lv_event_t *event)
{
    (void)event;
    city_query = 0;
    lv_obj_add_flag(city_results, LV_OBJ_FLAG_HIDDEN);
}

static void city_result_selected(lv_event_t *event)
{
    size_t index = (uintptr_t)lv_event_get_user_data(event);
    if (index >= city_matches.count) return;
    const coco_city_t *selected = &city_matches.items[index];
    if (!coco_city_save(selected)) {
        lv_label_set_text(editor_hint, "Could not save the city");
        city_results_back(NULL);
        return;
    }
    lv_label_set_text(city_value, selected->location);
    city_results_back(NULL);
    text_callback("");
    editor_hide();
}

static void city_results_refresh(lv_timer_t *timer)
{
    (void)timer;
    if (!city_query || !coco_city_search_result(city_query, &city_matches)) return;
    city_query = 0;
    lv_obj_clean(city_result_list);
    if (city_matches.failed || !city_matches.count) {
        label(city_result_list, city_matches.failed ? "City search failed. Try again." : "No matching cities.");
        return;
    }
    for (size_t i = 0; i < city_matches.count; ++i) {
        lv_obj_t *row = lv_button_create(city_result_list);
        lv_obj_set_size(row, lv_pct(100), 64);
        lv_obj_set_style_bg_color(row, lv_color_hex(0x252525), 0);
        lv_obj_set_style_shadow_width(row, 0, 0);
        lv_obj_add_event_cb(row, city_result_selected, LV_EVENT_CLICKED, (void *)(uintptr_t)i);
        lv_obj_t *name = label(row, city_matches.items[i].location);
        lv_obj_set_width(name, lv_pct(100));
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_WRAP);
        lv_obj_center(name);
    }
    lv_obj_scroll_to_y(city_result_list, 0, LV_ANIM_OFF);
}
static void editor_event(lv_event_t *event)
{
    coco_keyboard_commit();
    if (lv_event_get_code(event) == LV_EVENT_CANCEL) {
        text_callback(""); editor_hide(); return;
    }
    const char *text = lv_textarea_get_text(input);
    if (!text[0]) return;
    if (editing_city) {
        while (*text == ' ') ++text;
        size_t length = strlen(text);
        while (length && text[length - 1] == ' ') --length;
        if (!length || length >= COCO_CITY_SIZE) {
            lv_label_set_text(editor_hint, "Enter a shorter city name"); return;
        }
        char city[COCO_CITY_SIZE];
        memcpy(city, text, length);
        city[length] = '\0';
        city_query = coco_city_search(city);
        if (!city_query) { lv_label_set_text(editor_hint, "City search is unavailable"); return; }
        lv_obj_clean(city_result_list);
        label(city_result_list, "Searching...");
        lv_obj_move_foreground(city_results);
        lv_obj_remove_flag(city_results, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    if (strlen(text) > 1024) {
        lv_label_set_text(editor_hint, "Message is too long"); return;
    }
    if (!text_callback(text)) {
        lv_label_set_text(editor_hint, "Check your connection"); return;
    }
    lv_textarea_set_text(input, "");
    editor_hide();
}
static void editor_close(lv_event_t *event)
{
    (void)event;
    coco_keyboard_commit(); text_callback("");
    editor_hide();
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
    create_local_conditions(root);
    chat_button = button(root, "", 16, 16, 48);
    lv_obj_add_flag(chat_button, LV_OBJ_FLAG_HIDDEN);
    static const lv_point_precise_t plane[] = {{0, 9}, {20, 1}, {15, 20}, {9, 14}, {20, 1}, {7, 12}, {0, 9}};
    lv_obj_t *plane_icon = lv_line_create(chat_button);
    lv_line_set_points(plane_icon, plane, sizeof(plane) / sizeof(plane[0]));
    lv_obj_set_style_line_color(plane_icon, lv_color_hex(0xeee8df), 0);
    lv_obj_set_style_line_width(plane_icon, 2, 0);
    lv_obj_center(plane_icon);
    lv_obj_add_event_cb(chat_button, switch_chat, LV_EVENT_CLICKED, chat_button);
    chat_badge = label(chat_button, "");
    lv_obj_add_flag(chat_button, LV_OBJ_FLAG_OVERFLOW_VISIBLE);
    lv_obj_align(chat_badge, LV_ALIGN_TOP_RIGHT, 15, -12);
    lv_obj_set_style_bg_color(chat_badge, lv_color_hex(0xb52f41), 0);
    lv_obj_set_style_bg_opa(chat_badge, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(chat_badge, LV_RADIUS_CIRCLE, 0);
    lv_obj_set_style_pad_hor(chat_badge, 5, 0);
    lv_obj_add_flag(chat_badge, LV_OBJ_FLAG_HIDDEN);
    mic_button = button(root, LV_SYMBOL_AUDIO, 136, 398, 68);
    lv_obj_set_size(mic_button, 288, 68);
    lv_obj_set_style_radius(mic_button, 20, 0);
    lv_obj_set_style_pad_all(mic_button, 12, 0);
    // Keep the app's state colors while LVGL blocks input during startup and replies.
    lv_obj_set_style_recolor_opa(mic_button, LV_OPA_TRANSP, LV_STATE_DISABLED);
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
    chat_panel = lv_obj_create(root);
    lv_obj_set_pos(chat_panel, 0, 0); lv_obj_set_size(chat_panel, 480, 480);
    lv_obj_set_style_bg_color(chat_panel, lv_color_hex(0x101010), 0);
    lv_obj_set_style_border_width(chat_panel, 0, 0);
    lv_obj_set_style_radius(chat_panel, 0, 0);
    lv_obj_set_style_pad_all(chat_panel, 0, 0);
    lv_obj_remove_flag(chat_panel, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *chat_back = button(chat_panel, LV_SYMBOL_LEFT, 16, 16, 48);
    lv_obj_add_event_cb(chat_back, switch_chat, LV_EVENT_CLICKED, NULL);
    lv_obj_t *chat_title = label(chat_panel, "Chat");
    lv_obj_set_pos(chat_title, 78, 26);
    lv_obj_set_style_text_font(chat_title, &coco_large_font, 0);
    chat_clear_button = button(chat_panel, LV_SYMBOL_TRASH, 416, 16, 48);
    lv_obj_add_event_cb(chat_clear_button, open_chat_clear, LV_EVENT_CLICKED, NULL);
    lv_obj_add_state(chat_clear_button, LV_STATE_DISABLED);
    chat_list = lv_obj_create(chat_panel);
    lv_obj_set_pos(chat_list, 16, 75); lv_obj_set_size(chat_list, 448, 279);
    lv_obj_set_style_bg_opa(chat_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(chat_list, 0, 0);
    lv_obj_set_style_pad_all(chat_list, 0, 0);
    lv_obj_set_style_pad_row(chat_list, 8, 0);
    lv_obj_set_flex_flow(chat_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(chat_list, LV_DIR_VER);
    chat_status = label(chat_panel, "");
    lv_obj_set_pos(chat_status, 24, 360);
    lv_obj_set_width(chat_status, 432);
    lv_label_set_long_mode(chat_status, LV_LABEL_LONG_MODE_WRAP);
    chat_snapshot = heap_caps_malloc(COCO_CHAT_CAPACITY * sizeof(*chat_snapshot), MALLOC_CAP_SPIRAM);
    lv_obj_add_flag(chat_panel, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(chat_refresh, 500, NULL);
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
    lv_obj_t *voice_title = label(preferences, "Voice language");
    lv_obj_set_style_text_font(voice_title, &coco_large_font, 0);
    lv_obj_set_pos(voice_title, 20, 257);
    voice_language_dropdown = lv_dropdown_create(preferences);
    lv_dropdown_set_options(voice_language_dropdown, "auto\nko\neng");
    lv_obj_set_pos(voice_language_dropdown, 290, 245);
    lv_obj_set_size(voice_language_dropdown, 130, 48);
    lv_obj_set_style_bg_color(voice_language_dropdown, lv_color_hex(0x252525), 0);
    lv_obj_set_style_text_color(voice_language_dropdown, lv_color_hex(0xeee8df), 0);
    lv_obj_set_style_text_font(voice_language_dropdown, &coco_hangul_font, 0);
    lv_dropdown_set_selected(voice_language_dropdown, coco_store_voice_language());
    lv_obj_add_event_cb(voice_language_dropdown, voice_language_changed, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_t *reset_button = lv_button_create(preferences);
    lv_obj_set_pos(reset_button, 20, 466); lv_obj_set_size(reset_button, 400, 56);
    lv_obj_set_style_bg_color(reset_button, lv_color_hex(0x713535), 0);
    lv_obj_set_style_shadow_width(reset_button, 0, 0);
    reset_key_label = label(reset_button, "Delete OpenAI key");
    lv_obj_set_style_text_font(reset_key_label, &coco_large_font, 0);
    lv_obj_center(reset_key_label);
    lv_obj_add_event_cb(reset_button, reset_key_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *view_key = lv_button_create(preferences);
    lv_obj_set_pos(view_key, 20, 392); lv_obj_set_size(view_key, 400, 56);
    lv_obj_t *view_label = label(view_key, "View OpenAI key");
    lv_obj_set_style_text_font(view_label, &coco_large_font, 0); lv_obj_center(view_label);
    lv_obj_add_event_cb(view_key, show_key_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *city_button = lv_button_create(preferences);
    lv_obj_set_pos(city_button, 20, 310); lv_obj_set_size(city_button, 400, 64);
    lv_obj_set_style_bg_color(city_button, lv_color_hex(0x252525), 0);
    lv_obj_set_style_shadow_width(city_button, 0, 0);
    lv_obj_t *city_title = label(city_button, "City");
    lv_obj_set_style_text_font(city_title, &coco_large_font, 0);
    lv_obj_align(city_title, LV_ALIGN_LEFT_MID, 2, 0);
    city_value = label(city_button, "");
    lv_obj_set_width(city_value, 266);
    lv_label_set_long_mode(city_value, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(city_value, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_align(city_value, LV_ALIGN_RIGHT_MID, -2, 0);
    lv_obj_add_event_cb(city_button, city_editor_open, LV_EVENT_CLICKED, NULL);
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
    city_search_button = lv_button_create(editor);
    lv_obj_set_pos(city_search_button, 330, 118); lv_obj_set_size(city_search_button, 138, 48);
    lv_obj_set_style_bg_color(city_search_button, lv_color_hex(0x194b61), 0);
    lv_obj_t *search_label = label(city_search_button, "Search");
    lv_obj_set_style_text_font(search_label, &coco_large_font, 0);
    lv_obj_center(search_label);
    lv_obj_add_event_cb(city_search_button, editor_event, LV_EVENT_CLICKED, NULL);
    lv_obj_add_flag(city_search_button, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
    city_results = lv_obj_create(root);
    lv_obj_set_size(city_results, 480, 480);
    lv_obj_set_style_bg_color(city_results, lv_color_hex(0x101010), 0);
    lv_obj_set_style_border_width(city_results, 0, 0);
    lv_obj_set_style_radius(city_results, 0, 0);
    lv_obj_set_style_pad_all(city_results, 0, 0);
    lv_obj_remove_flag(city_results, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_t *results_back = button(city_results, LV_SYMBOL_LEFT, 16, 16, 48);
    lv_obj_add_event_cb(results_back, city_results_back, LV_EVENT_CLICKED, NULL);
    lv_obj_t *results_title = label(city_results, "Select a city");
    lv_obj_set_pos(results_title, 78, 26);
    lv_obj_set_style_text_font(results_title, &coco_large_font, 0);
    city_result_list = lv_obj_create(city_results);
    lv_obj_set_pos(city_result_list, 16, 76); lv_obj_set_size(city_result_list, 448, 388);
    lv_obj_set_style_bg_opa(city_result_list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(city_result_list, 0, 0);
    lv_obj_set_style_pad_all(city_result_list, 0, 0);
    lv_obj_set_style_pad_row(city_result_list, 8, 0);
    lv_obj_set_flex_flow(city_result_list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_scroll_dir(city_result_list, LV_DIR_VER);
    lv_obj_add_flag(city_results, LV_OBJ_FLAG_HIDDEN);
    lv_timer_create(city_results_refresh, 150, NULL);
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
    if (!coco_ui_chat_open()) mochi_show(error_latched ? "error" : offline ? "idle" : expression);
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
    open_settings(NULL);
}
