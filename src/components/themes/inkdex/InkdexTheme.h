#pragma once

#include "components/themes/BaseTheme.h"

namespace ink {
struct Theme;
}

// Sizes used before the first new-UI render builds the device's ink::Theme (CrossInk's Lyra values, which every
// caller handles); metricsFor() starts from them too.
namespace InkdexMetrics {
constexpr ThemeMetrics defaults = {.batteryWidth = StatusBarMetrics::batteryWidth,
                                   .batteryHeight = StatusBarMetrics::batteryHeight,
                                   .topPadding = 5,
                                   .batteryBarHeight = 40,
                                   .headerHeight = 84,
                                   .verticalSpacing = 16,
                                   .previewPadding = 12,
                                   .previewHeightPercent = 30,
                                   .contentSidePadding = 20,
                                   .listRowHeight = 36,
                                   .listWithSubtitleRowHeight = 60,
                                   .listRowGap = 0,
                                   .listRowRadius = 6,
                                   .listInset = 20,
                                   .listSidePadding = 8,
                                   .listSelectionStyle = 1,
                                   .listScrollWidth = 4,
                                   .listScrollSide = 0,
                                   .listTitleBold = false,
                                   .headerSidePadding = 18,
                                   .headerUnderlineSize = 3,
                                   .headerTitleAlign = 0,
                                   .headerBatterySide = 0,
                                   .headerBatteryDetached = true,
                                   .menuRowHeight = 56,
                                   .menuSpacing = 6,
                                   .tabSpacing = 8,
                                   .tabBarHeight = 40,
                                   .tabBarAppearance = ThemeTabBarAppearance::Pill,
                                   .scrollBarWidth = 4,
                                   .scrollBarRightOffset = 5,
                                   .homeTopPadding = 56,
                                   .homeCoverHeight = 226,
                                   .homeCoverTileHeight = 242,
                                   .homeRecentBooksCount = 1,
                                   .homeContinueReadingInMenu = false,
                                   .homeMenuTopOffset = 16,
                                   .buttonHintsHeight = 40,
                                   .sideButtonHintsWidth = 30,
                                   .progressBarHeight = 16,
                                   .progressBarMarginTop = 1,
                                   .statusBarHorizontalMargin = 5,
                                   .statusBarVerticalMargin = 19,
                                   .keyboardKeyHeight = 56,
                                   .keyboardKeySpacing = 0,
                                   .keyboardCenteredText = false,
                                   .keyboardVerticalOffset = -7,
                                   .keyboardTextFieldWidthPercent = 85,
                                   .keyboardWidthPercent = 94,
                                   .popupTopOffsetRatio = 0.165f,
                                   .popupMarginX = 16,
                                   .popupMarginY = 12,
                                   .popupFrameThickness = 2,
                                   .popupCornerRadius = 6,
                                   .popupTextBold = false,
                                   .popupTextInverted = false,
                                   .popupTextBaselineOffsetY = -2,
                                   .popupProgressBarHeight = 4,
                                   .popupProgressDrawOutline = false,
                                   .popupProgressClampPercent = false,
                                   .popupProgressFillInverted = false,
                                   .popupProgressOutlineInverted = false,
                                   .optionPopupItemSpacing = 8,
                                   .optionPopupInnerPadding = 20,
                                   .optionPopupSelectionHPadding = 16,
                                   .optionPopupSelectionVPadding = 12,
                                   .optionPopupTitleGap = 16,
                                   .optionPopupUseSmallFont = true,
                                   .optionPopupOptionFontBold = false,
                                   .optionPopupSelectionRadius = 6,
                                   .optionPopupSelectionLight = true,
                                   .optionPopupDrawAllRows = false,
                                   .optionPopupDialogSideMargin = 20,
                                   .optionPopupTitleSeparator = true,
                                   .textFieldHorizontalPadding = 6,
                                   .textFieldNormalThickness = 1,
                                   .textFieldCursorThickness = 3,
                                   .textFieldLineEndOffset = 0};
}  // namespace InkdexMetrics

// The new UI's theme for every screen not redrawn with InkUi itself (file browser, reader menus, network and
// sync screens, ...): the same millimetre sizes, Lexend type, ink lines and key-hint bar as Today, Library,
// Pokémon, Apps and Settings. It replaced CrossInk's selectable themes (Classic, Lyra, Minimal, ...).
//
// Sizes come from the device's ink::Theme. It is built at the first new-UI render (the boot screen), which hands
// it to UITheme::useInkMetrics(); until then the metrics are InkdexMetrics::defaults.
class InkdexTheme : public BaseTheme {
 public:
  // The ThemeMetrics matching an ink::Theme (row, menu, key-hint and popup sizes).
  static ThemeMetrics metricsFor(const ink::Theme& t, const GfxRenderer& renderer);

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
  // Status line (time, battery) on top, then the title in the new UI's title face; a subtitle sits on the right.
  void drawHeader(const GfxRenderer& renderer, Rect rect, const char* title, const char* subtitle = nullptr,
                  bool readerContext = false, bool showStatus = true, bool filenameTitle = false) const override;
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
