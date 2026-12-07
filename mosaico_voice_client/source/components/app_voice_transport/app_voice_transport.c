// SPDX-License-Identifier: Apache-2.0
#include "app_voice_transport.h"
#include "app_voice_audio.h"
#include "app_config.h"
#include "voice_wire.h"
#include "voice_frame.h"
#include "voice_discovery.h"
#include "voice_connection.h"
#include "voice_preferences.h"
#include "voice_text_rpc.h"
#include "voice_error.h"
#include "voice_socket.h"
#include "cJSON.h"
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "esp_websocket_client.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <stdatomic.h>

#define MAX_MESSAGE 16384
#define QUEUE_DEPTH 8
#define INPUT_CHUNK 640
#define SEND_TIMEOUT pdMS_TO_TICKS(2000)
typedef struct {
    int kind;
    size_t size;
    void *data;
    unsigned generation;
    int64_t arrived_us;
} message_t;
/* The worker owns protocol/audio state. Event callbacks only assemble frames and
   transfer bounded messages. A queue overflow invalidates the connection. */
static struct {
    QueueHandle_t queue; esp_websocket_client_handle_t ws;
    voice_socket_t home_socket;
    app_voice_state_cb_t cb; void *cb_ctx;
    atomic_bool overflow;
    atomic_bool net, net_changed;
    atomic_uint generation;
    atomic_bool manual, ready;
    voice_connection_t connection;
    voice_discovery_t discovery;
    uint8_t *assembly; voice_frame_t frame;
    char session[37], turn[37], url[256], authorization[320];
    uint8_t session_raw[16], turn_raw[16], input[INPUT_CHUNK + 48];
    uint32_t seq, input_chunks, input_bytes, output_chunks, played, expected, max_send_us;
    int64_t peer_seq, last_event, turn_started, end_deadline, cancel_started, last_output_arrival;
    uint32_t max_output_gap_us,max_output_queue_us,max_control_send_us;
    atomic_bool active, input_pending, cancelling;
    unsigned playback_credit;
    bool accepted, capture, capture_draining, end_requested, playback, text_mode;
} voice;
static const char *TAG = "voice";
static SemaphoreHandle_t text_result_lock;
static struct { char turn[37],stage[32],error[64],response[257];bool truncated,finished;uint32_t played; } text_result;
static void text_result_stage(const char *stage,const char *error)
{
    if(!voice.text_mode)return;
    xSemaphoreTake(text_result_lock,portMAX_DELAY);
    snprintf(text_result.stage,sizeof(text_result.stage),"%s",stage);
    if(error)snprintf(text_result.error,sizeof(text_result.error),"%s",error);
    xSemaphoreGive(text_result_lock);
}
static void text_pending_error(const char *why)
{
    xSemaphoreTake(text_result_lock,portMAX_DELAY);
    if(!strcmp(text_result.stage,"queued")){snprintf(text_result.stage,sizeof(text_result.stage),"error");snprintf(text_result.error,sizeof(text_result.error),"%s",why);}
    xSemaphoreGive(text_result_lock);
}
static esp_err_t text_result_rpc(const esp_iris_rpc_request_t *request,uint8_t *response,size_t capacity,size_t *size,void *ctx)
{
    (void)ctx;*size=0;if(request->payload_size)return ESP_ERR_INVALID_ARG;
    cJSON *p=cJSON_CreateObject();if(!p)return ESP_ERR_NO_MEM;
    xSemaphoreTake(text_result_lock,portMAX_DELAY);
    cJSON_AddStringToObject(p,"turn_id",text_result.turn);cJSON_AddStringToObject(p,"stage",text_result.stage);
    cJSON_AddStringToObject(p,"last_error",text_result.error);cJSON_AddStringToObject(p,"response_text",text_result.response);
    cJSON_AddBoolToObject(p,"response_truncated",text_result.truncated);cJSON_AddBoolToObject(p,"playback_finished",text_result.finished);
    cJSON_AddNumberToObject(p,"played_bytes",text_result.played);xSemaphoreGive(text_result_lock);
    cJSON_AddBoolToObject(p,"ready",atomic_load(&voice.ready));cJSON_AddBoolToObject(p,"active",atomic_load(&voice.active));cJSON_AddBoolToObject(p,"pending",atomic_load(&voice.input_pending));
    uint8_t volume=80;char language[8];(void)app_voice_audio_get_volume(&volume);(void)voice_preferences_get(language,sizeof(language));
    cJSON_AddNumberToObject(p,"volume",volume);cJSON_AddStringToObject(p,"language",language);
    char *raw=cJSON_PrintUnformatted(p);cJSON_Delete(p);if(!raw)return ESP_ERR_NO_MEM;
    size_t n=strlen(raw);if(n>capacity){free(raw);return ESP_ERR_INVALID_SIZE;}memcpy(response,raw,n);free(raw);*size=n;return ESP_OK;
}
static bool turn_ready(void)
{
    return atomic_load(&voice.ready) && voice_connection_ready(&voice.connection) && atomic_load(&voice.net) && !atomic_load(&voice.net_changed) && !atomic_load(&voice.active) && !atomic_load(&voice.cancelling);
}
static esp_err_t submit_text(const char *text,size_t n,void *ctx);

