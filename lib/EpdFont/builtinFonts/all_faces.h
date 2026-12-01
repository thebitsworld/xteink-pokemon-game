#pragma once

#include <builtinFonts/ui_symbols_10.h>

#if !CROSSINK_SCALABLE_FONTS
// Noto Sans: the built-in reading font and the UI's typeface (the UI_10/UI_12 ids name its 10 and 12 faces).
// Regular and Bold also carry Cyrillic, Hebrew and Arabic for menus and titles; other reading fonts come from the
// SD card. A saved fontFamily of BITTER (dropped earlier) reads with Noto Sans (CrossPointSettings.cpp).
#include <builtinFonts/notosans_10_bold.h>
#include <builtinFonts/notosans_10_bolditalic.h>
#include <builtinFonts/notosans_10_italic.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_bolditalic.h>
#include <builtinFonts/notosans_12_italic.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_bolditalic.h>
#include <builtinFonts/notosans_14_italic.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_bolditalic.h>
#include <builtinFonts/notosans_16_italic.h>
#include <builtinFonts/notosans_16_regular.h>
#endif

// SMALL_FONT_ID: the reader's status bar at its smallest size.
#include <builtinFonts/notosans_8_regular.h>
