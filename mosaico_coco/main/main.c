#include <stdbool.h>
#include <stdatomic.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "bsp/esp_mosaico.h"
#include "coco_keyboard.h"
#include "mochi.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#define SAMPLE_RATE 24000
#define CHUNK_SAMPLES (SAMPLE_RATE / 50)
#define MAX_SAMPLES (SAMPLE_RATE * 8)
#define MIN_SAMPLES (SAMPLE_RATE / 4)
#define WIFI_READY BIT0

static const char *TAG = "mosaico_coco";
static EventGroupHandle_t wifi_state;
static int16_t codec_frames[CHUNK_SAMPLES * 4];
static QueueHandle_t text_requests;
static char conversation_id[33];
static lv_obj_t *bubble, *bubble_tail, *answer_label, *editor, *input, *keyboard;
static lv_obj_t *voice_hint;
static lv_timer_t *waiting_face_timer;
static uint32_t sending_tick;

enum { TURN_OFFLINE, TURN_IDLE, TURN_EDITING, TURN_TOUCH, TURN_RELEASED, TURN_BUTTON, TURN_REQUEST };
static atomic_int turn = TURN_OFFLINE;

typedef struct {
    char text[1025];
} text_request_t;

static bool change_turn(int from, int to)
{
    return atomic_compare_exchange_strong(&turn, &from, to);
}

static void ready_for_input(void)
{
    atomic_store(&turn, TURN_IDLE);
    ESP_LOGI(TAG, "Mochi input: ready");
}

static void show_face_status_locked(const char *expression, const char *reply, const char *status)
{
    if (waiting_face_timer) {
        lv_timer_pause(waiting_face_timer);
        if (!strcmp(expression, "focus")) {
            sending_tick = lv_tick_get();
        } else if (!reply && !status && !strcmp(expression, "thinking")) {
            const uint32_t elapsed = lv_tick_elaps(sending_tick);
            if (elapsed < 250) {
                // Let the sending pose reach the LCD without delaying the request.
                lv_timer_set_period(waiting_face_timer, 250 - elapsed);
                lv_timer_reset(waiting_face_timer);
                lv_timer_resume(waiting_face_timer);
                return;
            }
        }
    }
    mochi_show(expression);
    if (!status && !reply) {
        if (!strcmp(expression, "listening")) status = "녹음 중, 떼면 전송";
        else if (!strcmp(expression, "focus")) status = "보내는 중";
        else if (!strcmp(expression, "thinking")) status = "답변을 기다리는 중";
    }
    lv_label_set_text(voice_hint, status ? status : "누르고 말하기");
    if (reply) {
        lv_label_set_text(answer_label, reply);
        lv_obj_remove_flag(bubble, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(bubble_tail, LV_OBJ_FLAG_HIDDEN);
        lv_obj_scroll_to_y(bubble, 0, LV_ANIM_OFF);
    } else {
        lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(bubble_tail, LV_OBJ_FLAG_HIDDEN);
    }
}

static void show_face_locked(const char *expression, const char *reply)
{
    show_face_status_locked(expression, reply, NULL);
}

static void show_waiting_face(lv_timer_t *timer)
{
    (void)timer;
    show_face_locked("thinking", NULL);
}

static void show_face(const char *expression, const char *reply)
{
    if (answer_label && bsp_display_lock(-1)) {
        show_face_locked(expression, reply);
        bsp_display_unlock();
    }
}

static void speech_area_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED && change_turn(TURN_IDLE, TURN_TOUCH)) {
        ESP_LOGI(TAG, "Mochi input: busy");
        show_face_locked("listening", NULL);
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && change_turn(TURN_TOUCH, TURN_RELEASED)) {
        show_face_locked("focus", NULL);
    }
}

static void close_editor(void)
{
    coco_keyboard_commit();
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
}

static void send_click(lv_event_t *event)
{
    (void)event;
    const char *text = lv_textarea_get_text(input);
    if (!text[0] || atomic_load(&turn) != TURN_EDITING) return;
    if (strlen(text) >= sizeof(((text_request_t *)0)->text)) {
        lv_textarea_set_placeholder_text(input, "메시지가 너무 길어요");
        return;
    }
    text_request_t request = {0};
    strcpy(request.text, text);
    if (!change_turn(TURN_EDITING, TURN_REQUEST)) return;
    if (xQueueSend(text_requests, &request, 0) == pdPASS) {
        close_editor();
        show_face_locked("focus", NULL);
        lv_textarea_set_text(input, "");
    } else atomic_store(&turn, TURN_EDITING);
}

