#include "coco_keyboard.h"

#include <string.h>

#define JAMO_FIRST 0x3131
#define JAMO_LAST 0x3163
#define SYLLABLE_FIRST 0xac00
#define SYLLABLE_LAST 0xd7a3
#define GLYPH_SIZE 16

extern const uint8_t hangul_bitmap[] asm("_binary_coco_hangul_bin_start");

static bool glyph_descriptor(const lv_font_t *font, lv_font_glyph_dsc_t *glyph,
                             uint32_t codepoint, uint32_t next)
{
    (void)font;
    (void)next;
    uint32_t index;
    if (codepoint >= JAMO_FIRST && codepoint <= JAMO_LAST) {
        index = codepoint - JAMO_FIRST;
    } else if (codepoint >= SYLLABLE_FIRST && codepoint <= SYLLABLE_LAST) {
        index = codepoint - SYLLABLE_FIRST + JAMO_LAST - JAMO_FIRST + 1;
    } else {
        return false;
    }
    glyph->adv_w = GLYPH_SIZE;
    glyph->box_w = GLYPH_SIZE;
    glyph->box_h = GLYPH_SIZE;
    glyph->ofs_x = 0;
    glyph->ofs_y = -2;
    glyph->stride = 2;
    glyph->format = LV_FONT_GLYPH_FORMAT_A1;
    glyph->gid.index = index;
    return true;
}

static const void *glyph_bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *buffer)
{
    const uint8_t *packed = hangul_bitmap + glyph->gid.index * (GLYPH_SIZE * GLYPH_SIZE / 8);
    if (glyph->req_raw_bitmap) return packed;
    uint32_t stride = lv_draw_buf_width_to_stride(GLYPH_SIZE, LV_COLOR_FORMAT_A8);
    for (int y = 0; y < GLYPH_SIZE; y++) {
        for (int x = 0; x < GLYPH_SIZE; x++) {
            buffer->data[y * stride + x] = (packed[y * 2 + x / 8] & (0x80 >> (x % 8))) ? 255 : 0;
        }
    }
    return buffer;
}

const lv_font_t coco_hangul_font = {
    .get_glyph_dsc = glyph_descriptor,
    .get_glyph_bitmap = glyph_bitmap,
    .line_height = 19,
    .base_line = 4,
    .static_bitmap = 1,
    .fallback = LV_FONT_DEFAULT,
};

/* Compatibility jamo in Unicode's leading, medial and trailing syllable order. */
static const uint16_t leads[] = {
    0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141, 0x3142, 0x3143, 0x3145,
    0x3146, 0x3147, 0x3148, 0x3149, 0x314a, 0x314b, 0x314c, 0x314d, 0x314e,
};
static const uint16_t tails[] = {
    0, 0x3131, 0x3132, 0x3133, 0x3134, 0x3135, 0x3136, 0x3137, 0x3139, 0x313a,
    0x313b, 0x313c, 0x313d, 0x313e, 0x313f, 0x3140, 0x3141, 0x3142, 0x3144, 0x3145,
    0x3146, 0x3147, 0x3148, 0x314a, 0x314b, 0x314c, 0x314d, 0x314e,
};

typedef struct {
    uint16_t first, second, combined;
} jamo_pair_t;

static const jamo_pair_t vowel_pairs[] = {
    {0x3157, 0x314f, 0x3158}, {0x3157, 0x3150, 0x3159}, {0x3157, 0x3163, 0x315a},
    {0x315c, 0x3153, 0x315d}, {0x315c, 0x3154, 0x315e}, {0x315c, 0x3163, 0x315f},
    {0x3161, 0x3163, 0x3162},
};
static const jamo_pair_t tail_pairs[] = {
    {0x3131, 0x3145, 0x3133}, {0x3134, 0x3148, 0x3135}, {0x3134, 0x314e, 0x3136},
    {0x3139, 0x3131, 0x313a}, {0x3139, 0x3141, 0x313b}, {0x3139, 0x3142, 0x313c},
    {0x3139, 0x3145, 0x313d}, {0x3139, 0x314c, 0x313e}, {0x3139, 0x314d, 0x313f},
    {0x3139, 0x314e, 0x3140}, {0x3142, 0x3145, 0x3144},
};

#define COUNT(array) (sizeof(array) / sizeof((array)[0]))

static struct {
    uint16_t lead, vowel, tail;
    uint32_t cursor;
} composition;

static unsigned lookup(const uint16_t *table, size_t length, uint16_t codepoint)
{
    for (unsigned i = 0; i < length; i++) if (table[i] == codepoint) return i;
    return length;
}

