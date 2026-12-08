#pragma once
#include "components/InkTheme.h"

// The FreeInkUI font slots for the new UI (lists, popups, headers built on FreeInkApp): the theme's Noto Sans sizes.
// Row heights, header height and touch sizes are derived from the body font's line height by FreeInkApp.
struct UIScaleSpec {
  int smallFontId;
  int bodyFontId;
  int titleFontId;
};

inline UIScaleSpec uiScaleSpec() {
  const auto& t = inkUiTheme();
  return UIScaleSpec{t.secondary.id, t.body.id, t.cardTitle.id};
}
