#pragma once

#include <FreeInkUI.h>

#include <algorithm>

#include "InkTheme.h"

// Sliders drawn like the rest of the Inkdex UI: a thick track, black up to the value, grey after, and a rounded
// knob, sized from the theme (the fixed 3 px dotted track was thin on the X4 Pro and tiny on the Plus). Used by the
// reader's menu, Go to %, the interval pickers and the frontlight panel (PLAN 160).
inline void applyInkSlider(freeink::ui::SliderProps& slider) {
  namespace fui = freeink::ui;
  const auto& t = inkUiTheme();
  slider.trackHeight = static_cast<int16_t>(std::max(4, t.border * 3));
  slider.track = fui::Paint::dither(fui::Color::DarkGray);  // the unfilled part, visible on white
  slider.fill = fui::Paint::solid(fui::Color::Black);
  slider.border = fui::Paint::solid(fui::Color::Black);
  slider.knob = fui::Paint::solid(fui::Color::Black);
  slider.knobWidth = static_cast<int16_t>(std::max(10, t.controlH / 3));
  slider.knobHeight = static_cast<int16_t>(std::max(22, t.controlH * 7 / 10));
  slider.radius = static_cast<uint8_t>(std::max(2, t.radius / 2));
}
