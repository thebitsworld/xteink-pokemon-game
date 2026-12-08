#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenActivity.h"

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <ImageToneProfile.h>
#include <Logging.h>

#include <algorithm>
#include <cstdio>

#include "MappedInputManager.h"
#include "activities/util/ImageViewerGrayscale.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "vanquyen/VanQuyenService.h"

namespace {

constexpr int GAP = 14;
// The panel under the art keeps at least this many rows for the figures.
constexpr int MIN_PANEL_HEIGHT = 200;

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
  renderer.fillRect(x, y, width, height, false);
  renderer.drawRect(x, y, width, height, true);
  if (total == 0) return;
  const uint64_t filled = static_cast<uint64_t>(width - 4) * std::min(value, total) / total;
  if (filled > 0) renderer.fillRect(x + 2, y + 2, static_cast<int>(filled), height - 4, true);
}

// Share of the screen height the breakthrough art leaves white at the bottom
// (BAND_SHARE in scripts/generate_vanquyen_art.py).
constexpr int BAND_PERCENT = 24;

// One of the art files for this screen, or false (landscape, or not on the SD
// card). See scripts/generate_vanquyen_art.py.
bool artPath(const GfxRenderer& renderer, const char* name, char* out, const size_t size) {
  if (renderer.getScreenWidth() >= renderer.getScreenHeight()) return false;
  std::snprintf(out, size, "/vanquyen/%s-%d.bmp", name, renderer.getScreenWidth());
  return Storage.exists(out);
}

// Động phủ's art: its pages exist only with it.
bool caveArtPath(const GfxRenderer& renderer, char* out, const size_t size) {
  return artPath(renderer, "dong-phu", out, size);
}

// Draws a 2-bit art file at (left, top), `shown` rows of it (trimmed evenly at
// the top and bottom when the file is taller). Returns false when unreadable.
bool drawArt(GfxRenderer& renderer, const char* path, const int top, const int maxRows, int& shownRows) {
  FsFile file;
  if (!Storage.openFileForRead("VQART", path, file)) return false;
  Bitmap bitmap(file, true, imageToneProfile(renderer.supportsAbsoluteGrayscale()));
  bool ok = bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getHeight() > 0;
  if (ok) {
    const int screenWidth = renderer.getScreenWidth();
    const int shown = std::min(bitmap.getHeight(), maxRows);
    const float cropY = 1.0f - static_cast<float>(shown) / static_cast<float>(bitmap.getHeight());
    const int left = std::max(0, (screenWidth - bitmap.getWidth()) / 2);
    shownRows = shown;
    ok = renderer.drawBitmap(bitmap, left, top, 0, 0, 0.0f, cropY);
    if (ok && renderer.getRenderMode() == GfxRenderer::BW) {
      renderer.preserveImagePolarity(left, top, std::min(bitmap.getWidth(), screenWidth), shown);
    }
  }
  file.close();
  return ok;
}

}  // namespace

void VanQuyenActivity::onEnter() {
  Activity::onEnter();
  page_ = Page::Cave;
  reload();
  requestUpdate();
}

void VanQuyenActivity::onExit() {
  Activity::onExit();
  // Clear the gray art so the next screen does not keep its ghost.
  if (artShown_) {
    renderer.clearScreen();
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    artShown_ = false;
  }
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
    if (askRebirth_) {
      askRebirth_ = false;
      requestUpdate();
      return;
    }
    finish();
    return;
  }
  char path[48];
  if (message_.empty() && caveArtPath(renderer, path, sizeof(path)) &&
      (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
       mappedInput.wasReleased(MappedInputManager::Button::Right))) {
    page_ = page_ == Page::Cave ? Page::Details : Page::Cave;
    askRebirth_ = false;
    requestUpdate();
    return;
  }
  const bool confirm =
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) || mappedInput.wasScreenTapped(x, y);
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
      messageTitle_ = vanquyen::realmName(state_.realm);
      page_ = Page::Cave;
    } else {
      error_ = true;
    }
    requestUpdate();
    return;
  }
  if (!error_ && !fresh_ && vanquyen::canChuyenThe(state_)) {
    if (!askRebirth_) {
      askRebirth_ = true;
    } else {
      askRebirth_ = false;
      if (vanquyen::deviceVanQuyenService().chuyenThe(state_)) {
        char text[160];
        std::snprintf(text, sizeof(text), tr(STR_VQ_REBIRTH_DONE), static_cast<unsigned>(state_.lives) + 1U);
        message_ = text;
        messageTitle_ = vanquyen::lifeTitle(state_.lives);
        page_ = Page::Cave;
      } else {
        error_ = true;
      }
    }
    requestUpdate();
  }
}

