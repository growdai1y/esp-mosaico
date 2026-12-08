#include <stdbool.h>
#include <stdatomic.h>
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "bsp/esp_mosaico.h"
#include "app_config.h"
#include "coco_ui.h"
#include "coco_media.h"
extern const lv_font_t coco_hangul_font;
#include "mochi.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "coco_openai.h"
#include "coco_chat.h"
#include "coco_city.h"
#include "coco_store.h"
#include "sdkconfig.h"
#if CONFIG_COCO_SIM_CONSOLE
#include "esp_http_client.h"
#endif
#include "coco_settings.h"
#include "coco_settings_rpc.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "iris_ota_support.h"
#include "mbedtls/platform_util.h"

#define SAMPLE_RATE 24000
#define CHUNK_SAMPLES (SAMPLE_RATE / 50)
#define MAX_SAMPLES (SAMPLE_RATE * 8)
#define MIN_SAMPLES (SAMPLE_RATE / 4)
#define WIFI_READY BIT0

static const char *TAG = "mosaico_coco";
static EventGroupHandle_t wifi_state;
static int16_t codec_frames[CHUNK_SAMPLES * 4];
static QueueHandle_t text_requests;
enum { TURN_OFFLINE, TURN_IDLE, TURN_EDITING, TURN_TOUCH, TURN_RELEASED, TURN_BUTTON, TURN_REQUEST };
static atomic_int turn = TURN_OFFLINE;
static atomic_bool key_removed;
static atomic_bool voice_chat;
static int editing_origin = TURN_IDLE;
typedef struct { char text[COCO_CHAT_TEXT_BYTES + 1]; bool telegram; } text_request_t;
static bool screen_ready;
static bool change_turn(int from, int to)
{
    return atomic_compare_exchange_strong(&turn, &from, to);
}
static void show_face(const char *expression, const char *error)
{
    if (screen_ready && bsp_display_lock(-1)) {
        coco_ui_state(expression, error);
        bsp_display_unlock();
    }
}
static void ready_for_input(void)
{
    if (bsp_display_lock(-1)) {
        if (atomic_load(&key_removed)) {
            atomic_store(&turn, TURN_OFFLINE);
            coco_ui_setup_notice("OpenAI key deleted.\nSet up via USB, then restart Coco.");
        } else if (atomic_load(&turn) == TURN_EDITING) {
            // Wi-Fi may finish startup while the user is composing offline.
            editing_origin = TURN_IDLE;
        } else {
            coco_ui_state("idle", NULL);
            atomic_store(&turn, TURN_IDLE);
        }
        bsp_display_unlock();
    }
    ESP_LOGI(TAG, "Mochi input: ready");
}
static void show_openai_reply(const char *expression, const coco_openai_reply_t *reply)
{
    if (bsp_display_lock(-1)) {
        coco_ui_reply(reply);
        coco_ui_state(expression, NULL);
        bsp_display_unlock();
    }
}
static void show_request_error(const coco_openai_reply_t *reply, const char *question)
{
    if (bsp_display_lock(-1)) {
        coco_ui_failure(reply->question ? reply->question : question, reply->text,
                        reply->error[0] ? reply->error : "Response processing failed");
        bsp_display_unlock();
    }
}
static void speech_area_event(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSED && change_turn(TURN_IDLE, TURN_TOUCH)) {
        atomic_store(&voice_chat, coco_ui_chat_open());
#if CONFIG_COCO_SIM_CONSOLE
        ESP_LOGI(TAG, "Mochi input: busy");
#endif
        coco_ui_state("listening", NULL);
    } else if ((code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) && change_turn(TURN_TOUCH, TURN_RELEASED)) {
        coco_ui_state("focus", NULL);
    }
}
// Development input remains available without any on-screen keyboard.
static esp_err_t text_input_rpc(const esp_iris_rpc_request_t *request, uint8_t *response,
                               size_t capacity, size_t *size, void *context)
{
    (void)response; (void)capacity; (void)context;
    if (!request->payload_size || request->payload_size >= sizeof(((text_request_t *)0)->text) ||
        memchr(request->payload, 0, request->payload_size)) return ESP_ERR_INVALID_ARG;
    if (!change_turn(TURN_IDLE, TURN_REQUEST)) return ESP_ERR_INVALID_STATE;
    text_request_t message = {0};
    memcpy(message.text, request->payload, request->payload_size);
    if (xQueueSend(text_requests, &message, 0) != pdPASS) {
        ready_for_input(); return ESP_FAIL;
    }
    show_face("focus", NULL); *size = 0; return ESP_OK;
}
static esp_err_t voice_input_rpc(const esp_iris_rpc_request_t *request, uint8_t *response,
                                size_t capacity, size_t *size, void *context)
{
    (void)response; (void)capacity; (void)context;
    if (request->payload_size) return ESP_ERR_INVALID_ARG;
    if (!change_turn(TURN_IDLE, TURN_TOUCH)) return ESP_ERR_INVALID_STATE;
    atomic_store(&voice_chat, false);
    show_face("listening", NULL); *size = 0; return ESP_OK;
}
static bool text_input_event(const char *text)
{
    if (!text) {
        int origin = atomic_load(&turn);
        if ((origin != TURN_IDLE && origin != TURN_OFFLINE) || !change_turn(origin, TURN_EDITING)) return false;
        editing_origin = origin; return true;
    }
    if (!text[0]) {
        if (!change_turn(TURN_EDITING, editing_origin)) return false;
        coco_ui_state(editing_origin == TURN_OFFLINE ? "offline" : "idle", NULL);
        return true;
    }
    if (strlen(text) >= sizeof(((text_request_t *)0)->text) || editing_origin == TURN_OFFLINE ||
        !wifi_state || !(xEventGroupGetBits(wifi_state) & WIFI_READY)) return false;
    if (coco_ui_chat_open() && !coco_chat_is_configured()) return false;
    if (!change_turn(TURN_EDITING, TURN_REQUEST)) return false;
    text_request_t message = {.telegram = coco_ui_chat_open()}; strcpy(message.text, text);
    if (xQueueSend(text_requests, &message, 0) != pdPASS) {
        atomic_store(&turn, TURN_EDITING); return false;
    }
    coco_ui_state("focus", NULL); return true;
}
static esp_err_t reset_saved_key(void)
{
    int origin = atomic_load(&turn);
    if ((origin != TURN_IDLE && origin != TURN_OFFLINE) || !change_turn(origin, TURN_EDITING))
        return ESP_ERR_INVALID_STATE;
    esp_err_t err = coco_settings_key_delete();
    if (err == ESP_OK) atomic_store(&key_removed, true);
    atomic_store(&turn, err == ESP_OK ? TURN_OFFLINE : origin);
    return err;
}
static bool start_screen(void)
{
    bsp_display_config_t display = BSP_DISPLAY_DEFAULT_CONFIG();
#if CONFIG_COCO_SIM_CONSOLE
    // The Windows simulator BSP accepts one eight-line LCD DMA transfer at a time.
    display.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE;
    display.buffer_height = 8;
#else
    // Render a complete dirty region before TE-synchronized submission. The LCD
    // SPI driver splits large transfers to the bus's 8-line DMA transaction size.
    display.tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_TE_SYNC;
    display.buffer_height = BSP_LCD_V_RES;
#endif
    if (!bsp_display_start_with_config(&display) || !bsp_display_lock(-1)) return false;
    bsp_board_variant_t variant;
    ESP_ERROR_CHECK(bsp_board_variant_get(&variant));
    const gpio_num_t lcd_pins[] = {variant == BSP_BOARD_VARIANT_V1_0 ? BSP_LCD_SCL_V1_0 : BSP_LCD_SCL_V1_2,
                                  BSP_LCD_DATA0, BSP_LCD_DATA1, BSP_LCD_DATA2, BSP_LCD_DATA3};
    // The BSP defaults to weakest drive at 40 MHz; use margin for dynamic redraws.
    for (size_t i=0; i<sizeof(lcd_pins)/sizeof(lcd_pins[0]); ++i)
        ESP_ERROR_CHECK(gpio_set_drive_capability(lcd_pins[i], GPIO_DRIVE_CAP_2));
#if !CONFIG_COCO_SIM_CONSOLE
    ESP_LOGI(TAG, "LCD TE sync, 480-line render buffer, QSPI drive 2 (40 MHz)");
#endif
    lv_obj_t *root = lv_screen_active();
    lv_obj_remove_flag(root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(root, lv_color_black(), 0);
    lv_obj_set_style_text_color(root, lv_color_hex(0xeee8df), 0);
    lv_obj_set_style_text_font(root, &coco_hangul_font, 0);
    coco_ui_create(root, speech_area_event, text_input_event, reset_saved_key);
    screen_ready = true;
    bsp_display_unlock();
    ESP_LOGI(TAG, "Character UI ready: settings, History and microphone");
    return true;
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

static void start_wifi(const app_config_wifi_t *credentials)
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
    memcpy(config.sta.ssid, credentials->ssid, strlen(credentials->ssid));
    memcpy(config.sta.password, credentials->password, strlen(credentials->password));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    mbedtls_platform_zeroize(&config, sizeof(config));
    esp_sntp_config_t time_config = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    ESP_ERROR_CHECK(esp_netif_sntp_init(&time_config));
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

#if CONFIG_COCO_SIM_CONSOLE
static size_t simulator_microphone(int16_t *recording)
{
    const esp_http_client_config_t config = {
        .url = "http://10.0.2.2:8789/sim/microphone", .timeout_ms = 2500,
        .disable_auto_redirect = true, .buffer_size = 4096,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    if (!http) return 0;
    size_t count = 0;
    if (esp_http_client_set_header(http, "X-Coco-Sim-PCM", "1") == ESP_OK &&
        esp_http_client_open(http, 0) == ESP_OK) {
        int64_t length = esp_http_client_fetch_headers(http);
        if (esp_http_client_get_status_code(http) == 200 && length >= MIN_SAMPLES * 2 &&
            length <= MAX_SAMPLES * 2 && length % 2 == 0) {
            char *buffer = heap_caps_malloc(length, MALLOC_CAP_SPIRAM);
            if (buffer) {
                if (esp_http_client_read_response(http, buffer, length) == length) {
                    memcpy(recording, buffer, length);
                    count = length / 2;
                }
                free(buffer);
            }
        }
    }
    esp_http_client_cleanup(http);
    return count;
}
#endif

static void play_reply(coco_openai_reply_t *reply, esp_codec_dev_handle_t speaker);
static void chat_result(esp_err_t result, const char *failure)
{
    if (bsp_display_lock(-1)) {
        coco_ui_chat_status(result == ESP_OK ? "Sent to Telegram" : failure);
        bsp_display_unlock();
    }
}

static void send_chat_recording(const int16_t *recording, size_t count)
{
    if (!coco_chat_is_configured()) {
        chat_result(ESP_ERR_INVALID_STATE, "Telegram is not configured.");
        return;
    }
    bool audible = false;
    for (size_t i = 0; i < count; ++i) {
        if (recording[i] > 48 || recording[i] < -48) {
            audible = true;
            break;
        }
    }
    if (!audible) {
        ESP_LOGW(TAG, "Telegram recording: no audible microphone samples");
        chat_result(ESP_ERR_INVALID_RESPONSE, "No speech detected. Check the microphone and try again.");
        return;
    }
    char *transcript = NULL;
    esp_err_t err = coco_openai_telegram_voice(recording, count, &transcript);
    if (err == ESP_OK) {
        chat_result(coco_chat_send(transcript), "Telegram delivery could not be confirmed.");
    } else {
        chat_result(err, "Could not transcribe or prepare the voice message. Try again.");
    }
    cJSON_free(transcript);
}

static void text_task(void *speaker_context)
{
    esp_codec_dev_handle_t speaker = speaker_context;
    static text_request_t request;
    while (xQueueReceive(text_requests, &request, portMAX_DELAY) == pdPASS) {
        if (request.telegram) {
            esp_err_t err = coco_chat_send(request.text);
            chat_result(err, "Telegram delivery could not be confirmed.");
            ready_for_input();
            continue;
        }
        show_face("thinking", NULL);
        coco_openai_reply_t reply = {0};
        esp_err_t err = coco_openai_request(request.text, NULL, 0, &reply);
        if (err == ESP_OK) {
            play_reply(&reply, speaker);
        } else {
            ESP_LOGE(TAG, "OpenAI text failed: %s", esp_err_to_name(err));
            show_request_error(&reply, request.text);
        }
        coco_openai_reply_free(&reply);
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

static void play_reply(coco_openai_reply_t *reply, esp_codec_dev_handle_t speaker)
{
    static int16_t playback_frames[CHUNK_SAMPLES * 4];
        if (!reply->pcm_bytes) {
            show_openai_reply("complete", reply);
            if (reply->error[0]) show_request_error(reply, reply->question);
            ESP_LOGW(TAG, "Voice reply displayed without speech playback");
            return;
        }
        show_openai_reply("speaking", reply);
        size_t offset = 0;
        UBaseType_t previous_priority = uxTaskPriorityGet(NULL);
        vTaskPrioritySet(NULL, 8); // LVGL runs at 6: keep the I2S queue fed first.
        int current_volume = -1;
        while (offset < reply->pcm_bytes) {
            int wanted_volume = coco_ui_volume();
            if (current_volume != wanted_volume) {
                esp_codec_dev_set_out_vol(speaker, wanted_volume);
                current_volume = wanted_volume;
            }
            size_t bytes = reply->pcm_bytes - offset;
            if (bytes > CHUNK_SAMPLES * 2) bytes = CHUNK_SAMPLES * 2;
            size_t next_offset = offset + bytes < reply->pcm_bytes ? offset + bytes : offset + bytes - 2;
            int16_t next = (int16_t)(reply->pcm[next_offset] | (uint16_t)reply->pcm[next_offset+1] << 8);
            coco_pcm_expand(reply->pcm + offset, bytes / 2, next, playback_frames);
            if (esp_codec_dev_write(speaker, playback_frames, bytes * 4) != ESP_CODEC_DEV_OK) {
                ESP_LOGE(TAG, "Audio playback interrupted");
                snprintf(reply->error, sizeof(reply->error), "Speaker playback failed: I2S output interrupted");
                show_request_error(reply, reply->question);
                break;
            }
            offset += bytes;
        }
        vTaskDelay(pdMS_TO_TICKS(60)); // Drain queued I2S audio before returning to ready.
        vTaskPrioritySet(NULL, previous_priority);
        if (offset == reply->pcm_bytes) {
            show_openai_reply("complete", reply);
            ESP_LOGI(TAG, "Voice playback complete");
        }
}

static void request_reply(int16_t *recording, size_t count, esp_codec_dev_handle_t speaker)
{
    show_face("thinking", NULL);
    coco_openai_reply_t reply = {0};
    esp_err_t err = coco_openai_request(NULL, recording, count, &reply);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "OpenAI voice failed: %s", esp_err_to_name(err));
        show_request_error(&reply, "Voice question (transcription failed)");
    } else {
        play_reply(&reply, speaker);
    }
    coco_openai_reply_free(&reply);
}

void app_main(void)
{
    coco_openai_init();
    iris_ota_support_start();
    esp_err_t settings_err = coco_settings_init();
    text_requests = xQueueCreate(1, sizeof(text_request_t));
    ESP_ERROR_CHECK(text_requests ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_ERROR_CHECK(start_screen() ? ESP_OK : ESP_FAIL);
#if !CONFIG_COCO_SIM_CONSOLE
    coco_city_init();
#endif
    ESP_ERROR_CHECK(esp_iris_rpc_register(0xc0c0, 1, text_input_rpc, NULL));
    ESP_ERROR_CHECK(esp_iris_rpc_register(0xc0c0, 2, voice_input_rpc, NULL));
    ESP_ERROR_CHECK(coco_settings_rpc_start());
    bool key_present = false;
    if (settings_err == ESP_OK) settings_err = coco_settings_key_present(&key_present);
    if (settings_err != ESP_OK || !key_present) {
        if (settings_err != ESP_OK) ESP_LOGE(TAG, "API key storage unavailable: %s", esp_err_to_name(settings_err));
        if (bsp_display_lock(-1)) {
            coco_ui_setup_notice("Set your API key via USB on a PC.\nSave it, then restart Coco.");
            bsp_display_unlock();
        }
        // Setup-only startup is healthy: display and USB work without Wi-Fi/key.
        ESP_ERROR_CHECK(esp_iris_mark_healthy());
        ESP_LOGI(TAG, "USB setup ready: no API key, application marked healthy");
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
    }
    app_config_wifi_t credentials = {0};
    esp_err_t credentials_err = ESP_OK;
    if (CONFIG_COCO_WIFI_SSID[0] &&
        strlen(CONFIG_COCO_WIFI_SSID) < sizeof(credentials.ssid) &&
        strlen(CONFIG_COCO_WIFI_PASSWORD) < sizeof(credentials.password)) {
        memcpy(credentials.ssid, CONFIG_COCO_WIFI_SSID, strlen(CONFIG_COCO_WIFI_SSID));
        memcpy(credentials.password, CONFIG_COCO_WIFI_PASSWORD, strlen(CONFIG_COCO_WIFI_PASSWORD));
    } else {
        credentials_err = app_config_load_wifi(&credentials);
    }
    if (credentials_err != ESP_OK ||
        strlen(CONFIG_COCO_WIFI_SSID) > sizeof(((wifi_config_t *)0)->sta.ssid) ||
        strlen(CONFIG_COCO_WIFI_PASSWORD) > sizeof(((wifi_config_t *)0)->sta.password)) {
        mbedtls_platform_zeroize(&credentials, sizeof(credentials));
        ESP_LOGE(TAG, "Set valid Wi-Fi credentials in Vibe Mode");
        if (bsp_display_lock(-1)) {
            coco_ui_setup_notice("Configure Wi-Fi in Vibe Mode.\nSet your API key via USB.");
            bsp_display_unlock();
        }
        ESP_ERROR_CHECK(esp_iris_mark_healthy());
        for (;;) vTaskDelay(pdMS_TO_TICKS(1000));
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
    ESP_ERROR_CHECK(esp_codec_dev_set_out_vol(speaker, coco_ui_volume()));
    gpio_config_t button = {
        .pin_bit_mask = 1ULL << BSP_BUTTON_AI_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&button));
    start_wifi(&credentials);
    mbedtls_platform_zeroize(&credentials, sizeof(credentials));
    ESP_ERROR_CHECK(xTaskCreate(text_task, "coco_text", 12288, speaker, 4, NULL) == pdPASS ?
                    ESP_OK : ESP_ERR_NO_MEM);
    // Accept only after display, audio, network driver and worker startup succeed.
    ESP_ERROR_CHECK(esp_iris_mark_healthy());
    xEventGroupWaitBits(wifi_state, WIFI_READY, pdFALSE, pdTRUE, portMAX_DELAY);
#if CONFIG_COCO_SIM_CONSOLE
    coco_city_init();
    coco_store_load_voice_language();
#endif
    coco_city_conditions_start();
    coco_chat_start();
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
            show_face("error", "Check your Wi-Fi connection.");
            ready_for_input();
            continue;
        }
        if (state == TURN_BUTTON) {
            atomic_store(&voice_chat, coco_ui_chat_open());
            ESP_LOGI(TAG, "Mochi input: busy");
            show_face("listening", NULL);
        }
        ESP_LOGI(TAG, "Recording (up to 8 seconds)");
        size_t count = capture(microphone, recording, state != TURN_BUTTON);
#if CONFIG_COCO_SIM_CONSOLE
        size_t staged = simulator_microphone(recording);
        if (staged) count = staged;
        ESP_LOGI(TAG, "Simulator audio: %u PC microphone samples", (unsigned)staged);
#endif
        if (count >= MIN_SAMPLES) {
            int previous = atomic_exchange(&turn, TURN_REQUEST);
            ESP_LOGI(TAG, "Waiting for Coco");
            if (previous != TURN_RELEASED) show_face("focus", NULL);
            if (atomic_load(&voice_chat)) send_chat_recording(recording, count);
            else request_reply(recording, count, speaker);
        } else if (atomic_load(&voice_chat)) {
            chat_result(ESP_ERR_INVALID_SIZE, "Hold a little longer and speak.");
        } else {
            show_face("idle", "Hold a little longer and speak.");
        }
        ready_for_input();
    }
}
