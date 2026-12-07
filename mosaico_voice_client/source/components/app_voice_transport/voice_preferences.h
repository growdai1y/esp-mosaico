#pragma once
#include "esp_err.h"
#include <stddef.h>
esp_err_t voice_preferences_init(void);
esp_err_t voice_preferences_get(char *out,size_t capacity);
esp_err_t voice_preferences_set(const char *code);
const char *voice_preferences_snapshot(void);
