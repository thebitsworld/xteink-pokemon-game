#include "BookStatsView.h"

#include <FreeInkUICore.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>

#include <algorithm>
#include <array>
#include <cstdio>

#include "MappedInputManager.h"
#include "components/CompactHeader.h"
#include "components/TouchActionButtons.h"
#include "components/TouchHeaderBackButton.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"
#include "components/icons/listIcons.h"
#include "components/icons/syncIcons.h"
#include "fontIds.h"

namespace {
constexpr int kStatsButtonHintTopGap = 10;
constexpr int kStandaloneNoRtcMaxTopCardHeightDivisor = 2;
constexpr int kStandaloneNoRtcMaxVerticalOffset = 32;
constexpr int kPerBookRtcTopCardMaxExtra = 84;
// BookStatsActivity draws page dots just above the button hints, inside the last card's bottom edge.
constexpr int kPageIndicatorClearance = 14;

struct StatsLayout {
  int headerHeight;
  int headerDrawHeight;
  int topGap;
  int cardGap;
  int topCardTitleH;
  int topCardH;
  int globalCardH;
  int sectionTitleH;
  int sectionTitleFontId;
  int chartLabelFontId;
  int chartLabelW;
  int barH;
  int barGap;
  int chartTopPadding;
  int chartBottomPadding;
};

constexpr StatsLayout kDefaultLayout = {
    .headerHeight = 78,
    .headerDrawHeight = 67,
    .topGap = 8,
    .cardGap = 26,
    .topCardTitleH = 36,
    .topCardH = 214,
    .globalCardH = 154,
    .sectionTitleH = 34,
    .sectionTitleFontId = UI_10_FONT_ID,
    .chartLabelFontId = UI_10_FONT_ID,
    .chartLabelW = 88,
    .barH = 22,
    .barGap = 12,
    .chartTopPadding = 14,
    .chartBottomPadding = 14,
};

constexpr StatsLayout kCompactLayout = {
    .headerHeight = 67,
    .headerDrawHeight = 67,
    .topGap = 6,
    .cardGap = 8,
    .topCardTitleH = 30,
    .topCardH = 156,
    .globalCardH = 110,
    .sectionTitleH = 30,
    .sectionTitleFontId = UI_10_FONT_ID,
    .chartLabelFontId = SMALL_FONT_ID,
    .chartLabelW = 78,
    .barH = 16,
    .barGap = 8,
    .chartTopPadding = 8,
    .chartBottomPadding = 8,
};

constexpr std::array<StrId, READING_TIME_BUCKET_COUNT> TIME_BUCKET_LABELS = {
    StrId::STR_STATS_MORNING, StrId::STR_STATS_AFTERNOON, StrId::STR_STATS_EVENING, StrId::STR_STATS_NIGHT};
constexpr std::array<StrId, READING_DAY_OF_WEEK_COUNT> DAY_LABELS = {
    StrId::STR_STATS_MON, StrId::STR_STATS_TUE, StrId::STR_STATS_WED, StrId::STR_STATS_THU,
    StrId::STR_STATS_FRI, StrId::STR_STATS_SAT, StrId::STR_STATS_SUN};

const char* dayCountText(const uint16_t days) { return days == 1 ? tr(STR_STATS_DAY) : tr(STR_STATS_DAYS); }

int sectionCardHeight(const StatsLayout& layout, const int rowCount) {
  if (rowCount <= 0) {
    return layout.sectionTitleH + layout.chartTopPadding + layout.chartBottomPadding;
  }
  const int rowStride = layout.barH + layout.barGap;
  return layout.sectionTitleH + layout.chartTopPadding + layout.chartBottomPadding + layout.barH +
         (rowCount - 1) * rowStride;
}

bool shouldShowRtcBasedStats() { return halClock.isAvailable(); }

int noRtcCardBaseHeight(const StatsLayout& layout) { return layout.globalCardH; }

int statsHeaderHeight(const ThemeMetrics& metrics, const StatsLayout& layout, const MappedInputManager* mappedInput) {
  // xteink-pokemon: drawStatsHeader() draws CompactHeader's full height on button readers too; the smaller layout
  // height put the first card under the title (X3 "This Device").
  (void)layout;
  (void)mappedInput;
  return CompactHeader::height(metrics);
}

int statsContentHeight(const StatsLayout& layout, const int headerHeight, const bool globalPage,
                       const bool showRtcStats) {
  const int topCardH = globalPage ? layout.globalCardH : layout.topCardH;
  if (!showRtcStats) {
    return headerHeight + layout.topGap + topCardH;
  }
  const int timeOfDayH = sectionCardHeight(layout, static_cast<int>(TIME_BUCKET_LABELS.size()));
  const int dayOfWeekH = sectionCardHeight(layout, static_cast<int>(DAY_LABELS.size()));
  return headerHeight + layout.topGap + topCardH + layout.cardGap + timeOfDayH + layout.cardGap + dayOfWeekH;
}

int noRtcCombinedContentHeight(const StatsLayout& layout, const int headerHeight, const bool showAllDevicesStats) {
  const int cardBaseH = noRtcCardBaseHeight(layout);
  return headerHeight + layout.topGap + cardBaseH + layout.cardGap + layout.globalCardH +
         (showAllDevicesStats ? layout.cardGap + layout.globalCardH : 0);
}

bool statsLandscape(const GfxRenderer& renderer) {
  const auto orientation = renderer.getOrientation();
  return orientation == GfxRenderer::LandscapeClockwise || orientation == GfxRenderer::LandscapeCounterClockwise;
}

Rect statsSafeArea(const GfxRenderer& renderer, const bool showButtonHints) {
  return UITheme::getInstance().getScreenSafeArea(
      renderer, showButtonHints && UITheme::getButtonHintsReserve(renderer) > 0, false);
}

int statsAvailableHeight(const GfxRenderer& renderer, const bool showButtonHints) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  return statsSafeArea(renderer, showButtonHints).height - metrics.topPadding - metrics.verticalSpacing -
         (showButtonHints && UITheme::getButtonHintsReserve(renderer) > 0 ? kStatsButtonHintTopGap : 0);
}

void drawStatsHeader(GfxRenderer& renderer, const MappedInputManager* mappedInput, const char* title,
                     const bool showButtonHints, const bool showDate = false, const bool showSyncAction = false) {
  if (mappedInput && mappedInput->hasTouchHardware()) {
    TouchHeaderBackButton::drawCompact(renderer, title, false, showDate, TouchHeaderBackButton::TITLE_VERTICAL_OFFSET,
                                       showSyncAction ? TouchHeaderBackButton::TRAILING_ACTION_RESERVE : 0);
    if (showSyncAction) {
      // Touch has no Confirm hint, so Sync Reading Stats sits opposite the back button.
      const Rect header = TouchHeaderBackButton::compactHeaderRect(renderer);
      TouchHeaderBackButton::drawTrailingIcon(renderer, header, icon_cloud_upload_32);
      TouchRegistry::getInstance().add(TouchHeaderBackButton::trailingTouchRect(header), BookStatsTouchTarget::SyncAll,
                                       TouchRegistry::Item);
    }
  } else {
    const auto safe = statsSafeArea(renderer, showButtonHints);
    const auto& metrics = UITheme::getInstance().getMetrics();
    const Rect header = UITheme::getHeaderRect(renderer, CompactHeader::height(metrics), safe);
    CompactHeader::drawTitle(renderer, title, showDate, &header);
  }
}

StatsLayout measuredStatsLayout(const GfxRenderer& renderer, StatsLayout layout, const bool showRtcStats) {
  // Chart rows must reserve the text lane, not just the thinner bar bitmap.
  layout.barH = std::max(layout.barH, renderer.getLineHeight(layout.chartLabelFontId));
  const int cellH = renderer.getLineHeight(UI_12_FONT_ID) + 4 + renderer.getLineHeight(SMALL_FONT_ID);
  layout.globalCardH = std::max(layout.globalCardH, layout.topCardTitleH + cellH * 2);
  layout.topCardH = std::max(layout.topCardH, layout.topCardTitleH + cellH * (showRtcStats ? 3 : 2));
  if (statsLandscape(renderer)) {
    layout.sectionTitleFontId = SMALL_FONT_ID;
    layout.sectionTitleH = renderer.getLineHeight(SMALL_FONT_ID) + 4;
    layout.chartLabelFontId = SMALL_FONT_ID;
    layout.barH = renderer.getLineHeight(SMALL_FONT_ID);
    layout.barGap = 0;
    layout.chartTopPadding = layout.chartBottomPadding = 4;
  }
  return layout;
}

