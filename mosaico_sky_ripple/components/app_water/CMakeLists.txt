idf_component_register(SRCS "app_water.c" "water_model.c" "water_render.c" "water_clock.c" "water_constellation.c" "water_clock_ui.c" "water_timezone.c" "water_region_ui.c"
    INCLUDE_DIRS "include"
    REQUIRES esp-gsp
    PRIV_REQUIRES esp_timer nvs_flash)
include("${MOSAICO_UTILS_ROOT}/mosaico-tools/cmake/gsp_bundle.cmake")
mosaico_gsp_add_ui_bundle(${COMPONENT_LIB} "ui/main.json")
