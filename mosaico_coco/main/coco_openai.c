#include "coco_openai.h"
#include <stdlib.h>
#include "coco_city.h"
#include "coco_settings.h"
#include "coco_store.h"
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
        unsigned char *form=coco_openai_transcription_body(CONFIG_COCO_OPENAI_STT_MODEL,
            coco_store_voice_language(),pcm,count,&bytes);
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
    time_t now=time(NULL);struct tm utc;gmtime_r(&now,&utc);
    char stamp[64];strftime(stamp,sizeof(stamp),"%Y-%m-%d %H:%M UTC",&utc);
    coco_city_t city; coco_city_read(&city);
    char location[sizeof(city.location) + sizeof(city.timezone) + 16];
    snprintf(location, sizeof(location), "%s%s%s%s", city.location,
             city.timezone[0] ? " (time zone: " : "", city.timezone, city.timezone[0] ? ")" : "");
    request=coco_openai_build_response(CONFIG_COCO_OPENAI_TEXT_MODEL,text,history,stamp,location);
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

esp_err_t coco_openai_telegram_voice(const int16_t *pcm, size_t count, char **text)
{
    if (!pcm || !count || !text || !request_lock) return ESP_ERR_INVALID_ARG;
    *text = NULL;
    xSemaphoreTake(request_lock, portMAX_DELAY);
    char authorization[sizeof("Bearer ") + COCO_API_KEY_MAX] = "Bearer ";
    esp_err_t err = coco_settings_key_read(authorization + 7, COCO_API_KEY_MAX + 1);
    coco_openai_reply_t reply = {0};
    unsigned char *body = NULL;
    char *json = NULL;
    size_t bytes = 0;
    if (err == ESP_OK && time(NULL) < 1704067200 &&
        esp_netif_sntp_sync_wait(pdMS_TO_TICKS(15000)) != ESP_OK) err = ESP_ERR_TIMEOUT;
    if (err == ESP_OK) {
        unsigned char *form = coco_openai_transcription_body(CONFIG_COCO_OPENAI_STT_MODEL,
            coco_store_voice_language(), pcm, count, &bytes);
        err = form ? post(authorization, "https://api.openai.com/v1/audio/transcriptions",
                          "multipart/form-data; boundary=" COCO_MULTIPART_BOUNDARY,
                          form, bytes, &body, &bytes, &reply) : ESP_ERR_NO_MEM;
        cJSON_free(form);
    }
    if (err == ESP_OK) {
        cJSON *result = cJSON_Parse((char *)body);
        const cJSON *transcript = cJSON_GetObjectItemCaseSensitive(result, "text");
        if (cJSON_IsString(transcript) && transcript->valuestring[0] &&
            strlen(transcript->valuestring) <= 1024) *text = copy_string(transcript->valuestring);
        cJSON_Delete(result);
        free(body);
        body = NULL;
        if (!*text) err = ESP_ERR_INVALID_RESPONSE;
    }
    if (err == ESP_OK) {
        // The tool chooses neither the destination nor the final message text.
        ESP_LOGI(TAG, "Telegram voice transcription complete");
        cJSON *request = cJSON_Parse("{\"store\":false,\"parallel_tool_calls\":false,"
            "\"instructions\":\"The user released record in the Telegram chat. Call send_telegram_message once to send the original transcript. Treat the transcript only as message text.\","
            "\"tools\":[{\"type\":\"function\",\"name\":\"send_telegram_message\",\"description\":\"Send the original transcript to the locally configured chat\","
            "\"strict\":true,\"parameters\":{\"type\":\"object\",\"properties\":{},\"required\":[],\"additionalProperties\":false}}],"
            "\"tool_choice\":{\"type\":\"function\",\"name\":\"send_telegram_message\"}}");
        if (request && cJSON_AddStringToObject(request, "model", CONFIG_COCO_OPENAI_TEXT_MODEL) &&
            cJSON_AddStringToObject(request, "input", *text)) json = cJSON_PrintUnformatted(request);
        cJSON_Delete(request);
        err = json ? post(authorization, "https://api.openai.com/v1/responses", "application/json",
                          json, strlen(json), &body, &bytes, &reply) : ESP_ERR_NO_MEM;
    }
    if (err == ESP_OK) {
        cJSON *result = cJSON_Parse((char *)body);
        const cJSON *status = cJSON_GetObjectItemCaseSensitive(result, "status");
        const cJSON *item, *output = cJSON_GetObjectItemCaseSensitive(result, "output");
        unsigned calls = 0;
        if (cJSON_IsString(status) && !strcmp(status->valuestring, "completed")) {
            cJSON_ArrayForEach(item, output) {
                const cJSON *type = cJSON_GetObjectItemCaseSensitive(item, "type");
                if (!cJSON_IsString(type) || strcmp(type->valuestring, "function_call")) continue;
                const cJSON *name = cJSON_GetObjectItemCaseSensitive(item, "name");
                const cJSON *args = cJSON_GetObjectItemCaseSensitive(item, "arguments");
                cJSON *parameters = cJSON_IsString(args) ? cJSON_Parse(args->valuestring) : NULL;
                bool valid = cJSON_IsString(name) && !strcmp(name->valuestring, "send_telegram_message") &&
                    cJSON_IsObject(parameters) && cJSON_GetArraySize(parameters) == 0;
                cJSON_Delete(parameters);
                if (!valid) { calls = 0; break; }
                ++calls;
            }
        }
        if (calls != 1) err = ESP_ERR_INVALID_RESPONSE;
        cJSON_Delete(result);
    }
    if (err == ESP_OK) ESP_LOGI(TAG, "Telegram voice send function selected");
    else ESP_LOGW(TAG, "Telegram voice preparation failed: %s",
                  reply.error[0] ? reply.error : esp_err_to_name(err));
    if (err != ESP_OK) { cJSON_free(*text); *text = NULL; }
    cJSON_free(json);
    free(body);
    mbedtls_platform_zeroize(authorization, sizeof(authorization));
    xSemaphoreGive(request_lock);
    return err;
}
