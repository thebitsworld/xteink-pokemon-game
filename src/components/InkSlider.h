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

// The unified bar (owner, 2026-12-18; the frontlight panel's look): an outlined white pill filled black up to the
// value, no knob. Call drawInkBarOutline() after fui::slider() with the same rect: the slider draws no border.
inline void applyInkBar(freeink::ui::SliderProps& slider, const int16_t height) {
  namespace fui = freeink::ui;
  slider.trackHeight = std::max<int16_t>(8, height);
  slider.track = fui::Paint::solid(fui::Color::White);
  slider.fill = fui::Paint::solid(fui::Color::Black);
  slider.border = fui::Paint::none();
  slider.knob = fui::Paint::none();
  slider.knobWidth = 4;
  slider.radius = static_cast<uint8_t>(slider.trackHeight / 2);
  slider.horizontalPadding = 0;
}

// The bar's height for a row whose −/+ buttons are `button` px tall (as InkUi's barRow).
inline int16_t inkBarHeight(const int button) {
  const auto& t = inkUiTheme();
  return static_cast<int16_t>(std::clamp(std::max(t.controlH / 2, button * 3 / 5), 12, 34));
}

inline void drawInkBarOutline(freeink::ui::DrawTarget& target, const freeink::ui::Rect& sliderRect,
                              const freeink::ui::SliderProps& slider) {
  namespace fui = freeink::ui;
  const auto& t = inkUiTheme();
  const fui::Rect track{sliderRect.x, static_cast<int16_t>(sliderRect.y + (sliderRect.height - slider.trackHeight) / 2),
                        sliderRect.width, slider.trackHeight};
  target.stroke(track, fui::Paint::solid(fui::Color::Black), static_cast<uint8_t>(std::max(2, t.border)),
                slider.radius);
}

// A bordered − / + button (InkUi's stepButton) drawn square and centred in `lane`; the caller keeps the lane as the
// hit area, wider than the drawing, so a slightly missed tap still counts.
inline void drawInkStepButton(freeink::ui::DrawTarget& target, const freeink::ui::Rect& lane, const bool plus,
                              const bool enabled = true) {
  namespace fui = freeink::ui;
  const auto& t = inkUiTheme();
  const int16_t side = std::min(lane.width, lane.height);
  const fui::Rect box{static_cast<int16_t>(lane.x + (lane.width - side) / 2),
                      static_cast<int16_t>(lane.y + (lane.height - side) / 2), side, side};
  const uint8_t radius = static_cast<uint8_t>(std::min<int>(t.radius, side / 4));
  const int16_t stroke = static_cast<int16_t>(std::max(2, t.border));
  const fui::Paint ink = enabled ? fui::Paint::solid(fui::Color::Black) : fui::Paint::dither(fui::Color::DarkGray);
  target.fill(box, fui::Paint::solid(fui::Color::White), radius);
  target.stroke(box, ink, static_cast<uint8_t>(stroke), radius);
  const int16_t len = static_cast<int16_t>(side / 2);
  const int16_t bar = static_cast<int16_t>(std::max(2, side / 14));
  const int16_t cx = static_cast<int16_t>(box.x + side / 2);
  const int16_t cy = static_cast<int16_t>(box.y + side / 2);
  target.fill(fui::Rect{static_cast<int16_t>(cx - len / 2), static_cast<int16_t>(cy - bar / 2), len, bar}, ink);
  if (plus) target.fill(fui::Rect{static_cast<int16_t>(cx - bar / 2), static_cast<int16_t>(cy - len / 2), bar, len}, ink);
}

// Height of a reader slider's control band (its − / + buttons): InkUi's step button, between the old fixed 30 px and
// 6 mm so two sliders still fit the reader menu's pane.
inline int16_t inkSliderControlHeight() {
  const auto& t = inkUiTheme();
  return static_cast<int16_t>(std::clamp(ink::stepButtonSize(t), 30, std::max(30, ink::mm(t, 6.0f))));
}
