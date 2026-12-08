#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "EpdFontFamily.h"

enum Color : uint8_t { Clear = 0x00, White = 0x01, LightGray = 0x05, DarkGray = 0x0A, Black = 0x10 };

class GfxRenderer {
 public:
  std::array<int, 4> insets{};
  int getScreenWidth() const { return 800; }
  int getScreenHeight() const { return 480; }
  int getLineHeight(int) const { return 20; }
  int getTextWidth(int, const char* text, EpdFontFamily::Style = EpdFontFamily::REGULAR) const {
    return static_cast<int>(std::string(text).size()) * 8;
  }
  int getSpaceWidth(int, EpdFontFamily::Style = EpdFontFamily::REGULAR) const { return 8; }
  std::vector<std::string> wrappedText(int, const char* text, int, int maxLines, EpdFontFamily::Style) const {
    if (maxLines <= 0 || text == nullptr || text[0] == '\0') return {};
    return {text};
  }
  void displayBuffer() const {}
  void fillRect(int, int, int, int, bool = true) const {}
  void drawRoundedRect(int, int, int, int, int, int, bool) const {}
  void fillRoundedRect(int, int, int, int, int, Color) const {}
  void fillRoundedRect(int, int, int, int, int, bool, bool, bool, bool, Color) const {}
  void drawRoundedRect(int, int, int, int, int, int, bool, bool, bool, bool, bool) const {}
};
