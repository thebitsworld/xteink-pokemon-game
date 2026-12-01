#pragma once

#include <InkUi.h>

class GfxRenderer;

// The popup's sheet sizes come from the device's ink::Theme; tests use its defaults on a touch device.
inline const ink::Theme& inkTheme(const GfxRenderer&) {
  static const ink::Theme theme = [] {
    ink::Theme t;
    t.touch = true;
    return t;
  }();
  return theme;
}
inline const ink::Theme& inkUiTheme() { return inkTheme(*static_cast<const GfxRenderer*>(nullptr)); }
