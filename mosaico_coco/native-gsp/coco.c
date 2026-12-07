#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include <winhttp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GSP_BUNDLE_ENABLE_RAW_IDS
#include "bundle_gsp.h"
#include "gsp_sim_bridge.h"

#define PCM_RATE 24000
#define RECORD_CAPACITY (PCM_RATE * 2 * 8)
#define RESPONSE_CAPACITY (PCM_RATE * 2 * 60)
#define WAVE_HEADER_SIZE 44

static const WAVEFORMATEX pcm_format = { WAVE_FORMAT_PCM, 1, PCM_RATE, PCM_RATE * 2, 2, 16, 0 };
static char recording[RECORD_CAPACITY];
static HWAVEIN microphone;
static WAVEHDR capture;
static char question[1024];
static char *response;
static DWORD request_size, response_size;
static DWORD http_status;
static bool voice_request;
static HANDLE worker;
static void *poll_timer;

static void label(esp_gsp_handle_t ui, const char *text)
{
    esp_gsp_set_text(ui, GSP_COCO_BIND_ANSWER, text);
}

static void close_mic(void)
{
    if (microphone) {
        waveInReset(microphone);
        if (capture.dwFlags & WHDR_PREPARED) {
            waveInUnprepareHeader(microphone, &capture, sizeof(capture));
        }
        waveInClose(microphone);
        microphone = NULL;
    }
}

static DWORD WINAPI exchange(void *unused)
{
    (void)unused;
    DWORD limit = voice_request ? RESPONSE_CAPACITY : 8192;
    DWORD offset = voice_request ? WAVE_HEADER_SIZE : 0;
    DWORD status_size = sizeof(http_status);
    HINTERNET http = WinHttpOpen(L"Mosaico Coco", WINHTTP_ACCESS_TYPE_NO_PROXY,
                                 WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!http) return 1;
    WinHttpSetTimeouts(http, 5000, 5000, 10000, 65000);
    HINTERNET connection = WinHttpConnect(http, L"127.0.0.1", 8787, 0);
    HINTERNET call = connection ? WinHttpOpenRequest(connection, L"POST",
        voice_request ? L"/voice" : L"/text", NULL, WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES, 0) : NULL;
    wchar_t token[256], headers[448];
    DWORD token_size = GetEnvironmentVariableW(L"COCO_DEVICE_TOKEN", token, 256);
    bool success = false;
    if (call && token_size > 0 && token_size < 256) {
        swprintf(headers, sizeof(headers) / sizeof(headers[0]),
                 L"Authorization: Bearer %ls\r\nContent-Type: %ls\r\n", token,
                 voice_request ? L"application/octet-stream" : L"text/plain; charset=utf-8");
        if (WinHttpSendRequest(call, headers, (DWORD)-1, voice_request ? recording : question,
                               request_size, request_size, 0) && WinHttpReceiveResponse(call, NULL) &&
            WinHttpQueryHeaders(call, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &http_status, &status_size,
                                WINHTTP_NO_HEADER_INDEX) && http_status == 200) {
            response = malloc(offset + limit + 1);
            if (response) {
                for (;;) {
                    DWORD read = 0;
                    if (!WinHttpReadData(call, response + offset + response_size,
                                         limit + 1 - response_size, &read)) break;
                    response_size += read;
                    if (response_size > limit) break;
                    if (!read) {
                        success = response_size > 0 && (!voice_request || response_size % 2 == 0);
                        break;
                    }
                }
            }
        }
    }
    if (call) WinHttpCloseHandle(call);
    if (connection) WinHttpCloseHandle(connection);
    WinHttpCloseHandle(http);
    return success ? 0 : 1;
}

static void send_request(esp_gsp_handle_t ui, bool voice, DWORD size)
{
    PlaySoundW(NULL, NULL, 0);
    free(response);
    response = NULL;
    response_size = http_status = 0;
    request_size = size;
    voice_request = voice;
    worker = CreateThread(NULL, 0, exchange, NULL, 0, NULL);
    label(ui, worker ? "Waiting for Coco..." : "Could not start request");
}

