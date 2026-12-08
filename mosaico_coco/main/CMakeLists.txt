idf_component_register(SRCS "main.c" "coco_keyboard.c" "coco_font_large.c" "coco_media.c" "mochi.c" "coco_openai.c" "coco_openai_protocol.c" "coco_ui.c" "coco_store.c" INCLUDE_DIRS "."
    EMBED_FILES "coco_hangul.bin" "coco_large.bin" "mochi_frames.bin" PRIV_REQUIRES
    esp-mosaico-bsp esp_wifi esp_event esp_netif esp_http_client nvs_flash esp_driver_gpio esp_driver_uart
    esp_mosaico_app_recovery app_config mbedtls cjson esp_timer)
target_sources(${COMPONENT_LIB} PRIVATE "coco_settings.c" "coco_settings_rpc.c" "coco_chat.c" "coco_city.c" "coco_sim_storage.c")
