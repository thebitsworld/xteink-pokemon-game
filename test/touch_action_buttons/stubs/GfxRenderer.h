#pragma once

#include <EpdFontFamily.h>

#include <cstdint>

enum Color : uint8_t { Clear = 0x00, White = 0x01, LightGray = 0x05, DarkGray = 0x0A, Black = 0x10 };

class GfxRenderer {
 public:
  int getLineHeight(int) const { return 20; }
  int getTextWidth(int, const char*, EpdFontFamily::Style) const { return 0; }
  void fillRect(int, int, int, int, bool) const {}
  void drawRect(int, int, int, int, bool) const {}
  void drawRoundedRect(int, int, int, int, int, int, bool) const {}
  void fillRoundedRect(int, int, int, int, int, Color) const {}
  void drawText(int, int, int, const char*, bool, EpdFontFamily::Style) const {}
};
