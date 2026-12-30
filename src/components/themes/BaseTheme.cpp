#include "BaseTheme.h"

#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
#include "util/BatteryDiagnosticLog.h"
#endif

#include <FreeInkUIGfxRenderer.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalScreenCalibration.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <string>

#include "CrossPointSettings.h"
#include "DeviceCapabilities.h"
#include "I18n.h"
#include "RecentBooksStore.h"
#include "activities/reader/BookReadingStats.h"
#include "components/HeaderDate.h"
#include "components/InkTheme.h"
#include "components/TouchActionButtons.h"
#include "components/TouchRegistry.h"
#include "components/UIScale.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "fontIds.h"
#include "util/PercentText.h"

// Internal constants
namespace {
constexpr int homeMenuMargin = 20;
constexpr int homeMarginTop = 30;

// xteink-pokemon: the reader status bar's battery in the Inkdex style - a rounded ink outline as tall as the status
// font's capitals (so it grows with the Plus's 34 px line), a nub, and a fill in proportion to the charge.
struct InkBattery {
  int w = 0;       // body and nub
  int h = 0;
  int stroke = 1;
  int capTop = 0;  // the capitals' top, from the text's y
};

InkBattery inkBatteryFor(const GfxRenderer& renderer, const int fontId) {
  InkBattery b;
  const auto caps = renderer.getTextVerticalBounds(fontId, "H");
  const int capH = std::max(6, caps.bottom - caps.top);
  b.stroke = std::max(1, inkTheme(renderer).border - 1);
  b.h = capH + 2 * b.stroke;
  b.w = b.h * 2 + std::max(2, b.h / 6);
  b.capTop = caps.top - b.stroke;
  return b;
}

void drawInkBattery(const GfxRenderer& renderer, const InkBattery& b, const int x, const int textY,
                    const uint16_t percentage, const bool black) {
  const int y = textY + b.capTop;
  const int nubW = std::max(2, b.h / 6);
  const int bodyW = b.w - nubW;
  const int radius = std::max(1, b.h / 4);
  renderer.drawRoundedRect(x, y, bodyW, b.h, b.stroke, radius, black);
  const int nubH = std::max(2, b.h / 2 - b.stroke);
  renderer.fillRect(x + bodyW, y + (b.h - nubH) / 2, nubW, nubH, black);
  const int gap = b.stroke + 1;
  const int innerW = bodyW - 2 * gap;
  const int innerH = b.h - 2 * gap;
  if (innerW <= 0 || innerH <= 0) return;
  if (gpio.isUsbConnected()) {
    // Charging: full, with the bolt cut out where it fits.
    renderer.fillRect(x + gap, y + gap, innerW, innerH, black);
    if (innerW >= 8 && innerH >= 8) {
      BaseTheme::drawBatteryLightningBolt(renderer, x + gap + (innerW - 7) / 2, y + gap + (innerH - 8) / 2, !black);
    }
    return;
  }
  const int fill = innerW * std::min<int>(percentage, 100) / 100;
  if (fill > 0) renderer.fillRect(x + gap, y + gap, std::max(fill, 2), innerH, black);
}

}  // namespace

int BaseTheme::readerBatteryIconWidth(const GfxRenderer& renderer, const int fontId) {
  return inkBatteryFor(renderer, fontId).w;
}

void BaseTheme::drawBatteryOutline(const GfxRenderer& renderer, int x, int y, int battWidth, int rectHeight,
                                   const bool foregroundBlack) {
  // Top line
  renderer.drawLine(x + 1, y, x + battWidth - 3, y, foregroundBlack);
  // Bottom line
  renderer.drawLine(x + 1, y + rectHeight - 1, x + battWidth - 3, y + rectHeight - 1, foregroundBlack);
  // Left line
  renderer.drawLine(x, y + 1, x, y + rectHeight - 2, foregroundBlack);
  // Battery end
  renderer.drawLine(x + battWidth - 2, y + 1, x + battWidth - 2, y + rectHeight - 2, foregroundBlack);
  renderer.drawPixel(x + battWidth - 1, y + 3, foregroundBlack);
  renderer.drawPixel(x + battWidth - 1, y + rectHeight - 4, foregroundBlack);
  renderer.drawLine(x + battWidth - 1, y + 4, x + battWidth - 1, y + rectHeight - 5, foregroundBlack);
}

