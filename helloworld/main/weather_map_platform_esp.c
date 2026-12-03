#include "weather_map_platform.h"
#include "esp_spiffs.h"
#include "esp_partition.h"
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include <stdlib.h>
#include <string.h>

/* Formatting is permitted only for a completely erased new partition. A corrupt
   existing cache is left intact, rather than deleting retained provider tiles. */
static bool partition_erased(void)
{
    const esp_partition_t *partition=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,
        ESP_PARTITION_SUBTYPE_DATA_SPIFFS,"mapcache");
    if(!partition)return false;
    unsigned char bytes[512];
    for(size_t offset=0;offset<partition->size;offset+=sizeof bytes){
        size_t length=partition->size-offset;if(length>sizeof bytes)length=sizeof bytes;
        if(esp_partition_read(partition,offset,bytes,length)!=ESP_OK)return false;
        for(size_t i=0;i<length;i++)if(bytes[i]!=0xff)return false;
    }
    return true;
}
bool weather_map_platform_init(void)
{
    static bool ready,mounted;
    if(ready)return true;
    if(!mounted){
        const esp_vfs_spiffs_conf_t config={.base_path="/mapcache",.partition_label="mapcache",
            .max_files=4,.format_if_mount_failed=false};
        esp_err_t result=esp_vfs_spiffs_register(&config);
        if(result!=ESP_OK){
            if(!partition_erased()||esp_spiffs_format("mapcache")!=ESP_OK)return false;
            result=esp_vfs_spiffs_register(&config);
        }
        if(result!=ESP_OK)return false;
        mounted=true;
    }
    ready=weather_map_cache_init("/mapcache");return ready;
}
unsigned char *weather_map_platform_http(const char *url,size_t *size)
{
    if(size)*size=0;
    if(!url||!size||strncmp(url,"https://",8)||!weather_map_cache_can_write())return NULL;
    const esp_http_client_config_t config={.url=url,.crt_bundle_attach=esp_crt_bundle_attach,
        .timeout_ms=2000,.buffer_size=2048,.keep_alive_enable=false,
        .disable_auto_redirect=true,.user_agent=WEATHER_MAP_USER_AGENT};
    esp_http_client_handle_t client=esp_http_client_init(&config);if(!client)return NULL;
    unsigned char *body=NULL;bool ok=false;size_t used=0;
    const int64_t started=esp_timer_get_time();
    if(esp_http_client_open(client,0)!=ESP_OK)goto done;
    const int64_t expected=esp_http_client_fetch_headers(client);
    if(expected<0||expected>WEATHER_MAP_PNG_MAX_BYTES||esp_http_client_get_status_code(client)!=200)goto done;
    body=malloc(WEATHER_MAP_PNG_MAX_BYTES+1);if(!body)goto done;
    while(esp_timer_get_time()-started<10000000){
        size_t amount=WEATHER_MAP_PNG_MAX_BYTES+1-used;if(amount>8192)amount=8192;
        const int got=esp_http_client_read(client,(char *)body+used,(int)amount);
        if(got<0)goto done;
        if(!got){ok=used>0&&esp_http_client_is_complete_data_received(client);break;}
        used+=(size_t)got;if(used>WEATHER_MAP_PNG_MAX_BYTES)goto done;
    }
done:
    esp_http_client_close(client);esp_http_client_cleanup(client);
    if(!ok){free(body);return NULL;}
    *size=used;return body;
}
