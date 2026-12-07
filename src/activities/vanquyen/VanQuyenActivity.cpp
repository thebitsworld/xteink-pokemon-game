#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "vanquyen/VanQuyenService.h"

namespace {

// "1.234.567": Vietnamese digit grouping, also fine for English readers.
void formatNumber(const uint32_t value, char* out, const size_t size) {
  char digits[16];
  const int n = std::snprintf(digits, sizeof(digits), "%lu", static_cast<unsigned long>(value));
  size_t o = 0;
  for (int i = 0; i < n && o + 1 < size; ++i) {
    if (i > 0 && (n - i) % 3 == 0 && o + 1 < size) out[o++] = '.';
    if (o + 1 < size) out[o++] = digits[i];
  }
  out[o] = '\0';
}

void drawBar(const GfxRenderer& renderer, const int x, const int y, const int width, const int height,
             const uint32_t value, const uint32_t total) {
  renderer.drawRect(x, y, width, height, true);
  if (total == 0) return;
  const uint64_t filled = static_cast<uint64_t>(width - 4) * std::min(value, total) / total;
  if (filled > 0) renderer.fillRect(x + 2, y + 2, static_cast<int>(filled), height - 4, true);
}

}  // namespace

void VanQuyenActivity::onEnter() {
  Activity::onEnter();
  reload();
  requestUpdate();
}

void VanQuyenActivity::reload() {
  const auto status = vanquyen::deviceVanQuyenService().load(state_);
  error_ = status == vanquyen::LoadStatus::Error;
  fresh_ = status == vanquyen::LoadStatus::Fresh;
}

void VanQuyenActivity::loop() {
  int x = 0;
  int y = 0;
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  const bool confirm = mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y);
  if (!confirm) return;
  if (!message_.empty()) {
    message_.clear();
    requestUpdate();
    return;
  }
  if (!error_ && vanquyen::canBreakthrough(state_)) {
    if (vanquyen::deviceVanQuyenService().breakthrough(state_)) {
      char text[160];
      std::snprintf(text, sizeof(text), tr(STR_VQ_BREAK_DONE), vanquyen::realmName(state_.realm));
      message_ = text;
    } else {
      error_ = true;
    }
    requestUpdate();
  }
}

int VanQuyenActivity::drawLines(const int fontId, const int x, const int y, const int width, const char* text,
                                const int maxLines, const bool bold) {
  const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  const auto lines = renderer.wrappedText(fontId, text, width, maxLines, style);
  const int lineHeight = renderer.getLineHeight(fontId);
  int lineY = y;
  for (const auto& line : lines) {
    renderer.drawText(fontId, x, lineY, line.c_str(), true, style);
    lineY += lineHeight;
  }
  return lineY - y;
}

void VanQuyenActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);

  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, tr(STR_VANQUYEN), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_VANQUYEN), nullptr);
  }

  const int x = safe.x + 20;
  const int width = safe.width - 40;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) + metrics.verticalSpacing + 8;
  const int gap = 14;
  char line[192];
  char number[24];
  char number2[24];

  if (error_) {
    drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_SAVE_ERROR), 4);
  } else if (!message_.empty()) {
    drawLines(UI_12_FONT_ID, x, y, width, message_.c_str(), 4, true);
  } else {
    // Realm and stage, e.g. "Luyện Khí · Tầng 3".
    char stage[32];
    vanquyen::subStageName(state_.realm, vanquyen::subStage(state_), stage, sizeof(stage));
    std::snprintf(line, sizeof(line), stage[0] ? "%s · %s" : "%s", vanquyen::realmName(state_.realm), stage);
    renderer.drawText(LEXENDDECA_16_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(LEXENDDECA_16_FONT_ID) + gap;

    formatNumber(state_.linhKhi, number, sizeof(number));
    std::snprintf(line, sizeof(line), "%s: %s", tr(STR_VQ_LINH_KHI), number);
    renderer.drawText(UI_12_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID) + 6;

    if (state_.realm < vanquyen::LAST_REALM) {
      const uint32_t size = vanquyen::subStageSize(state_.realm);
      const uint32_t done = std::min(vanquyen::subStageProgress(state_), size);
      formatNumber(done, number, sizeof(number));
      formatNumber(size, number2, sizeof(number2));
      std::snprintf(line, sizeof(line), "%s: %s / %s", tr(STR_VQ_NEXT_STAGE), number, number2);
      renderer.drawText(SMALL_FONT_ID, x, y, line, true);
      y += renderer.getLineHeight(SMALL_FONT_ID) + 4;
      drawBar(renderer, x, y, width, 16, done, size);
      y += 16 + gap;
    }

    const int small = renderer.getLineHeight(SMALL_FONT_ID) + 3;
    std::snprintf(line, sizeof(line), "%s: %u · %s: %luh%02lu", tr(STR_VQ_BOOKS_DONE),
                  static_cast<unsigned>(state_.booksFinished), tr(STR_VQ_READ_MINUTES),
                  static_cast<unsigned long>(state_.lifetimeMinutes / 60),
                  static_cast<unsigned long>(state_.lifetimeMinutes % 60));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + gap - 3;

    // Reading rhythm: streak, bùa, weekly challenge, rằm / mùng một, công pháp.
    const uint32_t today = vanquyen::VanQuyenService::localDay();
    if (today == 0) {
      y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_NO_CLOCK), 2);
    } else {
      // A streak whose missed days the bùa cannot cover is already over.
      const uint32_t missed = state_.lastReadingDay == 0 || today <= state_.lastReadingDay + 1
                               ? 0
                               : today - std::max(state_.lastReadingDay, state_.coveredThrough) - 1;
      const unsigned streak = missed > state_.bua ? 0U : state_.streak;
      std::snprintf(line, sizeof(line), tr(STR_VQ_STREAK_BUA), streak, static_cast<unsigned>(state_.bua),
                    static_cast<unsigned>(vanquyen::MAX_BUA));
      renderer.drawText(SMALL_FONT_ID, x, y, line, true);
      y += small;
      const unsigned weekDays = state_.week == vanquyen::weekOf(today) ? state_.weekDays : 0U;
      std::snprintf(line, sizeof(line), tr(STR_VQ_WEEKLY), std::min(weekDays, 5U),
                    static_cast<unsigned>(vanquyen::WEEKLY_DAYS));
      renderer.drawText(SMALL_FONT_ID, x, y, line, true, weekDays >= vanquyen::WEEKLY_DAYS ? EpdFontFamily::BOLD
                                                                                             : EpdFontFamily::REGULAR);
      y += small;
      const int lunar = vanquyen::VanQuyenService::lunarDayOf(today);
      if (lunar == 1 || lunar == 15) {
        renderer.drawText(SMALL_FONT_ID, x, y, lunar == 1 ? tr(STR_VQ_LUNAR_FIRST) : tr(STR_VQ_LUNAR_FULL), true,
                          EpdFontFamily::BOLD);
        y += small;
      }
    }
    const auto& service = vanquyen::deviceVanQuyenService();
    if (service.lastBookHash() != 0 && !service.lastBookTitle().empty()) {
      std::snprintf(line, sizeof(line), tr(STR_VQ_CONG_PHAP), service.lastBookTitle().c_str(),
                    static_cast<unsigned>(vanquyen::congPhapTang(state_, service.lastBookHash())));
      y += drawLines(SMALL_FONT_ID, x, y, width, line, 1);
    }
    y += gap - 3;

    // Linh căn: one bar per element, scaled to the strongest.
    renderer.drawText(UI_12_FONT_ID, x, y, tr(STR_VQ_ROOTS), true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID) + 4;
    uint32_t strongest = 0;
    for (const uint32_t v : state_.rootLinhKhi) strongest = std::max(strongest, v);
    const int labelWidth = 70;
    for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
      renderer.drawText(SMALL_FONT_ID, x, y, vanquyen::elementName(static_cast<vanquyen::Element>(e)), true);
      drawBar(renderer, x + labelWidth, y + 2, width - labelWidth, 12, state_.rootLinhKhi[e], strongest);
      y += renderer.getLineHeight(SMALL_FONT_ID) + 2;
    }
    y += gap;

    if (fresh_) {
      drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_NO_SAVE), 3);
    } else if (state_.realm >= vanquyen::LAST_REALM) {
      drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_PEAK), 3);
    } else if (vanquyen::canBreakthrough(state_)) {
      std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL_DONE), vanquyen::realmName(state_.realm + 1));
      drawLines(UI_12_FONT_ID, x, y, width, line, 3, true);
    } else if (vanquyen::trialOpen(state_)) {
      // Thiên kiếp: the reading trial runs.
      const auto& trial = vanquyen::trialFor(state_.realm + 1);
      const uint32_t today = vanquyen::VanQuyenService::localDay();
      const unsigned minutesToday = today != 0 && state_.dayIndex == today ? state_.minutesToday : 0U;
      std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL), vanquyen::realmName(state_.realm + 1),
                    static_cast<unsigned>(trial.minutesPerDay), static_cast<unsigned>(state_.trialDays),
                    static_cast<unsigned>(trial.days), minutesToday);
      y += drawLines(UI_12_FONT_ID, x, y, width, line, 3, true) + 4;
      drawBar(renderer, x, y, width, 16, state_.trialDays, trial.days);
    } else {
      const auto& next = vanquyen::realmInfo(state_.realm + 1);
      formatNumber(next.threshold, number, sizeof(number));
      // The threshold goes in as grouped text: its "%u" becomes the digits.
      std::string text = tr(STR_VQ_BREAK_NEEDS);
      const size_t first = text.find("%u");
      if (first != std::string::npos) text.replace(first, 2, number);
      std::snprintf(line, sizeof(line), text.c_str(), vanquyen::realmName(state_.realm + 1),
                    static_cast<unsigned>(next.booksNeeded));
      drawLines(UI_12_FONT_ID, x, y, width, line, 3);
    }
  }

  const bool canBreak = !error_ && message_.empty() && vanquyen::canBreakthrough(state_);
  const char* confirmLabel = !message_.empty() ? tr(STR_OK) : canBreak ? tr(STR_VQ_BREAKTHROUGH) : "";
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), confirmLabel, "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);

  renderer.displayBuffer();
}

#endif
