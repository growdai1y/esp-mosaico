#include "coco_openai.h"
#include <stdlib.h>
#include "coco_settings.h"
#include "mbedtls/platform_util.h"
#include <string.h>
#include <time.h>
#include "sdkconfig.h"
#include "esp_crt_bundle.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
static const char *TAG="coco_openai";
static SemaphoreHandle_t request_lock;
static cJSON *history;
static int64_t last_turn_us;

static void *json_alloc(size_t bytes)
{
    void *result=heap_caps_malloc(bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    return result?result:malloc(bytes);
}
void coco_openai_init(void)
{
    cJSON_Hooks hooks={.malloc_fn=json_alloc,.free_fn=free};cJSON_InitHooks(&hooks);
    request_lock=xSemaphoreCreateMutex();ESP_ERROR_CHECK(request_lock?ESP_OK:ESP_ERR_NO_MEM);
}
static unsigned char *read_body(esp_http_client_handle_t http,size_t *bytes)
{
    size_t capacity=8192,used=0;unsigned char *body=json_alloc(capacity+1);
    if(!body)return NULL;
    while(true){
        if(used==capacity){
            if(capacity==COCO_REPLY_LIMIT){free(body);return NULL;}
            size_t next_size=capacity*2;unsigned char *next=json_alloc(next_size+1);
            if(!next){free(body);return NULL;}
            memcpy(next,body,used);free(body);body=next;capacity=next_size;
        }
        int received=esp_http_client_read(http,(char *)body+used,capacity-used);
        if(received<0){free(body);return NULL;}
        if(!received){
            if(!esp_http_client_is_complete_data_received(http)){free(body);return NULL;}
            body[used]=0;*bytes=used;return body;
        }
        used+=received;
    }
}
static esp_err_t post(const char *authorization,const char *url,const char *type,const void *request,size_t bytes,
                      unsigned char **body,size_t *body_bytes, coco_openai_reply_t *reply)
{
    *body=NULL;*body_bytes=0;
    const esp_http_client_config_t config={.url=url,.method=HTTP_METHOD_POST,.timeout_ms=90000,
        .crt_bundle_attach=esp_crt_bundle_attach,.disable_auto_redirect=true,.buffer_size=4096,
        .buffer_size_tx=2048}; // Fits the supported 1024-byte key plus header syntax.
    esp_http_client_handle_t http=esp_http_client_init(&config);
    if(!http)return ESP_ERR_NO_MEM;
    esp_err_t err=esp_http_client_set_header(http,"Authorization",authorization);
    if(err==ESP_OK)err=esp_http_client_set_header(http,"Content-Type",type);
    if(err==ESP_OK)err=esp_http_client_open(http,bytes);
    size_t sent=0;
    while(err==ESP_OK && sent<bytes){
        int written=esp_http_client_write(http,(const char *)request+sent,bytes-sent);
        if(written<=0){err=ESP_FAIL;break;}sent+=written;
    }
    if(err==ESP_OK){
        int64_t length=esp_http_client_fetch_headers(http);
        int status=esp_http_client_get_status_code(http);
        if(status!=200 || length>COCO_REPLY_LIMIT){
            ESP_LOGE(TAG,"OpenAI %s HTTP %d",url,status);err=ESP_FAIL;
            size_t error_bytes=0;
            unsigned char *error_body=status!=200?read_body(http,&error_bytes):NULL;
            cJSON *root=error_body?cJSON_Parse((char *)error_body):NULL;
            cJSON *code=cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(root,"error"),"code");
            if(cJSON_IsString(code)) coco_openai_format_error(reply->error,sizeof(reply->error),url,status,code->valuestring);
            cJSON_Delete(root);free(error_body);
        }else{
            *body=read_body(http,body_bytes);
            if(!*body)err=ESP_ERR_INVALID_RESPONSE;
        }
    }
    if(err!=ESP_OK && !reply->error[0]) coco_openai_format_error(reply->error,sizeof(reply->error),url,esp_http_client_get_status_code(http),esp_err_to_name(err));
    esp_http_client_cleanup(http);return err;
}
static char *copy_string(const char *text)
{
    char *copy=cJSON_malloc(strlen(text)+1);if(copy)strcpy(copy,text);return copy;
}
static void remember_turn(const char *input,const char *answer)
{
    cJSON *pair=cJSON_CreateArray(),*user=cJSON_CreateObject(),*assistant=cJSON_CreateObject();
    if(!pair || !user || !assistant)goto failed;
    if(!cJSON_AddStringToObject(user,"role","user") || !cJSON_AddStringToObject(user,"content",input) ||
       !cJSON_AddStringToObject(assistant,"role","assistant") || !cJSON_AddStringToObject(assistant,"content",answer))goto failed;
    if(!cJSON_AddItemToArray(pair,user))goto failed;
    user=NULL;
    if(!cJSON_AddItemToArray(pair,assistant))goto failed;
    assistant=NULL;
    if(!history)history=cJSON_CreateArray();
    if(!history)goto failed;
    while(cJSON_GetArraySize(pair)){
        cJSON *item=cJSON_DetachItemFromArray(pair,0);
        if(!cJSON_AddItemToArray(history,item)){cJSON_Delete(item);goto failed;}
    }
    while(cJSON_GetArraySize(history)>8)cJSON_DeleteItemFromArray(history,0);
    cJSON_Delete(pair);return;
failed:
    cJSON_Delete(pair);cJSON_Delete(user);cJSON_Delete(assistant);
    cJSON_Delete(history);history=NULL;
}
esp_err_t coco_openai_request(const char *text,const int16_t *pcm,size_t count,coco_openai_reply_t *reply)
{
    if(!reply || !request_lock ||
        ((!text || !*text) && (!pcm || !count)) || (text && pcm))return ESP_ERR_INVALID_ARG;
    memset(reply,0,sizeof(*reply));xSemaphoreTake(request_lock,portMAX_DELAY);
    esp_err_t err=ESP_OK;char *transcript=NULL,*request=NULL;unsigned char *body=NULL;size_t bytes=0;
    /* One credential snapshot for the entire STT/Responses/TTS turn. */
    char authorization[sizeof("Bearer ") + COCO_API_KEY_MAX] = "Bearer ";
    err=coco_settings_key_read(authorization + 7,COCO_API_KEY_MAX + 1);
    if(err!=ESP_OK)goto done;
    if(time(NULL)<1704067200 && esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000))!=ESP_OK){err=ESP_ERR_TIMEOUT;goto done;}
    if(last_turn_us && esp_timer_get_time()-last_turn_us>1800000000LL){cJSON_Delete(history);history=NULL;}
    if(pcm){
        unsigned char *form=coco_openai_transcription_body(CONFIG_COCO_OPENAI_STT_MODEL,pcm,count,&bytes);
        if(!form){err=ESP_ERR_NO_MEM;goto done;}
        err=post(authorization,"https://api.openai.com/v1/audio/transcriptions",
                 "multipart/form-data; boundary=" COCO_MULTIPART_BOUNDARY,form,bytes,&body,&bytes,reply);
        cJSON_free(form);if(err!=ESP_OK)goto done;
        cJSON *root=cJSON_Parse((char *)body),*value=cJSON_GetObjectItemCaseSensitive(root,"text");
        if(cJSON_IsString(value) && value->valuestring[0] && strlen(value->valuestring)<=8192)transcript=copy_string(value->valuestring);
        cJSON_Delete(root);free(body);body=NULL;
        if(!transcript){err=ESP_ERR_INVALID_RESPONSE;goto done;}
        text=transcript;
        ESP_LOGI(TAG,"Transcription complete: %u bytes",(unsigned)strlen(text));
    }
    time_t now=time(NULL)+9*60*60;struct tm local;gmtime_r(&now,&local);
    char stamp[64];strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M KST (Asia/Seoul)",&local);
    request=coco_openai_build_response(CONFIG_COCO_OPENAI_TEXT_MODEL,text,history,stamp,CONFIG_COCO_DEFAULT_LOCATION);
    if(!request){err=ESP_ERR_NO_MEM;goto done;}
    err=post(authorization,"https://api.openai.com/v1/responses","application/json",request,strlen(request),&body,&bytes,reply);
    cJSON_free(request);request=NULL;if(err!=ESP_OK)goto done;
    bool valid=coco_openai_parse_response((char *)body,reply);free(body);body=NULL;
    if(!valid){err=ESP_ERR_INVALID_RESPONSE;goto done;}
    reply->question=copy_string(text);
    if(!reply->question){coco_openai_reply_free(reply);err=ESP_ERR_NO_MEM;goto done;}
    remember_turn(text,reply->text);last_turn_us=esp_timer_get_time();
    ESP_LOGI(TAG,"Responses complete: text=%u bytes sources=%s",(unsigned)strlen(reply->text),reply->sources[0]?"yes":"no");
    {
        request=coco_openai_speech_body(CONFIG_COCO_OPENAI_TTS_MODEL,reply->text);
        esp_err_t speech_err=request?post(authorization,"https://api.openai.com/v1/audio/speech","application/json",request,strlen(request),&body,&bytes,reply):ESP_ERR_NO_MEM;
        if(speech_err==ESP_OK && bytes && bytes%2==0){
            reply->pcm=body;reply->pcm_bytes=bytes;body=NULL;
            ESP_LOGI(TAG,"Speech synthesis complete: %u PCM bytes",(unsigned)bytes);
        }else {
            if(!reply->error[0]) coco_openai_format_error(reply->error,sizeof(reply->error),"Speech synthesis",0,
                speech_err==ESP_OK?"Invalid PCM response":esp_err_to_name(speech_err));
            ESP_LOGW(TAG,"Speech synthesis failed; keeping the text answer");
        }
    }
done:
    if(err!=ESP_OK && !reply->error[0]) coco_openai_format_error(reply->error,sizeof(reply->error),"OpenAI",0,esp_err_to_name(err));
    if(err!=ESP_OK && !reply->question && text) reply->question=copy_string(text);
    mbedtls_platform_zeroize(authorization,sizeof(authorization));
    free(body);cJSON_free(request);cJSON_free(transcript);xSemaphoreGive(request_lock);return err;
}