bool VanQuyenActivity::lifeLine(char* out, const size_t size) const {
  if (state_.lives == 0) return false;
  std::snprintf(out, size, tr(STR_VQ_LIFE), static_cast<unsigned>(state_.lives) + 1U,
                vanquyen::lifeTitle(state_.lives));
  return true;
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

// Realm and stage, linh khí, the bar to the next stage; the full form adds the
// quyển and reading-time line.
int VanQuyenActivity::drawStage(const int x, const int top, const int width, const bool compact) {
  int y = top;
  char line[192];
  char number[24];
  char number2[24];
  char stage[32];
  vanquyen::subStageName(state_.realm, vanquyen::subStage(state_), stage, sizeof(stage));
  std::snprintf(line, sizeof(line), stage[0] ? "%s · %s" : "%s", vanquyen::realmName(state_.realm), stage);
  renderer.drawText(LEXENDDECA_16_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(LEXENDDECA_16_FONT_ID) + (compact ? 6 : GAP);

  formatNumber(state_.linhKhi, number, sizeof(number));
  std::snprintf(line, sizeof(line), "%s: %s", tr(STR_VQ_LINH_KHI), number);
  renderer.drawText(UI_12_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
  const bool hasNext = state_.realm < vanquyen::LAST_REALM;
  const uint32_t size = hasNext ? vanquyen::subStageSize(state_) : 0;
  const uint32_t done = hasNext ? std::min(vanquyen::subStageProgress(state_), size) : 0;
  formatNumber(done, number, sizeof(number));
  formatNumber(size, number2, sizeof(number2));
  if (compact) {
    if (hasNext) {
      std::snprintf(line, sizeof(line), "%s / %s", number, number2);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, line);
      renderer.drawText(SMALL_FONT_ID, x + width - textWidth, y + 2, line, true);
    }
    y += renderer.getLineHeight(UI_12_FONT_ID) + 2;
  } else {
    y += renderer.getLineHeight(UI_12_FONT_ID) + 6;
    if (hasNext) {
      std::snprintf(line, sizeof(line), "%s: %s / %s", tr(STR_VQ_NEXT_STAGE), number, number2);
      renderer.drawText(SMALL_FONT_ID, x, y, line, true);
      y += renderer.getLineHeight(SMALL_FONT_ID) + 4;
    }
  }
  if (hasNext) {
    const int barHeight = compact ? 12 : 16;
    drawBar(renderer, x, y, width, barHeight, done, size);
    y += barHeight + (compact ? 8 : GAP);
  }
  if (!compact) {
    std::snprintf(line, sizeof(line), "%s: %u · %s: %luh%02lu", tr(STR_VQ_BOOKS_DONE),
                  static_cast<unsigned>(state_.booksFinished), tr(STR_VQ_READ_MINUTES),
                  static_cast<unsigned long>(state_.lifetimeMinutes / 60),
                  static_cast<unsigned long>(state_.lifetimeMinutes % 60));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + GAP - 3;
  }
  return y - top;
}

// Streak, bùa, weekly challenge, rằm / mùng một.
int VanQuyenActivity::drawRhythm(const int x, const int top, const int width) {
  int y = top;
  char line[192];
  const int small = renderer.getLineHeight(SMALL_FONT_ID) + 3;
  const uint32_t today = vanquyen::VanQuyenService::localDay();
  if (today == 0) return drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_NO_CLOCK), 2);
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
  renderer.drawText(SMALL_FONT_ID, x, y, line, true,
                    weekDays >= vanquyen::WEEKLY_DAYS ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
  y += small;
  const int lunar = vanquyen::VanQuyenService::lunarDayOf(today);
  if (lunar == 1 || lunar == 15) {
    renderer.drawText(SMALL_FONT_ID, x, y, lunar == 1 ? tr(STR_VQ_LUNAR_FIRST) : tr(STR_VQ_LUNAR_FULL), true,
                      EpdFontFamily::BOLD);
    y += small;
  }
  return y - top;
}

// Linh căn: one bar per element, scaled to the strongest.
int VanQuyenActivity::drawRoots(const int x, const int top, const int width) {
  int y = top;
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
  if (state_.thienLinhCan > 0) {
    char line[64];
    std::snprintf(line, sizeof(line), tr(STR_VQ_THIEN_LINH_CAN),
                  vanquyen::elementName(static_cast<vanquyen::Element>(state_.thienLinhCan - 1)));
    renderer.drawText(SMALL_FONT_ID, x, y, line, true);
    y += renderer.getLineHeight(SMALL_FONT_ID) + 2;
  }
  return y - top;
}

// The công pháp of the book read last (this boot); nothing before a book was opened.
int VanQuyenActivity::drawCongPhap(const int x, const int top, const int width) {
  const auto& service = vanquyen::deviceVanQuyenService();
  if (service.lastBookHash() == 0 || service.lastBookTitle().empty()) return 0;
  char line[192];
  std::snprintf(line, sizeof(line), tr(STR_VQ_CONG_PHAP), service.lastBookTitle().c_str(),
                static_cast<unsigned>(vanquyen::congPhapTang(state_, service.lastBookHash())));
  return drawLines(SMALL_FONT_ID, x, top, width, line, 1);
}

// What comes next: no save yet, the peak, the trial, the breakthrough, or what it needs.
int VanQuyenActivity::drawGoal(const int x, const int top, const int width, const int maxLines, const int fontId) {
  char line[192];
  char number[24];
  if (!message_.empty()) return drawLines(fontId, x, top, width, message_.c_str(), maxLines, true);
  if (askRebirth_) return drawLines(fontId, x, top, width, tr(STR_VQ_REBIRTH_ASK), maxLines, true);
  if (fresh_) return drawLines(fontId, x, top, width, tr(STR_VQ_NO_SAVE), maxLines);
  if (state_.realm >= vanquyen::LAST_REALM) return drawLines(fontId, x, top, width, tr(STR_VQ_PEAK), maxLines);
  if (vanquyen::canBreakthrough(state_)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL_DONE), vanquyen::realmName(state_.realm + 1));
    return drawLines(fontId, x, top, width, line, maxLines, true);
  }
  if (vanquyen::trialOpen(state_)) {
    // Thiên kiếp: the reading trial runs.
    const auto& trial = vanquyen::trialFor(state_.realm + 1);
    const uint32_t today = vanquyen::VanQuyenService::localDay();
    const unsigned minutesToday = today != 0 && state_.dayIndex == today ? state_.minutesToday : 0U;
    std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL), vanquyen::realmName(state_.realm + 1),
                  static_cast<unsigned>(trial.minutesPerDay), static_cast<unsigned>(state_.trialDays),
                  static_cast<unsigned>(trial.days), minutesToday);
    int y = top + drawLines(fontId, x, top, width, line, maxLines, true) + 4;
    drawBar(renderer, x, y, width, 14, state_.trialDays, trial.days);
    return y + 14 - top;
  }
  const uint8_t next = state_.realm + 1;
  formatNumber(vanquyen::realmThreshold(state_, next), number, sizeof(number));
  // The threshold goes in as grouped text: its "%u" becomes the digits.
  std::string text = tr(STR_VQ_BREAK_NEEDS);
  const size_t first = text.find("%u");
  if (first != std::string::npos) text.replace(first, 2, number);
  std::snprintf(line, sizeof(line), text.c_str(), vanquyen::realmName(state_.realm + 1),
                static_cast<unsigned>(vanquyen::quyenNeeded(state_, next)));
  return drawLines(fontId, x, top, width, line, maxLines);
}

