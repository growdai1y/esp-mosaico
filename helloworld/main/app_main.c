#include "app_display.h"
#include "bundle_gsp.h"
#include "esp_err.h"
#include "water_ui.h"

void app_main(void)
{
    esp_gsp_esp_lcd_config_t display;
    ESP_ERROR_CHECK(app_display_init(&display));
    esp_gsp_config_t screen = gsp_bundle_config();
    esp_gsp_handle_t ui = NULL;
    ESP_ERROR_CHECK(esp_gsp_esp_lcd_start(&screen, &display, &ui));
    ESP_ERROR_CHECK(water_ui_init(ui));
}
