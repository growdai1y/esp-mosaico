// SPDX-License-Identifier: Apache-2.0
#include "voice_text_rpc.h"
#include <string.h>
#include <stdbool.h>
static voice_text_submit_t submit;static void *submit_ctx;
static esp_err_t text_rpc(const esp_iris_rpc_request_t *r,uint8_t *out,size_t cap,size_t *size,void *ctx)
{
 (void)ctx;*size=0;static const char ack[]={"{\"queued\":true}"};
 if(!r->payload || !r->payload_size || r->payload_size>2048 || cap<sizeof(ack)-1)return ESP_ERR_INVALID_SIZE;
 unsigned scalars=0;bool visible=false;
 for(size_t i=0;i<r->payload_size;){
  uint8_t c=r->payload[i++];unsigned more;uint32_t cp,min;
  if(c<0x80){more=0;cp=c;min=0;}else if(c>=0xc2 && c<=0xdf){more=1;cp=c&31;min=0x80;}else if(c>=0xe0 && c<=0xef){more=2;cp=c&15;min=0x800;}else if(c>=0xf0 && c<=0xf4){more=3;cp=c&7;min=0x10000;}else return ESP_ERR_INVALID_ARG;
  if(i+more>r->payload_size)return ESP_ERR_INVALID_ARG;
  while(more--){c=r->payload[i++];if((c&0xc0)!=0x80)return ESP_ERR_INVALID_ARG;cp=(cp<<6)|(c&63);}
  if(cp<min || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff) || !cp)return ESP_ERR_INVALID_ARG;
  if(cp>32)visible=true;
  if(++scalars>1000)return ESP_ERR_INVALID_SIZE;
 }
 if(!visible)return ESP_ERR_INVALID_ARG;
 esp_err_t e=submit((const char*)r->payload,r->payload_size,submit_ctx);if(e)return e;
 memcpy(out,ack,sizeof(ack)-1);*size=sizeof(ack)-1;return ESP_OK;
}
esp_err_t voice_text_rpc_start(voice_text_submit_t fn,void *ctx){if(!fn)return ESP_ERR_INVALID_ARG;submit=fn;submit_ctx=ctx;return esp_iris_rpc_register(0x4d56,1,text_rpc,NULL);}
