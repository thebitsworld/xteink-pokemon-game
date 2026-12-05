#pragma once

#include <stdint.h>
#include "epdiy.h"

// Make a block of 4 pixels lighter on the EPD.
#define CLEAR_BYTE 0B10101010
// Make a block of 4 pixels darker on the EPD.
#define DARK_BYTE 0B01010101

/**
 * Type signature of a framebuffer to display output lookup function.
 */
typedef void (*lut_func_t)(
    const uint32_t* line_buffer, uint8_t* epd_input, const uint8_t* lut, uint32_t epd_width
);

/**
 * Type signature of a LUT preparation function.
 */
typedef void (*lut_build_func_t)(uint8_t* lut, const EpdWaveformPhases* phases, int frame);

typedef struct {
    lut_build_func_t build_func;
    lut_func_t lookup_func;
} LutFunctionPair;

/**
 * Select the appropriate LUT building and lookup function
 * for the selected draw mode and allocated LUT size.
 */
LutFunctionPair find_lut_functions(enum EpdDrawMode mode, uint32_t lut_size);

/// 1ppB + S3 VE：256 项 × 4 字节。index = (to << 4) | from。
#define EPD_1PPB_LUT_1K_SIZE 1024
void epd_build_1ppB_lut_1k(uint8_t* lut, const EpdWaveformPhases* phases, int frame);

/// True when the aligned 1ppB lookup (S3 assembly or the S31 C stub) packs
/// pixels in the same order as the scalar lookup, and both line masks enable
/// the same bit pairs. Allocates ~1 KB briefly.
bool epd_pixel_order_selftest(void);

#if defined(CONFIG_IDF_TARGET_ESP32S31)
// xteink-pokemon: the S31 pixel-pair lookup (lut.c, selected by a 64K LUT). The expansion turns a 1K table built by
// epd_build_1ppB_lut_1k (in the first 1 KB of `lut`) into the 64K pair table in place.
void epd_expand_1k_to_pairs_s31(uint8_t* lut);
void epd_calc_epd_input_1ppB_pairs_s31(const uint32_t* ld, uint8_t* epd_input, const uint8_t* conversion_lut,
                                       uint32_t epd_width);
/// True when the pair lookup gives the same output as the 1K lookup for every pixel pair. Allocates 65 KB briefly.
bool epd_pair_lookup_selftest(void);
#endif

/**
 * Apply a mask to a line buffer.
 * `len` must be divisible by 4.
 */
void epd_apply_line_mask(uint8_t* buf, const uint8_t* mask, int len);

// legacy functions
void bit_shift_buffer_right(uint8_t* buf, uint32_t len, int shift);
void nibble_shift_buffer_right(uint8_t* buf, uint32_t len);
