#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "nvs.h"
#include "freertos/semphr.h"
#include "../main/coco_settings.h"
#include "../main/coco_settings_rpc.h"
#include "esp_iris.h"
static esp_iris_rpc_handler_t rpc[4];
esp_err_t esp_iris_rpc_register(uint16_t service,uint16_t method,esp_iris_rpc_handler_t handler,void *context) {
    assert(service==0xc0c0 && method>=0x10 && method<=0x13 && !context);rpc[method-0x10]=handler;return ESP_OK;
}
static char disk[1025], staged[1025], legacy[1025], legacy_staged[1025];
static coco_telegram_settings_t telegram_disk, telegram_staged, telegram_legacy;
static int fail_write, fail_commit, bad_read, open_error, opens;
esp_err_t nvs_flash_init_partition(const char *p) {assert(!strcmp(p,"nvs") || !strcmp(p,"sysmeta")); return ESP_OK;}
esp_err_t nvs_open_from_partition(const char *p,const char *ns,int mode,nvs_handle_t *h) {
    (void)mode; ++opens;
    if (!strcmp(p,"sysmeta") && !strcmp(ns,"coco_chat")) { *h=3; return open_error; }
    assert((!strcmp(p,"sysmeta") && !strcmp(ns,"coco_keys")) || (!strcmp(p,"nvs") && !strcmp(ns,"coco"))); *h=!strcmp(p,"sysmeta")?1:2; return open_error;
}
esp_err_t nvs_get_str(nvs_handle_t h,const char *k,char *out,size_t *n) {
    const char *value=h==1?disk:legacy;
    if (h==3) {
        if (!strcmp(k,"bot_token")) value=telegram_legacy.bot_token;
        else if (!strcmp(k,"daddy_id")) value=telegram_legacy.chat_id;
        else return ESP_ERR_NVS_NOT_FOUND;
    } else assert(!strcmp(k,"openai_api_key"));
    if(!value[0]) return ESP_ERR_NVS_NOT_FOUND;
    size_t need=strlen(value)+1; if(!out){*n=need;return ESP_OK;}
    if(*n<need)return ESP_ERR_NVS_INVALID_LENGTH;
    memcpy(out,value,need);*n=need; if(bad_read)out[0]='!';return ESP_OK;
}
esp_err_t nvs_set_str(nvs_handle_t h,const char *k,const char *value) {(void)k;if(fail_write)return ESP_FAIL;strcpy(h==1?staged:legacy_staged,value);return ESP_OK;}
esp_err_t nvs_set_blob(nvs_handle_t h,const char *key,const void *value,size_t size) {
    assert(h==3 && !strcmp(key,"usb_profile_v1") && size==sizeof(telegram_staged));
    if(fail_write)return ESP_FAIL;
    memcpy(&telegram_staged,value,size);
    return ESP_OK;
}
esp_err_t nvs_get_blob(nvs_handle_t h,const char *key,void *out,size_t *size) {
    assert(h==3 && !strcmp(key,"usb_profile_v1") && *size==sizeof(telegram_disk));
    if (!telegram_disk.bot_token[0]) return ESP_ERR_NVS_NOT_FOUND;
    memcpy(out,&telegram_disk,*size);
    if (bad_read) ((coco_telegram_settings_t *)out)->mosaico_name[0]='X';
    return ESP_OK;
}
esp_err_t nvs_commit(nvs_handle_t h) {
    if(fail_commit)return ESP_FAIL;
    if (h==3) telegram_disk=telegram_staged;
    else strcpy(h==1?disk:legacy,h==1?staged:legacy_staged);
    return ESP_OK;
}
esp_err_t nvs_erase_key(nvs_handle_t h,const char *k) {(void)k;if(fail_write)return ESP_FAIL;(h==1?staged:legacy_staged)[0]=0;return ESP_OK;}
void nvs_close(nvs_handle_t h) {(void)h;}
SemaphoreHandle_t xSemaphoreCreateMutex(void) {return (void *)1;}
int xSemaphoreTake(SemaphoreHandle_t s,unsigned t){(void)s;(void)t;return 1;}
int xSemaphoreGive(SemaphoreHandle_t s){(void)s;return 1;}

