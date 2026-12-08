#include "coco_sim_storage.h"
#include "sdkconfig.h"

#if CONFIG_COCO_SIM_CONSOLE
#include <stdio.h>
#include "esp_http_client.h"

static bool transfer(const char *route, const char *scope, void *buffer, size_t capacity,
                     const void *source, size_t source_size, size_t *received)
{
    char url[96];
    snprintf(url, sizeof(url), "http://10.0.2.2:8789/sim/%s", route);
    const esp_http_client_config_t config = {
        .url = url, .method = source ? HTTP_METHOD_POST : HTTP_METHOD_GET,
        .timeout_ms = 1600, .disable_auto_redirect = true,
    };
    esp_http_client_handle_t http = esp_http_client_init(&config);
    if (!http) return false;
    bool ok = false;
    if (esp_http_client_set_header(http, "X-Coco-Sim-Storage", scope) != ESP_OK ||
        (source && esp_http_client_set_header(http, "Content-Type", "application/octet-stream") != ESP_OK) ||
        esp_http_client_open(http, source_size) != ESP_OK) goto done;
    for (size_t sent = 0; sent < source_size;) {
        int written = esp_http_client_write(http, (const char *)source + sent, source_size - sent);
        if (written <= 0) goto done;
        sent += written;
    }
    int64_t length = esp_http_client_fetch_headers(http);
    int status = esp_http_client_get_status_code(http);
    if (source) ok = status == 204;
    else if (status == 200 && length > 0 && length <= capacity &&
             esp_http_client_read_response(http, buffer, length) == length) {
        *received = length;
        ok = true;
    }
done:
    esp_http_client_cleanup(http);
    return ok;
}

bool coco_sim_storage_read(const char *route, const char *scope, void *data, size_t capacity, size_t *size)
{
    return transfer(route, scope, data, capacity, NULL, 0, size);
}

bool coco_sim_storage_write(const char *route, const char *scope, const void *data, size_t size)
{
    return transfer(route, scope, NULL, 0, data, size, NULL);
}
#endif