void BaseTheme::drawBatteryLightningBolt(const GfxRenderer& renderer, int boltX, int boltY,
                                         const bool foregroundBlack) {
  // Draw lightning bolt (white/inverted on black fill for visibility)
  renderer.drawLine(boltX + 4, boltY + 0, boltX + 5, boltY + 0, foregroundBlack);
  renderer.drawLine(boltX + 3, boltY + 1, boltX + 4, boltY + 1, foregroundBlack);
  renderer.drawLine(boltX + 2, boltY + 2, boltX + 5, boltY + 2, foregroundBlack);
  renderer.drawLine(boltX + 3, boltY + 3, boltX + 4, boltY + 3, foregroundBlack);
  renderer.drawLine(boltX + 2, boltY + 4, boltX + 3, boltY + 4, foregroundBlack);
  renderer.drawLine(boltX + 1, boltY + 5, boltX + 4, boltY + 5, foregroundBlack);
  renderer.drawLine(boltX + 2, boltY + 6, boltX + 3, boltY + 6, foregroundBlack);
  renderer.drawLine(boltX + 1, boltY + 7, boltX + 2, boltY + 7, foregroundBlack);
}

void BaseTheme::fillBatteryIcon(const GfxRenderer& renderer, Rect rect, uint16_t percentage,
                                const bool foregroundBlack) const {
  const bool charging = gpio.isUsbConnected();

  if (charging) {
    // Solid fill when charging so lightning bolt is visible.
    renderer.fillRect(rect.x + 2, rect.y + 2, rect.width - 5, rect.height - 4, foregroundBlack);
    drawBatteryLightningBolt(renderer, rect.x + 4, rect.y + 2, !foregroundBlack);
  } else {
    if (percentage > 10) {
      renderer.fillRect(rect.x + 2, rect.y + 2, 3, rect.height - 4, foregroundBlack);
    }
    if (percentage > 40) {
      renderer.fillRect(rect.x + 6, rect.y + 2, 3, rect.height - 4, foregroundBlack);
    }
    if (percentage > 70) {
      renderer.fillRect(rect.x + 10, rect.y + 2, 3, rect.height - 4, foregroundBlack);
    }
  }
}

void BaseTheme::drawBatteryLeft(const GfxRenderer& renderer, Rect rect, const uint16_t percentage,
                                const bool showPercentage, const bool foregroundBlack, const int fontId) const {
  // Left aligned: icon on left, percentage on right (reader mode)
  // The icon's nub makes its visual center sit slightly below its bounding
  // box. Lift it one pixel to center it with the percentage text.
  const int y = rect.y + 5 + (renderer.getLineHeight(fontId) - renderer.getLineHeight(SMALL_FONT_ID)) / 2;

  if (showPercentage) {
    const auto percentageText = std::to_string(percentage) + "%";
    renderer.drawText(fontId, rect.x + batteryPercentSpacing + rect.width, rect.y, percentageText.c_str(),
                      foregroundBlack);
  }

  const Rect iconRect{rect.x, y, rect.width, rect.height};
  drawBatteryOutline(renderer, rect.x, y, rect.width, rect.height, foregroundBlack);
  fillBatteryIcon(renderer, iconRect, percentage, foregroundBlack);
}

void BaseTheme::drawBatteryRight(const GfxRenderer& renderer, Rect rect, const uint16_t percentage,
                                 const bool showPercentage, const bool foregroundBlack, const int fontId) const {
  // Right aligned: percentage on left, icon on right (UI headers)
  // rect.x is already positioned for the icon (drawHeader calculated it)
  const int y = rect.y + 5 + (renderer.getLineHeight(fontId) - renderer.getLineHeight(SMALL_FONT_ID)) / 2;

  if (showPercentage) {
    const auto percentageText = std::to_string(percentage) + "%";
    const int textWidth = renderer.getTextWidth(fontId, percentageText.c_str());
    renderer.drawText(fontId, rect.x - textWidth - batteryPercentSpacing, rect.y, percentageText.c_str(),
                      foregroundBlack);
  }

  const Rect iconRect{rect.x, y, rect.width, rect.height};
  drawBatteryOutline(renderer, rect.x, y, rect.width, rect.height, foregroundBlack);
  fillBatteryIcon(renderer, iconRect, percentage, foregroundBlack);
}

Rect BaseTheme::buttonMenuTouchTarget(const Rect rowRect, const Rect menuRect, const bool isLastItem,
                                      const int rowSpacing) {
  if (!isLastItem) return rowRect;

  const int touchTop = std::max(menuRect.y, rowRect.y - rowSpacing / 2);
  const int rowBottom = rowRect.y + rowRect.height;
  const int menuBottom = menuRect.y + menuRect.height;
  return Rect{rowRect.x, touchTop, rowRect.width, std::max(rowBottom, menuBottom) - touchTop};
}

