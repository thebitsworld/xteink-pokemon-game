#include "QrDisplayActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <string>
#include <vector>

#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "util/QrUtils.h"

void QrDisplayActivity::onEnter() {
  Activity::onEnter();
  requestUpdate();
}

void QrDisplayActivity::onExit() { Activity::onExit(); }

void QrDisplayActivity::loop() {
  int x = 0;
  int y = 0;
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back) ||
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y)) {
    finish();
    return;
  }
}

void QrDisplayActivity::render(RenderLock&&) {
  renderer.clearScreen();
  auto metrics = UITheme::getInstance().getMetrics();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);

  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const char* heading = title ? title : tr(STR_DISPLAY_QR);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, heading, false);
  } else {
    GUI.drawHeader(renderer, header, heading, nullptr);
  }

  const int availableWidth = safe.width - 40;
  const int startY = TouchHeaderBackButton::contentTop(renderer, mappedInput) + metrics.verticalSpacing;
  int availableHeight = safe.y + safe.height - startY - metrics.verticalSpacing - 40;

  // The caption under the code: up to four lines, the code takes what is left.
  std::vector<std::string> lines;
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  if (!caption.empty()) {
    lines = renderer.wrappedText(UI_10_FONT_ID, caption.c_str(), availableWidth, 4);
    availableHeight -= static_cast<int>(lines.size()) * lineHeight + metrics.verticalSpacing;
  }

  const Rect qrBounds(safe.x + 20, startY, availableWidth, availableHeight);
  QrUtils::drawQrCode(renderer, qrBounds, textPayload);
  int y = startY + availableHeight + metrics.verticalSpacing;
  for (const auto& line : lines) {
    renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
    y += lineHeight;
  }

  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);

  renderer.displayBuffer();
}
