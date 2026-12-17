#pragma once

#include <builtinFonts/ui_symbols_10.h>

#include <ScalableFontConfig.h>
#if !CROSSINK_SCALABLE_BUILTINS
// Noto Sans: the built-in reading font and the UI's typeface (the UI_10/UI_12 ids name its 10 and 12 faces).
// Regular and Bold also carry Cyrillic, Hebrew and Arabic for menus and titles; other reading fonts come from the
// SD card. A saved fontFamily of BITTER (dropped earlier) reads with Noto Sans (CrossPointSettings.cpp).
// Regular and Bold only: book italics draw upright unless the reader picks a font from the SD card.
// The Metalio Plus (CROSSINK_INK_LARGE_FONTS) carries none of them: it reads at 14 and 16 pt with its 1-bit UI faces
// (notoui_*, main.cpp; owner, 2026-12-17, PLAN 185).
#if !CROSSINK_INK_LARGE_FONTS
#include <builtinFonts/notosans_10_bold.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_regular.h>
#endif
#endif

#if !CROSSINK_INK_LARGE_FONTS
// SMALL_FONT_ID: the reader's status bar at its smallest size.
#include <builtinFonts/notosans_8_regular.h>
#endif
