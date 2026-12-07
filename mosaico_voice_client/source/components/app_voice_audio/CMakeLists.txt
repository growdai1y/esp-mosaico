idf_component_register(SRCS "app_voice_audio.c" "voice_volume.c" INCLUDE_DIRS "include" PRIV_REQUIRES esp_driver_i2s esp_timer esp-mosaico-bsp esp_codec_dev nvs_flash)
