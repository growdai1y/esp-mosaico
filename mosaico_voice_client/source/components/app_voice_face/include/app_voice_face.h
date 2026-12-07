#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_gsp.h"
#include "app_voice_settings.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct app_voice_face *app_voice_face_handle_t;
/** Called on the GSP render task. Only enqueue work; do not block. */
typedef void (*app_voice_face_ptt_cb_t)(bool pressed, void *ctx);
/** UI must already contain this component's ui_bundle scene. */
esp_gsp_err_t app_voice_face_create(esp_gsp_handle_t ui, app_voice_face_handle_t *out);
/** Configure before starting pointer input; callback/context must outlive face. */
esp_gsp_err_t app_voice_face_set_ptt_callback(app_voice_face_handle_t face, app_voice_face_ptt_cb_t cb, void *ctx);
/** Persistent internal __net_* status; independent of voice events and TTL.
 * Call from the same UI owner as update. Unknown stages return invalid argument. */
esp_gsp_err_t app_voice_face_set_connection(app_voice_face_handle_t face, const char *stage);
/** Render-task callback: enqueue commands only. */
typedef bool (*app_voice_face_settings_cb_t)(app_voice_settings_command_t command, void *ctx);
esp_gsp_err_t app_voice_face_set_settings_callback(app_voice_face_handle_t face, app_voice_face_settings_cb_t cb, void *ctx);
/** UI owner only. Volume commands return a bounded requested percent without
 * optimistic display changes; report actual audio value with set_volume.
 * Returns model acceptance, independently of deferred/retried render errors. */
bool app_voice_face_settings_command(app_voice_face_handle_t face, app_voice_settings_command_t command, unsigned *requested);
const char *app_voice_face_language_code(unsigned index);
esp_gsp_err_t app_voice_face_set_language(app_voice_face_handle_t face, const char *code, app_voice_volume_feedback_t feedback, bool close_picker);
esp_gsp_err_t app_voice_face_set_volume(app_voice_face_handle_t face, unsigned actual, app_voice_volume_feedback_t feedback);
/** Update from one application UI owner task. now_ms is monotonic milliseconds.
 * Repeated expression/animation extends TTL without restarting its frames.
 * ttl_ms=0 means no expiry. Unknown values display idle. */
esp_gsp_err_t app_voice_face_update(app_voice_face_handle_t face, const char *stage, const char *expression, const char *animation, uint32_t ttl_ms, uint64_t now_ms);
/** Call every 20ms from the same task as update; skipped frames catch up. */
esp_gsp_err_t app_voice_face_tick(app_voice_face_handle_t face, uint64_t now_ms);
/** Stop dispatch first. On failure retain handle/UI and retry before freeing. */
esp_gsp_err_t app_voice_face_destroy(app_voice_face_handle_t *face);
#ifdef __cplusplus
}
#endif