static void keyboard_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_CLICKED && change_turn(TURN_IDLE, TURN_EDITING)) {
        ESP_LOGI(TAG, "Mochi input: busy");
        coco_keyboard_commit();
        mochi_pause();
        lv_obj_remove_flag(editor, LV_OBJ_FLAG_HIDDEN);
        lv_obj_remove_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_state(input, LV_STATE_FOCUSED);
    } else if (code == LV_EVENT_READY) {
        send_click(event);
    } else if (code == LV_EVENT_CANCEL && change_turn(TURN_EDITING, TURN_IDLE)) {
        close_editor();
        mochi_show("idle");
        ESP_LOGI(TAG, "Mochi input: ready");
    }
}

static lv_obj_t *make_area(lv_obj_t *parent, int y)
{
    lv_obj_t *area = lv_obj_create(parent);
    lv_obj_remove_style_all(area);
    lv_obj_remove_flag(area, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(area, 0, y);
    lv_obj_set_size(area, 480, 240);
    return area;
}

static void start_screen(void)
{
    bsp_display_config_t display = BSP_DISPLAY_DEFAULT_CONFIG();
    // Use partial refresh because the BSP's QSPI bus caps transfers at eight full-width rows.
    display.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE;
    display.buffer_height = 8;
    if (!bsp_display_start_with_config(&display) || !bsp_display_lock(-1)) {
        ESP_LOGE(TAG, "Could not initialize the display");
        return;
    }
    lv_obj_t *root = lv_screen_active();
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(0xb3a998), 0);
    lv_obj_set_style_text_font(root, &coco_hangul_font, 0);
    mochi_create(root);

    lv_obj_t *hint = lv_label_create(root);
    lv_label_set_text(hint, "터치해서 메시지 입력");
    lv_obj_align(hint, LV_ALIGN_TOP_MID, 0, 36);
    voice_hint = lv_label_create(root);
    lv_label_set_text(voice_hint, "누르고 말하기");
    lv_obj_align(voice_hint, LV_ALIGN_BOTTOM_MID, 0, -12);

    bubble_tail = lv_obj_create(root);
    lv_obj_remove_style_all(bubble_tail);
    lv_obj_set_size(bubble_tail, 18, 18);
    lv_obj_align(bubble_tail, LV_ALIGN_TOP_MID, 0, 289);
    lv_obj_set_style_transform_rotation(bubble_tail, 450, 0);
    lv_obj_set_style_bg_color(bubble_tail, lv_color_hex(0xfff5da), 0);
    lv_obj_set_style_bg_opa(bubble_tail, LV_OPA_COVER, 0);
    lv_obj_remove_flag(bubble_tail, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    bubble = lv_obj_create(root);
    lv_obj_set_size(bubble, 432, 139);
    lv_obj_align(bubble, LV_ALIGN_TOP_MID, 0, 302);
    lv_obj_set_style_radius(bubble, 18, 0);
    lv_obj_set_style_bg_color(bubble, lv_color_hex(0xfff5da), 0);
    lv_obj_set_style_text_color(bubble, lv_color_hex(0x222018), 0);
    lv_obj_set_style_border_width(bubble, 0, 0);
    answer_label = lv_label_create(bubble);
    lv_obj_set_width(answer_label, lv_pct(100));
    lv_label_set_long_mode(answer_label, LV_LABEL_LONG_MODE_WRAP);
    lv_obj_add_flag(bubble, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_flag(bubble_tail, LV_OBJ_FLAG_HIDDEN);

    lv_obj_add_event_cb(make_area(root, 0), keyboard_event, LV_EVENT_CLICKED, NULL);
    lv_obj_t *speech_area = make_area(root, 240);
    lv_obj_add_flag(speech_area, LV_OBJ_FLAG_PRESS_LOCK);
    lv_obj_add_event_cb(speech_area, speech_area_event, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(speech_area, speech_area_event, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(speech_area, speech_area_event, LV_EVENT_PRESS_LOST, NULL);

    editor = make_area(root, 0);
    lv_obj_set_style_bg_color(editor, lv_color_hex(0x121110), 0);
    lv_obj_set_style_bg_opa(editor, LV_OPA_COVER, 0);
    input = lv_textarea_create(editor);
    lv_obj_set_pos(input, 24, 156);
    lv_obj_set_size(input, 342, 48);
    lv_obj_set_style_text_font(input, &coco_hangul_font, LV_PART_MAIN);
    lv_textarea_set_one_line(input, true);
    lv_textarea_set_max_length(input, 1024);
    lv_textarea_set_placeholder_text(input, "메시지 입력");
    lv_obj_t *send = lv_button_create(editor);
    lv_obj_set_pos(send, 376, 156);
    lv_obj_set_size(send, 80, 48);
    lv_obj_set_style_bg_color(send, lv_color_hex(0x675542), 0);
    lv_obj_add_event_cb(send, send_click, LV_EVENT_CLICKED, NULL);
    lv_obj_t *send_label = lv_label_create(send);
    lv_label_set_text(send_label, "Send");
    lv_obj_center(send_label);
    lv_obj_add_flag(editor, LV_OBJ_FLAG_HIDDEN);
    keyboard = coco_keyboard_create(root, input);
    lv_obj_add_event_cb(keyboard, keyboard_event, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(keyboard, keyboard_event, LV_EVENT_CANCEL, NULL);
    lv_obj_add_flag(keyboard, LV_OBJ_FLAG_HIDDEN);
    waiting_face_timer = lv_timer_create(show_waiting_face, 250, NULL);
    if (waiting_face_timer) lv_timer_pause(waiting_face_timer);
    bsp_display_unlock();
    ESP_LOGI(TAG, "Coco LCD controls ready");
}

_Static_assert(BSP_AUDIO_DEFAULT_SAMPLE_RATE == SAMPLE_RATE * 2 &&
               BSP_AUDIO_DEFAULT_CHANNELS == 2 && BSP_AUDIO_DEFAULT_BITS_PER_SAMPLE == 16,
               "Coco expects 48 kHz stereo 16-bit BSP audio");

static void wifi_event(void *arg, esp_event_base_t base, int32_t event, void *data)
{
    if (base == IP_EVENT && event == IP_EVENT_STA_GOT_IP) {
        xEventGroupSetBits(wifi_state, WIFI_READY);
        ESP_LOGI(TAG, "Wi-Fi connected");
    } else if (event == WIFI_EVENT_STA_START || event == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_state, WIFI_READY);
        esp_wifi_connect();
    }
}

static void start_wifi(void)
{
    ESP_ERROR_CHECK(nvs_flash_init());
    wifi_state = xEventGroupCreate();
    ESP_ERROR_CHECK(wifi_state ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_create_default_wifi_sta() ? ESP_OK : ESP_FAIL);
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    wifi_config_t config = {0};
    memcpy(config.sta.ssid, CONFIG_COCO_WIFI_SSID, strlen(CONFIG_COCO_WIFI_SSID));
    memcpy(config.sta.password, CONFIG_COCO_WIFI_PASSWORD, strlen(CONFIG_COCO_WIFI_PASSWORD));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    ESP_ERROR_CHECK(esp_wifi_start());
}

static bool button_pressed(void)
{
    return gpio_get_level(BSP_BUTTON_AI_GPIO) == BSP_BUTTON_ACTIVE_LEVEL;
}

static size_t capture(esp_codec_dev_handle_t microphone, int16_t *recording, bool touch)
{
    size_t count = 0;
    while ((touch ? atomic_load(&turn) == TURN_TOUCH : button_pressed()) && count < MAX_SAMPLES) {
        if (esp_codec_dev_read(microphone, codec_frames, sizeof(codec_frames)) != ESP_CODEC_DEV_OK) {
            ESP_LOGE(TAG, "Microphone read failed");
            return 0;
        }
        for (size_t i = 0; i < CHUNK_SAMPLES; ++i) {
            const int16_t *frame = codec_frames + i * 4;
            recording[count++] = (frame[0] + frame[1] + frame[2] + frame[3]) / 4;
        }
    }
    return count;
}

static bool play_reply(esp_http_client_handle_t http, esp_codec_dev_handle_t speaker, int length)
{
    int16_t samples[CHUNK_SAMPLES];
    while (length > 0) {
        int bytes = length < (int)sizeof(samples) ? length : (int)sizeof(samples);
        if (esp_http_client_read_response(http, (char *)samples, bytes) != bytes) {
            return false;
        }
        for (int i = 0; i < bytes / 2; ++i) {
            for (int j = 0; j < 4; ++j) {
                codec_frames[i * 4 + j] = samples[i];
            }
        }
        if (esp_codec_dev_write(speaker, codec_frames, bytes * 4) != ESP_CODEC_DEV_OK) {
            return false;
        }
        length -= bytes;
    }
    return true;
}

typedef struct {
    char expression[MOCHI_EXPRESSION_SIZE];
    bool host_playback;
} reply_headers_t;

static esp_err_t read_reply_headers(esp_http_client_event_t *event)
{
    if (event->event_id != HTTP_EVENT_ON_HEADER || !event->header_key || !event->header_value) {
        return ESP_OK;
    }
    reply_headers_t *headers = event->user_data;
    if (!strcasecmp(event->header_key, "X-Coco-Expression") &&
        strlen(event->header_value) < sizeof(headers->expression) && mochi_has_expression(event->header_value)) {
        strcpy(headers->expression, event->header_value);
    }
#if CONFIG_COCO_SIM_CONSOLE
    if (!strcasecmp(event->header_key, "X-Coco-Playback") && !strcmp(event->header_value, "host")) {
        headers->host_playback = true;
    }
#endif
    return ESP_OK;
}

static void text_task(void *unused)
{
    (void)unused;
    const char *voice_url = CONFIG_COCO_SERVER_URL;
    size_t url_length = strlen(voice_url);
    char url[sizeof(CONFIG_COCO_SERVER_URL)];
    if (url_length < 6 || strcmp(voice_url + url_length - 6, "/voice")) {
        ESP_LOGE(TAG, "Coco requires a gateway URL ending in /voice");
        vTaskDelete(NULL);
        return;
    }
    snprintf(url, sizeof(url), "%.*s/text", (int)url_length - 6, voice_url);
    static text_request_t request;
    static char reply[8193];
    while (xQueueReceive(text_requests, &request, portMAX_DELAY) == pdPASS) {
        const char *input = request.text;
        size_t used = strlen(input);
        reply_headers_t headers = { .expression = "complete" };
        esp_http_client_config_t config = { .url = url, .method = HTTP_METHOD_POST,
                                           .event_handler = read_reply_headers, .user_data = &headers,
                                           .timeout_ms = 65000, .disable_auto_redirect = true };
        esp_http_client_handle_t http = esp_http_client_init(&config);
        if (http) {
            esp_err_t err = esp_http_client_set_header(http, "Authorization", "Bearer " CONFIG_COCO_DEVICE_TOKEN);
            if (err == ESP_OK) err = esp_http_client_set_header(http, "X-Coco-Conversation", conversation_id);
            if (err == ESP_OK) err = esp_http_client_set_header(http, "Content-Type", "text/plain; charset=utf-8");
            if (err == ESP_OK) err = esp_http_client_open(http, used);
            if (err == ESP_OK && esp_http_client_write(http, input, used) == used) {
                show_face("thinking", NULL);
                int64_t length = esp_http_client_fetch_headers(http);
                int status = esp_http_client_get_status_code(http);
                if (status == 200 && length > 0 && length < sizeof(reply) &&
                    esp_http_client_read_response(http, reply, (int)length) == length) {
                    reply[length] = 0;
                    show_face(headers.expression, reply);
                    printf("\nCoco: %s\n", reply);
                } else { show_face("error", "답변을 받지 못했어요."); ESP_LOGE(TAG, "Text reply failed (HTTP %d)", status); }
            } else { show_face("error", "메시지를 보내지 못했어요."); ESP_LOGE(TAG, "Text upload to gateway failed"); }
            esp_http_client_cleanup(http);
        } else show_face("error", "메시지를 보내지 못했어요.");
        ready_for_input();
    }
    vTaskDelete(NULL);
}

#if CONFIG_COCO_SIM_CONSOLE
static void console_text_task(void *unused)
{
    (void)unused;
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 2048, 0, 0, NULL, 0));
    static text_request_t request;
    size_t used = 0;
    bool overflow = false;
    ESP_LOGI(TAG, "Text ready: enter a question in the simulator UART0 console");
    while (true) {
        uint8_t ch;
        if (uart_read_bytes(UART_NUM_0, &ch, 1, portMAX_DELAY) != 1) continue;
        if (ch != '\r' && ch != '\n') {
            if (used < sizeof(request.text) - 1) request.text[used++] = ch;
            else overflow = true;
            continue;
        }
        if (!used) continue;
        request.text[used] = 0;
        if (!overflow && change_turn(TURN_IDLE, TURN_REQUEST)) {
            ESP_LOGI(TAG, "Mochi input: busy");
            show_face("focus", NULL);
            if (xQueueSend(text_requests, &request, 0) != pdPASS) ready_for_input();
        } else ESP_LOGW(TAG, "Text rejected: a turn is active or the question exceeds 1024 bytes");
        used = 0;
        overflow = false;
    }
}
#endif

static void request_reply(int16_t *recording, size_t count, esp_codec_dev_handle_t speaker)
{
    reply_headers_t headers = { .expression = "speaking" };
    const esp_http_client_config_t config = {
        .url = CONFIG_COCO_SERVER_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 65000,
        .event_handler = read_reply_headers,
        .user_data = &headers,
        .disable_auto_redirect = true,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    if (!http) {
        ESP_LOGE(TAG, "Could not initialize gateway connection");
        show_face("error", "음성을 보내지 못했어요.");
        return;
    }
    int bytes = count * sizeof(*recording);
    esp_err_t err = esp_http_client_set_header(http, "Authorization", "Bearer " CONFIG_COCO_DEVICE_TOKEN);
    if (err == ESP_OK) {
        err = esp_http_client_set_header(http, "X-Coco-Conversation", conversation_id);
    }
    if (err == ESP_OK) {
        err = esp_http_client_set_header(http, "Content-Type", "application/octet-stream");
    }
    if (err == ESP_OK) {
        err = esp_http_client_open(http, bytes);
    }
    int sent = 0;
    while (err == ESP_OK && sent < bytes) {
        int written = esp_http_client_write(http, (char *)recording + sent, bytes - sent);
        if (written <= 0) {
            err = ESP_FAIL;
            break;
        }
        sent += written;
    }
    if (err == ESP_OK) {
        show_face("thinking", NULL);
        int64_t length = esp_http_client_fetch_headers(http);
        int status = esp_http_client_get_status_code(http);
        bool valid_length = headers.host_playback ? length == 1 :
                            length > 0 && length <= SAMPLE_RATE * 2 * 60 && length % 2 == 0;
        if (status == 200 && valid_length) {
            ESP_LOGI(TAG, "Playing AI-generated voice");
            if (answer_label && bsp_display_lock(-1)) {
                show_face_status_locked(headers.expression, NULL, "답변 재생 중");
                bsp_display_unlock();
            }
            bool played;
            if (headers.host_playback) {
                char completion;
                played = esp_http_client_read_response(http, &completion, 1) == 1 && completion == '1';
            } else {
                played = play_reply(http, speaker, (int)length);
            }
            if (!played) {
                ESP_LOGE(TAG, "Audio playback interrupted");
                show_face("error", "음성 재생이 중단됐어요.");
            } else {
                ESP_LOGI(TAG, "Voice playback complete");
                if (!strcmp(headers.expression, "speaking")) show_face("complete", NULL);
                else if (voice_hint && bsp_display_lock(-1)) {
                    lv_label_set_text(voice_hint, "누르고 말하기");
                    bsp_display_unlock();
                }
            }
        } else {
            ESP_LOGE(TAG, "Invalid gateway response (HTTP %d)", status);
            show_face("error", status == 422 ? "마이크에서 음성을 받지 못했어요." : "음성 답변을 받지 못했어요.");
        }
    } else {
        ESP_LOGE(TAG, "Gateway upload failed: %s", esp_err_to_name(err));
        show_face("error", "음성을 보내지 못했어요.");
    }
    esp_http_client_cleanup(http);
}

void app_main(void)
{
    text_requests = xQueueCreate(1, sizeof(text_request_t));
    ESP_ERROR_CHECK(text_requests ? ESP_OK : ESP_ERR_NO_MEM);
    start_screen();
    if (!CONFIG_COCO_WIFI_SSID[0] || !CONFIG_COCO_DEVICE_TOKEN[0] ||
        strlen(CONFIG_COCO_WIFI_SSID) > sizeof(((wifi_config_t *)0)->sta.ssid) ||
        strlen(CONFIG_COCO_WIFI_PASSWORD) > sizeof(((wifi_config_t *)0)->sta.password)) {
        ESP_LOGE(TAG, "Set valid Wi-Fi credentials and a device token in menuconfig");
        show_face("error", "Wi-Fi와 기기 설정을 확인하세요.");
        return;
    }
    int16_t *recording = heap_caps_malloc(MAX_SAMPLES * sizeof(*recording), MALLOC_CAP_SPIRAM);
    esp_codec_dev_handle_t microphone = bsp_audio_codec_microphone_init();
    esp_codec_dev_handle_t speaker = bsp_audio_codec_speaker_init();
    if (!recording || !microphone || !speaker) {
        ESP_LOGE(TAG, "Failed to initialize audio or allocate the PSRAM recording buffer");
        free(recording);
        return;
    }
    esp_codec_dev_sample_info_t format = {
        .sample_rate = BSP_AUDIO_DEFAULT_SAMPLE_RATE,
        .bits_per_sample = BSP_AUDIO_DEFAULT_BITS_PER_SAMPLE,
        .channel = BSP_AUDIO_DEFAULT_CHANNELS,
    };
    ESP_ERROR_CHECK(esp_codec_dev_open(microphone, &format));
    ESP_ERROR_CHECK(esp_codec_dev_open(speaker, &format));
    ESP_ERROR_CHECK(esp_codec_dev_set_in_gain(microphone, 30.0f));
    ESP_ERROR_CHECK(esp_codec_dev_set_out_vol(speaker, 50));
    gpio_config_t button = {
        .pin_bit_mask = 1ULL << BSP_BUTTON_AI_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));
    start_wifi();
    xEventGroupWaitBits(wifi_state, WIFI_READY, pdFALSE, pdTRUE, portMAX_DELAY);
    uint32_t random_id[4];
    esp_fill_random(random_id, sizeof(random_id));
    snprintf(conversation_id, sizeof(conversation_id),
             "%08" PRIx32 "%08" PRIx32 "%08" PRIx32 "%08" PRIx32,
             random_id[0], random_id[1], random_id[2], random_id[3]);
    ESP_ERROR_CHECK(xTaskCreate(text_task, "coco_text", 6144, NULL, 4, NULL) == pdPASS ?
                    ESP_OK : ESP_ERR_NO_MEM);
#if CONFIG_COCO_SIM_CONSOLE
    if (xTaskCreate(console_text_task, "coco_uart", 4096, NULL, 4, NULL) != pdPASS) {
        ESP_LOGE(TAG, "Could not start simulator text console");
    }
#endif
    ready_for_input();
    while (true) {
        xEventGroupWaitBits(wifi_state, WIFI_READY, pdFALSE, pdTRUE, portMAX_DELAY);
        while (button_pressed()) {
            vTaskDelay(pdMS_TO_TICKS(20));
        }
        // Keep draining I2S while idle so a new turn starts with current audio.
        int state;
        while ((state = atomic_load(&turn)) != TURN_TOUCH && state != TURN_RELEASED) {
            if (button_pressed() && change_turn(TURN_IDLE, TURN_BUTTON)) {
                state = TURN_BUTTON;
                break;
            }
            ESP_ERROR_CHECK(esp_codec_dev_read(microphone, codec_frames, sizeof(codec_frames)));
        }
        if (!(xEventGroupGetBits(wifi_state) & WIFI_READY)) {
            show_face("error", "Wi-Fi 연결을 확인하세요.");
            ready_for_input();
            continue;
        }
        if (state == TURN_BUTTON) {
            ESP_LOGI(TAG, "Mochi input: busy");
            show_face("listening", NULL);
        }
        ESP_LOGI(TAG, "Recording (up to 8 seconds)");
        size_t count = capture(microphone, recording, state != TURN_BUTTON);
        if (count >= MIN_SAMPLES) {
            int previous = atomic_exchange(&turn, TURN_REQUEST);
            ESP_LOGI(TAG, "Waiting for Coco");
            if (previous != TURN_RELEASED) show_face("focus", NULL);
            request_reply(recording, count, speaker);
        } else show_face("idle", "조금 더 길게 누르고 말해 주세요.");
        ready_for_input();
    }
}
