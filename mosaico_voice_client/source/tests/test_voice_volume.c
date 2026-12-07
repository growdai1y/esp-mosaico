#include <assert.h>
#include <string.h>
#include "voice_volume.h"
#include "nvs.h"
static int saved=-1, staged=-1, commits_fail, apply_fail;
static unsigned audible=80, applications;
SemaphoreHandle_t xSemaphoreCreateMutex(void) { return (void*)1; }
int xSemaphoreTake(SemaphoreHandle_t s,unsigned t) { (void)s;(void)t;return 1; }
int xSemaphoreGive(SemaphoreHandle_t s) { (void)s;return 1; }
esp_err_t nvs_open(const char *ns,int mode,nvs_handle_t *h) { assert(!strcmp(ns,"app_voice")); *h=1; return saved<0 && mode==NVS_READONLY ? ESP_ERR_NVS_NOT_FOUND : ESP_OK; }
esp_err_t nvs_get_u8(nvs_handle_t h,const char *key,uint8_t *p) { (void)h;assert(!strcmp(key,"volume")); if(saved<0)return ESP_ERR_NVS_NOT_FOUND; *p=saved;return ESP_OK; }
esp_err_t nvs_set_u8(nvs_handle_t h,const char *key,uint8_t p) { (void)h;assert(!strcmp(key,"volume"));staged=p;return ESP_OK; }
esp_err_t nvs_commit(nvs_handle_t h) { (void)h;if(commits_fail) { --commits_fail;return ESP_FAIL; } saved=staged;return ESP_OK; }
void nvs_close(nvs_handle_t h) { (void)h; }
static esp_err_t apply(uint8_t p,void *ctx) { (void)ctx;applications++;if(apply_fail) { --apply_fail;return ESP_FAIL; } audible=p;return ESP_OK; }
int main(void)
{
    uint8_t p=0;
    assert(voice_volume_init((void*)1,apply,NULL)==ESP_OK);
    assert(voice_volume_get(&p)==ESP_OK && p==80 && saved==-1);
    assert(voice_volume_db()==-12.0f);
    assert(voice_volume_set(0)==ESP_OK && saved==0 && audible==0 && voice_volume_db()==-96.0f);
    assert(voice_volume_set(100)==ESP_OK && saved==100 && audible==100 && voice_volume_db()==0.0f);
    unsigned prior=applications;
    assert(voice_volume_set(101)==ESP_ERR_INVALID_ARG && applications==prior && saved==100);
    commits_fail=1;
    assert(voice_volume_set(50)==ESP_FAIL && audible==100 && saved==100);
    assert(voice_volume_get(&p)==ESP_OK && p==100);
    apply_fail=1;
    assert(voice_volume_set(40)==ESP_FAIL && audible==100 && saved==100);
    assert(voice_volume_get(&p)==ESP_OK && p==100);
    apply_fail=2;
    assert(voice_volume_set(25)==ESP_FAIL);
    assert(voice_volume_get(&p)==ESP_ERR_INVALID_STATE && p==100);
    assert(voice_volume_set(65)==ESP_OK);
    assert(voice_volume_init((void*)1,apply,NULL)==ESP_OK);
    assert(voice_volume_get(&p)==ESP_OK && p==65); /* Reboot reload. */
    saved=200;
    assert(voice_volume_init((void*)1,apply,NULL)==ESP_ERR_INVALID_ARG);
    assert(voice_volume_get(&p)==ESP_ERR_INVALID_ARG && p==80);
    return 0;
}