static void state(const char *stage, const char *expression, const char *animation, uint32_t ttl)
{
    if (voice.cb) {
        voice.cb(stage, expression, animation, ttl, voice.cb_ctx);
    }
}
static void network_phase(voice_connection_phase_t phase)
{
    voice_connection_set(&voice.connection,phase);
    if (phase != VOICE_NET_READY) atomic_store(&voice.ready,false);
    state(voice_connection_stage(&voice.connection),"","",0);
}
static void capture_diagnostics(void)
{
    app_voice_audio_capture_stats_t stats;
    app_voice_audio_capture_stats(&stats);
    ESP_LOGI(TAG,"Capture stats: reads=%lu bytes=%lu dma_ovf=%lu pcm_ovf=%lu peak=%lu/8 read_gap_us=%lu read_us=%lu send_us=%lu",
        (unsigned long)stats.read_calls,(unsigned long)stats.captured_bytes,(unsigned long)stats.dma_overflows,
        (unsigned long)stats.queue_overflows,(unsigned long)stats.queue_peak,(unsigned long)stats.max_read_gap_us,
        (unsigned long)stats.max_read_us,(unsigned long)voice.max_send_us);
}
static const char *str(cJSON *o, const char *k)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsString(v) ? v->valuestring : "";
}
static int64_t number(cJSON *o, const char *k)
{
    cJSON *v = cJSON_GetObjectItemCaseSensitive(o, k);
    return cJSON_IsNumber(v) ? (int64_t)v->valuedouble : -1;
}
static bool enqueue_generation(int kind, const void *p, size_t n, unsigned generation)
{
    message_t m = {.kind = kind, .size = n, .data = NULL, .generation = generation, .arrived_us=esp_timer_get_time()};
    if (n) {
        m.data = malloc(n + 1);
        if (!m.data) {
            return false;
        } memcpy(m.data, p, n);
        ((char*)m.data)[n] = 0;
    }
    if (xQueueSend(voice.queue, &m, 0) != pdTRUE) {
        free(m.data);
        return false;
    } return true;
}
static bool enqueue(int kind, const void *p, size_t n)
{
    return enqueue_generation(kind,p,n,atomic_load(&voice.generation));
}
static void ws_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)base;
    if ((unsigned)(uintptr_t)arg != atomic_load(&voice.generation)) return;
    if (id == WEBSOCKET_EVENT_CONNECTED) {
        if(voice.home_socket.ws) {
            esp_err_t e=voice_socket_connected(&voice.home_socket);
            ESP_LOGI(TAG,"Home TCP_NODELAY: %s",esp_err_to_name(e));
            if(e){network_phase(VOICE_NET_DISCONNECTED);if(!enqueue_generation(3,NULL,0,(unsigned)(uintptr_t)arg))voice.overflow=true;return;}
        }
        network_phase(voice.net ? VOICE_NET_CONNECTING : VOICE_NET_DISCONNECTED); return;
    }
    if (id == WEBSOCKET_EVENT_DISCONNECTED || id == WEBSOCKET_EVENT_ERROR) {
        network_phase(VOICE_NET_DISCONNECTED);
        voice.frame = (voice_frame_t) {
            0
        };
        if (!enqueue_generation(3, NULL, 0, (unsigned)(uintptr_t)arg)) {
            voice.overflow = true;
        } return;
    }
    if (id != WEBSOCKET_EVENT_DATA) {
        return;
    }
    esp_websocket_event_data_t *e = data;
    if (e->op_code != 1 && e->op_code != 2 && e->op_code != 0) {
        return;
    }
    int result = voice_frame_feed(&voice.frame, voice.assembly, MAX_MESSAGE, e->op_code,
                                  e->fin, e->payload_len, e->payload_offset, e->data_ptr, e->data_len);
    if (result < 0) {
        voice.overflow = true;
    } else if (result == 1 && !enqueue_generation(voice.frame.kind, voice.assembly, voice.frame.size, (unsigned)(uintptr_t)arg)) {
        voice.overflow = true;
    }
}
static bool send_json(const char *kind, cJSON *payload, bool turn)
{
    if (!payload) {
        payload = cJSON_CreateObject();
    }
    cJSON *v = cJSON_CreateObject(); if (!v || !payload) {
        cJSON_Delete(v);
        cJSON_Delete(payload);
        return false;
    }
    cJSON_AddNumberToObject(v, "v", 1); cJSON_AddStringToObject(v, "type", kind); cJSON_AddStringToObject(v, "session_id", voice.session); cJSON_AddNumberToObject(v, "seq", voice.seq++);
    if (turn) {
        cJSON_AddStringToObject(v, "turn_id", voice.turn);
    } cJSON_AddItemToObject(v, "payload", payload);
    char *raw = cJSON_PrintUnformatted(v); cJSON_Delete(v); if (!raw)return false;
    int n = strlen(raw); int64_t sending = esp_timer_get_time();
    int sent = esp_websocket_client_send_text(voice.ws, raw, n, SEND_TIMEOUT);
    uint32_t send_us = (uint32_t)(esp_timer_get_time()-sending);
    if (voice.capture && send_us > voice.max_send_us) voice.max_send_us = send_us;
    if(voice.expected && (!strcmp(kind,"playback.credit") || !strcmp(kind,"playback.started"))) {
        if(send_us>voice.max_control_send_us)voice.max_control_send_us=send_us;
        if(voice.output_chunks<8)ESP_LOGI(TAG,"Playback control: type=%s received=%lu available=%u send_us=%lu",kind,(unsigned long)voice.output_chunks,voice.playback_credit,(unsigned long)send_us);
    }
    free(raw); return sent == n;
}
static cJSON *pair(const char *k, int64_t a, const char *l, int64_t b)
{
    cJSON *p = cJSON_CreateObject();
    if (p) {
        cJSON_AddNumberToObject(p, k, a);
        cJSON_AddNumberToObject(p, l, b);
    } return p;
}
static void reset_turn(void)
{
    if(voice.text_mode){
        xSemaphoreTake(text_result_lock,portMAX_DELAY);
        if(strcmp(text_result.stage,"completed") && strcmp(text_result.stage,"error") && !text_result.finished){
            snprintf(text_result.stage,sizeof(text_result.stage),"error");snprintf(text_result.error,sizeof(text_result.error),"ABORTED");
        }
        xSemaphoreGive(text_result_lock);
    }
    app_voice_audio_stop();
    voice.active = voice.accepted = voice.capture = voice.capture_draining = voice.end_requested = voice.playback = false;
    voice.input_chunks = voice.input_bytes = voice.output_chunks = voice.played = voice.expected = 0;
    voice.text_mode=false;
    voice.last_output_arrival=0;voice.max_output_gap_us=voice.max_output_queue_us=voice.max_control_send_us=0;
}
static void playback_diagnostics(void)
{
    ESP_LOGI(TAG,"Playback transport: arrival_gap_us=%lu queue_wait_us=%lu control_send_us=%lu",(unsigned long)voice.max_output_gap_us,(unsigned long)voice.max_output_queue_us,(unsigned long)voice.max_control_send_us);
    app_voice_audio_playback_stats_t s; app_voice_audio_playback_stats(&s);
    ESP_LOGI(TAG,"Playback stats: accepted=%lu written=%lu underruns=%lu peak=%lu/8192 feed_gap_us=%lu started=%d",(unsigned long)s.accepted_bytes,(unsigned long)s.written_bytes,(unsigned long)s.underruns,(unsigned long)s.queue_peak,(unsigned long)s.max_feed_gap_us,s.started);
}
static unsigned playback_free(void) { size_t n=app_voice_audio_play_available(); return n>4096 ? 4096 : (unsigned)n; }
static void fail(const char *why)
{
    text_result_stage("error",why);
    if (voice.capture) capture_diagnostics();
    if (voice.playback) playback_diagnostics();
    if (voice.active && voice.ready) {
        voice.cancelling = true;
        voice.cancel_started = esp_timer_get_time();
        send_json("turn.cancel", NULL, true);
    } reset_turn();
    state("error", "concerned", "", 3000);
    printf("VOICE ERROR %s\n", why);
    fflush(stdout);
}
static void new_uuid(void)
{
    esp_fill_random(voice.turn_raw, 16); voice.turn_raw[6] = (voice.turn_raw[6] & 15) | 64; voice.turn_raw[8] = (voice.turn_raw[8] & 63) | 128;
    const uint8_t *p = voice.turn_raw; snprintf(voice.turn, sizeof(voice.turn), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", p[0], p[1], p[2], p[3], p[4], p[5], p[6], p[7], p[8], p[9], p[10], p[11], p[12], p[13], p[14], p[15]);
}
static void start_turn(const char *text)
{
    reset_turn();new_uuid();voice.active=true;voice.text_mode=text!=NULL;voice.turn_started=esp_timer_get_time();voice.max_send_us=0;
    const char *language=voice_preferences_snapshot();
    cJSON *p=cJSON_CreateObject();cJSON_AddStringToObject(p,"language",language);
    if(text) {
        cJSON_AddStringToObject(p,"input_format","text");cJSON_AddStringToObject(p,"text",text);
        xSemaphoreTake(text_result_lock,portMAX_DELAY);memset(&text_result,0,sizeof(text_result));
        snprintf(text_result.turn,sizeof(text_result.turn),"%s",voice.turn);snprintf(text_result.stage,sizeof(text_result.stage),"started");xSemaphoreGive(text_result_lock);
        printf("VOICE TEXT_TURN_STARTED turn=%s\n",voice.turn);fflush(stdout);
    } else {cJSON_AddStringToObject(p,"input_format","pcm_s16le");cJSON_AddNumberToObject(p,"sample_rate",16000);cJSON_AddNumberToObject(p,"channels",1);}
    if(!send_json("turn.start",p,true))fail("SEND");
}
static void ptt(app_voice_ptt_t command)
{
    if (command == APP_VOICE_PTT_CANCEL) {
        if (voice.active) {
            fail("CANCELLED");
        }
        return;
    }
    if (command == APP_VOICE_PTT_END) {
        if (voice.active) {
            voice.end_requested = true;
            voice.end_deadline = esp_timer_get_time() + 40000;
        } return;
    }
    if (!turn_ready()) {
        printf("VOICE ERROR NOT_READY_OR_BUSY\n");
        return;
    }
    start_turn(NULL);
}
static void control(const char *raw)
{
    cJSON *v = cJSON_Parse(raw); if (!v) {
        fail("BAD_JSON");
        return;
    }
    const char *kind = str(v, "type"); cJSON *p = cJSON_GetObjectItemCaseSensitive(v, "payload"); int64_t seq = number(v, "seq");
    if (!strcmp(kind, "session.ready")) {
        const char *sid = str(v, "session_id"); if (!voice_uuid_parse(sid, voice.session_raw) || seq < 0)goto invalid;
        if (!voice_connection_handshake(&voice.connection,atomic_load(&voice.net),atomic_load(&voice.net_changed),true)) goto done;
        reset_turn(); snprintf(voice.session, sizeof(voice.session), "%s", sid); voice.seq = 0; voice.peer_seq = seq; voice.ready = true; voice.cancelling = false; voice.last_event = esp_timer_get_time();
        state(voice_connection_stage(&voice.connection),"","",0); state("idle", "neutral", "", 0); printf("VOICE READY\n"); fflush(stdout); goto done;
    }
    if (!voice.ready || strcmp(str(v, "session_id"), voice.session) || seq <= voice.peer_seq) {
        goto done;
    }
    voice.peer_seq = seq; voice.last_event = esp_timer_get_time();
    if (!strcmp(kind, "ping")) {
        cJSON *pong = cJSON_Duplicate(p, true);
        if (!send_json("pong", pong, false)) {
            fail("SEND");
        } goto done;
    }
    if (voice.cancelling && !strcmp(str(v, "turn_id"), voice.turn) && (!strcmp(kind, "turn.cancelled") || !strcmp(kind, "error"))) {
        voice.cancelling = false;
        state("idle", "neutral", "", 0);
        printf("VOICE READY\n");
        fflush(stdout);
        goto done;
    }
    if (!voice.active || strcmp(str(v, "turn_id"), voice.turn)) {
        goto done;
    }
    if (!strcmp(kind, "turn.accepted")) {
        if(voice.text_mode){voice.accepted=true;text_result_stage("thinking",NULL);state("thinking","neutral","",0);goto done;}
        esp_err_t audio_err = app_voice_audio_capture_start();
        if (audio_err != ESP_OK) {
            ESP_LOGE(TAG, "Capture start failed: %s", esp_err_to_name(audio_err));
            fail("AUDIO_CAPTURE");
            goto done;
        } voice.accepted = voice.capture = true;
        state("listening","neutral","",0);
        printf("VOICE RECORDING\n");
        fflush(stdout);
    } else if (!strcmp(kind, "interaction")) {
        if (!strcmp(str(p,"stage"),"listening") && !voice.capture) goto done;
        state(str(p, "stage"), str(p, "expression"), str(p, "animation"), (uint32_t)number(p, "ttl_ms"));
    } else if (!strcmp(kind,"response.text")) {
        if(voice.text_mode) {
            const char *answer=str(p,"text");size_t n=strlen(answer);size_t cut=n<256?n:256;
            if(cut<n)while(cut && ((unsigned char)answer[cut]&0xc0)==0x80)--cut;
            xSemaphoreTake(text_result_lock,portMAX_DELAY);memcpy(text_result.response,answer,cut);text_result.response[cut]=0;text_result.truncated=cut<n;xSemaphoreGive(text_result_lock);
        }
    } else if (!strcmp(kind, "audio.start")) {
        int64_t size = number(p, "total_bytes");
        ESP_LOGI(TAG, "Output announcement: rate=%lld channels=%lld bytes=%lld", (long long)number(p, "sample_rate"), (long long)number(p, "channels"), (long long)size);
        if (strcmp(str(p, "format"), "pcm_s16le") || number(p, "sample_rate") != 24000 || number(p, "channels") != 1 || size <= 0 || size > 5760000 || size % 2) {
            fail("OUTPUT_FORMAT");
            goto done;
        }
        voice.expected = size;
        esp_err_t audio_err = app_voice_audio_play_start();
        if (audio_err != ESP_OK) {
            ESP_LOGE(TAG, "Playback start failed: %s", esp_err_to_name(audio_err));
            fail("AUDIO_PLAY_START");
            goto done;
        }
        voice.playback_credit=playback_free();
        if (!send_json("playback.credit", pair("available_bytes", voice.playback_credit, "received_chunk_index", -1), true)) {
            fail("SEND_CREDIT");
            goto done;
        }
    } else if (!strcmp(kind, "audio.end")) {
        ESP_LOGI(TAG, "Output end: received=%lu expected=%lu chunks=%lu announced=%lld/%lld", (unsigned long)voice.played, (unsigned long)voice.expected, (unsigned long)voice.output_chunks, (long long)number(p, "total_bytes"), (long long)number(p, "chunks"));
        if (!voice.playback || voice.played != voice.expected || number(p, "total_bytes") != voice.played || number(p, "chunks") != voice.output_chunks) {
            fail("OUTPUT_COUNT");
            goto done;
        }
        esp_err_t audio_err = app_voice_audio_finish();
        if (audio_err != ESP_OK) {
            ESP_LOGE(TAG, "Playback drain failed: %s", esp_err_to_name(audio_err));
            fail("AUDIO_DRAIN");
            goto done;
        }
        playback_diagnostics();
        if(voice.text_mode){xSemaphoreTake(text_result_lock,portMAX_DELAY);text_result.played=voice.played;text_result.finished=true;xSemaphoreGive(text_result_lock);text_result_stage("playback_finished",NULL);}
        cJSON *ack = cJSON_CreateObject(); cJSON_AddNumberToObject(ack, "played_bytes", voice.played);
        if (!send_json("playback.finished", ack, true)) {
            fail("SEND_FINISHED");
            goto done;
        }
        printf("VOICE PLAYBACK_FINISHED bytes=%lu\n", (unsigned long)voice.played); fflush(stdout);
    } else if (!strcmp(kind, "turn.completed")) {
        text_result_stage("completed",NULL);
        reset_turn();
        state("idle", "happy", "", 3000);
        printf("VOICE COMPLETE\n");
        fflush(stdout);
    } else if (!strcmp(kind, "turn.cancelled") || !strcmp(kind, "error")) {
        const char *server_code=voice_server_error_code(str(p,"code"));
        text_result_stage("error",server_code);
        reset_turn();
        state("error", "concerned", "", 3000);
        printf("VOICE ERROR %s\nVOICE READY\n",server_code);
        fflush(stdout);
    }
    goto done;
invalid: fail("INVALID_PROTOCOL");
done: cJSON_Delete(v);
}
static void binary(const uint8_t *p, size_t n,int64_t arrived_us)
{
    if (n < 48 || !voice.active || memcmp(p + 4, voice.session_raw, 16) || memcmp(p + 20, voice.turn_raw, 16)) {
        return;
    }
    if (!voice_wire_valid(p, n, 2, voice.session_raw, voice.turn_raw, voice.output_chunks) || voice_le32(p + 36) <= voice.peer_seq || !voice.expected || voice.played + n - 48 > voice.expected) {
        fail("INVALID_AUDIO");
        return;
    }
    uint32_t gap=voice.last_output_arrival ? (uint32_t)(arrived_us-voice.last_output_arrival) : 0;
    uint32_t queued=(uint32_t)(esp_timer_get_time()-arrived_us);voice.last_output_arrival=arrived_us;
    if(gap>voice.max_output_gap_us)voice.max_output_gap_us=gap;
    if(queued>voice.max_output_queue_us)voice.max_output_queue_us=queued;
    if(voice.output_chunks<8)ESP_LOGI(TAG,"Playback arrival: chunk=%lu gap_us=%lu queue_us=%lu",(unsigned long)voice.output_chunks,(unsigned long)gap,(unsigned long)queued);
    voice.peer_seq = voice_le32(p + 36); voice.last_event = esp_timer_get_time();
    if (!voice.playback) {
        if (!send_json("playback.started", NULL, true)) {
            fail("SEND");
            return;
        } voice.playback = true;
    }
    if (app_voice_audio_write(p + 48, n - 48) != ESP_OK) {
        fail("AUDIO_TX");
        return;
    }
    voice.played += n - 48; voice.output_chunks++;
    voice.playback_credit=playback_free();
    if (!send_json("playback.credit", pair("available_bytes", voice.playback_credit, "received_chunk_index", voice.output_chunks - 1), true)) {
        fail("SEND");
    }
}
static void wifi_event(void *a, esp_event_base_t base, int32_t id, void *data)
{
    (void)a; (void)data;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) { atomic_store(&voice.net, true); atomic_store(&voice.net_changed, true); network_phase(voice.manual ? VOICE_NET_CONNECTING : VOICE_NET_SEARCHING); }
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    }
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        atomic_store(&voice.net, false); atomic_store(&voice.net_changed, true);
        network_phase(VOICE_NET_DISCONNECTED);
        esp_wifi_connect();
    }
}
static esp_err_t wifi_start(void)
{
    ESP_ERROR_CHECK(esp_netif_init()); esp_err_t e = esp_event_loop_create_default(); if (e != ESP_OK && e != ESP_ERR_INVALID_STATE)return e;
    esp_netif_create_default_wifi_sta(); wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT(); ESP_ERROR_CHECK(esp_wifi_init(&init));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL)); ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL));
    wifi_config_t *cfg = calloc(1, sizeof(*cfg)); app_config_wifi_t *saved = calloc(1, sizeof(*saved)); if (!cfg || !saved) {
        free(cfg);
        free(saved);
        return ESP_ERR_NO_MEM;
    }
    esp_err_t config_error = app_config_load_wifi(saved);
    if (config_error == ESP_OK) {
        memcpy(cfg->sta.ssid, saved->ssid, strlen(saved->ssid));
        memcpy(cfg->sta.password, saved->password, strlen(saved->password));
    } else {
#ifdef CONFIG_APP_VOICE_SIMULATOR
        /* Explicit test SSID matches --wifi mosaico-voice; no credentials persisted. */strcpy((char*)cfg->sta.ssid, "mosaico-voice");
#else
        memset(saved, 0, sizeof(*saved)); free(saved); free(cfg);
        ESP_LOGW(TAG, "Wi-Fi shared configuration unavailable; configure in Vibe Mode");
        network_phase(VOICE_NET_UNCONFIGURED);
        return ESP_OK;
#endif
    }
    memset(saved, 0, sizeof(*saved)); free(saved); ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM)); ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA)); e = esp_wifi_set_config(WIFI_IF_STA, cfg); memset(cfg, 0, sizeof(*cfg)); free(cfg); if (e)return e;