int perBookRtcTopCardHeight(const StatsLayout& layout, const int extraHeight) {
  return layout.topCardH + std::min(extraHeight, kPerBookRtcTopCardMaxExtra);
}

int globalRtcCardHeightForPerBookRowSpacing(const StatsLayout& layout, const int perBookExtraHeight) {
  constexpr int perBookDataRowCount = 3;
  constexpr int globalDataRowCount = 2;
  const int perBookDataRowH =
      (perBookRtcTopCardHeight(layout, perBookExtraHeight) - layout.topCardTitleH) / perBookDataRowCount;
  return std::max(layout.globalCardH, layout.topCardTitleH + perBookDataRowH * globalDataRowCount);
}

// Tightens the top card's rows so the page dots clear the last card. Returns the total height reserved;
// anything the top card cannot give up comes out of the chart cards instead.
int pageIndicatorClearance(int& extraTopCardHeight, const bool showPageIndicators) {
  if (!showPageIndicators) return 0;
  extraTopCardHeight -= std::min(extraTopCardHeight, kPageIndicatorClearance);
  return kPageIndicatorClearance;
}

StatsLayout getStatsLayout(const GfxRenderer& renderer, const MappedInputManager* mappedInput, const bool globalPage,
                           const bool showButtonHints, const bool showRtcStats) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int availableHeight = statsAvailableHeight(renderer, showButtonHints);
  const auto defaultLayout = measuredStatsLayout(renderer, kDefaultLayout, showRtcStats);
  const auto compactLayout = measuredStatsLayout(renderer, kCompactLayout, showRtcStats);
  if (statsLandscape(renderer)) return compactLayout;
  const int defaultHeaderHeight = statsHeaderHeight(metrics, defaultLayout, mappedInput);
  const bool defaultFitsCurrentPage =
      statsContentHeight(defaultLayout, defaultHeaderHeight, globalPage, showRtcStats) <= availableHeight;
  const bool defaultMatchesPerBookCharts =
      !globalPage || !showRtcStats ||
      statsContentHeight(defaultLayout, defaultHeaderHeight, false, showRtcStats) <= availableHeight;
  if (defaultFitsCurrentPage && defaultMatchesPerBookCharts) {
    return defaultLayout;
  }
  // xteink-pokemon: when even the compact charts do not fit (the X3 with its key hints), the gaps between bars and
  // the chart padding give way, so the last weekday row and the page dots stay above the key hints.
  auto layout = compactLayout;
  if (showRtcStats) {
    const int over = statsContentHeight(layout, statsHeaderHeight(metrics, layout, mappedInput), globalPage, true) +
                     (showButtonHints ? kPageIndicatorClearance : 0) - availableHeight;
    if (over > 0) {
      const int gaps = static_cast<int>(TIME_BUCKET_LABELS.size() + DAY_LABELS.size()) - 2;
      const int gapCut = std::min(layout.barGap - 2, (over + gaps - 1) / gaps);
      layout.barGap -= gapCut;
      const int paddingCut = std::min(layout.chartTopPadding - 2, (std::max(0, over - gapCut * gaps) + 3) / 4);
      layout.chartTopPadding -= paddingCut;
      layout.chartBottomPadding -= paddingCut;
    }
  }
  return layout;
}

StatsLayout getNoRtcCombinedLayout(const GfxRenderer& renderer, const MappedInputManager* mappedInput,
                                   const bool showButtonHints, const bool showAllDevicesStats) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int availableHeight = statsAvailableHeight(renderer, showButtonHints);
  const auto defaultLayout = measuredStatsLayout(renderer, kDefaultLayout, false);
  const auto compactLayout = measuredStatsLayout(renderer, kCompactLayout, false);
  if (statsLandscape(renderer)) return compactLayout;
  if (noRtcCombinedContentHeight(defaultLayout, statsHeaderHeight(metrics, defaultLayout, mappedInput),
                                 showAllDevicesStats) <= availableHeight) {
    return defaultLayout;
  }
  return compactLayout;
}

bool fallbackEstimatedTimeLeft(const BookReadingStats& stats, const float progressPercent, uint32_t& seconds) {
  seconds = 0;
  if (progressPercent <= 0.0f || progressPercent >= 100.0f || stats.totalReadingSeconds < 120) {
    return false;
  }

  const float progress = progressPercent / 100.0f;
  const float estimate = (static_cast<float>(stats.totalReadingSeconds) * (1.0f - progress)) / progress;
  if (estimate <= 0.0f) {
    return false;
  }
  seconds = static_cast<uint32_t>(estimate + 0.5f);
  return seconds > 0;
}

bool cachedEstimatedTimeLeft(const BookReadingStats& stats, uint32_t& seconds) {
  seconds = stats.estimatedTimeLeftSeconds;
  return seconds > 0;
}

bool estimateFinishDateFromDailyPace(const BookReadingStats& stats, const ReadingStatsDateTime& today,
                                     const uint32_t estimatedReadingSeconds, const float progressPercent,
                                     ReadingStatsDate& outDate) {
  outDate = {};
  const uint32_t readSeconds =
      readingSecondsBehindProgress(stats.totalReadingSeconds, estimatedReadingSeconds, progressPercent);
  if (!today.isValid() || !stats.startDate.isValid() || estimatedReadingSeconds == 0 || readSeconds == 0) {
    return false;
  }

  const uint16_t elapsedDays = readingSpanDaysElapsed(stats.startDate, today.date);
  const uint16_t readingDays = std::max<uint16_t>(1, elapsedDays);

  // Convert remaining reading time into calendar time using the book's average reading seconds per calendar day.
  const uint64_t estimatedCalendarSeconds =
      (static_cast<uint64_t>(estimatedReadingSeconds) * static_cast<uint64_t>(readingDays) * 86400ULL +
       static_cast<uint64_t>(readSeconds) / 2ULL) /
      static_cast<uint64_t>(readSeconds);
  if (estimatedCalendarSeconds == 0) {
    return false;
  }

  ReadingStatsDateTime estimatedFinish = today;
  addSecondsToReadingStatsDateTime(estimatedFinish,
                                   static_cast<uint32_t>(std::min<uint64_t>(estimatedCalendarSeconds, UINT32_MAX)));
  outDate = estimatedFinish.date;
  return outDate.isValid();
}

float pagesPerMinute(const uint32_t totalPagesTurned, const uint32_t totalReadingSeconds) {
  if (totalReadingSeconds <= 60) {
    return 0.0f;
  }
  return static_cast<float>(totalPagesTurned) * 60.0f / static_cast<float>(totalReadingSeconds);
}

void drawCenteredLabel(const GfxRenderer& renderer, const int fontId, const int x, const int w, const int y,
                       const char* text, const bool bold = false) {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const auto visible = renderer.truncatedText(fontId, text, std::max(1, w - 8), style);
  const int textWidth = renderer.getTextWidth(fontId, visible.c_str(), style);
  renderer.drawText(fontId, x + (w - textWidth) / 2, y, visible.c_str(), true, style);
}

void drawStatCell(const GfxRenderer& renderer, const int x, const int w, const int y, const int h, const char* value,
                  const char* label) {
  const int valueLineH = renderer.getLineHeight(UI_12_FONT_ID);
  const int labelLineH = renderer.getLineHeight(SMALL_FONT_ID);
  const int totalTextH = valueLineH + 4 + labelLineH;
  const int textY = y + (h - totalTextH) / 2;
  drawCenteredLabel(renderer, UI_12_FONT_ID, x, w, textY, value, true);
  drawCenteredLabel(renderer, SMALL_FONT_ID, x, w, textY + valueLineH + 4, label);
}

