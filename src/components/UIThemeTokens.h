#pragma once
#ifndef SIMULATOR
#include <BoardConfig.h>
#endif
#include <FreeInkUIGfxRenderer.h>
#include <HalGPIO.h>
#include <HalTiltSensor.h>

#include <algorithm>
#include <cctype>
#include <string>

#include "AppCapabilities.h"
#include "CrossPointSettings.h"
#include "UITheme.h"
#if CROSSINK_INK_UI
#include "components/InkTheme.h"
#endif

namespace UiThemeTokensDetail {
inline int16_t scaledListMetric(const int metric) {
  constexpr int baseFontSize = 10;
  int scaleFontSize = baseFontSize;
  switch (SETTINGS.uiScale) {
    case CrossPointSettings::UI_SCALE_LARGE:
      scaleFontSize = 12;
      break;
    case CrossPointSettings::UI_SCALE_SMALL:
    default:
      break;
  }
  return static_cast<int16_t>((metric * scaleFontSize + baseFontSize / 2) / baseFontSize);
}
}  // namespace UiThemeTokensDetail

enum class UiListRowType : uint8_t {
  SingleLine,
  WithSubtitle,
};

inline int16_t uiListRowHeight(const freeink::ui::ThemeTokens& tokens, const UiListRowType rowType) {
  if (gpio.hasTouch()) return tokens.rowHeight;
#if CROSSINK_INK_UI
  if (inkThemeIfBuilt()) return tokens.rowHeight;
#endif

  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();
  switch (rowType) {
    case UiListRowType::SingleLine:
      return UiThemeTokensDetail::scaledListMetric(metrics.listRowHeight);
    case UiListRowType::WithSubtitle:
      return UiThemeTokensDetail::scaledListMetric(metrics.listWithSubtitleRowHeight);
  }
  return tokens.rowHeight;
}

inline uint16_t configureUiList(freeink::ui::ListProps& props, const freeink::ui::ThemeTokens& tokens,
                                const freeink::ui::Rect rect, const UiListRowType rowType = UiListRowType::SingleLine) {
  // Button-only menus used compact, single-line rows before their FreeInkUI
  // migration. Keep that layout unless the caller explicitly needs a subtitle.
#if CROSSINK_APP_CAP_TOUCH
  if (!gpio.hasTouch() && rowType == UiListRowType::SingleLine) props.labelText.maxLines = 1;
#else
  if (rowType == UiListRowType::SingleLine) props.labelText.maxLines = 1;
#endif
  if (props.rowHeight <= 0) props.rowHeight = uiListRowHeight(tokens, rowType);
  // Subtitle rows may wrap their labels, so retain FreeInkUI's font-derived
  // two-line height and avoid overlapping the following item.
  if (props.labelText.maxLines > 1) props.rowHeight = std::max(props.rowHeight, tokens.rowHeight);
  if (props.rowGap < 0) props.rowGap = tokens.listRowGap;
#if CROSSINK_INK_UI
  // Switches in list rows: the new UI's rounded toggle, sized from the control height.
  if (const auto* ink = inkThemeIfBuilt()) {
    props.toggleHeight = static_cast<int16_t>(ink->controlH * 4 / 5);
    props.toggleWidth = static_cast<int16_t>(props.toggleHeight * 9 / 5);
    props.toggleRadius = static_cast<uint8_t>(props.toggleHeight / 2);
    props.toggleKnobRadius = static_cast<uint8_t>(props.toggleHeight / 2);
    props.toggleKnobInset = static_cast<int16_t>(ink->border + 2);
    props.toggleBorderWidth = static_cast<uint8_t>(ink->border);
  }
#endif
  return freeink::ui::listVisibleRows(rect, props.rowHeight, props.rowGap);
}

inline void configureUiListSectionHeaders(freeink::ui::ListProps& props, const freeink::ui::ThemeTokens& tokens) {
  if (SETTINGS.uiTheme != CrossPointSettings::UI_THEME::ROUNDEDRAFF) return;

  props.headerText = tokens.titleText;
  props.headerText.bold = true;
  props.sectionGap = halTiltSensor.isAvailable() ? 10 : 20;
}

inline const char* uiListSectionHeaderLabel(std::string& storage, const char* label) {
  if (SETTINGS.uiTheme != CrossPointSettings::UI_THEME::ROUNDEDRAFF) return label;

  storage = label != nullptr ? label : "";
  std::transform(storage.begin(), storage.end(), storage.begin(),
                 [](const unsigned char c) { return static_cast<char>(std::toupper(c)); });
  return storage.c_str();
}

// Merges the active UITheme's shape with uiScale-derived sizes. Touch builds
// retain FreeInkUI's larger font-derived rows; button devices use the theme's
// compact one-line/two-line metrics, scaled with the selected UI font size.
#if CROSSINK_INK_UI
// Keys and keypad buttons in the new UI: white with an ink outline and rounded corners, pressed/selected in black.
inline freeink::ui::StyleSet inkKeyStyles(const ink::Theme& t) {
  namespace fui = freeink::ui;
  fui::StyleSet styles;
  styles.explicitlySet = true;
  fui::BoxStyle normal;
  normal.background = fui::Paint::solid(fui::Color::White);
  normal.foreground = fui::Paint::solid(fui::Color::Black);
  normal.border = fui::Paint::solid(fui::Color::Black);
  normal.borderWidth = static_cast<uint8_t>(t.border);
  normal.radius = static_cast<uint8_t>(t.radius);
  fui::BoxStyle inverted = normal;
  inverted.background = fui::Paint::solid(fui::Color::Black);
  inverted.foreground = fui::Paint::solid(fui::Color::White);
  styles.normal = normal;
  styles.selected = styles.focused = styles.active = inverted;
  styles.disabled = normal;
  styles.disabled.border = fui::Paint::none();
  return styles;
}

