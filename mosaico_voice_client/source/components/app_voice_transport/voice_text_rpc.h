#pragma once
#include "esp_iris.h"
typedef esp_err_t (*voice_text_submit_t)(const char *,size_t,void *);
esp_err_t voice_text_rpc_start(voice_text_submit_t submit,void *ctx);
