// SPDX-License-Identifier: Apache-2.0
#include <string.h>
#include <time.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#ifdef MOSAICO_ESP32SIM_WALL_CLOCK
#include "esp_sntp.h"
#endif
#include "esp_timer.h"
#include "esp_wifi.h"
#include "mbedtls/platform_util.h"
#include "mosaico_shared.h"
#include "nvs.h"
#include "water_network_time.h"

static const char *TAG = "water_time";
static esp_timer_handle_t reconnect_timer;
static bool has_ip;
static int startup_status = APP_WATER_TIME_PENDING;
static const char *const clock_namespace = "water_clock";
static const char *const clock_key = "last_time";

app_water_time_status_t water_network_time_status(int64_t *unix_seconds)
{
    const int status = __atomic_load_n(&startup_status, __ATOMIC_ACQUIRE);
    if (status == APP_WATER_TIME_SYNCED) {
        *unix_seconds = (int64_t)time(NULL);
    }
    return (app_water_time_status_t)status;
}

int64_t water_network_time_load(void)
{
    nvs_handle_t nvs;
    int64_t saved = 0;
    if (nvs_open(clock_namespace, NVS_READONLY, &nvs) == ESP_OK) {
        nvs_get_i64(nvs, clock_key, &saved);
        nvs_close(nvs);
    }
    return saved;
}

void water_network_time_save(int64_t unix_seconds)
{
    nvs_handle_t nvs;
    esp_err_t err = nvs_open(clock_namespace, NVS_READWRITE, &nvs);
    if (err == ESP_OK) {
        err = nvs_set_i64(nvs, clock_key, unix_seconds);
        if (err == ESP_OK) {
            err = nvs_commit(nvs);
        }
        nvs_close(nvs);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Unable to save the clock (%s)", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "Clock checkpoint saved");
    }
}

bool water_network_ready(void)
{
    return __atomic_load_n(&has_ip, __ATOMIC_ACQUIRE) &&
        __atomic_load_n(&startup_status, __ATOMIC_ACQUIRE) == APP_WATER_TIME_SYNCED;
}

static void connect_wifi(void *unused)
{
    (void)unused;
    if (esp_wifi_connect() != ESP_OK) {
        esp_timer_start_once(reconnect_timer, 5000000);
    }
}

static void on_wifi(void *sta, esp_event_base_t base, int32_t id, void *data)
{
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        connect_wifi(NULL);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        __atomic_store_n(&has_ip, false, __ATOMIC_RELEASE);
        esp_timer_start_once(reconnect_timer, 5000000);
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP &&
               ((const ip_event_got_ip_t *)data)->esp_netif == sta) {
        __atomic_store_n(&has_ip, true, __ATOMIC_RELEASE);
        esp_timer_stop(reconnect_timer);
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_netif_sntp_start());
    }
}

static void time_synced(struct timeval *time)
{
    (void)time;
    __atomic_store_n(&startup_status, APP_WATER_TIME_SYNCED, __ATOMIC_RELEASE);
    ESP_LOGI(TAG, "SNTP clock synchronized");
}

static bool valid_password(const char *password)
{
    size_t length = strlen(password);
    if (length == 0) {
        return true;
    }
    if (length < 8 || length > 64) {
        return false;
    }
    if (length == 64) {
        return strspn(password, "0123456789ABCDEFabcdef") == length;
    }
    for (size_t i = 0; i < length; ++i) {
        if ((unsigned char)password[i] < 0x20 || (unsigned char)password[i] > 0x7e) {
            return false;
        }
    }
    return true;
}

static esp_err_t start_station(wifi_config_t *config)
{
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK) {
        return err;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        return err;
    }

    esp_netif_t *sta = esp_netif_create_default_wifi_sta();
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init);
    if (err == ESP_OK) {
        err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_mode(WIFI_MODE_STA);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_STA, config);
    }
    const esp_timer_create_args_t timer = {.callback = connect_wifi, .name = "water_wifi_retry"};
    if (err == ESP_OK) {
        err = esp_timer_create(&timer, &reconnect_timer);
    }

    esp_sntp_config_t sntp = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp.start = false;
    sntp.wait_for_sync = false;
    sntp.sync_cb = time_synced;
    if (err == ESP_OK) {
#ifdef MOSAICO_ESP32SIM_WALL_CLOCK
        /* The preview's local server returns host time, even when the virtual CPU lags. */
        esp_sntp_set_sync_interval(15000);
#endif
        err = esp_netif_sntp_init(&sntp);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, sta);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, sta);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    if (err != ESP_OK) {
        esp_event_handler_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi);
        esp_event_handler_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi);
        esp_netif_sntp_deinit();
        if (reconnect_timer) {
            esp_timer_stop(reconnect_timer);
            esp_timer_delete(reconnect_timer);
            reconnect_timer = NULL;
        }
        esp_wifi_deinit();
        esp_netif_destroy_default_wifi(sta);
    }
    return err;
}

void water_network_time_start(void)
{
    char ssid[33] = {0};
    char password[65] = {0};
    esp_err_t err = mosaico_shared_get("wifi_ssid", ssid, sizeof(ssid));
    if (err == ESP_OK) {
        err = mosaico_shared_get("wifi_password", password, sizeof(password));
    }
    if (err == ESP_OK && ssid[0] && valid_password(password)) {
        wifi_config_t config = {0};
        memcpy(config.sta.ssid, ssid, strlen(ssid));
        memcpy(config.sta.password, password, strlen(password));
        config.sta.threshold.authmode = password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
        err = start_station(&config);
        mbedtls_platform_zeroize(&config, sizeof(config));
        if (err != ESP_OK) {
            __atomic_store_n(&startup_status, APP_WATER_TIME_UNAVAILABLE, __ATOMIC_RELEASE);
            ESP_LOGW(TAG, "Unable to start Wi-Fi (%s)", esp_err_to_name(err));
        }
    } else {
        __atomic_store_n(&startup_status, APP_WATER_TIME_UNAVAILABLE, __ATOMIC_RELEASE);
        ESP_LOGI(TAG, "No valid Vibe Mode Wi-Fi settings, using the offline clock");
    }
    mbedtls_platform_zeroize(password, sizeof(password));
    mbedtls_platform_zeroize(ssid, sizeof(ssid));
}
