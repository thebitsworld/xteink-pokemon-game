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
// Beast and egg sprites: the large and small sizes (scripts/generate_vanquyen_art.py).
constexpr int SPRITE_LARGE = 256;
constexpr int SPRITE_SMALL = 128;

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

// A beast or egg sprite (its white is see-through) with its top-left corner
// at (left, top). Returns false when the file is missing or unreadable.
bool drawSprite(GfxRenderer& renderer, const char* path, const int left, const int top) {
  FsFile file;
  if (!Storage.openFileForRead("VQART", path, file)) return false;
  Bitmap bitmap(file, true, imageToneProfile(renderer.supportsAbsoluteGrayscale()));
  bool ok = bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getHeight() > 0;
  if (ok) {
    ok = renderer.drawBitmap(bitmap, left, top, 0, 0);
    if (ok && renderer.getRenderMode() == GfxRenderer::BW) {
      renderer.preserveImagePolarity(left, top, bitmap.getWidth(), bitmap.getHeight());
    }
  }
  file.close();
  return ok;
}

// A beast's art at its form: kind is "" (2-bit 256 px), "-1b", "-nho" or
// "-nho1b" (see scripts/generate_vanquyen_art.py).
bool beastArtPath(const GfxRenderer& renderer, const vanquyen::Beast& beast, const char* kind, char* out,
                  const size_t size) {
  char name[48];
  std::snprintf(name, sizeof(name), "thu-%s-%u%s", vanquyen::speciesSlug(beast.species),
                static_cast<unsigned>(vanquyen::beastForm(beast.level)) + 1U, kind);
  return artPath(renderer, name, out, size);
}

bool eggArtPath(const GfxRenderer& renderer, const vanquyen::Grade grade, char* out, const size_t size) {
  char name[32];
  std::snprintf(name, sizeof(name), "trung-%s-nho1b", vanquyen::gradeSlug(grade));
  return artPath(renderer, name, out, size);
}

}  // namespace