void VanQuyenActivity::drawHeader(const char* title) {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  renderer.fillRect(header.x, header.y, header.width, header.height, false);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, header, title, false);
  } else {
    GUI.drawHeader(renderer, header, title, nullptr);
  }
}

void VanQuyenActivity::drawHints() {
  const bool canBreak = !error_ && message_.empty() && vanquyen::canBreakthrough(state_);
  const bool canRebirth = !error_ && !fresh_ && message_.empty() && vanquyen::canChuyenThe(state_);
  const char* confirmLabel = !message_.empty() ? tr(STR_OK)
                             : canBreak        ? tr(STR_VQ_BREAKTHROUGH)
                             : canRebirth      ? tr(STR_VQ_REBIRTH)
                                               : "";
  const char* pageLabel = !artShown_ || !message_.empty() ? ""
                          : page_ == Page::Cave           ? tr(STR_VQ_PAGE_DETAILS)
                                                          : tr(STR_VQ_PAGE_CAVE);
  const auto labels = mappedInput.mapLabels(askRebirth_ ? tr(STR_CANCEL) : mappedInput.withBackArrow(tr(STR_BACK)), confirmLabel, pageLabel, "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
}

// One page with everything: no art on the SD card, or landscape.
void VanQuyenActivity::renderText(const bool clearGray) {
  renderer.clearScreen();
  drawHeader(tr(STR_VANQUYEN));
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int x = safe.x + 20;
  const int width = safe.width - 40;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 8;
  if (error_) {
    drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_SAVE_ERROR), 4);
  } else if (!message_.empty()) {
    drawLines(UI_12_FONT_ID, x, y, width, message_.c_str(), 4, true);
  } else {
    y += drawStage(x, y, width, false);
    char life[48];
    if (lifeLine(life, sizeof(life))) {
      renderer.drawText(SMALL_FONT_ID, x, y, life, true, EpdFontFamily::BOLD);
      y += renderer.getLineHeight(SMALL_FONT_ID) + 3;
    }
    y += drawRhythm(x, y, width);
    y += drawCongPhap(x, y, width) + GAP - 3;
    y += drawRoots(x, y, width) + GAP;
    drawGoal(x, y, width, 3, UI_12_FONT_ID);
  }
  drawHints();
  renderer.displayBuffer(clearGray ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
}

