#pragma once

#include "components/themes/BaseTheme.h"

namespace ink {
struct Theme;
}

// The new UI's theme for every screen not redrawn with InkUi itself (file browser, reader menus, network and
// sync screens, ...): the same millimetre sizes, Lexend type, ink lines and key-hint bar as Today, Library,
// Pokémon, Apps and Settings. It replaced CrossInk's selectable themes (Classic, Lyra, Minimal, ...).
//
// Sizes come from the device's ink::Theme. It is built at the first new-UI render (the boot screen), which hands
// it to UITheme::useInkMetrics(); until then the metrics are Lyra's, which every caller already handles.
class InkdexTheme : public BaseTheme {
 public:
  // The ThemeMetrics matching an ink::Theme (row, menu, key-hint and popup sizes).
  static ThemeMetrics metricsFor(const ink::Theme& t);

  void drawButtonHints(GfxRenderer& renderer, const char* btn1, const char* btn2, const char* btn3, const char* btn4,
                       bool allowInvertedText = false) const override;
  int getMenuRowHeight(const GfxRenderer& renderer) const override;
  int getListRowStep(bool hasSubtitle, int rowHeightScale = 1) const override;
  int getListPageItems(int contentHeight, bool hasSubtitle, int rowHeightScale = 1) const override;
  void drawList(const GfxRenderer& renderer, Rect rect, int itemCount, int selectedIndex,
                const std::function<std::string(int index)>& rowTitle,
                const std::function<std::string(int index)>& rowSubtitle = nullptr,
                const std::function<UIIcon(int index)>& rowIcon = nullptr,
                const std::function<std::string(int index)>& rowValue = nullptr, bool highlightValue = false,
                const std::function<bool(int index)>& rowDimmed = nullptr,
                const std::function<bool(int index)>& isHeader = nullptr, int rowHeightScale = 1,
                bool showSelection = true) const override;
  void drawSubHeader(const GfxRenderer& renderer, Rect rect, const char* label,
                     const char* rightLabel = nullptr) const override;
  void drawTabBar(const GfxRenderer& renderer, Rect rect, const std::vector<TabInfo>& tabs,
                  bool selected) const override;
  bool tabIndexFromPoint(const GfxRenderer& renderer, Rect rect, const std::vector<TabInfo>& tabs, int x, int y,
                         int& index) const override;
  void drawButtonMenu(GfxRenderer& renderer, Rect rect, int buttonCount, int selectedIndex,
                      const std::function<const char*(int index)>& buttonLabel,
                      const std::function<UIIcon(int index)>& rowIcon) const override;
  Rect drawPopup(const GfxRenderer& renderer, const char* message, bool preserveBackdrop = false) const override;
  void drawHelpText(const GfxRenderer& renderer, Rect rect, const char* label) const override;
};
