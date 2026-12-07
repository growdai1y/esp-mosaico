// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <wchar.h>
#include "app_water.h"
#include "gsp_sim_bridge.h"
#include "water_places_parse.h"
#ifdef _WIN32
#include <windows.h>
#include <winhttp.h>
#endif

static app_water_handle_t controller;
static water_city_search_t search_state;
static water_city_t selected_city;
#ifdef _WIN32
static CRITICAL_SECTION search_lock;
static HANDLE search_thread, search_event, stop_event;
static unsigned generation;
static char pending_query[WATER_CITY_QUERY_BYTES];
static bool pending, lock_initialized;

static bool fetch(const char *query, water_city_search_t *result)
{
    char url[512];
    if (!water_places_url(query, url, sizeof url)) {
        return false;
    }
    wchar_t wide[512];
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, url, -1, wide, 512)) {
        return false;
    }
    URL_COMPONENTS parts = {.dwStructSize = sizeof parts, .dwHostNameLength = (DWORD) -1, .dwUrlPathLength = (DWORD) -1, .dwExtraInfoLength = (DWORD) -1};
    if (!WinHttpCrackUrl(wide, 0, 0, &parts)) {
        return false;
    }
    wchar_t host[128], path[512];
    if (parts.dwHostNameLength >= 128 || parts.dwUrlPathLength + parts.dwExtraInfoLength >= 512) {
        return false;
    }
    wmemcpy(host, parts.lpszHostName, parts.dwHostNameLength);
    host[parts.dwHostNameLength] = 0;
    wmemcpy(path, parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength) {
        wmemcpy(path + parts.dwUrlPathLength, parts.lpszExtraInfo, parts.dwExtraInfoLength);
    }
    path[parts.dwUrlPathLength + parts.dwExtraInfoLength] = 0;
    HINTERNET session = WinHttpOpen(L"SkyRipple/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET connection = NULL, request = NULL;
    bool ok = false;
    char *body = NULL;
    if (!session) {
        goto done;
    }
    WinHttpSetTimeouts(session, 5000, 5000, 5000, 5000);
    connection = WinHttpConnect(session, host, parts.nPort, 0);
    if (!connection) {
        goto done;
    }
    request = WinHttpOpenRequest(connection, L"GET", path, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request || !WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request, NULL)) {
        goto done;
    }
    DWORD status = 0, status_size = sizeof status;
    if (!WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX) || status != 200) {
        goto done;
    }
    body = malloc(16384);
    if (!body) {
        goto done;
    }
    size_t length = 0;
    for (;;) {
        DWORD available = 0, received = 0;
        if (!WinHttpQueryDataAvailable(request, &available)) {
            goto done;
        }
        if (!available) {
            break;
        }
        if (available >= 16384 - length || WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
            goto done;
        }
        if (!WinHttpReadData(request, body + length, available, &received) || !received) {
            goto done;
        }
        length += received;
    }
    body[length] = 0;
    ok = water_places_parse(body, length, result);
