#pragma once
#include "esp_transport_tcp.h"
#include "esp_transport_ws.h"
typedef struct {esp_transport_handle_t tcp,ws;} voice_socket_t;
esp_err_t voice_socket_open(voice_socket_t *socket);
esp_err_t voice_socket_connected(voice_socket_t *socket);
void voice_socket_close(voice_socket_t *socket);