static size_t pack_profile(uint8_t *payload, const char *id, const char *name)
{
    const char *fields[] = {"12345:fixture-token", id, "\xec\x95\x84\xeb\xb9\xa0", name};
    size_t length=0;
    for (size_t i=0; i<4; i++) {
        size_t size=strlen(fields[i]);
        payload[length++]=(uint8_t)size;
        memcpy(payload+length,fields[i],size);
        length+=size;
    }
    return length;
}

static void test_telegram(void)
{
    const char *mosaico_name="\xec\x8a\xb9\xec\x9e\xac";
    coco_telegram_settings_t profile;
    esp_iris_rpc_request_t request={0};
    uint8_t response[2]={9,9}, payload[128];
    size_t size=0;

    assert(rpc[2](&request,response,1,&size,NULL)==ESP_OK && size==1 && response[0]==0);
    strcpy(telegram_legacy.bot_token,"24680:legacy");
    strcpy(telegram_legacy.chat_id,"987654");
    assert(coco_settings_telegram_read(&profile)==ESP_OK && !strcmp(profile.chat_id,"987654"));
    assert(!strcmp(profile.telegram_name,"Telegram") && !strcmp(profile.mosaico_name,"Coco"));
    request.payload=payload;
    request.payload_size=pack_profile(payload,"-1001234567890",mosaico_name);
    assert(rpc[3](&request,response,sizeof(response),&size,NULL)==ESP_OK && size==0);
    assert(coco_settings_telegram_read(&profile)==ESP_OK && !strcmp(profile.chat_id,"-1001234567890"));
    assert(!strcmp(profile.telegram_name,"\xec\x95\x84\xeb\xb9\xa0") && !strcmp(profile.mosaico_name,mosaico_name));
    assert(coco_settings_telegram_save(payload,request.payload_size-1)==ESP_ERR_INVALID_ARG);
    assert(coco_settings_telegram_save(payload,pack_profile(payload,"4503599627370496",mosaico_name))==ESP_ERR_INVALID_ARG);
    assert(coco_settings_telegram_save(payload,pack_profile(payload,"1","\xc0\xaf"))==ESP_ERR_INVALID_ARG);
    assert(coco_settings_telegram_save(payload,pack_profile(payload,"1","first\nsecond"))==ESP_ERR_INVALID_ARG);
    bad_read=1;
    assert(coco_settings_telegram_save(payload,pack_profile(payload,"-1001234567890",mosaico_name))==ESP_ERR_INVALID_RESPONSE);
    bad_read=0;
    fail_commit=1;
    assert(coco_settings_telegram_save(payload,pack_profile(payload,"1","Replacement"))==ESP_FAIL);
    fail_commit=0;
    assert(coco_settings_telegram_read(&profile)==ESP_OK && !strcmp(profile.mosaico_name,mosaico_name));
    request.payload_size=0;
    memset(response,9,sizeof(response));
    assert(rpc[2](&request,response,sizeof(response),&size,NULL)==ESP_OK && size==1 && response[0]==1 && response[1]==9);
    assert(coco_settings_key_delete()==ESP_OK);
    assert(coco_settings_telegram_read(&profile)==ESP_OK && !strcmp(profile.mosaico_name,mosaico_name));
}

