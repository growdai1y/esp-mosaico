#include "weather_platform.h"
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "freertos/event_groups.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_netif_sntp.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "nvs_flash.h"
#include "nvs.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <time.h>
#include <stdatomic.h>
#ifndef CONFIG_MOSAICO_WEATHER_WIFI
#define CONFIG_MOSAICO_WEATHER_WIFI 0
#endif
static SemaphoreHandle_t mutex,done;
static EventGroupHandle_t events;
static TaskHandle_t task;
static esp_netif_t *station;
static esp_event_handler_instance_t wifi_handler,ip_handler;
static bool wifi_initialized,wifi_registered,ip_registered,wifi_started,sntp_started,nvs_ready;
static void (*iteration)(void);
static atomic_uint connection_revision;
enum { CONNECTED=1, STOP=2 };
static void wifi_event(void *ctx,esp_event_base_t base,int32_t id,void *data)
{
    (void)ctx;(void)data;
    if(base==WIFI_EVENT&&(id==WIFI_EVENT_STA_START||id==WIFI_EVENT_STA_DISCONNECTED)){
        xEventGroupClearBits(events,CONNECTED);esp_wifi_connect();
    }else if(base==IP_EVENT&&id==IP_EVENT_STA_GOT_IP){
        atomic_fetch_add(&connection_revision,1);xEventGroupSetBits(events,CONNECTED);
    }
}
bool weather_platform_init(void)
{
    atomic_store(&connection_revision,0);
    mutex=xSemaphoreCreateMutex();done=xSemaphoreCreateBinary();events=xEventGroupCreate();
    if(!mutex||!done||!events){weather_platform_stop();return false;}
    nvs_ready=nvs_flash_init()==ESP_OK;
    /* Never erase the device's existing NVS to recover a weather setting. */
    if(!CONFIG_MOSAICO_WEATHER_WIFI||!CONFIG_MOSAICO_WIFI_SSID[0]||!nvs_ready)return true;
    if(esp_netif_init()!=ESP_OK)return true;
    const esp_err_t event_result=esp_event_loop_create_default();
    if(event_result!=ESP_OK&&event_result!=ESP_ERR_INVALID_STATE)return true;
    station=esp_netif_create_default_wifi_sta();if(!station)return true;
    const wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    if(esp_wifi_init(&init)!=ESP_OK)return true;
    wifi_initialized=true;
    if(esp_event_handler_instance_register(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_event,NULL,&wifi_handler)!=ESP_OK)return true;
    wifi_registered=true;
    if(esp_event_handler_instance_register(IP_EVENT,IP_EVENT_STA_GOT_IP,wifi_event,NULL,&ip_handler)!=ESP_OK)return true;
    ip_registered=true;
    wifi_config_t wifi={0};
    snprintf((char *)wifi.sta.ssid,sizeof wifi.sta.ssid,"%s",CONFIG_MOSAICO_WIFI_SSID);
    snprintf((char *)wifi.sta.password,sizeof wifi.sta.password,"%s",CONFIG_MOSAICO_WIFI_PASSWORD);
    if(esp_wifi_set_storage(WIFI_STORAGE_RAM)!=ESP_OK||esp_wifi_set_mode(WIFI_MODE_STA)!=ESP_OK||
       esp_wifi_set_config(WIFI_IF_STA,&wifi)!=ESP_OK||esp_wifi_start()!=ESP_OK)return true;
    wifi_started=true;
    esp_sntp_config_t sync=ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp_started=esp_netif_sntp_init(&sync)==ESP_OK;
    return true;
}
static void work(void *unused)
{
    (void)unused;
    do{iteration();}while(!(xEventGroupWaitBits(events,STOP,pdFALSE,pdFALSE,pdMS_TO_TICKS(200))&STOP));
    xSemaphoreGive(done);vTaskDelete(NULL);
}
bool weather_platform_start(void (*step)(void))
{
    iteration=step;return xTaskCreate(work,"weather",12288,NULL,2,&task)==pdPASS;
}
void weather_platform_stop(void)
{
    if(task){xEventGroupSetBits(events,STOP);xSemaphoreTake(done,portMAX_DELAY);task=NULL;}
    if(sntp_started){esp_netif_sntp_deinit();sntp_started=false;}
    /* Registration and driver initialization can succeed even when start fails.
       Remove every callback before releasing the event group it accesses. */
    if(wifi_registered){
        esp_event_handler_instance_unregister(WIFI_EVENT,ESP_EVENT_ANY_ID,wifi_handler);
        wifi_registered=false;
    }
    if(ip_registered){
        esp_event_handler_instance_unregister(IP_EVENT,IP_EVENT_STA_GOT_IP,ip_handler);
        ip_registered=false;
    }
    if(wifi_started){esp_wifi_stop();wifi_started=false;}
    if(wifi_initialized){esp_wifi_deinit();wifi_initialized=false;}
    if(station){esp_netif_destroy_default_wifi(station);station=NULL;}
    if(events){vEventGroupDelete(events);events=NULL;}
    if(done){vSemaphoreDelete(done);done=NULL;}
    if(mutex){vSemaphoreDelete(mutex);mutex=NULL;}
}
void weather_platform_lock(void){xSemaphoreTake(mutex,portMAX_DELAY);}
void weather_platform_unlock(void){xSemaphoreGive(mutex);}
int64_t weather_platform_now(void){return (int64_t)time(NULL);}
bool weather_platform_online(void)
{
    return events&&(xEventGroupGetBits(events)&CONNECTED)&&time(NULL)>=1577836800;
}
unsigned weather_platform_connection_revision(void){return atomic_load(&connection_revision);}
const char *weather_platform_connection(void)
{
    if(!CONFIG_MOSAICO_WEATHER_WIFI||!CONFIG_MOSAICO_WIFI_SSID[0])return "Wi-Fi 설정 필요";
    if(!(xEventGroupGetBits(events)&CONNECTED))return "Wi-Fi 연결 대기 중";
    if(time(NULL)<1577836800)return "시간 동기화 대기 중";
    return "날씨 연결 실패 / 다시 시도 중";
}
char *weather_platform_http(const char *url)
{
    if(!(xEventGroupGetBits(events)&CONNECTED)||time(NULL)<1577836800)return NULL;
    const esp_http_client_config_t config={.url=url,.crt_bundle_attach=esp_crt_bundle_attach,
        .user_agent="Mosaico-Weather/1.0 (+https://github.com/growdai1y/esp-mosaico)",
        .timeout_ms=8000,.buffer_size=2048,.keep_alive_enable=false};
    esp_http_client_handle_t client=esp_http_client_init(&config);if(!client)return NULL;
    char *body=NULL;bool ok=false;size_t used=0;
    if(esp_http_client_open(client,0)!=ESP_OK)goto done;
    if(esp_http_client_fetch_headers(client)<0||esp_http_client_get_status_code(client)!=200)goto done;
    body=malloc(65536);if(!body)goto done;
    const TickType_t start=xTaskGetTickCount();
    while(used<65535&&!(xEventGroupGetBits(events)&STOP)&&xTaskGetTickCount()-start<pdMS_TO_TICKS(15000)){
        const int got=esp_http_client_read(client,body+used,(int)(65535-used));
        if(got<0)goto done;
        if(!got){if(esp_http_client_is_complete_data_received(client)){body[used]=0;ok=true;}break;}
        used+=(size_t)got;
    }
done:
    esp_http_client_close(client);esp_http_client_cleanup(client);
    if(!ok){free(body);body=NULL;}return body;
}
bool weather_platform_load(WeatherLocation *location)
{
    if(!nvs_ready)return false;
    nvs_handle_t handle;if(nvs_open("weather",NVS_READONLY,&handle)!=ESP_OK)return false;
    size_t size=sizeof *location;const esp_err_t err=nvs_get_blob(handle,"location_v1",location,&size);
    nvs_close(handle);return err==ESP_OK&&size==sizeof *location&&weather_location_valid(location);
}
bool weather_platform_save(const WeatherLocation *location)
{
    if(!nvs_ready)return false;
    nvs_handle_t handle;if(nvs_open("weather",NVS_READWRITE,&handle)!=ESP_OK)return false;
    bool ok=nvs_set_blob(handle,"location_v1",location,sizeof *location)==ESP_OK;
    if(ok)ok=nvs_commit(handle)==ESP_OK;
    nvs_close(handle);return ok;
}
