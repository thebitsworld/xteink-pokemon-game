#include "FullScreenMessageActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>

#include "fontIds.h"

void FullScreenMessageActivity::onEnter() {
  Activity::onEnter();

  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  constexpr int padding = 12;
  const int width = renderer.getScreenWidth() - 2 * (std::max(left, right) + padding);
  const int height = renderer.getScreenHeight() - top - bottom;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineHeight = std::max(1, renderer.getLineHeight(UI_10_FONT_ID));
  const int gap = lineHeight / 2;
  const int maxLines = std::max(1, (height - titleHeight - gap) / lineHeight);
  const auto lines = renderer.wrappedText(UI_10_FONT_ID, I18n::getInstance().get(message), width,
                                          hasHint ? std::max(1, maxLines / 2) : maxLines);
  std::vector<std::string> hintLines;
  if (hasHint) {
    hintLines = renderer.wrappedText(UI_10_FONT_ID, I18n::getInstance().get(hint), width,
                                     std::max(1, maxLines - static_cast<int>(lines.size()) - 1));
  }
  const int hintBlock = hintLines.empty() ? 0 : gap + static_cast<int>(hintLines.size()) * lineHeight;
  int y = top + (height - titleHeight - gap - static_cast<int>(lines.size()) * lineHeight - hintBlock) / 2;

  renderer.clearScreen();
  renderer.drawCenteredText(UI_12_FONT_ID, y, I18n::getInstance().get(title), true, EpdFontFamily::BOLD);
  y += titleHeight + gap;
  for (const auto& line : lines) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
    y += lineHeight;
  }
  if (!hintLines.empty()) {
    y += gap;
    for (const auto& line : hintLines) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str(), true, EpdFontFamily::BOLD);
      y += lineHeight;
    }
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}
