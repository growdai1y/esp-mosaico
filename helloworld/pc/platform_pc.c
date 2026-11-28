#include "gsp_sim_bridge.h"
#include "water_ui.h"
esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui) { return water_ui_init(ui); }
void gsp_bridge_app_deinit(esp_gsp_handle_t ui) { water_ui_deinit(ui); }