void drawSectionCard(const GfxRenderer& renderer, const int x, const int y, const int w, const int h, const char* title,
                     const StatsLayout& layout) {
  renderer.drawRect(x, y, w, h);
  renderer.drawLine(x, y + layout.sectionTitleH, x + w, y + layout.sectionTitleH);
  drawCenteredLabel(renderer, layout.sectionTitleFontId, x, w,
                    y + (layout.sectionTitleH - renderer.getLineHeight(layout.sectionTitleFontId)) / 2, title, true);
}

template <size_t N>
void drawHorizontalBars(GfxRenderer& renderer, const int x, const int y, const int w, const int h,
                        const std::array<uint32_t, N>& values, const std::array<StrId, N>& labels,
                        const StatsLayout& layout) {
  constexpr int labelLeftPadding = 10;
  constexpr int labelRightPadding = 18;
  constexpr int barLeftGap = 8;
  constexpr int rightPadding = 18;
  const uint32_t maxValue = *std::max_element(values.begin(), values.end());
  const int labelLineH = renderer.getLineHeight(layout.chartLabelFontId);
  const int rowContentH = std::max(labelLineH, layout.barH);
  const int baseContentH = layout.sectionTitleH + layout.chartTopPadding + layout.chartBottomPadding + rowContentH +
                           (static_cast<int>(N) - 1) * (rowContentH + layout.barGap);
  const int extraHeight = std::max(0, h - baseContentH);
  const int spacingSlotCount = static_cast<int>(N) + 1;
  const int extraPerSlot = spacingSlotCount > 0 ? extraHeight / spacingSlotCount : 0;
  const int extraRemainder = spacingSlotCount > 0 ? extraHeight % spacingSlotCount : 0;
  const int topPadding = layout.chartTopPadding + extraPerSlot + (extraRemainder > 0 ? 1 : 0);
  const int rowGap = layout.barGap + extraPerSlot;
  const int contentTop = y + layout.sectionTitleH + topPadding;
  const int rowStride = rowContentH + rowGap;
  int maxLabelW = 0;
  for (size_t i = 0; i < N; ++i) {
    maxLabelW = std::max(maxLabelW, renderer.getTextWidth(layout.chartLabelFontId, I18N.get(labels[i])));
  }
  const int labelColumnW = std::max(layout.chartLabelW, labelLeftPadding + maxLabelW + labelRightPadding);
  const int barX = x + labelColumnW + barLeftGap;
  const int barW = std::max(0, w - labelColumnW - barLeftGap - rightPadding);
  for (size_t i = 0; i < N; ++i) {
    const int rowTop = contentTop + static_cast<int>(i) * rowStride;
    const int labelY = rowTop + (rowContentH - labelLineH) / 2;
    const int barY = rowTop + (rowContentH - layout.barH) / 2;
    renderer.drawText(layout.chartLabelFontId, x + labelLeftPadding, labelY, I18N.get(labels[i]));
    if (maxValue > 0 && values[i] > 0) {
      const int fillW = std::max(2, static_cast<int>((static_cast<uint64_t>(barW) * values[i]) / maxValue));
      renderer.fillRect(barX, barY, fillW, layout.barH, true);
    }
  }
}

void drawPerBookStatsCard(GfxRenderer& renderer, const int x, const int y, const int w, const int h,
                          const std::string& bookTitle, const BookReadingStats& stats, const float progressPercent,
                          const bool hasEstimatedTimeLeft, const uint32_t estimatedTimeLeftSeconds,
                          const StatsLayout& layout, const uint32_t wordsPerMinute) {
  renderer.drawRect(x, y, w, h);
  renderer.drawLine(x, y + layout.topCardTitleH, x + w, y + layout.topCardTitleH);
  const std::string visibleTitle =
      renderer.truncatedText(renderer.filenameFontId(UI_10_FONT_ID), bookTitle.c_str(), w - 20, EpdFontFamily::BOLD);
  drawCenteredLabel(renderer, renderer.filenameFontId(UI_10_FONT_ID), x, w,
                    y + (layout.topCardTitleH - renderer.getLineHeight(UI_10_FONT_ID)) / 2, visibleTitle.c_str(), true);

  const bool showRtcStats = shouldShowRtcBasedStats();
  const int thirdW = w / 3;
  const int halfW = w / 2;
  const int rowCount = showRtcStats ? 3 : 2;
  const int rowH = (h - layout.topCardTitleH) / rowCount;
  char buf[40];

  snprintf(buf, sizeof(buf), "%u", static_cast<unsigned>(stats.sessionCount));
  drawStatCell(renderer, x, thirdW, y + layout.topCardTitleH, rowH, buf, tr(STR_STATS_SESSIONS_LBL));

  BookReadingStats::formatDuration(stats.totalReadingSeconds, buf, sizeof(buf));
  drawStatCell(renderer, x + thirdW, thirdW, y + layout.topCardTitleH, rowH, buf, tr(STR_STATS_TIME_LBL));

  if (progressPercent >= 0.0f) {
    snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(progressPercent + 0.5f));
  } else {
    snprintf(buf, sizeof(buf), "-");
  }
  drawStatCell(renderer, x + thirdW * 2, thirdW, y + layout.topCardTitleH, rowH, buf, tr(STR_STATS_PROGRESS_LBL));

  const char* const labels[4] = {tr(STR_STATS_AVG_SESSION_LBL), tr(STR_TIME_LEFT), tr(STR_STATS_PAGES_PER_MIN),
                                 tr(STR_WORDS_PER_MIN)};
  char values[4][sizeof(buf)] = {};
  const uint32_t avgSecs = stats.sessionCount > 0 ? stats.totalReadingSeconds / stats.sessionCount : 0;
  BookReadingStats::formatDuration(avgSecs, values[0], sizeof(values[0]));

  uint32_t fallbackEstimateSeconds = 0;
  uint32_t cachedEstimateSeconds = 0;
  const bool hasCachedEstimate = cachedEstimatedTimeLeft(stats, cachedEstimateSeconds);
  const bool hasFallbackEstimate = fallbackEstimatedTimeLeft(stats, progressPercent, fallbackEstimateSeconds);
  if (!stats.isCompleted && (hasEstimatedTimeLeft || hasCachedEstimate || hasFallbackEstimate)) {
    formatCompactReadingDuration(hasEstimatedTimeLeft ? estimatedTimeLeftSeconds
                                 : hasCachedEstimate  ? cachedEstimateSeconds
                                                      : fallbackEstimateSeconds,
                                 values[1], sizeof(values[1]));
  } else {
    snprintf(values[1], sizeof(values[1]), "-");
  }
  snprintf(values[2], sizeof(values[2]), "%.1f", pagesPerMinute(stats.totalPagesTurned, stats.totalReadingSeconds));
  snprintf(values[3], sizeof(values[3]), "%lu", static_cast<unsigned long>(wordsPerMinute));

  // Three equal cells; with a measured reading speed four, each as wide as its text needs. Where four do not fit, the
  // speed takes the place of the pages a minute.
  const int row2Y = y + layout.topCardTitleH + rowH;
  int textW[4];
  int slack = w;
  for (int i = 0; i < 4; ++i) {
    textW[i] = std::max(renderer.getTextWidth(SMALL_FONT_ID, labels[i]),
                        renderer.getTextWidth(UI_12_FONT_ID, values[i], EpdFontFamily::BOLD));
    slack -= textW[i];
  }
  constexpr int kMinCellSlack = 10;
  if (wordsPerMinute > 0 && slack >= 4 * kMinCellSlack) {
    int cellX = x;
    for (int i = 0; i < 4; ++i) {
      const int cellW = textW[i] + slack / 4;
      drawStatCell(renderer, cellX, cellW, row2Y, rowH, values[i], labels[i]);
      cellX += cellW;
    }
  } else {
    for (int i = 0; i < 3; ++i) {
      const int item = i == 2 && wordsPerMinute > 0 ? 3 : i;
      drawStatCell(renderer, x + thirdW * i, thirdW, row2Y, rowH, values[item], labels[item]);
    }
  }

  if (!showRtcStats) {
    return;
  }

  ReadingStatsDateTime today;
  const bool hasToday = getCurrentLocalReadingStatsDateTime(today);
  const ReadingStatsDate endDate = stats.isCompleted && stats.finishedDate.isValid()
                                       ? stats.finishedDate
                                       : (hasToday ? today.date : ReadingStatsDate{});
  const bool hasDaySpan = stats.startDate.isValid() && endDate.isValid();
  const uint16_t daysReading = hasDaySpan ? readingSpanDaysElapsed(stats.startDate, endDate) : 0;
  if (hasDaySpan) {
    snprintf(buf, sizeof(buf), "%u %s", static_cast<unsigned>(daysReading), dayCountText(daysReading));
  } else {
    snprintf(buf, sizeof(buf), "-");
  }
  char startedLabel[32];
  char dateBuf[24];
  formatReadingStatsShortDate(stats.startDate, dateBuf, sizeof(dateBuf));
  snprintf(startedLabel, sizeof(startedLabel), "%s %s", tr(STR_STATS_STARTED), dateBuf);
  const int startedY = y + layout.topCardTitleH + rowH * 2;
  TouchRegistry::getInstance().add(Rect(x, startedY, halfW, rowH), BookStatsTouchTarget::StartedDaysStat,
                                   TouchRegistry::Item);
  drawStatCell(renderer, x, halfW, startedY, rowH, buf, startedLabel);

  ReadingStatsDate finishDisplayDate;
  bool finished = stats.isCompleted;
  if (finished) {
    finishDisplayDate = stats.finishedDate;
  } else if (hasToday && (hasEstimatedTimeLeft || hasCachedEstimate || hasFallbackEstimate)) {
    const uint32_t remainingReadingSeconds = hasEstimatedTimeLeft ? estimatedTimeLeftSeconds
                                             : hasCachedEstimate  ? cachedEstimateSeconds
                                                                  : fallbackEstimateSeconds;
    if (!estimateFinishDateFromDailyPace(stats, today, remainingReadingSeconds, progressPercent, finishDisplayDate)) {
      ReadingStatsDateTime estimatedFinish = today;
      addSecondsToReadingStatsDateTime(estimatedFinish, remainingReadingSeconds);
      finishDisplayDate = estimatedFinish.date;
    }
  }
  formatReadingStatsShortDate(finishDisplayDate, buf, sizeof(buf));
  drawStatCell(renderer, x + halfW, halfW, y + layout.topCardTitleH + rowH * 2, rowH, buf,
               finished ? tr(STR_STATS_FINISHED_DATE) : tr(STR_STATS_EST_FINISH_DATE));
}