static uint16_t combine(const jamo_pair_t *pairs, size_t count, uint16_t first, uint16_t second)
{
    for (size_t i = 0; i < count; i++) {
        if (pairs[i].first == first && pairs[i].second == second) return pairs[i].combined;
    }
    return 0;
}

static jamo_pair_t split(const jamo_pair_t *pairs, size_t count, uint16_t combined)
{
    for (size_t i = 0; i < count; i++) if (pairs[i].combined == combined) return pairs[i];
    return (jamo_pair_t){.second = combined};
}

static uint16_t composing_character(void)
{
    if (!composition.lead) return composition.vowel;
    if (!composition.vowel) return composition.lead;
    unsigned lead = lookup(leads, COUNT(leads), composition.lead);
    unsigned vowel = composition.vowel - 0x314f;
    unsigned tail = lookup(tails, COUNT(tails), composition.tail);
    return SYLLABLE_FIRST + (lead * 21 + vowel) * 28 + tail;
}

void coco_keyboard_commit(void)
{
    memset(&composition, 0, sizeof(composition));
}

static void append(lv_obj_t *input, uint16_t codepoint)
{
    if (!codepoint) return;
    char utf8[] = {0xe0 | (codepoint >> 12), 0x80 | ((codepoint >> 6) & 63),
                   0x80 | (codepoint & 63), 0};
    lv_textarea_add_text(input, utf8);
}

static void insert_jamo(lv_obj_t *input, uint16_t jamo)
{
    const bool vowel = jamo >= 0x314f;
    uint16_t completed = composing_character();
    if (completed) lv_textarea_delete_char(input);

    if (vowel && composition.tail) {
        jamo_pair_t moved = split(tail_pairs, COUNT(tail_pairs), composition.tail);
        composition.tail = moved.first;
        completed = composing_character();
        composition.lead = moved.second;
        composition.vowel = jamo;
        composition.tail = 0;
    } else if (vowel && !composition.vowel) {
        composition.vowel = jamo;
        completed = 0;
    } else if (vowel) {
        uint16_t merged = combine(vowel_pairs, COUNT(vowel_pairs), composition.vowel, jamo);
        if (merged) {
            composition.vowel = merged;
            completed = 0;
        } else {
            composition.lead = 0;
            composition.vowel = jamo;
        }
    } else if (composition.lead && composition.vowel && !composition.tail &&
               lookup(tails, COUNT(tails), jamo) < COUNT(tails)) {
        composition.tail = jamo;
        completed = 0;
    } else {
        uint16_t merged = combine(tail_pairs, COUNT(tail_pairs), composition.tail, jamo);
        if (merged) {
            composition.tail = merged;
            completed = 0;
        } else {
            composition.lead = jamo;
            composition.vowel = 0;
            composition.tail = 0;
        }
    }
    append(input, completed);
    append(input, composing_character());
    composition.cursor = lv_textarea_get_cursor_pos(input);
}

static void erase(lv_obj_t *input)
{
    lv_textarea_delete_char(input);
    if (composition.tail) composition.tail = split(tail_pairs, COUNT(tail_pairs), composition.tail).first;
    else if (composition.vowel) composition.vowel = split(vowel_pairs, COUNT(vowel_pairs), composition.vowel).first;
    else composition.lead = 0;
    append(input, composing_character());
    composition.cursor = lv_textarea_get_cursor_pos(input);
}

#define LANGUAGE "EN/KR"
#define SHIFT "Shift"

static const char *const english[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", ".", "\n",
    "a", "s", "d", "f", "g", "h", "j", "k", "l", "?", ",", "\n",
    SHIFT, "z", "x", "c", "v", "b", "n", "m", "!", "-", "'", "\n",
    LANGUAGE, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_CLOSE, LV_SYMBOL_OK, "",
};
static const char *const korean[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "ㅂ", "ㅈ", "ㄷ", "ㄱ", "ㅅ", "ㅛ", "ㅕ", "ㅑ", "ㅐ", "ㅔ", ".", "\n",
    "ㅁ", "ㄴ", "ㅇ", "ㄹ", "ㅎ", "ㅗ", "ㅓ", "ㅏ", "ㅣ", "?", ",", "\n",
    SHIFT, "ㅋ", "ㅌ", "ㅊ", "ㅍ", "ㅠ", "ㅜ", "ㅡ", "!", "-", "'", "\n",
    LANGUAGE, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_CLOSE, LV_SYMBOL_OK, "",
};
static const char *const korean_shift[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "ㅃ", "ㅉ", "ㄸ", "ㄲ", "ㅆ", "ㅛ", "ㅕ", "ㅑ", "ㅒ", "ㅖ", ".", "\n",
    "ㅁ", "ㄴ", "ㅇ", "ㄹ", "ㅎ", "ㅗ", "ㅓ", "ㅏ", "ㅣ", "?", ",", "\n",
    SHIFT, "ㅋ", "ㅌ", "ㅊ", "ㅍ", "ㅠ", "ㅜ", "ㅡ", "!", "-", "'", "\n",
    LANGUAGE, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_CLOSE, LV_SYMBOL_OK, "",
};
static const char *const english_shift[] = {
    "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", LV_SYMBOL_BACKSPACE, "\n",
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", ".", "\n",
    "A", "S", "D", "F", "G", "H", "J", "K", "L", "?", ",", "\n",
    SHIFT, "Z", "X", "C", "V", "B", "N", "M", "!", "-", "'", "\n",
    LANGUAGE, LV_SYMBOL_LEFT, " ", LV_SYMBOL_RIGHT, LV_SYMBOL_CLOSE, LV_SYMBOL_OK, "",
};

