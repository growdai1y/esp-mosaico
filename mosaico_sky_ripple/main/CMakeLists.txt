idf_component_register(SRCS "main.c" "water_network_time.c" "water_weather.c" "water_gravity.c" "water_places.c" "water_places_parse.c"
    PRIV_REQUIRES app_display app_water esp-mosaico-bsp esp_iris
        esp_mosaico_app_recovery esp_mosaico_gsp_bundle esp_mosaico_gsp_iris
        freertos nvs_flash log esp_wifi esp_netif esp_event esp_timer mbedtls esp_http_client)

option(MOSAICO_ESP32SIM_WEATHER "Use built-in sample weather for ESP32Sim" OFF)
if(MOSAICO_ESP32SIM_WEATHER)
    set_property(SOURCE main.c water_weather.c APPEND PROPERTY COMPILE_DEFINITIONS MOSAICO_ESP32SIM_WEATHER)
    set_property(SOURCE water_network_time.c APPEND PROPERTY COMPILE_DEFINITIONS MOSAICO_ESP32SIM_WALL_CLOCK)
endif()
