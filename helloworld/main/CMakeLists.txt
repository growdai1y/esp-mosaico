idf_component_register(
    SRCS "app_main.c" "board_display.c" "water_ui.c" "water_settings.c" "water_physics.c" "water_reset.c"
         "weather.c" "weather_json.c" "weather_service.c" "weather_render.c" "weather_platform_esp.c" "water_scene.c" "water_captions.c" "water_light.c" "water_time_policy.c" "water_time_slider.c" "water_time_slider_render.c" "../third_party/cjson/cJSON.c"
         "weather_map.c" "weather_map_ui.c" "weather_map_service.c" "weather_map_cache.c" "weather_map_platform_esp.c" "../third_party/lodepng/lodepng.c"
    INCLUDE_DIRS "." "../third_party/cjson" "../third_party/lodepng"
    PRIV_REQUIRES esp-mosaico-bsp esp-gsp esp_lcd esp_display_present log esp_timer esp_wifi esp_event esp_netif esp_http_client mbedtls nvs_flash spiffs esp_partition
)
target_compile_options(${COMPONENT_LIB} PRIVATE -O3)
target_compile_definitions(${COMPONENT_LIB} PRIVATE CJSON_NESTING_LIMIT=32)
target_compile_definitions(${COMPONENT_LIB} PRIVATE WEATHER_MAP_ENABLED=1 LODEPNG_NO_COMPILE_ENCODER LODEPNG_NO_COMPILE_DISK LODEPNG_NO_COMPILE_ANCILLARY_CHUNKS LODEPNG_MAX_ALLOC=1048576)

include("${CMAKE_CURRENT_LIST_DIR}/../tools/generate_scene.cmake")
generate_scene("${CMAKE_BINARY_DIR}/generated-ui")
target_include_directories(${COMPONENT_LIB} PRIVATE "${CMAKE_BINARY_DIR}/generated-ui")
target_add_binary_data(${COMPONENT_LIB} "${CMAKE_BINARY_DIR}/generated-ui/water_glyphs.bin" BINARY)
gsp_add_bundle(${COMPONENT_LIB} SCENES "${CMAKE_BINARY_DIR}/generated-ui/main.json" PIXEL_FORMAT rgb565)

# 공식 Mosaico 도구가 Windows 공백 경로의 GSP 의존성 파일을 보정합니다.
if(CMAKE_HOST_WIN32)
    idf_build_get_property(build_python PYTHON)
    set(normalizer "$ENV{ESP_MOSAICO_HOME}/esp-mosaico-utils/mosaico-tools/tools/normalize_gsp_depfile.py")
    if(NOT EXISTS "${normalizer}")
        set(normalizer "C:/dev/espressif/esp-mosaico-vibe/submodule/esp-mosaico-utils/mosaico-tools/tools/normalize_gsp_depfile.py")
    endif()
    if(EXISTS "${normalizer}")
    set(bundle_dir "${CMAKE_CURRENT_BINARY_DIR}/gsp_gen_bundle")
    if(EXISTS "${bundle_dir}/bundle.d")
        execute_process(COMMAND "${build_python}" "${normalizer}" "${bundle_dir}/bundle.d"
            --repair-ninja-cache "${CMAKE_BINARY_DIR}" COMMAND_ERROR_IS_FATAL ANY)
    endif()
    add_custom_command(OUTPUT "${bundle_dir}/bundle.gspb" APPEND
        COMMAND "${build_python}" "${normalizer}" "${bundle_dir}/bundle.d"
        DEPENDS "${normalizer}")
    endif()
endif()