static const lv_buttonmatrix_ctrl_t widths[] = {
    1,1,1,1,1,1,1,1,1,1,2,
    1,1,1,1,1,1,1,1,1,1,1,
    1,1,1,1,1,1,1,1,1,1,1,
    2 | LV_BUTTONMATRIX_CTRL_NO_REPEAT,1,1,1,1,1,1,1,1,1,1,
    2,1,5,1,1,1,
};

static void key_pressed(lv_event_t *event)
{
    lv_obj_t *keyboard = lv_event_get_current_target_obj(event);
    lv_obj_t *input = lv_keyboard_get_textarea(keyboard);
    const char *key = lv_buttonmatrix_get_button_text(keyboard, lv_buttonmatrix_get_selected_button(keyboard));
    if (!key || !input) return;
    if (composition.cursor != lv_textarea_get_cursor_pos(input)) coco_keyboard_commit();

    lv_keyboard_mode_t mode = lv_keyboard_get_mode(keyboard);
    const bool ko = mode == LV_KEYBOARD_MODE_USER_1 || mode == LV_KEYBOARD_MODE_USER_2;
    const lv_keyboard_mode_t base = ko ? LV_KEYBOARD_MODE_USER_1 : LV_KEYBOARD_MODE_TEXT_LOWER;
    const bool shifted = mode != base;
    if (!strcmp(key, LANGUAGE)) {
        coco_keyboard_commit();
        lv_keyboard_set_mode(keyboard, ko ? LV_KEYBOARD_MODE_TEXT_LOWER : LV_KEYBOARD_MODE_USER_1);
        return;
    }
    if (!strcmp(key, SHIFT)) {
        const lv_keyboard_mode_t shift = ko ? LV_KEYBOARD_MODE_USER_2 : LV_KEYBOARD_MODE_TEXT_UPPER;
        lv_keyboard_set_mode(keyboard, shifted ? base : shift);
        return;
    }
    if (!strcmp(key, LV_SYMBOL_BACKSPACE)) {
        erase(input);
    } else if (ko && (uint8_t)key[0] == 0xe3) {
        uint16_t jamo = ((key[0] & 15) << 12) | ((key[1] & 63) << 6) | (key[2] & 63);
        insert_jamo(input, jamo);
    } else {
        coco_keyboard_commit();
        lv_keyboard_def_event_cb(event);
    }
    // Process the selected key before replacing the shifted key map.
    bool character = strcmp(key, LV_SYMBOL_BACKSPACE) && strcmp(key, LV_SYMBOL_LEFT) &&
                     strcmp(key, LV_SYMBOL_RIGHT) && strcmp(key, LV_SYMBOL_CLOSE) && strcmp(key, LV_SYMBOL_OK);
    if (shifted && character) lv_keyboard_set_mode(keyboard, base);
}

lv_obj_t *coco_keyboard_create(lv_obj_t *parent, lv_obj_t *textarea)
{
    lv_obj_t *keyboard = lv_keyboard_create(parent);
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_LOWER, english, widths);
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_TEXT_UPPER, english_shift, widths);
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_USER_1, korean, widths);
    lv_keyboard_set_map(keyboard, LV_KEYBOARD_MODE_USER_2, korean_shift, widths);
    lv_keyboard_set_textarea(keyboard, textarea);
    extern const lv_font_t coco_large_font;
    lv_obj_set_style_text_font(keyboard, &coco_large_font, LV_PART_ITEMS);
    lv_obj_remove_event_cb(keyboard, lv_keyboard_def_event_cb);
    lv_obj_add_event_cb(keyboard, key_pressed, LV_EVENT_VALUE_CHANGED, NULL);
    return keyboard;
}
