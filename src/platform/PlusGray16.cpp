#include "PlusGray16.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
#include <EpdiyLcd.h>
#elif defined(SIMULATOR)
#include <Arduino.h>

#include <cstdio>
#include <cstdlib>
#endif

namespace plus_gray16 {

void sink(const uint8_t* overlay, const int width, const int height, const int x0, const int y0, const int x1,
          const int y1) {
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  (void)width;
  (void)height;
  freeink::epdiyLcdSetGrayOverlay(overlay, static_cast<uint16_t>(x0), static_cast<uint16_t>(y0),
                                  static_cast<uint16_t>(x1), static_cast<uint16_t>(y1));
#elif defined(SIMULATOR)
  const char* dir = std::getenv("CROSSPOINT_SIM_GRAY16_DIR");
  if (overlay == nullptr || dir == nullptr || x0 >= x1 || y0 >= y1) return;
  char path[512];
  std::snprintf(path, sizeof(path), "%s/g16-%lu.pgm", dir, static_cast<unsigned long>(millis()));
  if (FILE* f = std::fopen(path, "wb")) {
    std::fprintf(f, "P5\n%d %d\n255\n", width, height);
    std::fwrite(overlay, 1, static_cast<size_t>(width) * height, f);
    std::fclose(f);
  }
#else
  (void)overlay;
  (void)width;
  (void)height;
  (void)x0;
  (void)y0;
  (void)x1;
  (void)y1;
#endif
}

}  // namespace plus_gray16
