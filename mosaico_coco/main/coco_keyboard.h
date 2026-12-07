#pragma once

#include "lvgl.h"

extern const lv_font_t coco_hangul_font;

lv_obj_t *coco_keyboard_create(lv_obj_t *parent, lv_obj_t *textarea);
void coco_keyboard_commit(void);