#ifndef CONFIG_APP_VOICE_SIMULATOR
    /* Voice credit/PCM cannot wait for the AP's DTIM wake cycle. The app owns
       Wi-Fi; keep the radio awake while this interactive application runs. */
    e = esp_wifi_set_ps(WIFI_PS_NONE);
    if (e != ESP_OK) return e;
    ESP_LOGI(TAG,"Voice Wi-Fi power save disabled for low latency");
#endif
    network_phase(VOICE_NET_WIFI_CONNECTING); return esp_wifi_start();
}
static void disconnect(void)
{
    text_result_stage("error","DISCONNECTED");
    text_pending_error("DISCONNECTED");
    network_phase(VOICE_NET_DISCONNECTED);
    atomic_fetch_add(&voice.generation, 1);
    voice.ready = voice.cancelling = false; reset_turn();
    if (voice.ws) {
        esp_websocket_client_stop(voice.ws);
        esp_websocket_client_destroy(voice.ws);
        voice.ws = NULL;
    }
    /* External transports are caller-owned, after client task has stopped. */
    voice_socket_close(&voice.home_socket);
    voice.frame = (voice_frame_t){0};
}
static void connect_server(bool home)
{
    network_phase(VOICE_NET_CONNECTING);
    esp_websocket_client_config_t cfg = {.uri = voice.url, .headers = home ? NULL : voice.authorization,
        .buffer_size = 4096, .network_timeout_ms = 5000, .reconnect_timeout_ms = 2000,
        .task_stack = 6144, .disable_auto_reconnect = home};
    if(home) {
        esp_err_t e=voice_socket_open(&voice.home_socket);
        if(e){printf("VOICE ERROR HOME_TRANSPORT\n");return;}
        cfg.ext_transport=voice.home_socket.ws;
    }
    voice.ws = esp_websocket_client_init(&cfg);
    if (!voice.ws) { voice_socket_close(&voice.home_socket);printf("VOICE ERROR WS_INIT\n"); return; }
    esp_websocket_register_events(voice.ws, WEBSOCKET_EVENT_ANY, ws_event, (void*)(uintptr_t)atomic_load(&voice.generation));
    if (esp_websocket_client_start(voice.ws) != ESP_OK) { disconnect(); printf("VOICE ERROR WS_START\n"); }
}
static void discover(void)
{
    char candidate[96];
    bool enabled = !voice.manual && atomic_load(&voice.net) && !atomic_load(&voice.net_changed);
    if (enabled && !voice.ws && !voice.active && esp_timer_get_time() >= voice.discovery.next_query)
        network_phase(VOICE_NET_SEARCHING);
    if (voice_discovery_poll(&voice.discovery, enabled, voice.active, voice.ws != NULL,
                             atomic_load(&voice.generation), esp_timer_get_time(), candidate, sizeof(candidate)) &&
        (!voice.ws || strcmp(voice.url,candidate))) {
        disconnect(); snprintf(voice.url,sizeof(voice.url),"%s",candidate);
        memset(voice.authorization,0,sizeof(voice.authorization)); connect_server(true);
    }
}
static void configure(const char *raw)
{
    cJSON *p = cJSON_Parse(raw); if (!p)return; const char *url = str(p, "url"), *token = str(p, "token");
    if ((strncmp(url, "ws://", 5) && strncmp(url, "wss://", 6)) || strlen(url) >= sizeof(voice.url) || !token[0] || strlen(token) > 250 || strchr(token, '\r') || strchr(token, '\n')) {
        cJSON_Delete(p);
        printf("VOICE ERROR CONFIG\n");
        return;
    }
    voice.manual = true;
    disconnect();
    voice.ready = false; voice.cancelling = false; reset_turn(); snprintf(voice.url, sizeof(voice.url), "%s", url); snprintf(voice.authorization, sizeof(voice.authorization), "Authorization: Bearer %s\r\n", token); cJSON_Delete(p);
    int64_t deadline = esp_timer_get_time() + 15000000; while (!voice.net && esp_timer_get_time() < deadline)vTaskDelay(pdMS_TO_TICKS(50));
    if (!voice.net) {
        printf("VOICE ERROR WIFI_TIMEOUT\n");
        return;
    }
    connect_server(false);
}
static void worker(void *arg)
{
    (void)arg; for (;;) {
        message_t m; if (xQueueReceive(voice.queue, &m, voice.capture ? 0 : pdMS_TO_TICKS(20)) == pdTRUE) {
            if ((m.kind <= 3 || m.kind==30 || m.kind==10) && m.generation != atomic_load(&voice.generation)) {
                if(m.kind==30)text_pending_error("STALE_REQUEST");
                if(m.kind==30 || m.kind==10)atomic_store(&voice.input_pending,false);
                /* A replaced client's final callbacks cannot invalidate its successor. */
            } else if (m.kind == 1) {
                control(m.data);
            } else if (m.kind == 2) {
                binary(m.data, m.size,m.arrived_us);
            } else if (m.kind == 3) {
                text_result_stage("error","DISCONNECTED");text_pending_error("DISCONNECTED");
                voice.ready = false;
                voice.cancelling = false;
                reset_turn();
                state("disconnected", "concerned", "", 0);
                printf("VOICE ERROR DISCONNECTED\n");
                if (!voice.manual) { disconnect(); voice.discovery.next_query = esp_timer_get_time() + 2000000; }
            } else if (m.kind == 4) {
                configure(m.data);
            } else if (m.kind == 20 || m.kind == 21) {
                state(m.kind == 20 ? "__face_hold" : "__face_run", "", "", 0); printf("VOICE FACE %s\n", m.kind == 20 ? "HELD" : "RUNNING"); fflush(stdout);
            } else if(m.kind==30) {
                if(turn_ready())start_turn(m.data);else {text_pending_error("NOT_READY_OR_BUSY");printf("VOICE ERROR TEXT_NOT_READY_OR_BUSY\n");}
                atomic_store(&voice.input_pending,false);
            } else if (m.kind >= 10 && m.kind <= 12) {
                ptt(m.kind - 10);
                if(m.kind==10)atomic_store(&voice.input_pending,false);
            }
            if (m.data) {
                memset(m.data, 0, m.size);
                free(m.data);
            }
        }
        if (atomic_exchange(&voice.net_changed, false)) {
            if (!voice.manual) { disconnect(); voice.discovery.next_query = esp_timer_get_time() + 1000000; }
        }
        discover();
        if (voice.overflow) {
            text_result_stage("error","QUEUE_OVERFLOW");text_pending_error("QUEUE_OVERFLOW");
            voice.overflow = false;
            voice.ready = false;
            voice.cancelling = false;
            reset_turn();
            if (voice.ws) {
                esp_websocket_client_close(voice.ws, pdMS_TO_TICKS(1000));
            } printf("VOICE ERROR QUEUE_OVERFLOW\n");
        }
        if (voice.capture) {
            if (voice.end_requested && !voice.capture_draining && esp_timer_get_time() >= voice.end_deadline) {
                esp_err_t ended = app_voice_audio_capture_end();
                if (ended != ESP_OK) {
                    fail("AUDIO_RX_OVERFLOW");
                    continue;
                }
                /* Producer has acknowledged stop. Send every accepted PCM chunk
                   before input.end; cancellation instead invalidates this ring. */
                voice.capture_draining = true;
            }
            size_t n = 0; esp_err_t e = app_voice_audio_read(voice.input + 48, INPUT_CHUNK, &n);
            if (e != ESP_OK && e != ESP_ERR_TIMEOUT) {
                ESP_LOGE(TAG, "Capture read failed: %s", esp_err_to_name(e));
                fail("AUDIO_RX");
                continue;
            }
            if (n) {
                if (n % 2 || voice.input_bytes + n > 960000) {
                    fail("INPUT_OVERFLOW");
                    continue;
                }
                voice_wire_encode(voice.input, 1, voice.session_raw, voice.turn_raw, voice.seq++, voice.input_chunks, n);
                int64_t sending = esp_timer_get_time();
                int sent = esp_websocket_client_send_bin(voice.ws, (char*)voice.input, n + 48, SEND_TIMEOUT);
                uint32_t send_us = (uint32_t)(esp_timer_get_time()-sending);
                if (send_us > voice.max_send_us) voice.max_send_us = send_us;
                if (sent != (int)(n + 48)) {
                    fail("SEND");
                    continue;
                } voice.input_chunks++; voice.input_bytes += n;
            } else if (voice.capture_draining) {
                capture_diagnostics();
                voice.capture = voice.capture_draining = false;
                ESP_LOGI(TAG, "Capture end: bytes=%lu chunks=%lu", (unsigned long)voice.input_bytes, (unsigned long)voice.input_chunks);
                if (!send_json("input.end", pair("chunks", voice.input_chunks, "total_bytes", voice.input_bytes), true)) fail("SEND");
            }
        }
        if (voice.playback && voice.played < voice.expected) {
            if (app_voice_audio_play_error()!=ESP_OK) { fail("AUDIO_TX"); continue; }
            unsigned available=playback_free();
            if(available>voice.playback_credit) {
                voice.playback_credit=available;
                if(!send_json("playback.credit",pair("available_bytes",available,"received_chunk_index",voice.output_chunks-1),true)){fail("SEND");continue;}
            }
        }
        if (voice.active && esp_timer_get_time() - voice.turn_started > 240000000) {
            fail("TURN_TIMEOUT");
        }
        if (voice.cancelling && esp_timer_get_time() - voice.cancel_started > 5000000) {
            voice.ready = false;
            voice.cancelling = false;
            reset_turn();
            if (voice.ws) {
                esp_websocket_client_stop(voice.ws);
                esp_websocket_client_start(voice.ws);
            } printf("VOICE ERROR CANCEL_TIMEOUT\n");
        }
    }
}
static void uart_worker(void *arg)
{
    (void)arg; char *line = calloc(1, 768); if (!line) {
        vTaskDelete(NULL);
        return;
    } size_t n = 0; bool drop = false;
    for (;;) {
        uint8_t c; if (uart_read_bytes(UART_NUM_0, &c, 1, pdMS_TO_TICKS(100)) != 1)continue;
        if (c == '\r' || c == '\n') {
            if (!drop && n) {
                line[n] = 0; if (!strncmp(line, "VOICE CONFIG ", 13)) {
                    if (!enqueue(4, line + 13, n - 13)) {
                        voice.overflow = true;
                    }
                } else if (!strcmp(line, "VOICE FACE HOLD")) {
                    enqueue(20, NULL, 0);
                } else if (!strcmp(line, "VOICE FACE RUN")) {
                    enqueue(21, NULL, 0);
                } else if (!strcmp(line, "VOICE PTT START")) {
                    app_voice_transport_ptt(APP_VOICE_PTT_START);
                } else if (!strcmp(line, "VOICE PTT END")) {
                    app_voice_transport_ptt(APP_VOICE_PTT_END);
                } else if (!strcmp(line, "VOICE PTT CANCEL")) {
                    app_voice_transport_ptt(APP_VOICE_PTT_CANCEL);
                }
            }
            memset(line, 0, 768); n = 0; drop = false;
        } else if (!drop) {
            if (n < 767) {
                line[n++] = c;
            } else {
                drop = true;
            }
        }
    }
}
static esp_err_t submit_text(const char *text,size_t n,void *ctx)
{
    (void)ctx;if(!voice.queue || !turn_ready())return ESP_ERR_INVALID_STATE;
    bool expected=false;if(!atomic_compare_exchange_strong(&voice.input_pending,&expected,true))return ESP_ERR_INVALID_STATE;
    if(!turn_ready()){atomic_store(&voice.input_pending,false);return ESP_ERR_INVALID_STATE;}
    xSemaphoreTake(text_result_lock,portMAX_DELAY);memset(&text_result,0,sizeof(text_result));snprintf(text_result.stage,sizeof(text_result.stage),"queued");xSemaphoreGive(text_result_lock);
    if(!enqueue(30,text,n)){text_pending_error("QUEUE_FULL");atomic_store(&voice.input_pending,false);return ESP_ERR_TIMEOUT;}return ESP_OK;
}
esp_err_t app_voice_transport_ptt(app_voice_ptt_t command)
{
    if(command>APP_VOICE_PTT_CANCEL || !voice.queue)return ESP_ERR_INVALID_ARG;
    if(command==APP_VOICE_PTT_START){bool expected=false;if(!turn_ready() || !atomic_compare_exchange_strong(&voice.input_pending,&expected,true))return ESP_ERR_INVALID_STATE;}
    if(enqueue(10+command,NULL,0))return ESP_OK;
    if(command==APP_VOICE_PTT_START)atomic_store(&voice.input_pending,false);
    return ESP_ERR_TIMEOUT;
}
esp_err_t app_voice_transport_get_language(char *out,size_t capacity) { return voice_preferences_get(out,capacity); }
esp_err_t app_voice_transport_set_language(const char *code) { if(atomic_load(&voice.active) || atomic_load(&voice.input_pending))return ESP_ERR_INVALID_STATE; return voice_preferences_set(code); }
esp_err_t app_voice_transport_start(app_voice_state_cb_t cb, void *ctx)
{
    esp_err_t preference_error=voice_preferences_init();
    if(preference_error)ESP_LOGW(TAG,"Language storage load: %s; using cached preference",esp_err_to_name(preference_error));
    if (voice.queue) {
        return ESP_ERR_INVALID_STATE;
    } voice.cb = cb; voice.cb_ctx = ctx; voice.peer_seq = -1;
    voice.queue = xQueueCreate(QUEUE_DEPTH, sizeof(message_t)); voice.assembly = malloc(MAX_MESSAGE); if (!voice.queue || !voice.assembly)return ESP_ERR_NO_MEM;
    esp_err_t e = app_voice_audio_init(); if (e)return e; e = wifi_start(); if (e)return e;
    if (!uart_is_driver_installed(UART_NUM_0)) {
        e = uart_driver_install(UART_NUM_0, 2048, 0, 0, NULL, 0);
        if (e) {
            return e;
        }
    }
    text_result_lock=xSemaphoreCreateMutex();if(!text_result_lock)return ESP_ERR_NO_MEM;
    if (xTaskCreate(worker, "voice", 8192, NULL, 5, NULL) != pdPASS || xTaskCreate(uart_worker, "voice_uart", 3072, NULL, 4, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    e=voice_text_rpc_start(submit_text,NULL);if(e)return e;
    e=esp_iris_rpc_register(0x4d56,2,text_result_rpc,NULL);if(e)return e;
    ESP_LOGI(TAG, "UART configuration ready; awaiting runtime credentials"); printf("VOICE CONFIG_READY\n"); fflush(stdout); return ESP_OK;
}