static void finish_recording(esp_gsp_handle_t ui)
{
    close_mic();
    if (capture.dwBytesRecorded < PCM_RATE / 2) {
        label(ui, "Speak for at least 0.25 seconds");
        return;
    }
    send_request(ui, true, capture.dwBytesRecorded);
}

static void on_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *unused)
{
    (void)unused;
    if (worker || event->type != ESP_GSP_EVENT_CALL) return;
    if (event->action_id == GSP_COCO_ACT_ID_RECORD_CLICK) {
        if (microphone) {
            finish_recording(ui);
            return;
        }
        PlaySoundW(NULL, NULL, 0);
        memset(&capture, 0, sizeof(capture));
        capture.lpData = recording;
        capture.dwBufferLength = sizeof(recording);
        if (waveInOpen(&microphone, WAVE_MAPPER, &pcm_format, 0, 0, CALLBACK_NULL) ||
            waveInPrepareHeader(microphone, &capture, sizeof(capture)) ||
            waveInAddBuffer(microphone, &capture, sizeof(capture)) || waveInStart(microphone)) {
            close_mic();
            label(ui, "Microphone unavailable. Check Windows microphone access.");
            return;
        }
        label(ui, "Recording... Tap again to send");
    } else if (!microphone && event->action_id == GSP_COCO_ACT_ID_SEND_CLICK && question[0]) {
        send_request(ui, false, (DWORD)strlen(question));
    } else if (!microphone && event->action_id == GSP_COCO_ACT_ID_KEYS_KEY) {
        size_t length = strlen(question);
        if ((event->arg == 8 || event->arg == 127) && length) question[length - 1] = 0;
        else if (event->arg >= 32 && event->arg <= 126 && length + 1 < sizeof(question)) {
            question[length] = (char)event->arg;
            question[length + 1] = 0;
        }
        esp_gsp_set_text(ui, GSP_COCO_BIND_PROMPT, question);
    }
}

static void poll_request(esp_gsp_handle_t ui, void *unused)
{
    (void)unused;
    if (microphone && (capture.dwFlags & WHDR_DONE)) finish_recording(ui);
    if (!worker || WaitForSingleObject(worker, 0) != WAIT_OBJECT_0) return;
    DWORD failed;
    GetExitCodeThread(worker, &failed);
    CloseHandle(worker);
    worker = NULL;
    if (failed) {
        char message[80];
        snprintf(message, sizeof(message), "Coco request failed (%lu)", (unsigned long)http_status);
        label(ui, message);
    } else if (voice_request) {
        static const char header[WAVE_HEADER_SIZE] = {
            'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
            1,0,1,0, (char)0xc0,0x5d,0,0, (char)0x80,(char)0xbb,0,0,
            2,0,16,0,'d','a','t','a',0,0,0,0
        };
        DWORD size = response_size + 36;
        memcpy(response, header, sizeof(header));
        memcpy(response + 4, &size, sizeof(size));
        memcpy(response + 40, &response_size, sizeof(response_size));
        label(ui, PlaySoundA(response, NULL, SND_ASYNC | SND_MEMORY)
            ? "Playing Coco response" : "Could not play the response");
    } else {
        response[response_size] = '\0';
        label(ui, response);
    }
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    esp_gsp_err_t err = esp_gsp_on_event(ui, on_event, NULL);
    if (err != ESP_GSP_OK) return err;
    poll_timer = esp_gsp_timer_create(ui, 40, poll_request, NULL);
    return poll_timer ? ESP_GSP_OK : ESP_GSP_ERR_NO_MEM;
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    if (poll_timer) esp_gsp_timer_delete(ui, poll_timer);
    close_mic();
    if (worker) {
        WaitForSingleObject(worker, INFINITE);
        CloseHandle(worker);
    }
    PlaySoundW(NULL, NULL, 0);
    free(response);
}