int main(int argc, char **argv) {
    char out[1025];bool present=true;
    if (argc > 1) {
        strcpy(legacy,"legacy-secret");strcpy(legacy_staged,legacy);
        if (!strcmp(argv[1],"reinstall")) {strcpy(disk,"shared-secret");strcpy(staged,disk);}
        if (!strcmp(argv[1],"migration-failure")) {
            fail_write=1;assert(coco_settings_init()==ESP_FAIL);
            assert(!disk[0] && !strcmp(legacy,"legacy-secret"));
            puts("migration failure preserves legacy key: PASS");return 0;
        }
        assert(coco_settings_init()==ESP_OK);
        assert(coco_settings_key_read(out,sizeof(out))==ESP_OK);
        if (!strcmp(argv[1],"reinstall")) assert(!strcmp(out,"shared-secret"));
        else assert(!strcmp(out,"legacy-secret") && !legacy[0]);
        fail_commit=1;assert(coco_settings_key_delete()==ESP_FAIL);fail_commit=0;
        assert(coco_settings_key_read(out,sizeof(out))==ESP_OK);
        assert(coco_settings_key_delete()==ESP_OK && !disk[0] && !legacy[0]);
        assert(coco_settings_key_present(&present)==ESP_OK && !present);
        puts("protected storage migration/reinstall/delete: PASS");return 0;
    }
    assert(coco_settings_init()==ESP_OK);
    assert(coco_settings_key_present(&present)==ESP_OK && !present);
    memset(out,'x',sizeof(out)); assert(coco_settings_key_read(out,sizeof(out))==ESP_ERR_NVS_NOT_FOUND && out[0]==0);
    unsigned char key[1025];memset(key,'a',sizeof(key));
    assert(coco_settings_key_save(key,1024)==ESP_OK);
    assert(coco_settings_key_present(&present)==ESP_OK && present);
    assert(coco_settings_key_read(out,sizeof(out))==ESP_OK && strlen(out)==1024);
    int before=opens;
    assert(coco_settings_key_save(key,1025)==ESP_ERR_INVALID_ARG);
    assert(coco_settings_key_save(key,0)==ESP_ERR_INVALID_ARG);
    assert(coco_settings_key_save(NULL,2)==ESP_ERR_INVALID_ARG);
    for(unsigned char c=0;c<=32;c++){key[1]=c;assert(coco_settings_key_save(key,3)==ESP_ERR_INVALID_ARG);}
    key[1]=127;assert(coco_settings_key_save(key,3)==ESP_ERR_INVALID_ARG);
    assert(opens==before && strlen(disk)==1024);
    key[1]='b'; fail_write=1; assert(coco_settings_key_save(key,3)==ESP_FAIL);fail_write=0;
    fail_commit=1;assert(coco_settings_key_save(key,3)==ESP_FAIL);fail_commit=0;assert(strlen(disk)==1024);
    bad_read=1;assert(coco_settings_key_save(key,3)==ESP_ERR_INVALID_RESPONSE);bad_read=0;
    assert(coco_settings_key_save(key,3)==ESP_OK);
    assert(coco_settings_init()==ESP_OK);assert(coco_settings_key_read(out,sizeof(out))==ESP_OK && !strcmp(out,"aba"));
    memset(out,'x',sizeof(out));open_error=ESP_FAIL;assert(coco_settings_key_read(out,sizeof(out))==ESP_FAIL);
    for(size_t i=0;i<sizeof(out);i++)assert(out[i]==0);
    open_error=0;assert(coco_settings_key_read(out,2)==ESP_ERR_NVS_INVALID_LENGTH && !out[0]);
    assert(coco_settings_key_present(NULL)==ESP_ERR_INVALID_ARG);
    assert(coco_settings_rpc_start()==ESP_OK);
    esp_iris_rpc_request_t request={0};uint8_t response[4]={9,9,9,9};size_t size=100;
    assert(rpc[0](&request,response,sizeof(response),&size,NULL)==ESP_OK && size==1 && response[0]==1);
    assert(rpc[0](&request,response,0,&size,NULL)==ESP_ERR_INVALID_SIZE && size==0);
    request.payload=(const uint8_t *)"new-key";request.payload_size=7;
    assert(rpc[0](&request,response,sizeof(response),&size,NULL)==ESP_ERR_INVALID_ARG && size==0);
    memset(response,9,sizeof(response));
    assert(rpc[1](&request,response,sizeof(response),&size,NULL)==ESP_OK && size==0);
    for(size_t i=0;i<sizeof(response);i++)assert(response[i]==9);
    request.payload_size=0;assert(rpc[1](&request,response,sizeof(response),&size,NULL)==ESP_ERR_INVALID_ARG && size==0);
    assert(coco_settings_key_read(out,sizeof(out))==ESP_OK && !strcmp(out,"new-key"));
    strcpy(legacy,"old-key");strcpy(legacy_staged,legacy);
    assert(coco_settings_key_delete()==ESP_OK);
    assert(!disk[0] && !legacy[0]);
    test_telegram();
    assert(coco_settings_key_present(&present)==ESP_OK && !present);
    puts("settings validation, bounds, failure handling and reopen: PASS");return 0;
}
