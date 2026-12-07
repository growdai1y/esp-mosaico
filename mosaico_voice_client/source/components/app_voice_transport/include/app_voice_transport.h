// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"
#include <stdint.h>
#include <stddef.h>
typedef enum {APP_VOICE_PTT_START, APP_VOICE_PTT_END, APP_VOICE_PTT_CANCEL} app_voice_ptt_t;
typedef void (*app_voice_state_cb_t)(const char *stage, const char *expression, const char *animation, uint32_t ttl_ms, void *ctx);
/* Start once after NVS. Callback runs on the voice worker or Wi-Fi/WebSocket event
   task for __net_* snapshots; it must copy strings and return promptly, thread-safe.
   UART0 accepts VOICE CONFIG JSON and VOICE PTT START|END|CANCEL. */
esp_err_t app_voice_transport_start(app_voice_state_cb_t cb, void *ctx);
esp_err_t app_voice_transport_ptt(app_voice_ptt_t command);

/* Task context only. Getter fills cached valid code even on a storage error.
   Language changes persist before publication and apply to the next turn. */
esp_err_t app_voice_transport_get_language(char *out, size_t capacity);
esp_err_t app_voice_transport_set_language(const char *code);