// A day with no reading is a real zero, not "< 1 min".
void formatDailyDuration(const uint32_t seconds, char* buf, const size_t len) {
  if (seconds == 0) {
    snprintf(buf, len, tr(STR_DURATION_MINUTES), 0UL);
    return;
  }
  BookReadingStats::formatDuration(seconds, buf, len);
}

void drawGlobalStatsCard(GfxRenderer& renderer, const int x, const int y, const int w, const int h, const char* title,
                         const GlobalReadingStats& stats, const StatsLayout& layout,
                         const DailyReadingStats::Summary* daily = nullptr) {
  renderer.drawRect(x, y, w, h);
  renderer.drawLine(x, y + layout.topCardTitleH, x + w, y + layout.topCardTitleH);
  const bool showRtcStats = shouldShowRtcBasedStats();
  drawCenteredLabel(renderer, UI_10_FONT_ID, x, w,
                    y + (layout.topCardTitleH - renderer.getLineHeight(UI_10_FONT_ID)) / 2, title, true);

  const int thirdW = w / 3;
  const int halfW = w / 2;
  const bool showDailyRow = showRtcStats && daily != nullptr;
  const int rowH = (h - layout.topCardTitleH) / (showDailyRow ? 3 : 2);
  char buf[40];

  snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(stats.totalSessions));
  drawStatCell(renderer, x, thirdW, y + layout.topCardTitleH, rowH, buf, tr(STR_STATS_SESSIONS_LBL));

  BookReadingStats::formatDuration(stats.totalReadingSeconds, buf, sizeof(buf));
  drawStatCell(renderer, x + thirdW, thirdW, y + layout.topCardTitleH, rowH, buf, tr(STR_STATS_TIME_LBL));

  snprintf(buf, sizeof(buf), "%.1f", pagesPerMinute(stats.totalPagesTurned, stats.totalReadingSeconds));
  drawStatCell(renderer, x + thirdW * 2, thirdW, y + layout.topCardTitleH, rowH, buf, tr(STR_STATS_PAGES_PER_MIN));

  const uint32_t avgSecs = stats.totalSessions > 0 ? stats.totalReadingSeconds / stats.totalSessions : 0;
  BookReadingStats::formatDuration(avgSecs, buf, sizeof(buf));
  if (showRtcStats) {
    drawStatCell(renderer, x, thirdW, y + layout.topCardTitleH + rowH, rowH, buf, tr(STR_STATS_AVG_SESSION_LBL));
  } else {
    drawStatCell(renderer, x, halfW, y + layout.topCardTitleH + rowH, rowH, buf, tr(STR_STATS_AVG_SESSION_LBL));
  }

  if (showRtcStats) {
    ReadingStatsDateTime today;
    const bool hasToday = getCurrentLocalReadingStatsDateTime(today);
    const uint16_t currentStreak = hasToday ? stats.currentReadingStreak(&today.date) : 0;
    if (currentStreak > 0) {
      snprintf(buf, sizeof(buf), "%u %s", static_cast<unsigned>(currentStreak), dayCountText(currentStreak));
    } else {
      snprintf(buf, sizeof(buf), "-");
    }
    drawStatCell(renderer, x + thirdW, thirdW, y + layout.topCardTitleH + rowH, rowH, buf,
                 tr(STR_STATS_READING_STREAK_LBL));
  }

  if (stats.completedBooks > 0) {
    snprintf(buf, sizeof(buf), "%lu", static_cast<unsigned long>(stats.completedBooks));
  } else {
    snprintf(buf, sizeof(buf), "-");
  }
  drawStatCell(renderer, showRtcStats ? x + thirdW * 2 : x + halfW, showRtcStats ? thirdW : halfW,
               y + layout.topCardTitleH + rowH, rowH, buf, tr(STR_STATS_COMPLETED_LBL));

  if (!showDailyRow) {
    return;
  }

  const int dailyY = y + layout.topCardTitleH + rowH * 2;
  if (daily->hasToday) {
    formatDailyDuration(daily->todaySeconds, buf, sizeof(buf));
  } else {
    snprintf(buf, sizeof(buf), "-");
  }
  drawStatCell(renderer, x, halfW, dailyY, rowH, buf, tr(STR_STATS_TODAY_LBL));

  if (daily->hasSevenDayAverage) {
    formatDailyDuration(daily->sevenDayAverageSeconds, buf, sizeof(buf));
  } else {
    snprintf(buf, sizeof(buf), "-");
  }
  drawStatCell(renderer, x + halfW, halfW, dailyY, rowH, buf, tr(STR_STATS_SEVEN_DAY_AVG_LBL));
}

void drawDateField(const GfxRenderer& renderer, const int x, const int y, const int w, const char* text,
                   const bool selected, const int touchTarget = -1) {
  const int h = renderer.getLineHeight(UI_12_FONT_ID) + 10;
  if (touchTarget >= 0) {
    TouchRegistry::getInstance().add(Rect(x, y, w, h), touchTarget, TouchRegistry::Item);
  }
  renderer.fillRectDither(x, y, w, h, selected ? Color::LightGray : Color::White);
  renderer.drawRect(x, y, w, h, true);
  if (selected) {
    renderer.drawRect(x + 1, y + 1, w - 2, h - 2, true);
  }
  drawCenteredLabel(renderer, UI_12_FONT_ID, x, w, y + 5, text);
}

