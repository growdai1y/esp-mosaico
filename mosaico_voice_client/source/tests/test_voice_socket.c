#include <assert.h>
#include <string.h>
#include <stdint.h>
#include "voice_socket.h"
#include "lwip/sockets.h"
static unsigned destroyed,options;static uintptr_t destroyed_ids[8];static int fd=7,option_error;static bool fail_ws,fail_tcp;static esp_err_t config_error;
esp_transport_handle_t esp_transport_tcp_init(void){return fail_tcp ? NULL : (void*)1;}
esp_transport_handle_t esp_transport_ws_init(esp_transport_handle_t t){assert(t==(void*)1);return fail_ws?NULL:(void*)2;}
void esp_transport_set_default_port(esp_transport_handle_t t,int p){assert(t==(void*)2 && p==80);}
esp_err_t esp_transport_ws_set_config(esp_transport_handle_t t,const esp_transport_ws_config_t *c){assert(t==(void*)2 && !strcmp(c->ws_path,"/v1/device") && c->propagate_control_frames && !c->headers && !c->auth);return config_error;}
int esp_transport_get_socket(esp_transport_handle_t t){assert(t==(void*)2);return fd;}
esp_err_t esp_transport_destroy(esp_transport_handle_t t){destroyed_ids[destroyed++]=(uintptr_t)t;return ESP_OK;}
int setsockopt(int s,int level,int name,const void *value,unsigned length){assert(s==7 && level==IPPROTO_TCP && name==TCP_NODELAY && length==sizeof(int) && *(const int*)value==1);options++;return option_error;}
int main(void){voice_socket_t s={0};assert(voice_socket_open(&s)==ESP_OK);assert(voice_socket_open(&s)==ESP_ERR_INVALID_STATE);assert(voice_socket_connected(&s)==ESP_OK && options==1);option_error=-1;assert(voice_socket_connected(&s)==ESP_FAIL);option_error=0;fd=-1;assert(voice_socket_connected(&s)==ESP_ERR_INVALID_STATE);voice_socket_close(&s);assert(!s.ws && !s.tcp && destroyed==2);voice_socket_close(&s);assert(destroyed==2);fd=7;assert(voice_socket_open(&s)==ESP_OK);assert(voice_socket_connected(&s)==ESP_OK);voice_socket_close(&s);assert(destroyed==4 && destroyed_ids[0]==2 && destroyed_ids[1]==1 && destroyed_ids[2]==2 && destroyed_ids[3]==1);fail_ws=true;assert(voice_socket_open(&s)==ESP_ERR_NO_MEM && !s.tcp && !s.ws && destroyed==5 && destroyed_ids[4]==1);fail_ws=false;config_error=ESP_FAIL;assert(voice_socket_open(&s)==ESP_FAIL && !s.tcp && !s.ws && destroyed==7 && destroyed_ids[5]==2 && destroyed_ids[6]==1);config_error=ESP_OK;fail_tcp=true;assert(voice_socket_open(&s)==ESP_ERR_NO_MEM && destroyed==7);assert(voice_socket_connected(&s)==ESP_ERR_INVALID_STATE);return 0;}
