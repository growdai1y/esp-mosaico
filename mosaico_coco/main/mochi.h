#pragma once

#include "lvgl.h"

#define MOCHI_EXPRESSION_SIZE 16

void mochi_create(lv_obj_t *parent);
void mochi_show(const char *expression);
void mochi_pause(void);
void mochi_set_scale(int percent);
bool mochi_has_expression(const char *expression);
