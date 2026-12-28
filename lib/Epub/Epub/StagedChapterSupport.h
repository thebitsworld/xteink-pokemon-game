#pragma once

// Readers with PSRAM only: the unpacker's 43 KB must outlive the framebuffer loan. A simulator has no PSRAM heap, so
// the ones of those readers take plain heap (InflateStream) and the X3's keeps the whole-chapter path.
#ifndef CROSSINK_STAGED_CHAPTERS
#if (defined(ARDUINO_ARCH_ESP32) && !defined(BOARD_HAS_PSRAM)) || \
    (defined(SIMULATOR) && !defined(SIMULATOR_DEVICE_X4_PRO) && !defined(SIMULATOR_DEVICE_METALIO_PLUS))
#define CROSSINK_STAGED_CHAPTERS 0
#else
#define CROSSINK_STAGED_CHAPTERS 1
#endif
#endif
