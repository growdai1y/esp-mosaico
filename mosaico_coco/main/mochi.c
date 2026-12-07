#include "mochi.h"

#include <string.h>
#include "zlib.h"

#include "esp_heap_caps.h"
#include "esp_log.h"

enum { HEADER_SIZE = 10, ENTRY_SIZE = 24, FRAME_HEADER_SIZE = 6, PALETTE_BYTES = 64 };
extern const uint8_t asset[] asm("_binary_mochi_frames_bin_start");
extern const uint8_t asset_end[] asm("_binary_mochi_frames_bin_end");

static lv_obj_t *image;
static lv_timer_t *timer;
static lv_image_dsc_t descriptor;
static uint16_t *pixels;
static uint8_t *indices;
static const uint8_t *frames, *current_clip, *next_frame;
static uint16_t clip_count, frames_left;

static uint16_t read16(const uint8_t *p)
{
    return p[0] | (uint16_t)p[1] << 8;
}

static uint32_t read32(const uint8_t *p)
{
    return read16(p) | (uint32_t)read16(p + 2) << 16;
}

static const uint8_t *find_clip(const char *expression)
{
    if (!expression || !expression[0]) return NULL;
    for (uint16_t i = 0; i < clip_count; ++i) {
        const uint8_t *entry = asset + HEADER_SIZE + i * ENTRY_SIZE;
        if (!strcmp(expression, (const char *)entry)) return entry;
    }
    return NULL;
}

bool mochi_has_expression(const char *expression)
{
    return find_clip(expression) != NULL;
}

static void restart_clip(void)
{
    next_frame = frames + read32(current_clip + 16);
    frames_left = read16(current_clip + 20);
}

static void advance_frame(lv_timer_t *unused)
{
    (void)unused;
    if (!frames_left && current_clip[22]) restart_clip();
    if (!frames_left || next_frame > asset_end - FRAME_HEADER_SIZE) {
        lv_timer_pause(timer);
        return;
    }

    const uint16_t duration = read16(next_frame);
    const uint32_t length = read32(next_frame + 2);
    const uint8_t *palette = next_frame + FRAME_HEADER_SIZE;
    if (length > (size_t)(asset_end - palette) || length <= PALETTE_BYTES) {
        lv_timer_pause(timer);
        return;
    }
    next_frame = palette + length;
    const size_t pixel_count = descriptor.data_size / sizeof(*pixels);
    uLongf output_length = pixel_count;
    if (uncompress(indices, &output_length, palette + PALETTE_BYTES, length - PALETTE_BYTES) != Z_OK ||
        output_length != pixel_count) {
        lv_timer_pause(timer);
        return;
    }
    uint16_t colors[PALETTE_BYTES / 2];
    for (unsigned i = 0; i < PALETTE_BYTES / 2; ++i) colors[i] = read16(palette + 2 * i);
    for (size_t i = 0; i < pixel_count; ++i) {
        pixels[i] = colors[indices[i] & (PALETTE_BYTES / 2 - 1)];
    }
    --frames_left;
    lv_obj_invalidate(image);
    lv_timer_set_period(timer, duration);
}

void mochi_create(lv_obj_t *parent)
{
    if (asset_end - asset < HEADER_SIZE || memcmp(asset, "MCHI", 4)) return;
    const uint16_t width = read16(asset + 4), height = read16(asset + 6);
    const uint16_t count = read16(asset + 8);
    if (!width || width > 480 || !height || height > 240 ||
        (size_t)(asset_end - asset) < HEADER_SIZE + (size_t)count * ENTRY_SIZE) return;
    clip_count = count;
    frames = asset + HEADER_SIZE + clip_count * ENTRY_SIZE;
    descriptor = (lv_image_dsc_t){
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565,
                   .w = width, .h = height, .stride = width * sizeof(*pixels)},
        .data_size = (uint32_t)width * height * sizeof(*pixels),
    };
    uint8_t *buffer = heap_caps_calloc(3, (size_t)width * height, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!buffer) {
        ESP_LOGE("mochi", "Could not allocate the expression image");
        return;
    }
    pixels = (uint16_t *)buffer;
    indices = buffer + descriptor.data_size;
    descriptor.data = (const uint8_t *)pixels;
    image = lv_image_create(parent);
    lv_image_set_src(image, &descriptor);
    lv_obj_align(image, LV_ALIGN_TOP_MID, 0, 144);
    timer = lv_timer_create(advance_frame, 100, NULL);
    mochi_show("idle");
}

void mochi_show(const char *expression)
{
    if (!timer) return;
    const uint8_t *clip = find_clip(expression);
    if (!clip || read32(clip + 16) >= (size_t)(asset_end - frames)) return;
    current_clip = clip;
    restart_clip();
    lv_timer_resume(timer);
    advance_frame(timer);
    lv_timer_reset(timer);
    ESP_LOGI("mochi", "Expression: %s", expression);
}

void mochi_pause(void)
{
    if (timer) lv_timer_pause(timer);
}
