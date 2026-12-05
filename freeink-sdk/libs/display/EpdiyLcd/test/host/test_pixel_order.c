// Runs epd_pixel_order_selftest() on the ESP32-S31 build of the epdiy core: the
// C lookup stub, the scalar lookup and both line masks must agree on where each
// pixel of a 4-pixel group lands.
#include <stdio.h>

#include "output_common/lut.h"
#include "output_common/render_context.h"

int main(void) {
  if (!epd_pixel_order_selftest()) {
    printf("FAIL epd_pixel_order_selftest (S31)\n");
    return 1;
  }
  // S31 order, spelled out: pixel 0 is bits 7:6, pixel 3 is bits 1:0.
  if (epd_line_mask_bits(0) != 0xC0 || epd_line_mask_bits(3) != 0x03 || epd_line_mask_bits(5) != 0x30) {
    printf("FAIL epd_line_mask_bits order\n");
    return 1;
  }
  // xteink-pokemon: the pixel-pair lookup (EPD_LUT_64K) against the 1K one.
  if (!epd_pair_lookup_selftest()) {
    printf("FAIL epd_pair_lookup_selftest (S31)\n");
    return 1;
  }
  printf("pixel order S31: ok\n");
  return 0;
}