// Tu luyện: the reading rhythm, linh căn and công pháp, beside the cave page.
void VanQuyenActivity::renderDetails() {
  renderer.clearScreen();
  drawHeader(tr(STR_VQ_PAGE_DETAILS));
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int x = safe.x + 20;
  const int width = safe.width - 40;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 8;
  char line[96];
  renderer.drawText(UI_12_FONT_ID, x, y, tr(STR_VQ_RHYTHM), true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(UI_12_FONT_ID) + 4;
  y += drawRhythm(x, y, width);
  std::snprintf(line, sizeof(line), "%s: %u · %s: %luh%02lu", tr(STR_VQ_BOOKS_DONE),
                static_cast<unsigned>(state_.booksFinished), tr(STR_VQ_READ_MINUTES),
                static_cast<unsigned long>(state_.lifetimeMinutes / 60),
                static_cast<unsigned long>(state_.lifetimeMinutes % 60));
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 2);
  if (lifeLine(line, sizeof(line))) {
    renderer.drawText(SMALL_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(SMALL_FONT_ID);
  }
  y += GAP;
  y += drawRoots(x, y, width) + GAP;
  renderer.drawText(UI_12_FONT_ID, x, y, tr(STR_VQ_CONG_PHAP_TITLE), true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(UI_12_FONT_ID) + 4;
  y += drawCongPhap(x, y, width);
  unsigned mastered = 0;
  for (const auto& c : state_.congPhap) {
    if (c.bookHash != 0 && c.tang >= vanquyen::CONG_PHAP_TANG) ++mastered;
  }
  std::snprintf(line, sizeof(line), tr(STR_VQ_CONG_PHAP_MASTERED), mastered);
  renderer.drawText(SMALL_FONT_ID, x, y, line, true);
  drawHints();
  renderer.displayBuffer(artShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  artShown_ = true;  // still the art's pages: Left/Right goes back to the cave
}

// Động phủ: the cave in 4-level gray, the main figures in a panel under it.
bool VanQuyenActivity::renderCave(const char* artPath) {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const int artTop = header.y + header.height;
  const int screenWidth = renderer.getScreenWidth();
  const int panelBottom = renderer.getScreenHeight() - UITheme::getInstance().getMetrics().buttonHintsHeight - 4;
  const int artHeight = std::max(0, panelBottom - artTop - MIN_PANEL_HEIGHT);
  const int x = 16;
  const int width = screenWidth - 32;
  artShown_ = true;

  int panelTop = artTop + artHeight;
  const auto drawFrame = [&](bool /*grayscale*/, const bool completeFrame) {
    // The art is made to fit (scripts/generate_vanquyen_art.py).
    int shown = artHeight;
    if (!drawArt(renderer, artPath, artTop, artHeight, shown)) return false;
    panelTop = artTop + shown;
    if (!completeFrame) return true;
    // Panel and chrome: drawn on the B/W page (and the planes when the panel is absolute).
    renderer.fillRect(0, panelTop, screenWidth, renderer.getScreenHeight() - panelTop, false);
    renderer.drawLine(0, panelTop, screenWidth, panelTop, 2, true);
    drawHeader(tr(STR_VANQUYEN));
    int y = panelTop + 8;
    if (error_) {
      drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_SAVE_ERROR), 4);
    } else if (!message_.empty()) {
      drawLines(UI_12_FONT_ID, x, y, width, message_.c_str(), 4, true);
    } else {
      y += drawStage(x, y, width, true);
      char line[96];
      char life[48];
      if (lifeLine(life, sizeof(life))) {
        std::snprintf(line, sizeof(line), "%s: %u · %s", tr(STR_VQ_BOOKS_DONE),
                      static_cast<unsigned>(state_.booksFinished), life);
      } else {
        std::snprintf(line, sizeof(line), "%s: %u", tr(STR_VQ_BOOKS_DONE), static_cast<unsigned>(state_.booksFinished));
      }
      renderer.drawText(SMALL_FONT_ID, x, y, line, true);
      y += renderer.getLineHeight(SMALL_FONT_ID) + 2;
      const int congPhap = drawCongPhap(x, y, width);
      y += congPhap + (congPhap > 0 ? 6 : 4);
      drawGoal(x, y, width, 3, SMALL_FONT_ID);
    }
    drawHints();
    return true;
  };
  if (!renderImageViewerGrayscale(renderer, drawFrame)) {
    LOG_ERR("VQART", "Could not draw %s", artPath);
    renderer.setRenderMode(GfxRenderer::BW);
    return false;
  }
  return true;
}

// Đột phá: the whole storm, the new realm and the message in the white band.
bool VanQuyenActivity::renderBreakthrough(const char* artPath) {
  const int screenWidth = renderer.getScreenWidth();
  const int screenHeight = renderer.getScreenHeight();
  const int bandTop = screenHeight - screenHeight * BAND_PERCENT / 100;
  artShown_ = true;
  const auto drawFrame = [&](bool /*grayscale*/, const bool completeFrame) {
    int shown = screenHeight;
    if (!drawArt(renderer, artPath, 0, screenHeight, shown)) return false;
    if (!completeFrame) return true;
    const char* realm = messageTitle_.c_str();
    const int realmWidth = renderer.getTextWidth(LEXENDDECA_16_FONT_ID, realm, EpdFontFamily::BOLD);
    int y = bandTop + 12;
    renderer.drawText(LEXENDDECA_16_FONT_ID, (screenWidth - realmWidth) / 2, y, realm, true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(LEXENDDECA_16_FONT_ID) + 6;
    drawLines(UI_12_FONT_ID, 16, y, screenWidth - 32, message_.c_str(), 2);
    drawHints();
    return true;
  };
  if (!renderImageViewerGrayscale(renderer, drawFrame)) {
    LOG_ERR("VQART", "Could not draw %s", artPath);
    renderer.setRenderMode(GfxRenderer::BW);
    return false;
  }
  return true;
}

void VanQuyenActivity::render(RenderLock&&) {
  char path[48];
  const bool art = caveArtPath(renderer, path, sizeof(path));
  if (art && !message_.empty() && !error_) {
    char storm[48];
    if (artPath(renderer, "dot-pha", storm, sizeof(storm)) && renderBreakthrough(storm)) return;
  }
  if (art && page_ == Page::Details) {
    renderDetails();
    return;
  }
  // While the thiên kiếp trial runs (or is passed), the cave gives way to the storm.
  char storm[48];
  const bool trial = !fresh_ && !error_ && message_.empty() && state_.realm < vanquyen::LAST_REALM &&
                     vanquyen::trialOpen(state_) && artPath(renderer, "thien-kiep", storm, sizeof(storm));
  if (art && renderCave(trial ? storm : path)) return;
  const bool clearGray = artShown_;  // leaving the gray art for the text page
  artShown_ = false;
  renderText(clearGray);
}

#endif
