#pragma once

#include <cstdint>

namespace freeink {

/// A rectangle of 4 bpp px laid over the grey page (epdiyLcdSetGrayPatches). `x`, `y`, `w`, `h` in the scan frame
/// of epdiyLcdBegin; `px` rows of (w + 1) / 2 bytes, px i of a row in the low nibble when i is even.
struct EpdiyLcdPatch {
  uint16_t x, y, w, h;
  const uint8_t* px;
};

/// `p` into `fb4` (the scan frame, `width` / 2 bytes a row, even column in the low nibble), the part outside the
/// frame left out. No dependency, so a host that mirrors the glass (the simulator) lays a patch with this same code.
inline void epdiyLcdLayPatch(uint8_t* fb4, const int width, const int height, const EpdiyLcdPatch& p) {
  const int stride = (p.w + 1) / 2;
  const int w = p.x + p.w > width ? width - p.x : p.w;
  const int h = p.y + p.h > height ? height - p.y : p.h;
  for (int j = 0; j < h; ++j) {
    const uint8_t* src = p.px + j * stride;
    uint8_t* row = fb4 + (p.y + j) * (width / 2);
    for (int i = 0; i < w; ++i) {
      const uint8_t level = (src[i / 2] >> (i % 2 ? 4 : 0)) & 0x0F;
      const int x = p.x + i;
      uint8_t& b = row[x / 2];
      b = x % 2 ? static_cast<uint8_t>((b & 0x0F) | level << 4) : static_cast<uint8_t>((b & 0xF0) | level);
    }
  }
}

}  // namespace freeink
