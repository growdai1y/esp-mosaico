#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "water_physics.h"

enum { WATER_RESET_X=28, WATER_GEAR_X=451, WATER_ACTION_Y=449 };

#define WATER_MESSAGE_BYTES 64
#define WATER_TEXT_WIDTH 296
#define WATER_TEXT_HEIGHT 28

typedef struct {
    int width;
    uint8_t alpha[WATER_TEXT_WIDTH*WATER_TEXT_HEIGHT];
    uint8_t contact[WATER_TEXT_WIDTH*WATER_TEXT_HEIGHT];
} WaterText;

typedef struct {
    bool open, dirty, weather_page, map_page, map_search;
    int field, keyboard, initial, vowel, final;
    int particles;
    int32_t wave;
    float viscosity;
    char messages[WATER_BODIES][WATER_MESSAGE_BYTES];
    char input[WATER_MESSAGE_BYTES];
    const char *error;
} WaterSettings;

bool water_settings_init(WaterSettings *s);
void water_settings_begin_map_search(WaterSettings *s);
void water_settings_close_font(void);
bool water_settings_tap(WaterSettings *s,int x,int y);
void water_settings_render(const WaterSettings *s,uint16_t *frame);
bool water_settings_gear_hit(int x,int y);
void water_settings_gear(uint16_t *frame,float turn);
bool water_reset_hit(int x,int y);
void water_reset_icon(uint16_t *frame,bool active,float angle,float ripple);
void water_text_rasterize(const char *text,WaterText *out);
void water_text_draw(uint16_t *frame,int x,int y,int box,const char *text,int size,uint16_t color);
void water_text_draw_right(uint16_t *frame,int right,int y,int box,const char *text,int size,uint16_t color);
void water_text_draw_center(uint16_t *frame,int x,int y,int box,const char *text,int size,uint16_t color);
