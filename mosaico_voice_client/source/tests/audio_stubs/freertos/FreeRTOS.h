#pragma once
#include <stdint.h>
#define pdMS_TO_TICKS(ms) ((ms)/10)
#define portMAX_DELAY 0xffffffffU
#define pdTRUE 1
#define pdFALSE 0
#define pdPASS 1
typedef unsigned TickType_t;