void BaseTheme::drawProgressBar(const GfxRenderer& renderer, Rect rect, const size_t current,
                                const size_t total) const {
  if (total == 0) {
    return;
  }

  // Use 64-bit arithmetic to avoid overflow for large files
  const int percent = static_cast<int>((static_cast<uint64_t>(current) * 100) / total);

  // Draw outline
  renderer.drawRect(rect.x, rect.y, rect.width, rect.height);

  // Draw filled portion
  const int fillWidth = (rect.width - 4) * percent / 100;
  if (fillWidth > 0) {
    renderer.fillRect(rect.x + 2, rect.y + 2, fillWidth, rect.height - 4);
  }

  // Draw percentage text centered below bar
  const std::string percentText = std::to_string(percent) + "%";
  renderer.drawCenteredText(UI_10_FONT_ID, rect.y + rect.height + 15, percentText.c_str());
}

void BaseTheme::drawHintLabel(const GfxRenderer& renderer, const int fontId, const EpdFontFamily::Style fontStyle,
                              const char* label, const Rect contentRect, const int singleLineYOffset,
                              const ButtonHintLayout::Alignment alignment, const int horizontalPadding,
                              const bool black) {
  if (label == nullptr || label[0] == '\0') return;

  const int maxTextWidth = ButtonHintLayout::maxTextWidth(contentRect.width, horizontalPadding);
  const int textWidth = renderer.getTextWidth(fontId, label, fontStyle);
  if (textWidth <= maxTextWidth) {
    const int textX =
        ButtonHintLayout::textX(contentRect.x, contentRect.width, textWidth, alignment, horizontalPadding);
    renderer.drawText(fontId, textX, contentRect.y + singleLineYOffset, label, black, fontStyle);
    return;
  }

  constexpr int lineGap = 2;
  const int overflowMaxWidth = ButtonHintLayout::overflowMaxTextWidth(contentRect.width, horizontalPadding, alignment);
  const int pixelHeight = renderer.getLineHeight(fontId);
  const int maxLines = ButtonHintLayout::maxVisibleLines(contentRect.height, pixelHeight, 2, lineGap);
  if (maxLines == 1) {
    // Current front-button guides cannot contain two complete rows of their
    // built-in font. Allocate one temporary string only on overflow and keep
    // the ellipsized label at the legacy single-line Y position.
    const std::string visibleLabel = renderer.truncatedText(fontId, label, overflowMaxWidth, fontStyle);
    const int visibleWidth = renderer.getTextWidth(fontId, visibleLabel.c_str(), fontStyle);
    const int visibleX =
        ButtonHintLayout::textX(contentRect.x, contentRect.width, visibleWidth, alignment, horizontalPadding);
    renderer.drawText(fontId, visibleX, contentRect.y + singleLineYOffset, visibleLabel.c_str(), black, fontStyle);
    return;
  }

  // Larger future guides may wrap. The transient vector and strings exist
  // only on the overflow path and are released before this helper returns.
  const auto lines = renderer.wrappedText(fontId, label, overflowMaxWidth, maxLines, fontStyle);
  int lineY = ButtonHintLayout::wrappedTextTop(contentRect.y, contentRect.height, pixelHeight,
                                               static_cast<int>(lines.size()), lineGap);
  for (const auto& line : lines) {
    const int lineWidth = renderer.getTextWidth(fontId, line.c_str(), fontStyle);
    const int lineX =
        ButtonHintLayout::textX(contentRect.x, contentRect.width, lineWidth, alignment, horizontalPadding);
    renderer.drawText(fontId, lineX, lineY, line.c_str(), black, fontStyle);
    lineY += pixelHeight + lineGap;
  }
}