// FreeInkUI switches drawn like the new UI's toggle: a rounded track with a round knob, sized from the control height.
inline void applyInkToggle(freeink::ui::ToggleRowProps& props) {
  const ink::Theme* t = inkThemeIfBuilt();
  if (t == nullptr) return;
  props.toggleHeight = static_cast<int16_t>(t->controlH * 4 / 5);
  props.toggleWidth = static_cast<int16_t>(props.toggleHeight * 9 / 5);
  props.radius = static_cast<uint8_t>(props.toggleHeight / 2);
  props.knobRadius = static_cast<uint8_t>(props.toggleHeight / 2);
  props.knobInset = static_cast<int16_t>(t->border + 2);
  props.borderWidth = static_cast<uint8_t>(t->border);
}
#endif

inline freeink::ui::ThemeTokens uiThemeTokens(const freeink::ui::GfxRendererTarget& target) {
  namespace fui = freeink::ui;
  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();

  fui::ThemeTokens tokens = fui::themeTokensForLineHeight(target.lineHeight(fui::GfxRendererTarget::FONT_BODY));
  tokens.listRowGap = static_cast<int16_t>(metrics.listRowGap);
  tokens.listRowRadius = static_cast<uint8_t>(metrics.listRowRadius);
  tokens.listInset = static_cast<int16_t>(metrics.listInset);
  tokens.listSidePadding = static_cast<int16_t>(metrics.listSidePadding);
  tokens.listSelectionStyle = static_cast<fui::SelectionStyle>(metrics.listSelectionStyle);
  tokens.listScrollWidth = static_cast<int16_t>(metrics.listScrollWidth);
  tokens.listScrollSide = static_cast<uint8_t>(metrics.listScrollSide);
  // The X4 Pro panel sits recessed behind the bezel, so an edge-hugging scroll
  // indicator disappears under it. Push it inward far enough to clear the bezel.
#ifndef SIMULATOR
  tokens.listScrollInset = (BoardConfig::isX4Pro() || CROSSINK_APP_DEVICE_X4CLASSIC) ? 7 : 0;
#endif
  tokens.headerSidePadding = static_cast<int16_t>(metrics.headerSidePadding);
  tokens.headerUnderline = static_cast<uint8_t>(metrics.headerUnderlineSize);
  tokens.headerTitleAlign = static_cast<fui::TextAlign>(metrics.headerTitleAlign);
  tokens.bodyText.bold = metrics.listTitleBold;
#if CROSSINK_INK_UI
  // Screens still built on FreeInkUI follow the new UI: millimetre rows with hairline dividers, black selection on
  // button devices, square rows, rounded controls and sheets.
  if (const auto* ink = inkThemeIfBuilt()) {
    tokens.rowHeight = static_cast<int16_t>(ink->rowH);
    tokens.minTouchSize = static_cast<int16_t>(ink->rowH);
    tokens.listMinRowHeight = static_cast<int16_t>(ink->rowH);
    tokens.listTouchMinRowHeight = static_cast<int16_t>(ink->rowH);
    tokens.listRowPaddingY = static_cast<int16_t>(ink->pad / 2);
    tokens.listTouchRowPaddingY = static_cast<int16_t>(ink->pad / 2);
    tokens.listTouchRowGap = 0;
    tokens.listRowGap = 0;
    tokens.listRowRadius = 0;
    tokens.listSeparator = fui::Paint::solid(fui::Color::Black);
    tokens.listInset = static_cast<int16_t>(ink->margin);
    tokens.listSidePadding = static_cast<int16_t>(ink->pad / 2);
    // Touch lists have no cursor to show; a black row there reads as "pressed" and stays after the tap.
    tokens.listSelectionStyle = ink->touch ? fui::SelectionStyle::Underline : fui::SelectionStyle::InvertFill;
    tokens.listScrollWidth = static_cast<int16_t>(ink->border);
    tokens.listScrollSide = 0;
    tokens.headerHeight = static_cast<int16_t>(ink->controlH + ink->gap);
    tokens.headerSidePadding = static_cast<int16_t>(ink->margin);
    tokens.headerUnderline = static_cast<uint8_t>(ink->border);
    tokens.headerTitleAlign = fui::TextAlign::Left;
    tokens.titleText.bold = true;
    tokens.bodyText.bold = false;
    tokens.controlRadius = static_cast<uint8_t>(ink->radius);
    tokens.sheetRadius = static_cast<uint8_t>(ink->radius * 2);
    // Buttons and keys: rounded, ink outline, focus in solid black (the default dithered grey reads as dirt).
    for (auto* set : {&tokens.button, &tokens.key}) {
      set->focused = set->selected;
      for (auto* box : {&set->normal, &set->selected, &set->focused, &set->active, &set->disabled}) {
        box->radius = static_cast<uint8_t>(ink->radius);
        if (set == &tokens.key) {
          box->border = fui::Paint::solid(fui::Color::Black);
          box->borderWidth = static_cast<uint8_t>(ink->border);
        }
      }
    }
    tokens.listRow.focused = tokens.listRow.selected;
    tokens.textField.normal.borderWidth = static_cast<uint8_t>(ink->border);
    tokens.textField.selected.borderWidth = static_cast<uint8_t>(ink->border + 1);
    tokens.textField.normal.radius = tokens.textField.selected.radius = static_cast<uint8_t>(ink->radius);
  }
#endif
  return tokens;
}