void VanQuyenActivity::onEnter() {
  Activity::onEnter();
  page_ = Page::Cave;
  view_ = BeastView::Main;
  reload();
  // Opening the game sees the eggs found: the card on Hôm nay stops saying so.
  if (!error_ && state_.newEggs > 0) {
    vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearNewEggs, 0, state_);
  }
  if (!error_) hatchMessage();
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
  const bool beasts = page_ == Page::Beasts && message_.empty() && !error_;
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    if (askRebirth_) {
      askRebirth_ = false;
      requestUpdate();
      return;
    }
    if (beasts) {
      // Back climbs Linh thú's lists, then returns to the cave.
      RenderLock lock(*this);
      if (confirmRow_ >= 0) {
        confirmRow_ = -1;
      } else if (view_ == BeastView::EggMenu) {
        openView(BeastView::Bag, 0);
      } else if (view_ != BeastView::Main) {
        openView(BeastView::Main, 0);
      } else {
        page_ = Page::Cave;
      }
      requestUpdate();
      return;
    }
    finish();
    return;
  }
  const bool tapped = mappedInput.wasScreenTapped(x, y);
  const bool confirm = mappedInput.wasReleased(MappedInputManager::Button::Confirm);
  if (beasts) {
    RenderLock lock(*this);  // rows_ is drawn on the render task
    beastsLoop(confirm, x, y, tapped);
    return;
  }
  if (message_.empty() && (mappedInput.wasReleased(MappedInputManager::Button::Left) ||
                           mappedInput.wasReleased(MappedInputManager::Button::Right))) {
    stepPage(mappedInput.wasReleased(MappedInputManager::Button::Right) ? 1 : -1);
    return;
  }
  if (!confirm && !tapped) return;
  if (!message_.empty()) {
    message_.clear();
    if (clearNewOnOk_) {
      clearNewOnOk_ = false;
      if (!vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearNew, 0, state_)) error_ = true;
    }
    requestUpdate();
    return;
  }
  if (!error_ && vanquyen::canBreakthrough(state_)) {
    if (vanquyen::deviceVanQuyenService().breakthrough(state_)) {
      char text[160];
      std::snprintf(text, sizeof(text), tr(STR_VQ_BREAK_DONE), vanquyen::realmName(state_.realm));
      message_ = text;
      messageTitle_ = vanquyen::realmName(state_.realm);
      stormMessage_ = true;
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
        stormMessage_ = true;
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
  renderer.drawText(NOTOSANS_16_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(NOTOSANS_16_FONT_ID) + (compact ? 6 : GAP);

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
  // Left/Right step through the pages; the label names the next one.
  char path[48];
  const bool art = caveArtPath(renderer, path, sizeof(path));
  const char* pageLabel = !message_.empty()                               ? ""
                          : page_ == Page::Cave && art                    ? tr(STR_VQ_PAGE_DETAILS)
                          : page_ == Page::Cave || page_ == Page::Details ? tr(STR_VQ_PAGE_BEASTS)
                                                                          : tr(STR_VQ_PAGE_CAVE);
  const auto labels = mappedInput.mapLabels(askRebirth_ ? tr(STR_CANCEL) : mappedInput.withBackArrow(tr(STR_BACK)),
                                            confirmLabel, pageLabel, "");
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
  renderer.displayBuffer(clearGray || grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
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
  renderer.displayBuffer(grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
  artShown_ = true;  // still the art's pages: onExit clears with a half refresh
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
  grayShown_ = true;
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
    const int realmWidth = renderer.getTextWidth(NOTOSANS_16_FONT_ID, realm, EpdFontFamily::BOLD);
    int y = bandTop + 12;
    renderer.drawText(NOTOSANS_16_FONT_ID, (screenWidth - realmWidth) / 2, y, realm, true, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(NOTOSANS_16_FONT_ID) + 6;
    drawLines(UI_12_FONT_ID, 16, y, screenWidth - 32, message_.c_str(), 2);
    drawHints();
    return true;
  };
  if (!renderImageViewerGrayscale(renderer, drawFrame)) {
    LOG_ERR("VQART", "Could not draw %s", artPath);
    renderer.setRenderMode(GfxRenderer::BW);
    return false;
  }
  grayShown_ = true;
  return true;
}

bool VanQuyenActivity::renderHatch(const char* artPath) {
  const int screenWidth = renderer.getScreenWidth();
  const int titleTop = 48;
  const int spriteTop = titleTop + renderer.getLineHeight(NOTOSANS_16_FONT_ID) + 24;
  artShown_ = true;
  const auto drawFrame = [&](bool /*grayscale*/, const bool completeFrame) {
    if (!drawSprite(renderer, artPath, (screenWidth - SPRITE_LARGE) / 2, spriteTop)) return false;
    if (!completeFrame) return true;
    const char* title = messageTitle_.c_str();
    const int titleWidth = renderer.getTextWidth(NOTOSANS_16_FONT_ID, title, EpdFontFamily::BOLD);
    renderer.drawText(NOTOSANS_16_FONT_ID, (screenWidth - titleWidth) / 2, titleTop, title, true, EpdFontFamily::BOLD);
    drawLines(UI_12_FONT_ID, 24, spriteTop + SPRITE_LARGE + 24, screenWidth - 48, message_.c_str(), 6);
    drawHints();
    return true;
  };
  if (!renderImageViewerGrayscale(renderer, drawFrame)) {
    LOG_ERR("VQART", "Could not draw %s", artPath);
    renderer.setRenderMode(GfxRenderer::BW);
    return false;
  }
  grayShown_ = true;
  return true;
}

void VanQuyenActivity::render(RenderLock&&) {
  if (page_ == Page::Beasts && message_.empty() && !error_) {
    renderBeasts();
    return;
  }
  char path[48];
  const bool art = caveArtPath(renderer, path, sizeof(path));
  if (art && !message_.empty() && !error_ && stormMessage_) {
    char storm[48];
    if (artPath(renderer, "dot-pha", storm, sizeof(storm)) && renderBreakthrough(storm)) return;
  }
  if (!message_.empty() && !error_ && clearNewOnOk_ && hatchBeast_ >= 0 && hatchBeast_ < state_.beastCount) {
    char hatch[64];
    if (beastArtPath(renderer, state_.beasts[hatchBeast_], "", hatch, sizeof(hatch)) && renderHatch(hatch)) return;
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

// --- Pages ---

void VanQuyenActivity::stepPage(const int direction) {
  char path[48];
  Page pages[3];
  int count = 0;
  pages[count++] = Page::Cave;
  if (caveArtPath(renderer, path, sizeof(path))) pages[count++] = Page::Details;
  pages[count++] = Page::Beasts;
  int index = 0;
  for (int i = 0; i < count; ++i) {
    if (pages[i] == page_) index = i;
  }
  {
    RenderLock lock(*this);
    page_ = pages[(index + direction + count) % count];
    askRebirth_ = false;
    if (page_ == Page::Beasts) openView(BeastView::Main, 0);
  }
  requestUpdate();
}

bool VanQuyenActivity::hatchMessage() {
  const vanquyen::Beast* first = nullptr;
  unsigned more = 0;
  for (uint8_t i = 0; i < state_.beastCount; ++i) {
    if ((state_.beasts[i].flags & vanquyen::BEAST_NEW) == 0) continue;
    if (first == nullptr) {
      first = &state_.beasts[i];
      hatchBeast_ = i;
    } else {
      ++more;
    }
  }
  if (first == nullptr) return false;
  char text[224];
  const bool banMenh = (first->flags & vanquyen::BEAST_BAN_MENH) != 0;
  int n = std::snprintf(text, sizeof(text), banMenh ? tr(STR_VQ_HATCHED_BAN_MENH) : tr(STR_VQ_HATCHED),
                        vanquyen::speciesName(first->species),
                        vanquyen::gradeName(static_cast<vanquyen::Grade>(first->grade)));
  if (more > 0 && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
    std::snprintf(text + n, sizeof(text) - static_cast<size_t>(n), tr(STR_VQ_HATCHED_MORE), more);
  }
  message_ = text;
  messageTitle_ = tr(STR_VQ_HATCH_TITLE);
  stormMessage_ = false;
  clearNewOnOk_ = true;
  page_ = Page::Cave;
  return true;
}

// --- Linh thú ---

namespace {

vanquyen::Grade gradeOf(const uint8_t g) { return static_cast<vanquyen::Grade>(g); }

// "Băng Giao · Linh · cấp 7"
std::string beastTitle(const vanquyen::Beast& beast) {
  char line[96];
  std::snprintf(line, sizeof(line), tr(STR_VQ_BEAST_LINE), vanquyen::speciesName(beast.species),
                vanquyen::gradeName(gradeOf(beast.grade)), static_cast<unsigned>(beast.level));
  return line;
}

// "Hộ pháp · Bản mệnh · kinh nghiệm 12/280"
std::string beastSubtitle(const vanquyen::State& state, const uint8_t index) {
  const vanquyen::Beast& beast = state.beasts[index];
  std::string out;
  if (state.hoPhap == index + 1) out += tr(STR_VQ_HO_PHAP);
  if ((beast.flags & vanquyen::BEAST_BAN_MENH) != 0) {
    if (!out.empty()) out += " · ";
    out += tr(STR_VQ_TAG_BAN_MENH);
  }
  if ((beast.flags & vanquyen::BEAST_CONTRACTED) == 0) {
    if (!out.empty()) out += " · ";
    out += tr(STR_VQ_TAG_VIEN);
  }
  if (!out.empty()) out += " · ";
  char line[64];
  const vanquyen::Grade grade = gradeOf(beast.grade);
  if (beast.level >= vanquyen::levelCap(grade)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BEAST_MAX), vanquyen::gradeName(grade));
  } else {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BEAST_EXP), static_cast<unsigned long>(beast.exp),
                  static_cast<unsigned long>(vanquyen::expForLevel(beast.level)));
  }
  out += line;
  return out;
}

bool freeIncubator(const vanquyen::State& state) {
  for (uint8_t i = 0; i < vanquyen::incubatorSlots(state); ++i) {
    if (state.incubators[i].grade == 0) return true;
  }
  return false;
}

}  // namespace

void VanQuyenActivity::openView(const BeastView view, const uint8_t arg) {
  view_ = view;
  viewArg_ = arg;
  selected_ = 0;
  firstRow_ = 0;
  confirmRow_ = -1;
  buildRows();
  // Start on the first row that does something (a beast's menu opens on its info row).
  for (int i = 0; i < static_cast<int>(rows_.size()); ++i) {
    if (rows_[i].kind != RowKind::Info) {
      selected_ = i;
      break;
    }
  }
}

void VanQuyenActivity::buildRows() {
  rows_.clear();
  char title[128];
  char subtitle[128];
  const auto add = [this](const std::string& t, const std::string& s, const RowKind kind, const uint8_t arg,
                          const vanquyen::BeastAction action = vanquyen::BeastAction::ClearNew,
                          const bool confirm = false) {
    Row row;
    row.title = t;
    row.subtitle = s;
    row.kind = kind;
    row.arg = arg;
    row.action = action;
    row.confirm = confirm;
    rows_.push_back(std::move(row));
  };
  switch (view_) {
    case BeastView::Main: {
      for (uint8_t i = 0; i < vanquyen::INCUBATOR_SLOTS; ++i) {
        const vanquyen::Incubator& slot = state_.incubators[i];
        if (slot.grade == 0 && i >= vanquyen::incubatorSlots(state_)) continue;
        if (slot.grade == 0) {
          std::snprintf(title, sizeof(title), tr(STR_VQ_INCUBATOR_EMPTY), static_cast<unsigned>(i) + 1U);
          add(title, tr(STR_VQ_INCUBATOR_PICK), RowKind::Incubator, i);
          continue;
        }
        const vanquyen::Grade grade = gradeOf(slot.grade - 1);
        const unsigned due = vanquyen::hatchMinutes(grade);
        std::snprintf(title, sizeof(title), tr(STR_VQ_INCUBATOR), static_cast<unsigned>(i) + 1U,
                      vanquyen::gradeName(grade), static_cast<unsigned>(slot.minutes), due);
        add(title, slot.minutes >= due ? tr(STR_VQ_INCUBATOR_WAIT) : tr(STR_VQ_INCUBATOR_READ), RowKind::Incubator, i);
      }
      unsigned eggs = 0;
      std::string counts;
      for (uint8_t g = 0; g < vanquyen::GRADE_COUNT; ++g) {
        eggs += state_.eggBag[g];
        std::snprintf(subtitle, sizeof(subtitle), "%s%s %u", g == 0 ? "" : " · ", vanquyen::gradeName(gradeOf(g)),
                      static_cast<unsigned>(state_.eggBag[g]));
        counts += subtitle;
      }
      std::snprintf(title, sizeof(title), tr(STR_VQ_EGG_BAG_LINE), eggs);
      add(title, counts, RowKind::Bag, 0);
      // The hộ pháp first, then the others in hatching order.
      if (state_.hoPhap != 0 && state_.hoPhap <= state_.beastCount) {
        const uint8_t i = static_cast<uint8_t>(state_.hoPhap - 1);
        add(beastTitle(state_.beasts[i]), beastSubtitle(state_, i), RowKind::Beast, i);
      }
      for (uint8_t i = 0; i < state_.beastCount; ++i) {
        if (state_.hoPhap == i + 1) continue;
        add(beastTitle(state_.beasts[i]), beastSubtitle(state_, i), RowKind::Beast, i);
      }
      break;
    }
    case BeastView::Bag:
      for (uint8_t g = 0; g < vanquyen::GRADE_COUNT; ++g) {
        if (state_.eggBag[g] == 0) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_EGG_ROW), vanquyen::gradeName(gradeOf(g)),
                      static_cast<unsigned>(state_.eggBag[g]));
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_EGG_ROW_SUB),
                      static_cast<unsigned>(vanquyen::hatchMinutes(gradeOf(g))),
                      static_cast<unsigned long>(vanquyen::refineLinhKhi(gradeOf(g))));
        add(title, subtitle, RowKind::EggGrade, g);
      }
      if (rows_.empty()) add(tr(STR_VQ_BAG_EMPTY), "", RowKind::Info, 0);
      break;
    case BeastView::EggMenu: {
      const uint8_t g = viewArg_;
      const vanquyen::Grade grade = gradeOf(g);
      if (state_.eggBag[g] > 0 && freeIncubator(state_)) {
        add(tr(STR_VQ_ACT_INCUBATE), "", RowKind::Action, g, vanquyen::BeastAction::PlaceEgg);
      }
      if (g + 1 < vanquyen::GRADE_COUNT && state_.eggBag[g] >= vanquyen::EGG_FUSE_COUNT) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_FUSE), vanquyen::gradeName(gradeOf(g + 1)));
        add(title, "", RowKind::Action, g, vanquyen::BeastAction::FuseEggs);
      }
      if (state_.eggBag[g] > 0) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_REFINE),
                      static_cast<unsigned long>(vanquyen::refineLinhKhi(grade)));
        add(title, "", RowKind::Action, g, vanquyen::BeastAction::RefineEgg, true);
      }
      if (rows_.empty()) add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
      break;
    }
    case BeastView::SlotMenu: {
      const vanquyen::Incubator& slot = state_.incubators[viewArg_ % vanquyen::INCUBATOR_SLOTS];
      if (slot.grade != 0) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_TAKE_BACK), static_cast<unsigned>(slot.minutes));
        add(title, "", RowKind::Action, viewArg_, vanquyen::BeastAction::TakeEggBack, slot.minutes > 0);
      } else {
        add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
      }
      break;
    }
    case BeastView::BeastMenu: {
      const uint8_t i = viewArg_;
      if (i >= state_.beastCount) {
        add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
        break;
      }
      const vanquyen::Beast& beast = state_.beasts[i];
      const bool contracted = (beast.flags & vanquyen::BEAST_CONTRACTED) != 0;
      const bool banMenh = (beast.flags & vanquyen::BEAST_BAN_MENH) != 0;
      add(beastTitle(beast), beastSubtitle(state_, i), RowKind::Info, i);
      if (contracted && state_.hoPhap != i + 1) {
        add(tr(STR_VQ_ACT_HO_PHAP), "", RowKind::Action, i, vanquyen::BeastAction::SetHoPhap);
      }
      if (!contracted && vanquyen::contractedCount(state_) < vanquyen::contractSlots(state_)) {
        add(tr(STR_VQ_ACT_CONTRACT), "", RowKind::Action, i, vanquyen::BeastAction::Contract);
      }
      if (contracted && !banMenh && vanquyen::vienCount(state_) < vanquyen::VIEN_MAX) {
        add(tr(STR_VQ_ACT_TO_VIEN), "", RowKind::Action, i, vanquyen::BeastAction::SendToVien);
      }
      if (!banMenh) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_RELEASE),
                      static_cast<unsigned long>(vanquyen::releaseLinhKhi(beast)),
                      static_cast<unsigned>(vanquyen::releaseYeuDan(beast)));
        add(title, "", RowKind::Action, i, vanquyen::BeastAction::Release, true);
      }
      if (rows_.size() == 1) add(banMenh ? tr(STR_VQ_BAN_MENH_STAYS) : tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
      break;
    }
  }
  if (selected_ >= static_cast<int>(rows_.size())) selected_ = std::max(0, static_cast<int>(rows_.size()) - 1);
}