void BaseTheme::drawSideButtonHints(const GfxRenderer& renderer, const char* topBtn, const char* bottomBtn) const {
  if (gpio.hasTouch()) return;

  const int screenWidth = renderer.getScreenWidth();
  constexpr int buttonWidth = BaseMetrics::values.sideButtonHintsWidth;  // Width on screen (height when rotated)
  constexpr int buttonHeight = 80;                                       // Height on screen (width when rotated)
  constexpr int buttonMargin = 4;

  if (deviceHasEdgeSideButtons(gpio)) {
    // Edge-button layout (X3, X4 Pro): Up on left side, Down on right side, positioned higher
    constexpr int x3ButtonY = 155;

    if (topBtn != nullptr && topBtn[0] != '\0') {
      const int leftX = UITheme::getHintSafeX(renderer, buttonMargin, buttonWidth);
      renderer.drawRect(leftX, x3ButtonY, buttonWidth, buttonHeight);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, topBtn);
      const int textHeight = renderer.getTextHeight(SMALL_FONT_ID);
      const int textX = leftX + (buttonWidth - textHeight) / 2;
      const int textY = x3ButtonY + (buttonHeight + textWidth) / 2;
      renderer.drawTextRotated90CW(SMALL_FONT_ID, textX, textY, topBtn);
    }

    if (bottomBtn != nullptr && bottomBtn[0] != '\0') {
      const int rightX = UITheme::getHintSafeX(renderer, screenWidth - buttonMargin - buttonWidth, buttonWidth);
      renderer.drawRect(rightX, x3ButtonY, buttonWidth, buttonHeight);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, bottomBtn);
      const int textHeight = renderer.getTextHeight(SMALL_FONT_ID);
      const int textX = rightX + (buttonWidth - textHeight) / 2;
      const int textY = x3ButtonY + (buttonHeight + textWidth) / 2;
      renderer.drawTextRotated90CW(SMALL_FONT_ID, textX, textY, bottomBtn);
    }
  } else {
    // X4 layout: Both buttons stacked on right side
    const auto insets = renderer.getViewableInsets().rotated(static_cast<unsigned>(renderer.getOrientation()));
    const int topButtonY = std::clamp(
        345, static_cast<int>(insets.edges[0]),
        std::max(static_cast<int>(insets.edges[0]), renderer.getScreenHeight() - insets.edges[2] - 2 * buttonHeight));
    const char* labels[] = {topBtn, bottomBtn};
    const int x = UITheme::getHintSafeX(renderer, screenWidth - buttonMargin - buttonWidth, buttonWidth);

    if (topBtn != nullptr && topBtn[0] != '\0') {
      renderer.drawLine(x, topButtonY, x + buttonWidth - 1, topButtonY);
      renderer.drawLine(x, topButtonY, x, topButtonY + buttonHeight - 1);
      renderer.drawLine(x + buttonWidth - 1, topButtonY, x + buttonWidth - 1, topButtonY + buttonHeight - 1);
    }

    if ((topBtn != nullptr && topBtn[0] != '\0') || (bottomBtn != nullptr && bottomBtn[0] != '\0')) {
      renderer.drawLine(x, topButtonY + buttonHeight, x + buttonWidth - 1, topButtonY + buttonHeight);
    }

    if (bottomBtn != nullptr && bottomBtn[0] != '\0') {
      renderer.drawLine(x, topButtonY + buttonHeight, x, topButtonY + 2 * buttonHeight - 1);
      renderer.drawLine(x + buttonWidth - 1, topButtonY + buttonHeight, x + buttonWidth - 1,
                        topButtonY + 2 * buttonHeight - 1);
      renderer.drawLine(x, topButtonY + 2 * buttonHeight - 1, x + buttonWidth - 1, topButtonY + 2 * buttonHeight - 1);
    }

    for (int i = 0; i < 2; i++) {
      if (labels[i] != nullptr && labels[i][0] != '\0') {
        const int y = topButtonY + i * buttonHeight;
        const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, labels[i]);
        const int textHeight = renderer.getTextHeight(SMALL_FONT_ID);
        const int textX = x + (buttonWidth - textHeight) / 2;
        const int textY = y + (buttonHeight + textWidth) / 2;
        renderer.drawTextRotated90CW(SMALL_FONT_ID, textX, textY, labels[i]);
      }
    }
  }
}

void BaseTheme::fillPopupProgress(const GfxRenderer& renderer, const Rect& layout, const int progress) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int barHeight = metrics.popupProgressBarHeight;
  const int barWidth =
      std::max(0, layout.width - metrics.popupMarginX * 2);  // twice the margin in drawPopup to match text width
  const int barX = layout.x + (layout.width - barWidth) / 2;
  const int barY = layout.y + layout.height - metrics.popupMarginY / 2 - barHeight / 2 - 1;
  if (barWidth <= 0 || barHeight <= 0) {
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    return;
  }

  const int scaledProgress = metrics.popupProgressClampPercent ? std::clamp(progress, 0, 100) : progress;
  const int fillWidth = barWidth * scaledProgress / 100;

  if (metrics.popupProgressDrawOutline) {
    renderer.drawRect(barX, barY, barWidth, barHeight, 1, metrics.popupProgressOutlineInverted);
  }
  if (fillWidth > 0) {
    renderer.fillRect(barX, barY, fillWidth, barHeight, metrics.popupProgressFillInverted);
  }

  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
}

