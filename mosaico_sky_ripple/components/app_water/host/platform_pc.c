// SPDX-License-Identifier: Apache-2.0
#include <stdio.h>
#include "app_water.h"
#include "gsp_sim_bridge.h"

static app_water_handle_t controller;

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    return app_water_create(ui, NULL, NULL, &controller);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    if (controller) {
        const app_water_stats_t stats = app_water_stats(controller);
        fprintf(stderr, "water_backend: rendered_requests=%u physics_steps=%u taps=%u light_changes=%u error=%d\n",
                stats.frames, stats.physics_steps, stats.inputs, stats.light_changes, (int)stats.last_error);
        const esp_gsp_err_t err = app_water_destroy(&controller);
        if (err != ESP_GSP_OK) {
            fprintf(stderr, "water_backend: cleanup failed (%d)\n", err);
        }
    }
}
