#include <stddef.h>

#include "epd_display.h"

// E0470A01 / 684×1216 40pin。总线按本板 16bit，不是原厂 demo 板的 8bit/20MHz。
// 波形在应用侧 epd_hl_init(&E0470_WAVEFORM)，这里不挂社区 LUT。
const EpdDisplay_t E0470_DISPLAY = {
    .width = 1216,
    .height = 684,
#if FREEINK_DEVICE_METALIO_PLUS
    // Metalio E-Ink4 Plus: same glass on an 8-bit bus at 20 MHz (vendor S31 board).
    .bus_width = 8,
    .bus_speed = 20,
#else
    .bus_width = 16,
    .bus_speed = 24,
#endif
    .default_waveform = NULL,
};
