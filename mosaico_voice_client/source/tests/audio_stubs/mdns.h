#pragma once
#include <stddef.h>
#include <stdint.h>
#define ESP_IPADDR_TYPE_V4 0
typedef struct { const char *key, *value; } mdns_txt_item_t;
typedef struct mdns_ip_addr_s {
    struct { unsigned type; union { struct { uint32_t addr; } ip4; } u_addr; } addr;
    struct mdns_ip_addr_s *next;
} mdns_ip_addr_t;
typedef struct mdns_result_s {
    struct mdns_result_s *next;
    uint16_t port;
    mdns_txt_item_t *txt;
    uint8_t *txt_value_len;
    size_t txt_count;
    mdns_ip_addr_t *addr;
} mdns_result_t;
#include <stdbool.h>
#include "esp_err.h"
typedef struct mdns_search_once_s mdns_search_once_t;
#define MDNS_TYPE_PTR 12
esp_err_t mdns_init(void);
mdns_search_once_t *mdns_query_async_new(const char *,const char *,const char *,uint16_t,uint32_t,size_t,void *);
bool mdns_query_async_get_results(mdns_search_once_t *,uint32_t,mdns_result_t **,uint8_t *);
esp_err_t mdns_query_async_delete(mdns_search_once_t *);
void mdns_query_results_free(mdns_result_t *);
