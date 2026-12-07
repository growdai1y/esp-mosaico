idf_component_register(SRCS "main.c" "coco_keyboard.c" "mochi.c" INCLUDE_DIRS "."
    EMBED_FILES "coco_hangul.bin" "mochi_frames.bin" PRIV_REQUIRES
    esp-mosaico-bsp esp_wifi esp_event esp_netif esp_http_client nvs_flash esp_driver_gpio esp_driver_uart)
