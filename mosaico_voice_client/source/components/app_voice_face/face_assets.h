#pragma once
#include <stddef.h>
#include <stdint.h>
typedef enum { FACE_LOOP, FACE_ONCE, FACE_HOLD } face_mode_t;
typedef struct { const uint32_t *rows; uint16_t duration_ms; } face_frame_t;
typedef struct { const char *id; face_mode_t mode; uint16_t count; const face_frame_t *frames; } face_asset_t;
extern const face_asset_t face_assets[];
extern const unsigned face_asset_count;
#ifdef FACE_ASSETS_HOST
extern const unsigned char face_pixels[];
#else
extern const unsigned char face_pixels[] __asm__("_binary_mochi_pixels_bin_start");
#endif
extern const size_t face_pixels_size;
