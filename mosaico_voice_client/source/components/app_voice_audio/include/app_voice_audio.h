// SPDX-License-Identifier: Apache-2.0
#pragma once
#include "esp_err.h"
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
typedef struct {
    uint32_t read_calls, captured_bytes, dma_overflows, queue_overflows;
    uint32_t max_read_gap_us, max_read_us, queue_peak, generation;
} app_voice_audio_capture_stats_t;
void app_voice_audio_capture_stats(app_voice_audio_capture_stats_t *out);
/* Task context only, not a render callback. Get always fills the current cached
   percentage, even on storage/consistency failure. Set persists and applies under
   the audio mutex; failure restores old storage/audio or reports inconsistency. */
esp_err_t app_voice_audio_get_volume(uint8_t *percent);
esp_err_t app_voice_audio_set_volume(uint8_t percent);
typedef struct {
    uint32_t accepted_bytes, written_bytes, underruns, queue_peak, max_feed_gap_us;
    bool started;
} app_voice_audio_playback_stats_t;
void app_voice_audio_playback_stats(app_voice_audio_playback_stats_t *out);
size_t app_voice_audio_play_available(void);
esp_err_t app_voice_audio_play_error(void);
/* Voice worker owns lifecycle/playback; internal reader alone drains RX while
   capture runs. End stops/joins the reader and preserves queued PCM for reads;
   stop discards it. Half duplex: capture 16kHz, playback 24kHz. */
esp_err_t app_voice_audio_init(void);
esp_err_t app_voice_audio_capture_start(void);
esp_err_t app_voice_audio_read(void *pcm, size_t capacity, size_t *read_bytes);
esp_err_t app_voice_audio_capture_end(void);
esp_err_t app_voice_audio_play_start(void);
esp_err_t app_voice_audio_write(const void *pcm, size_t size);
esp_err_t app_voice_audio_finish(void);
void app_voice_audio_stop(void);