void drawDateAdjustButton(const GfxRenderer& renderer, const int x, const int y, const int size,
                          const freeink::Icon& icon, const int touchTarget) {
  TouchRegistry::getInstance().add(Rect(x, y, size, size), touchTarget, TouchRegistry::Item);
  renderer.drawRect(x, y, size, size, true);
  const freeink::ui::BitmapRef bitmap{icon.bits, icon.w, icon.h, freeink::ui::BitmapFormat::Mask1, true};
  freeink::ui::forEachBitmapPixel(
      freeink::ui::Rect{static_cast<int16_t>(x), static_cast<int16_t>(y), static_cast<int16_t>(size),
                        static_cast<int16_t>(size)},
      bitmap, freeink::ui::BitmapMode::Center,
      [&renderer](const int16_t px, const int16_t py) { renderer.drawPixel(px, py, true); });
}
}  // namespace

void renderPerBookStatsPage(GfxRenderer& renderer, const MappedInputManager* mappedInput, const std::string& bookTitle,
                            const BookReadingStats& stats, const float progressPercent, const bool hasEstimatedTimeLeft,
                            const uint32_t estimatedTimeLeftSeconds, const bool showButtonHints,
                            const bool showEditButton, const bool showMoreButton,
                            const uint32_t wordsPerMinute) {
  renderer.clearScreen();
  const bool showRtcStats = shouldShowRtcBasedStats();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto& layout = getStatsLayout(renderer, mappedInput, false, showButtonHints, showRtcStats);
  drawStatsHeader(renderer, mappedInput, tr(STR_READING_STATS), showButtonHints, true);
  const auto safe = statsSafeArea(renderer, showButtonHints);
  const int cardX = safe.x + metrics.contentSidePadding;
  const int cardW = safe.width - metrics.contentSidePadding * 2;
  const int availableHeight = statsAvailableHeight(renderer, showButtonHints);
  int topCardH = layout.topCardH;
  const int headerHeight = statsHeaderHeight(metrics, layout, mappedInput);
  const auto header = UITheme::getHeaderRect(renderer, headerHeight, safe);
  int y = header.y + header.height + layout.topGap;

  if (showRtcStats && statsLandscape(renderer)) {
    // Keep every statistic visible: the main card and the two existing charts
    // share columns instead of overflowing a short landscape viewport.
    const int leftW = (cardW - layout.cardGap) / 2;
    const int chartX = cardX + leftW + layout.cardGap;
    const int chartW = cardW - leftW - layout.cardGap;
    const int timeH = sectionCardHeight(layout, static_cast<int>(TIME_BUCKET_LABELS.size()));
    const int dayH = sectionCardHeight(layout, static_cast<int>(DAY_LABELS.size()));
    const int bodyH = std::max(layout.topCardH, timeH + layout.cardGap + dayH);
    drawPerBookStatsCard(renderer, cardX, y, leftW, bodyH, bookTitle, stats, progressPercent, hasEstimatedTimeLeft,
                         estimatedTimeLeftSeconds, layout, wordsPerMinute);
    drawSectionCard(renderer, chartX, y, chartW, timeH, tr(STR_STATS_TIME_OF_DAY), layout);
    drawHorizontalBars(renderer, chartX, y, chartW, timeH, stats.timeOfDaySeconds, TIME_BUCKET_LABELS, layout);
    const int dayY = y + timeH + layout.cardGap;
    drawSectionCard(renderer, chartX, dayY, chartW, dayH, tr(STR_STATS_DAY_OF_WEEK), layout);
    drawHorizontalBars(renderer, chartX, dayY, chartW, dayH, stats.dayOfWeekSeconds, DAY_LABELS, layout);
  } else if (showRtcStats) {
    const int timeOfDayH = sectionCardHeight(layout, static_cast<int>(TIME_BUCKET_LABELS.size()));
    const int dayOfWeekH = sectionCardHeight(layout, static_cast<int>(DAY_LABELS.size()));
    const int compactContentHeight =
        headerHeight + layout.topGap + layout.topCardH + layout.cardGap + timeOfDayH + layout.cardGap + dayOfWeekH;
    const int extraHeight = std::max(0, availableHeight - compactContentHeight);
    int extraTopCardHeight = std::min(extraHeight, kPerBookRtcTopCardMaxExtra);
    const int indicatorClearance = pageIndicatorClearance(extraTopCardHeight, showButtonHints);
    const int remainingExtraHeight = std::max(0, extraHeight - extraTopCardHeight - indicatorClearance);
    const int timeOfDayExtraHeight = (remainingExtraHeight * 4) / 11;
    const int dayOfWeekExtraHeight = remainingExtraHeight - timeOfDayExtraHeight;
    const int timeOfDayCardH = timeOfDayH + timeOfDayExtraHeight;
    const int dayOfWeekCardH = dayOfWeekH + dayOfWeekExtraHeight;
    topCardH += extraTopCardHeight;

    drawPerBookStatsCard(renderer, cardX, y, cardW, topCardH, bookTitle, stats, progressPercent, hasEstimatedTimeLeft,
                         estimatedTimeLeftSeconds, layout, wordsPerMinute);
    y += topCardH + layout.cardGap;

    drawSectionCard(renderer, cardX, y, cardW, timeOfDayCardH, tr(STR_STATS_TIME_OF_DAY), layout);
    drawHorizontalBars(renderer, cardX, y, cardW, timeOfDayCardH, stats.timeOfDaySeconds, TIME_BUCKET_LABELS, layout);
    y += timeOfDayCardH + layout.cardGap;

    drawSectionCard(renderer, cardX, y, cardW, dayOfWeekCardH, tr(STR_STATS_DAY_OF_WEEK), layout);
    drawHorizontalBars(renderer, cardX, y, cardW, dayOfWeekCardH, stats.dayOfWeekSeconds, DAY_LABELS, layout);
  } else {
    const int compactContentHeight = headerHeight + layout.topGap + layout.topCardH;
    const int extraHeight = std::max(0, availableHeight - compactContentHeight);
    if (showButtonHints) {
      topCardH += extraHeight;
    } else {
      // The sleep-screen variant has no footer controls, so on tall portrait displays the
      // single card can balloon and create huge internal gaps between the two stat rows.
      // Cap the card growth and spend the rest as outer margin instead.
      const int maxStandaloneCardHeight =
          std::max(layout.topCardH, renderer.getScreenHeight() / kStandaloneNoRtcMaxTopCardHeightDivisor);
      topCardH = std::min(layout.topCardH + extraHeight, maxStandaloneCardHeight);
      const int unusedExtraHeight = extraHeight - (topCardH - layout.topCardH);
      y += std::min(unusedExtraHeight / 3, kStandaloneNoRtcMaxVerticalOffset);
    }
    drawPerBookStatsCard(renderer, cardX, y, cardW, topCardH, bookTitle, stats, progressPercent, hasEstimatedTimeLeft,
                         estimatedTimeLeftSeconds, layout, wordsPerMinute);
  }

  if (showButtonHints && mappedInput) {
    const auto labels =
        mappedInput->mapLabels(mappedInput->withBackArrow(tr(STR_BACK)), showEditButton ? tr(STR_EDIT) : "", "",
                               showMoreButton ? tr(STR_MORE) : "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  }
}


// xteink-pokemon (PLAN 33): minutes read on each of the last 30 days, oldest on the left. A card with the totals,
// then a card with one bar a day under a top line at a round number of minutes; Mondays get a tick under the base
// line, the first and last day their dates.
void renderRecentDaysPage(GfxRenderer& renderer, const MappedInputManager* mappedInput, const uint32_t* seconds,
                          const uint8_t count, const uint32_t lastDay, const bool showButtonHints,
                          const bool showMoreButton) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto& layout = getStatsLayout(renderer, mappedInput, true, showButtonHints, true);
  drawStatsHeader(renderer, mappedInput, tr(STR_STATS_LAST_30_DAYS), showButtonHints);
  const auto safe = statsSafeArea(renderer, showButtonHints);
  const int cardX = safe.x + metrics.contentSidePadding;
  const int cardW = safe.width - metrics.contentSidePadding * 2;
  const int headerHeight = statsHeaderHeight(metrics, layout, mappedInput);
  const auto header = UITheme::getHeaderRect(renderer, headerHeight, safe);
  int y = header.y + header.height + layout.topGap;
  const int bottom =
      safe.y + metrics.topPadding + statsAvailableHeight(renderer, showButtonHints) - kPageIndicatorClearance;

  const auto summary = DailyReadingStats::summarizeDays(seconds, count);
  char buf[40];
  // Totals: two rows of two.
  const int cellH = renderer.getLineHeight(UI_12_FONT_ID) + 4 + renderer.getLineHeight(SMALL_FONT_ID) + 12;
  const int totalsH = cellH * 2;
  const int halfW = cardW / 2;
  renderer.drawRect(cardX, y, cardW, totalsH);
  formatDailyDuration(summary.totalSeconds, buf, sizeof(buf));
  drawStatCell(renderer, cardX, halfW, y, cellH, buf, tr(STR_STATS_30_DAY_TOTAL_LBL));
  formatDailyDuration(summary.averageSeconds, buf, sizeof(buf));
  drawStatCell(renderer, cardX + halfW, halfW, y, cellH, buf, tr(STR_STATS_DAILY_AVG_LBL));
  snprintf(buf, sizeof(buf), "%u / %u", static_cast<unsigned>(summary.daysRead), static_cast<unsigned>(count));
  drawStatCell(renderer, cardX, halfW, y + cellH, cellH, buf, tr(STR_STATS_DAYS_READ_LBL));
  formatDailyDuration(summary.bestSeconds, buf, sizeof(buf));
  drawStatCell(renderer, cardX + halfW, halfW, y + cellH, cellH, buf, tr(STR_STATS_BEST_DAY_LBL));
  y += totalsH + layout.cardGap;

  // The chart card: title = the dates it covers.
  ReadingStatsDate firstDate, lastDate;
  char from[24], to[24], title[56];
  const bool datesOk = count > 0 && lastDay + 1 >= count &&
                       readingStatsDateFromDayIndex(lastDay - (count - 1), firstDate) &&
                       readingStatsDateFromDayIndex(lastDay, lastDate);
  if (datesOk) {
    formatReadingStatsShortDate(firstDate, from, sizeof(from));
    formatReadingStatsShortDate(lastDate, to, sizeof(to));
    snprintf(title, sizeof(title), "%s - %s", from, to);
  } else {
    snprintf(title, sizeof(title), "%s", tr(STR_STATS_LAST_30_DAYS));
  }
  const int chartH = std::max(layout.sectionTitleH + 80, bottom - y);
  drawSectionCard(renderer, cardX, y, cardW, chartH, title, layout);
  if (showButtonHints && mappedInput) {
    const auto labels = mappedInput->mapLabels(mappedInput->withBackArrow(tr(STR_EXIT)), "",
                                               mappedInput->withBackArrow(tr(STR_BACK)),
                                               showMoreButton ? tr(STR_MORE) : "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  }
  if (count == 0) return;

  const int labelFont = SMALL_FONT_ID;
  const int labelH = renderer.getLineHeight(labelFont);
  const uint32_t scale = DailyReadingStats::chartScaleMinutes(summary.bestSeconds);
  snprintf(buf, sizeof(buf), tr(STR_DURATION_MINUTES), static_cast<unsigned long>(scale));
  const int axisW = renderer.getTextWidth(labelFont, buf) + 12;
  const int plotX = cardX + axisW;
  const int plotW = cardW - axisW - 10;
  const int plotTop = y + layout.sectionTitleH + layout.chartTopPadding + labelH / 2;
  const int plotBottom = y + chartH - layout.chartBottomPadding - labelH - 8;
  const int plotH = std::max(10, plotBottom - plotTop);
  // Top line (dotted) with its value, base line solid.
  renderer.drawText(labelFont, cardX + 6, plotTop - labelH / 2, buf);
  for (int x = plotX; x < plotX + plotW; x += 4) renderer.drawPixel(x, plotTop, true);
  renderer.drawLine(plotX, plotBottom, plotX + plotW, plotBottom);
  renderer.drawText(labelFont, cardX + axisW - 6 - renderer.getTextWidth(labelFont, "0"), plotBottom - labelH / 2,
                    "0");

  const int slot = plotW / count;
  const int barW = std::max(2, slot * 2 / 3);
  const int startX = plotX + (plotW - slot * count) / 2;
  for (uint8_t i = 0; i < count; ++i) {
    const int x = startX + i * slot + (slot - barW) / 2;
    const uint64_t minutes = (static_cast<uint64_t>(seconds[i]) + 59) / 60;
    if (minutes > 0) {
      const int h = std::max(2, static_cast<int>(std::min<uint64_t>(plotH, minutes * plotH / scale)));
      renderer.fillRect(x, plotBottom - h, barW, h, true);
    }
    ReadingStatsDate date;
    if (lastDay + 1 >= count && readingStatsDateFromDayIndex(lastDay - (count - 1 - i), date) &&
        readingStatsDayOfWeekIndex(date) == 0) {
      renderer.drawLine(x + barW / 2, plotBottom, x + barW / 2, plotBottom + 4);
    }
  }
  if (datesOk) {
    const int labelY = plotBottom + 6;
    renderer.drawText(labelFont, startX, labelY, from);
    const char* today = tr(STR_STATS_TODAY_LBL);
    renderer.drawText(labelFont, startX + slot * count - renderer.getTextWidth(labelFont, today), labelY, today);
  }
}

void renderGlobalStatsPage(GfxRenderer& renderer, const MappedInputManager* mappedInput, const char* screenTitle,
                           const GlobalReadingStats& stats, const bool showButtonHints, const bool showMoreButton,
                           const DailyReadingStats::Summary* daily, const bool showSyncAction) {
  renderer.clearScreen();
  const bool showRtcStats = shouldShowRtcBasedStats();
  // With the daily row the card has three data rows, so it is sized exactly like the per-book card.
  const bool showDailyRow = showRtcStats && daily != nullptr;
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto& layout = getStatsLayout(renderer, mappedInput, !showDailyRow, showButtonHints, showRtcStats);
  drawStatsHeader(renderer, mappedInput, screenTitle, showButtonHints, false, showSyncAction);
  const auto safe = statsSafeArea(renderer, showButtonHints);
  const int cardX = safe.x + metrics.contentSidePadding;
  const int cardW = safe.width - metrics.contentSidePadding * 2;
  const int availableHeight = statsAvailableHeight(renderer, showButtonHints);
  int globalCardH = showDailyRow ? layout.topCardH : layout.globalCardH;
  const int headerHeight = statsHeaderHeight(metrics, layout, mappedInput);
  const auto header = UITheme::getHeaderRect(renderer, headerHeight, safe);
  int y = header.y + header.height + layout.topGap;

  if (showRtcStats && statsLandscape(renderer)) {
    // Keep every statistic visible: the main card and the two existing charts
    // share columns instead of overflowing a short landscape viewport.
    const int leftW = (cardW - layout.cardGap) / 2;
    const int chartX = cardX + leftW + layout.cardGap;
    const int chartW = cardW - leftW - layout.cardGap;
    const int timeH = sectionCardHeight(layout, static_cast<int>(TIME_BUCKET_LABELS.size()));
    const int dayH = sectionCardHeight(layout, static_cast<int>(DAY_LABELS.size()));
    const int bodyH = std::max(globalCardH, timeH + layout.cardGap + dayH);
    drawGlobalStatsCard(renderer, cardX, y, leftW, bodyH, tr(STR_STATS_ALL_TIME), stats, layout,
                        showDailyRow ? daily : nullptr);
    drawSectionCard(renderer, chartX, y, chartW, timeH, tr(STR_STATS_TIME_OF_DAY), layout);
    drawHorizontalBars(renderer, chartX, y, chartW, timeH, stats.timeOfDaySeconds, TIME_BUCKET_LABELS, layout);
    const int dayY = y + timeH + layout.cardGap;
    drawSectionCard(renderer, chartX, dayY, chartW, dayH, tr(STR_STATS_DAY_OF_WEEK), layout);
    drawHorizontalBars(renderer, chartX, dayY, chartW, dayH, stats.dayOfWeekSeconds, DAY_LABELS, layout);
  } else if (showRtcStats) {
    const int timeOfDayH = sectionCardHeight(layout, static_cast<int>(TIME_BUCKET_LABELS.size()));
    const int dayOfWeekH = sectionCardHeight(layout, static_cast<int>(DAY_LABELS.size()));
    const int compactContentHeight =
        headerHeight + layout.topGap + globalCardH + layout.cardGap + timeOfDayH + layout.cardGap + dayOfWeekH;
    const int extraHeight = std::max(0, availableHeight - compactContentHeight);
    int extraTopCardHeight = std::min(extraHeight, kPerBookRtcTopCardMaxExtra);
    if (!showDailyRow) {
      const int perBookCompactContentHeight =
          headerHeight + layout.topGap + layout.topCardH + layout.cardGap + timeOfDayH + layout.cardGap + dayOfWeekH;
      const int perBookExtraHeight = std::max(0, availableHeight - perBookCompactContentHeight);
      const int targetGlobalCardH = globalRtcCardHeightForPerBookRowSpacing(layout, perBookExtraHeight);
      extraTopCardHeight = std::min(extraHeight, std::max(0, targetGlobalCardH - layout.globalCardH));
    }
    const int indicatorClearance = pageIndicatorClearance(extraTopCardHeight, showButtonHints);
    const int remainingExtraHeight = std::max(0, extraHeight - extraTopCardHeight - indicatorClearance);
    const int timeOfDayExtraHeight = (remainingExtraHeight * 4) / 11;
    const int dayOfWeekExtraHeight = remainingExtraHeight - timeOfDayExtraHeight;
    const int timeOfDayCardH = timeOfDayH + timeOfDayExtraHeight;
    const int dayOfWeekCardH = dayOfWeekH + dayOfWeekExtraHeight;
    globalCardH += extraTopCardHeight;

    drawGlobalStatsCard(renderer, cardX, y, cardW, globalCardH, tr(STR_STATS_ALL_TIME), stats, layout,
                        showDailyRow ? daily : nullptr);
    y += globalCardH + layout.cardGap;

    drawSectionCard(renderer, cardX, y, cardW, timeOfDayCardH, tr(STR_STATS_TIME_OF_DAY), layout);
    drawHorizontalBars(renderer, cardX, y, cardW, timeOfDayCardH, stats.timeOfDaySeconds, TIME_BUCKET_LABELS, layout);
    y += timeOfDayCardH + layout.cardGap;

    drawSectionCard(renderer, cardX, y, cardW, dayOfWeekCardH, tr(STR_STATS_DAY_OF_WEEK), layout);
    drawHorizontalBars(renderer, cardX, y, cardW, dayOfWeekCardH, stats.dayOfWeekSeconds, DAY_LABELS, layout);
  } else {
    const int compactContentHeight = headerHeight + layout.topGap + layout.globalCardH;
    globalCardH += std::max(0, availableHeight - compactContentHeight);
    drawGlobalStatsCard(renderer, cardX, y, cardW, globalCardH, tr(STR_STATS_ALL_TIME), stats, layout);
  }

  if (showButtonHints && mappedInput) {
    const auto labels =
        mappedInput->mapLabels(mappedInput->withBackArrow(tr(STR_EXIT)), showSyncAction ? tr(STR_SYNC) : "",
                               mappedInput->withBackArrow(tr(STR_BACK)), showMoreButton ? tr(STR_MORE) : "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  }
}

void renderNoRtcCombinedStatsPage(GfxRenderer& renderer, const MappedInputManager* mappedInput,
                                  const std::string& bookTitle, const BookReadingStats& bookStats,
                                  const float progressPercent, const bool hasEstimatedTimeLeft,
                                  const uint32_t estimatedTimeLeftSeconds, const GlobalReadingStats& deviceStats,
                                  const GlobalReadingStats* allDevicesStats, const bool showButtonHints,
                                  const bool showSyncAction, const uint32_t wordsPerMinute) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto& layout = getNoRtcCombinedLayout(renderer, mappedInput, showButtonHints, allDevicesStats != nullptr);
  drawStatsHeader(renderer, mappedInput, tr(STR_READING_STATS), showButtonHints, false, showSyncAction);
  const auto safe = statsSafeArea(renderer, showButtonHints);
  const int cardX = safe.x + metrics.contentSidePadding;
  const int cardW = safe.width - metrics.contentSidePadding * 2;
  const int availableHeight = statsAvailableHeight(renderer, showButtonHints);
  const int headerHeight = statsHeaderHeight(metrics, layout, mappedInput);
  const int compactContentHeight = noRtcCombinedContentHeight(layout, headerHeight, allDevicesStats != nullptr);
  const int extraHeight = std::max(0, availableHeight - compactContentHeight);
  const int visibleCardCount = allDevicesStats ? 3 : 2;
  const int extraPerCard = visibleCardCount > 0 ? extraHeight / visibleCardCount : 0;
  const int extraRemainder = visibleCardCount > 0 ? extraHeight % visibleCardCount : 0;
  const int perBookExtraHeight = extraPerCard + (extraRemainder > 0 ? 1 : 0);
  const int deviceExtraHeight = extraPerCard + (extraRemainder > 1 ? 1 : 0);
  const int allDevicesExtraHeight = allDevicesStats ? extraPerCard : 0;
  const int perBookCardH = noRtcCardBaseHeight(layout) + perBookExtraHeight;
  const int deviceCardH = layout.globalCardH + deviceExtraHeight;
  const int allDevicesCardH = layout.globalCardH + allDevicesExtraHeight;

  const auto header = UITheme::getHeaderRect(renderer, headerHeight, safe);
  int y = header.y + header.height + layout.topGap;
  if (statsLandscape(renderer)) {
    const int columnW = (cardW - layout.cardGap * (visibleCardCount - 1)) / visibleCardCount;
    const int cardH = std::max(layout.globalCardH, availableHeight - headerHeight - layout.topGap);
    drawPerBookStatsCard(renderer, cardX, y, columnW, cardH, bookTitle, bookStats, progressPercent,
                         hasEstimatedTimeLeft, estimatedTimeLeftSeconds, layout, wordsPerMinute);
    drawGlobalStatsCard(renderer, cardX + columnW + layout.cardGap, y, columnW, cardH, tr(STR_STATS_THIS_DEVICE_SCREEN),
                        deviceStats, layout);
    if (allDevicesStats) {
      drawGlobalStatsCard(renderer, cardX + (columnW + layout.cardGap) * 2, y, columnW, cardH,
                          tr(STR_STATS_ALL_DEVICES_SCREEN), *allDevicesStats, layout);
    }
  } else {
    drawPerBookStatsCard(renderer, cardX, y, cardW, perBookCardH, bookTitle, bookStats, progressPercent,
                         hasEstimatedTimeLeft, estimatedTimeLeftSeconds, layout, wordsPerMinute);
    y += perBookCardH + layout.cardGap;

    drawGlobalStatsCard(renderer, cardX, y, cardW, deviceCardH, tr(STR_STATS_THIS_DEVICE_SCREEN), deviceStats, layout);
    y += deviceCardH;

    if (allDevicesStats) {
      y += layout.cardGap;
      drawGlobalStatsCard(renderer, cardX, y, cardW, allDevicesCardH, tr(STR_STATS_ALL_DEVICES_SCREEN),
                          *allDevicesStats, layout);
    }
  }

  if (showButtonHints && mappedInput) {
    const auto labels =
        mappedInput->mapLabels(mappedInput->withBackArrow(tr(STR_BACK)), showSyncAction ? tr(STR_SYNC) : "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  }
}

void renderEditBookDatesPage(GfxRenderer& renderer, const MappedInputManager* mappedInput, const std::string& bookTitle,
                             const BookReadingStats& stats, const int selectedField, const bool showButtonHints) {
  renderer.clearScreen();
  drawStatsHeader(renderer, mappedInput, tr(STR_READING_STATS), showButtonHints);
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safe = statsSafeArea(renderer, showButtonHints);
#if CROSSINK_APP_CAP_TOUCH
  const bool landscape = statsLandscape(renderer);
  const bool showTouchControls = mappedInput && mappedInput->hasTouch();
  const int actionTotalHeight =
      showTouchControls ? (landscape ? TouchActionButtons::defaultHeight()
                                     : TouchActionButtons::defaultHeight() * 2 + TouchActionButtons::defaultGap())
                        : 0;
#else
  const int actionTotalHeight = 0;
#endif
  const int titleY =
      std::max(safe.y + 96 + UITheme::getDisplayStatusBarHeightIncrease(), safe.y + CompactHeader::contentTop(metrics));
  const int cardY = titleY + renderer.getLineHeight(UI_12_FONT_ID) + 12;
  const int contentBottom = safe.y + safe.height - metrics.verticalSpacing - actionTotalHeight -
                            (actionTotalHeight ? TouchActionButtons::defaultGap() : 0);
  const int cardW = safe.width - 120;
  // xteink-pokemon: rows step by the font heights and fields fit their text (fixed 24/66 px rows and 46-68 px fields
  // cut the month and year and crowded the rows with the Plus's fonts); never smaller than the X3/X4 layout.
  const int labelH = renderer.getLineHeight(UI_10_FONT_ID);
  const int fieldH = renderer.getLineHeight(UI_12_FONT_ID) + 10;
  const int row1Offset = std::max(66, 24 + labelH + 12);
  const int minSectionGap = labelH + fieldH + 24;
  const int cardH = std::min(std::max(250, row1Offset + minSectionGap + fieldH + 24), contentBottom - cardY);
  const int cardX = safe.x + (safe.width - cardW) / 2;
  const std::string visibleTitle = renderer.truncatedText(renderer.filenameFontId(UI_12_FONT_ID), bookTitle.c_str(),
                                                          safe.width - 80, EpdFontFamily::BOLD);
  drawCenteredLabel(renderer, renderer.filenameFontId(UI_12_FONT_ID), safe.x, safe.width, titleY, visibleTitle.c_str(),
                    true);
  renderer.drawRect(cardX, cardY, cardW, cardH);

  const int sectionGap = std::max(std::min(104, cardH - 126), minSectionGap);
  const int row1Y = cardY + row1Offset;
  const int row2Y = row1Y + sectionGap;
  int widestMonth = 0;
  for (uint8_t month = 1; month <= 12; ++month) {
    char token[8];
    formatReadingStatsMonthToken(ReadingStatsDate{2000, month, 1}, token, sizeof(token));
    widestMonth = std::max(widestMonth, renderer.getTextWidth(UI_12_FONT_ID, token));
  }
  const int fieldPad = 16;  // drawCenteredLabel keeps 8 px clear, plus a little air
  const int monthW = std::max(52, widestMonth + fieldPad);
  const int dayW = std::max(46, renderer.getTextWidth(UI_12_FONT_ID, "00") + fieldPad);
  const int yearW = std::max(68, renderer.getTextWidth(UI_12_FONT_ID, "0000") + fieldPad);
  const int gap = 14;
  const int totalFieldW = monthW + gap + dayW + gap + yearW;
#if CROSSINK_APP_CAP_TOUCH
  constexpr int adjustButtonSize = 60;
  constexpr int adjustButtonRightPadding = 34;
  constexpr int adjustButtonGap = 24;
  const int adjustButtonX = cardX + cardW - adjustButtonRightPadding - adjustButtonSize;
  const int fieldAreaW = showTouchControls ? adjustButtonX - cardX - adjustButtonGap : cardW;
#else
  const int fieldAreaW = cardW;
#endif
  const int fieldStartX = cardX + (std::max(totalFieldW, fieldAreaW) - totalFieldW) / 2;

  char monthBuf[8];
  char dayBuf[8];
  char yearBuf[8];

  drawCenteredLabel(renderer, UI_10_FONT_ID, cardX, cardW, cardY + 24, tr(STR_STATS_START_DATE), true);
  formatReadingStatsMonthToken(stats.startDate, monthBuf, sizeof(monthBuf));
  snprintf(dayBuf, sizeof(dayBuf), "%s", stats.startDate.isValid() ? "" : "-");
  if (stats.startDate.isValid()) {
    snprintf(dayBuf, sizeof(dayBuf), "%02u", static_cast<unsigned>(stats.startDate.day));
    snprintf(yearBuf, sizeof(yearBuf), "%u", static_cast<unsigned>(stats.startDate.year));
  } else {
    snprintf(dayBuf, sizeof(dayBuf), "-");
    snprintf(yearBuf, sizeof(yearBuf), "-");
  }
  drawDateField(renderer, fieldStartX, row1Y, monthW, monthBuf, selectedField == 0, BookStatsTouchTarget::dateField(0));
  drawDateField(renderer, fieldStartX + monthW + gap, row1Y, dayW, dayBuf, selectedField == 1,
                BookStatsTouchTarget::dateField(1));
  drawDateField(renderer, fieldStartX + monthW + gap + dayW + gap, row1Y, yearW, yearBuf, selectedField == 2,
                BookStatsTouchTarget::dateField(2));

  drawCenteredLabel(renderer, UI_10_FONT_ID, cardX, cardW, cardY + 24 + sectionGap, tr(STR_STATS_FINISHED_DATE), true);
  const bool showFinishedFields = stats.isCompleted && stats.finishedDate.isValid();
  formatReadingStatsMonthToken(showFinishedFields ? stats.finishedDate : ReadingStatsDate{}, monthBuf,
                               sizeof(monthBuf));
  if (showFinishedFields) {
    snprintf(dayBuf, sizeof(dayBuf), "%02u", static_cast<unsigned>(stats.finishedDate.day));
    snprintf(yearBuf, sizeof(yearBuf), "%u", static_cast<unsigned>(stats.finishedDate.year));
  } else {
    snprintf(dayBuf, sizeof(dayBuf), "-");
    snprintf(yearBuf, sizeof(yearBuf), "-");
  }
  drawDateField(renderer, fieldStartX, row2Y, monthW, monthBuf, selectedField == 3, BookStatsTouchTarget::dateField(3));
  drawDateField(renderer, fieldStartX + monthW + gap, row2Y, dayW, dayBuf, selectedField == 4,
                BookStatsTouchTarget::dateField(4));
  drawDateField(renderer, fieldStartX + monthW + gap + dayW + gap, row2Y, yearW, yearBuf, selectedField == 5,
                BookStatsTouchTarget::dateField(5));

#if CROSSINK_APP_CAP_TOUCH
  if (showTouchControls) {
    drawDateAdjustButton(renderer, adjustButtonX, row1Y + (fieldH - adjustButtonSize) / 2, adjustButtonSize,
                         icon_chevron_up_32, BookStatsTouchTarget::DateAdjustUp);
    drawDateAdjustButton(renderer, adjustButtonX, row2Y + (fieldH - adjustButtonSize) / 2, adjustButtonSize,
                         icon_chevron_down_32, BookStatsTouchTarget::DateAdjustDown);

    const Rect actionArea{safe.x + metrics.contentSidePadding,
                          safe.y + safe.height - metrics.verticalSpacing - actionTotalHeight,
                          safe.width - metrics.contentSidePadding * 2, actionTotalHeight};
    auto actions = TouchActionButtons::vertical(actionArea, 2);
    if (landscape) {
      const int width = (actionArea.width - TouchActionButtons::defaultGap()) / 2;
      actions.container = actionArea;
      actions.count = 2;
      actions.buttons[0] = Rect{actionArea.x, actionArea.y, width, actionArea.height};
      actions.buttons[1] = Rect{actionArea.x + width + TouchActionButtons::defaultGap(), actionArea.y,
                                actionArea.width - width - TouchActionButtons::defaultGap(), actionArea.height};
    }
    const char* labels[] = {tr(STR_SAVE), tr(STR_CANCEL)};
    TouchActionButtons::draw(renderer, actions, labels, 0, -1, UI_10_FONT_ID);
    TouchRegistry::getInstance().add(actions.buttons[0], BookStatsTouchTarget::DateSave, TouchRegistry::Item);
    TouchRegistry::getInstance().add(actions.buttons[1], BookStatsTouchTarget::DateCancel, TouchRegistry::Item);
  }
#endif

  if (showButtonHints && mappedInput) {
    const auto labels = mappedInput->mapLabels(mappedInput->withBackArrow(tr(STR_BACK)), tr(STR_NEXT_FIELD),
                                               tr(STR_DIR_UP), tr(STR_DIR_DOWN));
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  }
}