void BaseTheme::drawReaderStatusBar(const GfxRenderer& renderer, const ReaderStatusBarPosition position,
                                    const ReaderStatusBarContent& content,
                                    const ReaderStatusBarConfig* overrideConfig) const {
  const ReaderStatusBarConfig config = overrideConfig ? *overrideConfig : SETTINGS.readerStatusBar(position);
  if (config.hidden) return;
  const ThemeMetrics& metrics = UITheme::getInstance().getMetrics();
  const int fontId = content.outsideReader ? UITheme::getDisplayStatusBarFontId() : UITheme::getReaderStatusBarFontId();
  const int textLaneHeight = content.outsideReader ? UITheme::getDisplayStatusBarTextHeight(renderer)
                                                   : UITheme::getReaderStatusBarTextHeight(renderer);
  const bool top = position == ReaderStatusBarPosition::Top;
  const bool foregroundBlack = !content.darkMode;
  const bool clockAvailable = halClock.isAvailable() || content.previewClock != nullptr;
  const bool hasText = config.hasTextItems(clockAvailable) || (!top && content.autoTurnLabel != nullptr);
  const int progressHeight = config.progressBar != CrossPointSettings::HIDE_PROGRESS
                                 ? static_cast<int>((config.progressBarThickness + 1) * 2)
                                 : 0;
  const int progressSpace = progressHeight > 0 ? progressHeight + metrics.progressBarMarginTop : 0;
  const int textHeight = hasText ? textLaneHeight : 0;
  const int totalHeight = readerStatusBarTotalHeight(position, hasText, progressSpace, textLaneHeight);
  if (totalHeight <= 0) return;

  int marginTop, marginRight, marginBottom, marginLeft;
  renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);
  const auto corners = renderer.getViewableInsets().corners(static_cast<unsigned>(renderer.getOrientation()));
  marginLeft = std::max(marginLeft, corners[top ? 0 : 3]);
  marginRight = std::max(marginRight, corners[top ? 1 : 2]);
  const int screenWidth = renderer.getScreenWidth();
  const int edgeY = content.previewOriginY >= 0
                        ? content.previewOriginY
                        : (top ? UITheme::getTopStatusBarY(renderer) + content.edgePadding
                               : renderer.getScreenHeight() - marginBottom - totalHeight - content.edgePadding);
  const int textY =
      edgeY + (top ? progressSpace : 0) +
      (hasText ? (top ? ReaderStatusBarConfig::TOP_TEXT_INSET : (textHeight - renderer.getLineHeight(fontId)) / 2) : 0);

  const float chapterProgress =
      content.chapterProgress >= 0
          ? content.chapterProgress
          : (content.chapterPageCount > 0 ? 100.0f * content.chapterPage / content.chapterPageCount : 0.0f);
  if (progressHeight > 0 && content.showProgress) {
    const float percent =
        config.progressBar == CrossPointSettings::BOOK_PROGRESS ? content.bookProgress : chapterProgress;
    const int bookmarkOffset = !top && !hasText && content.bookmarked
                                   ? metrics.statusBarHorizontalMargin + 1 + ReaderStatusBarConfig::BOOKMARK_WIDTH + 4
                                   : 0;
    const int barWidth = std::max(0, screenWidth - marginLeft - marginRight - bookmarkOffset);
    const int filled = static_cast<int>(barWidth * std::clamp(percent, 0.0f, 100.0f) / 100.0f);
    const int barY = top ? edgeY : edgeY + totalHeight - progressHeight;
    // xteink-pokemon: the Inkdex progress bar - a hairline track the whole way, the read part in full ink.
    const int track = inkTheme(renderer).hairline;
    renderer.fillRect(marginLeft + bookmarkOffset, barY + (progressHeight - track) / 2, barWidth, track,
                      foregroundBlack);
    renderer.fillRect(marginLeft + bookmarkOffset, barY, filled, progressHeight, foregroundBlack);
    if (config.chapterMarks && config.progressBar == CrossPointSettings::BOOK_PROGRESS && content.chapterMarks) {
      // Gaps in the read part, ticks past it. A Thin bar is as low as its track: its ticks reach over it.
      const int markWidth = progressHeight >= 6 ? std::max(2, track) : track;
      const int tickHeight = std::max(progressHeight, track + 3);
      const int tickY = top ? barY : barY + progressHeight - tickHeight;
      for (int i = 0; i < content.chapterMarks->count; ++i) {
        const int x = barWidth * content.chapterMarks->at[i] / ChapterMarks::WHOLE_BOOK;
        if (x + markWidth > barWidth) break;
        const bool read = x < filled;
        renderer.fillRect(marginLeft + bookmarkOffset + x, read ? barY : tickY, markWidth,
                          read ? progressHeight : tickHeight, read != foregroundBlack);
      }
    }
  }
  int bookmarkReserve = 0;
  if (!top && content.bookmarked) {
    constexpr int bookmarkWidth = ReaderStatusBarConfig::BOOKMARK_WIDTH;
    constexpr int bookmarkHeight = ReaderStatusBarConfig::BOOKMARK_HEIGHT;
    const int bookmarkY = hasText ? textY + (metrics.batteryHeight - bookmarkHeight) / 2 + 5 +
                                        (renderer.getLineHeight(fontId) - renderer.getLineHeight(SMALL_FONT_ID)) / 2
                                  : edgeY;
    const int bookmarkX = marginLeft + metrics.statusBarHorizontalMargin + 1;
    renderer.fillRect(bookmarkX, bookmarkY, bookmarkWidth, bookmarkHeight, foregroundBlack);
    const int notchX[3] = {bookmarkX, bookmarkX + bookmarkWidth, bookmarkX + bookmarkWidth / 2};
    const int notchY[3] = {bookmarkY + bookmarkHeight, bookmarkY + bookmarkHeight, bookmarkY + bookmarkHeight - 5};
    renderer.fillPolygon(notchX, notchY, 3, content.darkMode);
    bookmarkReserve = bookmarkWidth + 4;
  }
  if (!hasText) return;

  const bool batteryIcon = config.batteryStyle != ReaderStatusBarBatteryStyle::PercentOnly;
  const bool batteryPercent = config.batteryStyle != ReaderStatusBarBatteryStyle::IconOnly;
  const InkBattery inkBattery = inkBatteryFor(renderer, fontId);
  // Measure and draw the same value even when the battery poll interval expires mid-render.
  const uint16_t batteryPercentage =
      content.batteryPercentage >= 0
          ? static_cast<uint16_t>(content.batteryPercentage)
          : (config.contains(ReaderStatusBarItem::Battery) ? powerManager.getBatteryPercentage() : 0);
  const auto itemText = [&](const ReaderStatusBarItem item, char* scratch, const size_t len) -> const char* {
    switch (item) {
      case ReaderStatusBarItem::Date:
        return formatHeaderDateText(scratch, len) ? scratch : nullptr;
      case ReaderStatusBarItem::Clock:
        if (content.previewClock) return content.previewClock;
        return halClock.isAvailable() &&
                       halClock.formatTime(scratch, len, SETTINGS.clockUtcOffsetQ, SETTINGS.clockFormat == 1)
                   ? scratch
                   : nullptr;
      case ReaderStatusBarItem::Battery:
        // Icon styles are drawn separately; percentage-only renders as plain text.
        snprintf(scratch, len, "%u%%", static_cast<unsigned>(batteryPercentage));
        return scratch;
      case ReaderStatusBarItem::TimeLeftBook:
        return content.timeLeftBook;
      case ReaderStatusBarItem::TimeLeftChapter:
        return content.timeLeftChapter;
      case ReaderStatusBarItem::ChapterPageCount:
        if (!content.showProgress || content.chapterPageCount <= 0) return nullptr;
        snprintf(scratch, len, "%s%d/%d", content.pageCountEstimated ? "~" : "", content.chapterPage,
                 content.chapterPageCount);
        return scratch;
      case ReaderStatusBarItem::StablePageNumber:
        if (!content.showProgress || content.stablePageCount <= 0 || content.stablePage <= 0) return nullptr;
        snprintf(scratch, len, "%d/%d", content.stablePage, content.stablePageCount);
        return scratch;
      case ReaderStatusBarItem::BookProgressPercentage:
        if (!content.showProgress) return nullptr;
        formatPercentText(scratch, len, content.bookProgress, config.percentageFormat);
        return scratch;
      case ReaderStatusBarItem::ChapterProgressPercentage:
        if (!content.showProgress || (content.chapterProgress < 0 && content.chapterPageCount <= 0)) return nullptr;
        formatPercentText(scratch, len, chapterProgress, config.percentageFormat);
        return scratch;
      case ReaderStatusBarItem::ReadingSpeed:
        if (content.wordsPerMinute == 0) return nullptr;
        snprintf(scratch, len, "%lu %s", static_cast<unsigned long>(content.wordsPerMinute), tr(STR_WPM));
        return scratch;
      case ReaderStatusBarItem::TitleBook:
        return content.bookTitle;
      case ReaderStatusBarItem::TitleChapter:
        return content.chapterTitle;
      default:
        return nullptr;
    }
  };
  const auto measureItem = [&](const ReaderStatusBarItem item, const int maxWidth) {
    if (item == ReaderStatusBarItem::Battery && batteryIcon) {
      int width = inkBattery.w;
      if (batteryPercent) {
        char percent[8];
        snprintf(percent, sizeof(percent), "%u%%", static_cast<unsigned>(batteryPercentage));
        width += batteryPercentSpacing + renderer.getTextWidth(fontId, percent);
      }
      return width;
    }
    char scratch[48];
    const char* value = itemText(item, scratch, sizeof(scratch));
    return value && value[0] ? std::min(maxWidth, renderer.getTextWidth(fontId, value)) : 0;
  };
  const auto drawItem = [&](const ReaderStatusBarItem item, const int x, const int allowedWidth,
                            const bool alignRight) {
    if (item == ReaderStatusBarItem::Battery && batteryIcon) {
      if (allowedWidth < inkBattery.w) return;
      char percent[8];
      snprintf(percent, sizeof(percent), "%u%%", static_cast<unsigned>(batteryPercentage));
      const int percentW = renderer.getTextWidth(fontId, percent);
      const bool showPercent = batteryPercent && allowedWidth >= inkBattery.w + batteryPercentSpacing + percentW;
#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
      if (showPercent && !content.previewClock)
        BatteryDiagnosticLog::noteDisplayPercent(batteryPercentage, textY + renderer.getLineHeight(fontId));
#endif
      // Top right: the percentage, then the icon at the edge; elsewhere the icon, then the percentage.
      if (top && alignRight) {
        const int iconX = x + allowedWidth - inkBattery.w;
        drawInkBattery(renderer, inkBattery, iconX, textY, batteryPercentage, foregroundBlack);
        if (showPercent) {
          renderer.drawText(fontId, iconX - batteryPercentSpacing - percentW, textY, percent, foregroundBlack);
        }
      } else {
        drawInkBattery(renderer, inkBattery, x, textY, batteryPercentage, foregroundBlack);
        if (showPercent) {
          renderer.drawText(fontId, x + inkBattery.w + batteryPercentSpacing, textY, percent, foregroundBlack);
        }
      }
      return;
    }
    char scratch[48];
    const char* value = itemText(item, scratch, sizeof(scratch));
    if (!value || !value[0] || allowedWidth <= 0) return;
    std::string clipped;
    int width = renderer.getTextWidth(fontId, value);
    if (width > allowedWidth) {
      clipped = renderer.truncatedText(fontId, value, allowedWidth);
      value = clipped.c_str();
      width = renderer.getTextWidth(fontId, value);
    }
    renderer.drawText(fontId, x + (alignRight ? allowedWidth - width : 0), textY, value, foregroundBlack);
#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
    if (item == ReaderStatusBarItem::Battery && clipped.empty() && !content.previewClock)
      BatteryDiagnosticLog::noteDisplayPercent(batteryPercentage, textY + renderer.getLineHeight(fontId));
#endif
  };

  constexpr int itemGap = 8;
  int leftEdge =
      top ? std::max(marginLeft, StatusBarMetrics::sideInset) : marginLeft + metrics.statusBarHorizontalMargin + 1;
  int rightEdge = screenWidth - (top ? std::max(marginRight, StatusBarMetrics::sideInset)
                                     : marginRight + metrics.statusBarHorizontalMargin);
  if (content.horizontalBounds) {
    // A header can be narrower than the screen because of button-hint gutters.
    leftEdge = std::max(leftEdge, content.horizontalBounds->x + StatusBarMetrics::sideInset);
    rightEdge = std::min(rightEdge,
                         content.horizontalBounds->x + content.horizontalBounds->width - StatusBarMetrics::sideInset);
  }
  const int available = std::max(0, rightEdge - leftEdge);

  if (config.centered) {
    // One centered group in slot order; the bottom bar's auto-turn label still replaces the center item.
    std::array<ReaderStatusBarItem, ReaderStatusBarConfig::SLOT_COUNT> items = config.slots;
    if (!top && content.autoTurnLabel) items[ReaderStatusBarConfig::CENTER] = ReaderStatusBarItem::TitleChapter;
    std::array<int, ReaderStatusBarConfig::SLOT_COUNT> itemWidths{};
    for (unsigned i = 0; i < itemWidths.size(); ++i) itemWidths[i] = measureItem(items[i], available);
    const char* glyph = readerStatusBarSeparatorGlyph(config.separator);
    const int groupCenterX =
        content.horizontalBounds ? content.horizontalBounds->x + content.horizontalBounds->width / 2 : screenWidth / 2;
    const int separatorWidth = renderer.getTextWidth(fontId, glyph);
    auto group = layoutCenteredReaderStatusBarItems(leftEdge, rightEdge, groupCenterX, itemWidths, separatorWidth,
                                                    bookmarkReserve);
    // Ellipsized text ends short of its trimmed slot; lay out again on the drawn widths so no gap is left.
    bool trimmed = false;
    for (unsigned i = 0; i < items.size(); ++i) {
      if (group.widths[i] <= 0 || group.widths[i] >= itemWidths[i]) continue;
      if (items[i] == ReaderStatusBarItem::Battery && batteryIcon) {
        // A squeezed battery drops its percentage, or disappears, so no separator sits beside a gap.
        itemWidths[i] = group.widths[i] >= inkBattery.w ? inkBattery.w : 0;
        trimmed = true;
        continue;
      }
      char scratch[48];
      const char* value = itemText(items[i], scratch, sizeof(scratch));
      if (!value || !value[0]) continue;
      // +1 because truncatedText keeps only candidates strictly narrower than the limit, so drawItem
      // reproduces this same string instead of dropping another character.
      itemWidths[i] = renderer.getTextWidth(fontId, renderer.truncatedText(fontId, value, group.widths[i]).c_str()) + 1;
      trimmed = true;
    }
    if (trimmed) {
      group = layoutCenteredReaderStatusBarItems(leftEdge, rightEdge, groupCenterX, itemWidths, separatorWidth,
                                                 bookmarkReserve);
    }
    for (unsigned i = 0; i < items.size(); ++i) {
      if (group.widths[i] > 0) drawItem(items[i], group.x[i], group.widths[i], false);
    }
    for (int i = 0; i < group.separatorCount; ++i) {
      renderer.drawText(fontId, group.separatorX[i], textY, glyph, foregroundBlack);
    }
    return;
  }

  std::array<int, ReaderStatusBarConfig::SLOT_COUNT> widths{};
  for (unsigned i = ReaderStatusBarConfig::LEFT_FIRST; i <= ReaderStatusBarConfig::LEFT_THIRD; ++i) {
    widths[i] = measureItem(config.slots[i], available);
  }
  for (unsigned i = ReaderStatusBarConfig::RIGHT_FIRST; i <= ReaderStatusBarConfig::RIGHT_THIRD; ++i) {
    widths[i] = measureItem(config.slots[i], available);
  }
  fitReaderStatusBarSideWidths(widths, available, bookmarkReserve, itemGap);
  const auto placement = layoutReaderStatusBarItems(leftEdge, rightEdge, widths, bookmarkReserve, itemGap);
  for (unsigned i = ReaderStatusBarConfig::LEFT_FIRST; i <= ReaderStatusBarConfig::LEFT_THIRD; ++i) {
    if (widths[i] > 0) drawItem(config.slots[i], placement.x[i], widths[i], false);
  }
  for (unsigned i = ReaderStatusBarConfig::RIGHT_FIRST; i <= ReaderStatusBarConfig::RIGHT_THIRD; ++i) {
    if (widths[i] > 0) drawItem(config.slots[i], placement.x[i], widths[i], true);
  }

  const int centerWidth = placement.centerRight - placement.centerLeft;
  const auto centerItem =
      !top && content.autoTurnLabel ? ReaderStatusBarItem::TitleChapter : config.slots[ReaderStatusBarConfig::CENTER];
  if (centerWidth > 0) {
    const int width = measureItem(centerItem, centerWidth);
    if (width > 0) {
      const int centerX = content.horizontalBounds
                              ? content.horizontalBounds->x + (content.horizontalBounds->width - width) / 2
                              : (screenWidth - width) / 2;
      const int centeredX = std::clamp(centerX, placement.centerLeft, placement.centerRight - width);
      drawItem(centerItem, centeredX, width, false);
    }
  }
}

void BaseTheme::drawTextField(const GfxRenderer& renderer, Rect rect, const int textWidth, bool cursorMode,
                              int contentStartX, int contentWidth) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int lineHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineY = rect.y + rect.height + lineHeight + metrics.verticalSpacing;
  const int thickness = cursorMode ? metrics.textFieldCursorThickness : metrics.textFieldNormalThickness;
  if (contentWidth > 0) {
    renderer.drawLine(rect.x + contentStartX, lineY,
                      rect.x + contentStartX + contentWidth + metrics.textFieldLineEndOffset, lineY, thickness, true);
  } else {
    const int lineW = textWidth + metrics.textFieldHorizontalPadding * 2;
    const int lineStart = rect.x + (rect.width - lineW) / 2;
    renderer.drawLine(lineStart, lineY, lineStart + lineW + metrics.textFieldLineEndOffset, lineY, thickness, true);
  }
}