done:
    free(body);
    if (request) {
        WinHttpCloseHandle(request);
    }
    if (connection) {
        WinHttpCloseHandle(connection);
    }
    if (session) {
        WinHttpCloseHandle(session);
    }
    return ok;
}
static DWORD WINAPI search_run(void *unused)
{
    (void)unused;
    HANDLE events[] = {stop_event, search_event};
    for (;;) {
        DWORD event = WaitForMultipleObjects(2, events, FALSE, INFINITE);
        if (event != WAIT_OBJECT_0 + 1) {
            break;
        }
        for (;;) {
            char query[WATER_CITY_QUERY_BYTES];
            unsigned ticket, request;
            EnterCriticalSection(&search_lock);
            bool work = pending;
            pending = false;
            ticket = generation;
            request = search_state.request;
            memcpy(query, pending_query, sizeof query);
            LeaveCriticalSection(&search_lock);
            if (!work || WaitForSingleObject(stop_event, 0) == WAIT_OBJECT_0) {
                break;
            }
            water_city_search_t result = {.request = request};
            result.state = fetch(query, &result) ? WATER_SEARCH_READY : WATER_SEARCH_ERROR;
            EnterCriticalSection(&search_lock);
            if (water_places_accept(ticket, generation)) {
                search_state = result;
            }
            LeaveCriticalSection(&search_lock);
        }
    }
    return 0;
}
#endif
static void search(const char *query, unsigned request)
{
#ifdef _WIN32
    char url[512];
    bool valid = query && strlen(query) < WATER_CITY_QUERY_BYTES && water_places_url(query, url, sizeof url);
    EnterCriticalSection(&search_lock);
    ++generation;
    memset(&search_state, 0, sizeof search_state);
    search_state.request = request;
    pending = valid && search_thread;
    if (pending) {
        strcpy(pending_query, query);
        search_state.state = WATER_SEARCH_BUSY;
    } else {
        search_state.state = query && query[0] ? WATER_SEARCH_ERROR : WATER_SEARCH_IDLE;
    }
    LeaveCriticalSection(&search_lock);
    if (search_event) {
        SetEvent(search_event);
    }
#else
    (void)query;
    search_state = (water_city_search_t) {
        .request = request, .state = WATER_SEARCH_OFFLINE
    };
#endif
}
static void search_read(water_city_search_t *out)
{
    if (!out) {
        return;
    }
#ifdef _WIN32
    EnterCriticalSection(&search_lock);
    *out = search_state;
    LeaveCriticalSection(&search_lock);
#else
    *out = search_state;
#endif
}
static void select_city(const water_city_t *city)
{
    if (water_places_valid(city)) {
        selected_city = *city;
        fprintf(stderr, "water_backend: selected_city=%s timezone=%s\n", city->name, city->timezone);
    }
}
/* Reproducible native previews only; absent/unknown preset keeps live UTC. */
static int preview_scene(void)
{
    const char *name = getenv("WATER_PREVIEW_SCENE");
    static const char *const names[] = {"day", "night", "rain", "fog"};
    for (int i = 0; name && i < 4; ++i) if (!strcmp(name, names[i])) return i;
    return -1;
}
static bool sample_weather(water_location_t location, water_weather_t *out)
{
    (void)location;
    *out = (water_weather_t) {
        .code = 2, .temperature_tenths = 185, .wind_tenths = 32, .wind_degrees = 270
    };
    const int scene = preview_scene();
    if (scene >= 0) {
        static const uint8_t codes[] = {0,0,63,45};
        out->code = codes[scene];
        out->temperature_tenths = scene == 1 ? 41 : 123;
    }
    return true;
}
static app_water_time_status_t read_time(int64_t *out)
{
    time_t now = time(NULL);
    if (now == (time_t) -1) {
        return APP_WATER_TIME_UNAVAILABLE;
    }
    const int scene = preview_scene();
    static time_t preview_started;
    if (scene >= 0) {
        if (!preview_started) preview_started = now;
        *out = (scene == 1 ? INT64_C(1798124400) : INT64_C(1796439600)) + (now - preview_started);
    } else *out = (int64_t)now;
    return APP_WATER_TIME_SYNCED;
}
static void search_stop(void)
{
#ifdef _WIN32
    if (!lock_initialized) {
        return;
    }
    if (stop_event) {
        SetEvent(stop_event);
    }
    if (search_thread) {
        WaitForSingleObject(search_thread, INFINITE);
        CloseHandle(search_thread);
        search_thread = NULL;
    }
    if (search_event) {
        CloseHandle(search_event);
        search_event = NULL;
    }
    if (stop_event) {
        CloseHandle(stop_event);
        stop_event = NULL;
    }
    DeleteCriticalSection(&search_lock);
    lock_initialized = false;
#endif
}
esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    selected_city = (water_city_t) {
        .location = {375665, 1269780}, .name = "Seoul", .country = "South Korea", .admin = "Seoul", .timezone = "Asia/Seoul"
    };
    memset(&search_state, 0, sizeof search_state);
#ifdef _WIN32
    InitializeCriticalSection(&search_lock);
    lock_initialized = true;
    generation = 0;
    pending = false;
    search_event = CreateEvent(NULL, FALSE, FALSE, NULL);
    stop_event = CreateEvent(NULL, TRUE, FALSE, NULL);
    if (search_event && stop_event) {
        search_thread = CreateThread(NULL, 0, search_run, NULL, 0, NULL);
    }
    if (!search_thread) {
        search_state.state = WATER_SEARCH_ERROR;
    }
#endif
    const app_water_clock_options_t clock = {.read_time = read_time};
    /* Search and UTC clock are live; simulator weather is explicitly a deterministic sample. */
    const app_water_weather_options_t weather = {.location = selected_city.location, .read = sample_weather, .sample = true, .city = selected_city, .select_city = select_city, .search = search, .search_read = search_read};
    esp_gsp_err_t err = app_water_create(ui, &clock, &weather, &controller);
    if (err != ESP_GSP_OK) {
        search_stop();
    }
    return err;
}
void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    search_stop();
    if (controller) {
        const app_water_stats_t stats = app_water_stats(controller);
        fprintf(stderr, "water_backend: rendered_requests=%u physics_steps=%u taps=%u light_changes=%u error=%d\n",
                stats.frames, stats.physics_steps, stats.inputs, stats.light_changes, (int)stats.last_error);
        const esp_gsp_err_t err = app_water_destroy(&controller);
        if (err != ESP_GSP_OK) {
            fprintf(stderr, "water_backend: cleanup failed (%d)\n", err);
        }
    }
}
