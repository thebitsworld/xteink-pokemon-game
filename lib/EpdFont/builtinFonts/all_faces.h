#pragma once

#include <builtinFonts/ui_symbols_10.h>

#include <ScalableFontConfig.h>
#if !CROSSINK_SCALABLE_BUILTINS
// Noto Sans: the built-in reading font and the UI's typeface (the UI_10/UI_12 ids name its 10 and 12 faces).
// Regular and Bold also carry Cyrillic, Hebrew and Arabic for menus and titles; other reading fonts come from the
// SD card. A saved fontFamily of BITTER (dropped earlier) reads with Noto Sans (CrossPointSettings.cpp).
// Regular and Bold only: book italics draw upright unless the reader picks a font from the SD card.
// The Metalio Plus (CROSSINK_INK_LARGE_FONTS) reads at 14 and 16 only - 10 and 12 pt are too small at 297 PPI - and
// its UI has its own 1-bit faces (notoui_*), so it leaves out 10, 12 and the 8 pt SMALL face.
#if !CROSSINK_INK_LARGE_FONTS
#include <builtinFonts/notosans_10_bold.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#endif
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_regular.h>
#endif

#if !CROSSINK_INK_LARGE_FONTS
// SMALL_FONT_ID: the reader's status bar at its smallest size.
#include <builtinFonts/notosans_8_regular.h>
#endif
