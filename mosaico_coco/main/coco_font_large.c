#include "lvgl.h"
extern const uint8_t large_bitmap[] asm("_binary_coco_large_bin_start");
static const uint8_t ascii_widths[95] = {5,8,11,13,13,22,16,7,8,8,11,13,7,8,7,9,13,13,13,13,13,13,13,13,13,13,7,7,13,13,13,11,23,15,16,15,17,14,13,17,17,7,13,16,13,19,17,18,15,18,15,14,14,17,14,21,14,13,14,8,9,8,13,13,15,14,15,12,15,13,8,14,15,7,7,13,7,22,15,15,15,15,9,11,9,15,13,19,12,13,11,8,6,8,13};
static bool glyph(const lv_font_t *font, lv_font_glyph_dsc_t *out, uint32_t cp, uint32_t next)
{
    (void)font; (void)next;
    uint32_t index;
    if (cp >= 0x20 && cp <= 0x7e) index = cp - 0x20;
    else if (cp >= 0x3131 && cp <= 0x3163) index = 95 + cp - 0x3131;
    else if (cp >= 0xac00 && cp <= 0xd7a3) index = 95 + 51 + cp - 0xac00;
    else return false;
    out->adv_w = cp >= 0x20 && cp <= 0x7e ? ascii_widths[cp-0x20] : 24; out->box_w = 24; out->box_h = 24;
    out->ofs_x = 0; out->ofs_y = -3; out->stride = 3;
    out->format = LV_FONT_GLYPH_FORMAT_A1; out->gid.index = index;
    return true;
}
static const void *bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *buffer)
{
    const uint8_t *packed = large_bitmap + glyph->gid.index * 72;
    if (glyph->req_raw_bitmap) return packed;
    uint32_t stride = lv_draw_buf_width_to_stride(24, LV_COLOR_FORMAT_A8);
    for (int y = 0; y < 24; ++y)
        for (int x = 0; x < 24; ++x)
            buffer->data[y * stride + x] = packed[y * 3 + x / 8] & (0x80 >> (x % 8)) ? 255 : 0;
    return buffer;
}
const lv_font_t coco_large_font = {
    .get_glyph_dsc = glyph, .get_glyph_bitmap = bitmap,
    .line_height = 29, .base_line = 6, .static_bitmap = 1, .fallback = LV_FONT_DEFAULT,
};
