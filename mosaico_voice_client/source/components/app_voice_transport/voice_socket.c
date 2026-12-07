// SPDX-License-Identifier: Apache-2.0
#include "voice_socket.h"
#include "lwip/sockets.h"
#include <stddef.h>
void voice_socket_close(voice_socket_t *socket)
{
 if(socket->ws)esp_transport_destroy(socket->ws);
 if(socket->tcp)esp_transport_destroy(socket->tcp);
 socket->ws=socket->tcp=NULL;
}
esp_err_t voice_socket_open(voice_socket_t *socket)
{
 if(socket->ws || socket->tcp)return ESP_ERR_INVALID_STATE;
 socket->tcp=esp_transport_tcp_init();if(!socket->tcp)return ESP_ERR_NO_MEM;
 socket->ws=esp_transport_ws_init(socket->tcp);if(!socket->ws){voice_socket_close(socket);return ESP_ERR_NO_MEM;}
 esp_transport_set_default_port(socket->ws,80);
 esp_transport_ws_config_t cfg={.ws_path="/v1/device",.propagate_control_frames=true};
 esp_err_t e=esp_transport_ws_set_config(socket->ws,&cfg);if(e)voice_socket_close(socket);return e;
}
esp_err_t voice_socket_connected(voice_socket_t *socket)
{
 int fd=socket->ws ? esp_transport_get_socket(socket->ws) : -1;
 if(fd<0)return ESP_ERR_INVALID_STATE;
 int enabled=1;return setsockopt(fd,IPPROTO_TCP,TCP_NODELAY,&enabled,sizeof(enabled))==0 ? ESP_OK : ESP_FAIL;
}
