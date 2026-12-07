// SPDX-License-Identifier: Apache-2.0
#include "app_display.h"
#include "app_voice_face.h"
#include "app_voice_transport.h"
#include "app_voice_audio.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "nvs_flash.h"
#include "ui_bundle.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdio.h>
#include <stdatomic.h>
#include <string.h>
typedef struct {
    char stage[24], expression[24], animation[32];
    uint32_t ttl;
} face_event_t;
static struct {
    esp_gsp_handle_t ui;
    app_voice_face_handle_t face;
    QueueHandle_t events;
    QueueHandle_t connection_events;
    QueueHandle_t settings_events;
    uint8_t volume;
    atomic_bool hold_face;
} application;
static void voice_state(const char *stage, const char *expression, const char *animation, uint32_t ttl, void *ctx)
{
    (void)ctx;
    if (!strcmp(stage, "__face_hold")) {
        atomic_store(&application.hold_face, true);
        return;
    }
    if (!strcmp(stage, "__face_run")) {
        atomic_store(&application.hold_face, false);
        return;
    }
    if (!strncmp(stage, "__net_", 6)) {
        if (application.connection_events) {
            face_event_t event = {0};
            snprintf(event.stage, sizeof(event.stage), "%s", stage);
            xQueueOverwrite(application.connection_events, &event);
        }
        return;
    }
    if (!application.events) {
        return;
    }
    face_event_t event = {.ttl = ttl};
    snprintf(event.stage, sizeof(event.stage), "%s", stage);
    snprintf(event.expression, sizeof(event.expression), "%s", expression);
    snprintf(event.animation, sizeof(event.animation), "%s", animation);
    /* State snapshots coalesce; audio must never wait for rendering. */
    xQueueOverwrite(application.events, &event);
}
static void face_ptt(bool pressed, void *ctx)
{
    (void)ctx;
    if(app_voice_transport_ptt(pressed ? APP_VOICE_PTT_START : APP_VOICE_PTT_END)!=ESP_OK) {
        voice_state("error","concerned","",3000,NULL);
    }
}
static bool face_settings(app_voice_settings_command_t command,void *ctx)
{
    (void)ctx;
    /* Render task never calls codec/NVS or waits for the UI owner. */
    return application.settings_events && xQueueSend(application.settings_events,&command,0)==pdTRUE;
}
static void refresh_language(esp_err_t saved,bool close_picker)
{
    char actual[8]="ko";
    esp_err_t read=app_voice_transport_get_language(actual,sizeof(actual));
    app_voice_volume_feedback_t feedback=saved!=ESP_OK ? APP_VOICE_VOLUME_SAVE_FAILED:read!=ESP_OK ? APP_VOICE_VOLUME_LOAD_FAILED:APP_VOICE_VOLUME_SAVED;
    app_voice_face_set_language(application.face,actual,feedback,close_picker && feedback==APP_VOICE_VOLUME_SAVED);
}
static void apply_settings(app_voice_settings_command_t command)
{
    unsigned requested=0;
    if(!app_voice_face_settings_command(application.face,command,&requested)) return;
    if(command==APP_VOICE_SETTINGS_OPEN) {
        uint8_t actual=application.volume;
        esp_err_t err=app_voice_audio_get_volume(&actual);
        application.volume=actual;
        app_voice_face_set_volume(application.face,application.volume,err==ESP_OK ? APP_VOICE_VOLUME_SAVED:APP_VOICE_VOLUME_LOAD_FAILED);
        refresh_language(ESP_OK,false);
    }
    if(command==APP_VOICE_SETTINGS_LANGUAGE) refresh_language(ESP_OK,false);
    if(command>=APP_VOICE_SETTINGS_LANG_0 && command<=APP_VOICE_SETTINGS_LANG_5) {
        const char *code=app_voice_face_language_code(requested);
        if(code) refresh_language(app_voice_transport_set_language(code),true);
    }
    if(command==APP_VOICE_SETTINGS_UP || command==APP_VOICE_SETTINGS_DOWN) {
        esp_err_t saved=app_voice_audio_set_volume((uint8_t)requested);
        uint8_t actual=application.volume;
        esp_err_t read=app_voice_audio_get_volume(&actual);
        application.volume=actual;
        app_voice_face_set_volume(application.face,application.volume,saved!=ESP_OK ? APP_VOICE_VOLUME_SAVE_FAILED:read!=ESP_OK ? APP_VOICE_VOLUME_LOAD_FAILED:APP_VOICE_VOLUME_SAVED);
    }
}
static void face_worker(void *ctx)
{
    (void)ctx; face_event_t event, connection;
    bool connection_dirty=false;
    for (;;) {
        if (xQueueReceive(application.connection_events, &connection, 0) == pdTRUE) {
            connection_dirty=true;
        }
        if(connection_dirty) {
            /* Keep the newest snapshot until GSP confirms its repaint, even
             * while the animation diagnostic hold is active. */
            connection_dirty=app_voice_face_set_connection(application.face, connection.stage)!=ESP_GSP_OK;
        }
        if (xQueueReceive(application.events, &event, pdMS_TO_TICKS(20)) == pdTRUE && !atomic_load(&application.hold_face)) {
            app_voice_face_update(application.face, event.stage, event.expression, event.animation, event.ttl, esp_timer_get_time() / 1000);
        }
        app_voice_settings_command_t command;
        if(xQueueReceive(application.settings_events,&command,0)==pdTRUE) apply_settings(command);
        if (!atomic_load(&application.hold_face)) {
            app_voice_face_tick(application.face, esp_timer_get_time() / 1000);
        }
    }
}
void app_main(void)
{
    bool worker_started=false;
    application.volume=80;
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init()); iris_ota_support_start();
    esp_gsp_config_t config;
    if (ui_bundle_open(&config) == ESP_OK) {
        esp_gsp_esp_lcd_config_t display;
        if (app_display_init(&display) == ESP_OK) {
            ESP_ERROR_CHECK(iris_screen_mirror_init());
            ESP_ERROR_CHECK(esp_gsp_esp_lcd_start(&config, &display, &application.ui));
            ESP_ERROR_CHECK(iris_screen_mirror_attach(application.ui));
            esp_gsp_err_t face_err=app_voice_face_create(application.ui, &application.face);
            if (face_err == ESP_GSP_OK) {
                application.events = xQueueCreate(1, sizeof(face_event_t));
                application.connection_events = xQueueCreate(1, sizeof(face_event_t));
                application.settings_events = xQueueCreate(8, sizeof(app_voice_settings_command_t));
                if(!application.events) ESP_LOGE("voice_app","voice event queue allocation failed");
                if(!application.connection_events) ESP_LOGE("voice_app","connection queue allocation failed");
                if(!application.settings_events) ESP_LOGE("voice_app","settings queue allocation failed");
                if (application.events && application.connection_events && application.settings_events) {
                    app_voice_face_set_settings_callback(application.face, face_settings, NULL);
                    app_voice_face_set_ptt_callback(application.face, face_ptt, NULL);
                    worker_started=xTaskCreate(face_worker, "voice_face", 4096, NULL, 4, NULL)==pdPASS;
                    if(!worker_started) ESP_LOGE("voice_app","voice_face task creation failed (stack=4096)");
                }
            } else ESP_LOGE("voice_app","face initialization failed: 0x%x",face_err);
        }
    }
    if(!worker_started) {
        ESP_LOGE("voice_app", "UI worker unavailable; voice transport remains stopped");
        if(application.settings_events) { vQueueDelete(application.settings_events); application.settings_events=NULL; }
        if(application.events) { vQueueDelete(application.events); application.events=NULL; }
        if(application.connection_events) { vQueueDelete(application.connection_events); application.connection_events=NULL; }
        return;
    }
    ESP_ERROR_CHECK(app_voice_transport_start(voice_state, NULL));
}
