#include <assert.h>
#include <string.h>
#include "voice_preferences.h"
#include "nvs.h"
#include "freertos/semphr.h"
static char saved[16],staged[16];static int fail_commit,fail_load;
SemaphoreHandle_t xSemaphoreCreateMutex(void){return (void*)1;}
int xSemaphoreTake(SemaphoreHandle_t s,unsigned t){(void)s;(void)t;return 1;}
int xSemaphoreGive(SemaphoreHandle_t s){(void)s;return 1;}
esp_err_t nvs_open(const char *ns,int mode,nvs_handle_t *h){assert(!strcmp(ns,"app_voice"));*h=1;if(mode==NVS_READONLY && fail_load)return ESP_FAIL;return ESP_OK;}
esp_err_t nvs_get_str(nvs_handle_t h,const char *key,char *out,size_t *n){(void)h;assert(!strcmp(key,"language"));if(!*saved)return ESP_ERR_NVS_NOT_FOUND;assert(*n>strlen(saved));strcpy(out,saved);*n=strlen(saved)+1;return ESP_OK;}
esp_err_t nvs_set_str(nvs_handle_t h,const char *key,const char *v){(void)h;assert(!strcmp(key,"language"));strcpy(staged,v);return ESP_OK;}
esp_err_t nvs_commit(nvs_handle_t h){(void)h;if(fail_commit){--fail_commit;return ESP_FAIL;}strcpy(saved,staged);return ESP_OK;}
void nvs_close(nvs_handle_t h){(void)h;}
int main(void){
 char out[8];assert(voice_preferences_init()==ESP_OK);assert(voice_preferences_get(out,sizeof(out))==ESP_OK && !strcmp(out,"ko") && !*saved);
 const char *turn=voice_preferences_snapshot();assert(voice_preferences_set("auto")==ESP_OK);assert(!strcmp(turn,"ko"));assert(!strcmp(voice_preferences_snapshot(),"auto"));
 assert(voice_preferences_set("xx")==ESP_ERR_INVALID_ARG);assert(voice_preferences_set(NULL)==ESP_ERR_INVALID_ARG);assert(!strcmp(saved,"auto"));
 const char *all[]={"en","ko","ja","ar","bg","cs","da","de","el","es","et","fi","fr","hi","hr","hu","id","it","lt","lv","nl","pl","pt","ro","ru","sk","sl","sv","tr","uk","vi","auto"};
 for(unsigned i=0;i<sizeof(all)/sizeof(*all);i++){assert(voice_preferences_set(all[i])==ESP_OK);assert(!strcmp(voice_preferences_snapshot(),all[i]));}
 fail_commit=1;assert(voice_preferences_set("ja")==ESP_FAIL);assert(!strcmp(saved,"auto"));assert(voice_preferences_get(out,sizeof(out))==ESP_OK && !strcmp(out,"auto"));
 assert(voice_preferences_set("ko")==ESP_OK);assert(voice_preferences_init()==ESP_OK);assert(!strcmp(voice_preferences_snapshot(),"ko"));
 fail_load=1;assert(voice_preferences_init()==ESP_FAIL);assert(voice_preferences_get(out,sizeof(out))==ESP_FAIL && !strcmp(out,"ko"));fail_load=0;
 strcpy(saved,"xx");assert(voice_preferences_init()==ESP_ERR_INVALID_ARG);assert(voice_preferences_get(out,sizeof(out))==ESP_ERR_INVALID_ARG && !strcmp(out,"ko"));
 assert(voice_preferences_get(out,2)==ESP_ERR_INVALID_ARG);return 0;
}