void VanQuyenActivity::activateRow(const int index) {
  if (index < 0 || index >= static_cast<int>(rows_.size())) return;
  const Row row = rows_[index];
  switch (row.kind) {
    case RowKind::Info:
      return;
    case RowKind::Incubator:
      if (state_.incubators[row.arg].grade != 0) {
        openView(BeastView::SlotMenu, row.arg);
      } else {
        openView(BeastView::Bag, 0);
      }
      return;
    case RowKind::Bag:
      openView(BeastView::Bag, 0);
      return;
    case RowKind::Beast:
      openView(BeastView::BeastMenu, row.arg);
      return;
    case RowKind::EggGrade:
      openView(BeastView::EggMenu, row.arg);
      return;
    case RowKind::Action:
      break;
  }
  if (row.confirm && confirmRow_ != index) {
    confirmRow_ = index;
    return;
  }
  confirmRow_ = -1;
  if (!vanquyen::deviceVanQuyenService().beastAction(row.action, row.arg, state_)) {
    LOG_ERR("VanQuyen", "Beast action %u on %u failed", static_cast<unsigned>(row.action),
            static_cast<unsigned>(row.arg));
    openView(BeastView::Main, 0);
    return;
  }
  // Back to the list the action came from, or to the main one.
  if (view_ == BeastView::EggMenu && row.action != vanquyen::BeastAction::PlaceEgg) {
    openView(BeastView::Bag, 0);
    if (rows_.size() == 1 && rows_[0].kind == RowKind::Info) openView(BeastView::Main, 0);
  } else {
    openView(BeastView::Main, 0);
  }
}

