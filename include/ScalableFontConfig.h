#pragma once

// CROSSINK_SCALABLE_FONTS reads .ttf / .otf fonts from the SD card (FreeInkFont). Upstream CrossInk also replaces the
// built-in reading fonts with outlines compiled into the image (Lexend Deca and Bitter, lib/EpdFont/scalableFonts,
// ~660 KB of flash). This fork keeps its bitmap Noto Sans (the UI's typeface and the built-in reading font):
// CROSSINK_BITMAP_BUILTIN_FONTS=1 adds the SD card's scalable fonts and leaves the built-in fonts as they are.
#if defined(CROSSINK_SCALABLE_FONTS) && CROSSINK_SCALABLE_FONTS && \
    !(defined(CROSSINK_BITMAP_BUILTIN_FONTS) && CROSSINK_BITMAP_BUILTIN_FONTS)
#define CROSSINK_SCALABLE_BUILTINS 1
#else
#define CROSSINK_SCALABLE_BUILTINS 0
#endif
