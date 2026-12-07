#pragma once
#include "esp_err.h"
typedef void *esp_transport_handle_t;
void esp_transport_set_default_port(esp_transport_handle_t,int);
int esp_transport_get_socket(esp_transport_handle_t);
esp_err_t esp_transport_destroy(esp_transport_handle_t);