bool VanQuyenActivity::beastsLoop(const bool confirm, const int tapX, const int tapY, const bool tapped) {
  const int count = static_cast<int>(rows_.size());
  if (count == 0) buildRows();
  if (mappedInput.wasReleased(MappedInputManager::Button::Down) ||
      mappedInput.wasReleased(MappedInputManager::Button::Right)) {
    if (count > 0) selected_ = (selected_ + 1) % count;
    confirmRow_ = -1;
    requestUpdate();
    return true;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Up) ||
      mappedInput.wasReleased(MappedInputManager::Button::Left)) {
    if (count > 0) selected_ = (selected_ + count - 1) % count;
    confirmRow_ = -1;
    requestUpdate();
    return true;
  }
  if (tapped) {
    if (tapY < rowsTop_ || rowHeight_ <= 0) return false;
    const int row = firstRow_ + (tapY - rowsTop_) / rowHeight_;
    if (row >= firstRow_ + rowsShown_ || row >= count) return false;
    (void)tapX;
    if (row != selected_) confirmRow_ = -1;
    selected_ = row;
    activateRow(row);
    requestUpdate();
    return true;
  }
  if (confirm) {
    activateRow(selected_);
    requestUpdate();
    return true;
  }
  return false;
}

void VanQuyenActivity::renderBeasts() {
  if (rows_.empty()) buildRows();
  renderer.clearScreen();
  char title[96];
  switch (view_) {
    case BeastView::Main:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_BEASTS));
      break;
    case BeastView::Bag:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_EGG_BAG));
      break;
    case BeastView::EggMenu:
      std::snprintf(title, sizeof(title), tr(STR_VQ_EGG_TITLE), vanquyen::gradeName(gradeOf(viewArg_)));
      break;
    case BeastView::SlotMenu:
      std::snprintf(title, sizeof(title), tr(STR_VQ_SLOT_TITLE), static_cast<unsigned>(viewArg_) + 1U);
      break;
    case BeastView::BeastMenu:
      std::snprintf(title, sizeof(title), "%s",
                    viewArg_ < state_.beastCount ? vanquyen::speciesName(state_.beasts[viewArg_].species) : "");
      break;
  }
  drawHeader(title);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int x = safe.x + 20;
  const int width = safe.width - 40;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 8;
  const int small = renderer.getLineHeight(SMALL_FONT_ID) + 3;
  char line[192];
  // The art, when it is on the SD card: the hộ pháp's card on the main page,
  // the beast large in its menu, the egg in the egg and slot menus.
  char art[64];
  const int screenWidth = renderer.getScreenWidth();
  if (view_ == BeastView::Main) {
    const vanquyen::Beast* guard = vanquyen::hoPhapBeast(state_);
    if (guard != nullptr && beastArtPath(renderer, *guard, "-nho1b", art, sizeof(art)) &&
        drawSprite(renderer, art, x, y)) {
      const int textX = x + SPRITE_SMALL + GAP;
      const int textWidth = width - SPRITE_SMALL - GAP;
      int textY = y + 6;
      textY += drawLines(UI_12_FONT_ID, textX, textY, textWidth, tr(STR_VQ_HO_PHAP), 1, true) + 4;
      textY += drawLines(SMALL_FONT_ID, textX, textY, textWidth, beastTitle(*guard).c_str(), 2) + 2;
      drawLines(SMALL_FONT_ID, textX, textY, textWidth,
                beastSubtitle(state_, static_cast<uint8_t>(guard - state_.beasts)).c_str(), 3);
      y += SPRITE_SMALL + 8;
    }
  } else if (view_ == BeastView::BeastMenu) {
    if (viewArg_ < state_.beastCount && beastArtPath(renderer, state_.beasts[viewArg_], "-1b", art, sizeof(art)) &&
        drawSprite(renderer, art, (screenWidth - SPRITE_LARGE) / 2, y - 8)) {
      y += SPRITE_LARGE - 8;
    }
  } else if (view_ == BeastView::EggMenu || view_ == BeastView::SlotMenu) {
    int grade = view_ == BeastView::EggMenu ? viewArg_ : -1;
    if (view_ == BeastView::SlotMenu && viewArg_ < vanquyen::INCUBATOR_SLOTS) {
      grade = state_.incubators[viewArg_].grade - 1;
    }
    if (grade >= 0 && eggArtPath(renderer, gradeOf(static_cast<uint8_t>(grade)), art, sizeof(art)) &&
        drawSprite(renderer, art, (screenWidth - SPRITE_SMALL) / 2, y)) {
      y += SPRITE_SMALL + 4;
    }
  }
  if (view_ == BeastView::Main) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BEAST_COUNTS), static_cast<unsigned>(vanquyen::contractedCount(state_)),
                  static_cast<unsigned>(vanquyen::contractSlots(state_)),
                  static_cast<unsigned>(vanquyen::vienCount(state_)), static_cast<unsigned>(vanquyen::VIEN_MAX),
                  static_cast<unsigned>(state_.yeuDan));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
    std::snprintf(line, sizeof(line), tr(STR_VQ_NEXT_EGG),
                  static_cast<unsigned>(vanquyen::EGG_ROLL_MINUTES - state_.eggRollMinutes),
                  static_cast<unsigned>(std::min<uint8_t>(state_.eggMisses, vanquyen::EGG_MISSES_BEFORE_GUARANTEE)),
                  static_cast<unsigned>(vanquyen::EGG_MISSES_BEFORE_GUARANTEE));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
    if (vanquyen::beastsAsleep(state_, vanquyen::VanQuyenService::localDay())) {
      y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_ASLEEP), 2, true) + 2;
    }
    if (state_.beastCount == 0) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_NO_BEAST), 3) + 2;
    if (!vanquyen::roomForBeast(state_)) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_NO_ROOM), 2, true) + 2;
  } else if (view_ == BeastView::Bag && freeIncubator(state_) == false) {
    y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_NO_FREE_SLOT), 2) + 2;
  }
  if (confirmRow_ >= 0) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_CONFIRM_AGAIN), 2, true) + 2;
  (void)small;
  y += 6;

  // The rows: title and subtitle, the selection inverted.
  const int bottom = renderer.getScreenHeight() - UITheme::getInstance().getMetrics().buttonHintsHeight - 4;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int subHeight = renderer.getLineHeight(SMALL_FONT_ID);
  rowHeight_ = titleHeight + subHeight + 12;
  rowsTop_ = y;
  rowsShown_ = std::max(1, (bottom - y) / rowHeight_);
  const int count = static_cast<int>(rows_.size());
  if (selected_ < firstRow_) firstRow_ = selected_;
  if (selected_ >= firstRow_ + rowsShown_) firstRow_ = selected_ - rowsShown_ + 1;
  firstRow_ = std::max(0, std::min(firstRow_, std::max(0, count - rowsShown_)));
  for (int i = firstRow_; i < count && i < firstRow_ + rowsShown_; ++i) {
    const Row& row = rows_[i];
    const int top = rowsTop_ + (i - firstRow_) * rowHeight_;
    const bool sel = i == selected_ && row.kind != RowKind::Info;
    if (sel) {
      renderer.fillRect(x - 8, top, width + 16, rowHeight_ - 4, true);
    } else {
      renderer.drawLine(x - 8, top + rowHeight_ - 3, x + width + 8, top + rowHeight_ - 3, 1, true);
    }
    const auto titleLines =
        renderer.wrappedText(UI_12_FONT_ID, row.title.c_str(), width, 1,
                             row.kind == RowKind::Info ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    if (!titleLines.empty()) {
      renderer.drawText(UI_12_FONT_ID, x, top + 4, titleLines[0].c_str(), !sel,
                        row.kind == RowKind::Info ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR);
    }
    if (!row.subtitle.empty()) {
      const auto subLines = renderer.wrappedText(SMALL_FONT_ID, row.subtitle.c_str(), width, 1);
      if (!subLines.empty()) renderer.drawText(SMALL_FONT_ID, x, top + 4 + titleHeight, subLines[0].c_str(), !sel);
    }
  }
  if (count > rowsShown_) {
    std::snprintf(line, sizeof(line), "%d/%d", selected_ + 1, count);
    const int w = renderer.getTextWidth(SMALL_FONT_ID, line);
    renderer.drawText(SMALL_FONT_ID, x + width - w, bottom - subHeight, line, true);
  }

  const char* confirmLabel = selected_ < count && rows_[selected_].kind != RowKind::Info ? tr(STR_SELECT) : "";
  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), confirmLabel, tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
  renderer.displayBuffer(grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
}

#endif
