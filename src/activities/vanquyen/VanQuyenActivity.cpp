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

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/util/ImageViewerGrayscale.h"
#include "components/TouchActionButtons.h"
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
// Item icons beside a row's text, and the smaller ones on the battle screen.
constexpr int ICON = 48;
constexpr int ICON_SMALL = 32;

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

// Landscape Động phủ: the art's share of the screen width (LAND_ART_SHARE in
// scripts/generate_vanquyen_art.py), the figures on the right.
constexpr int LAND_ART_PERCENT = 59;

bool isLandscape(const GfxRenderer& renderer) { return renderer.getScreenWidth() > renderer.getScreenHeight(); }

// One of the art files for this screen, or false (not on the SD card). Files
// are named by the portrait width (the short side) in both orientations. See
// scripts/generate_vanquyen_art.py.
bool artPath(const GfxRenderer& renderer, const char* name, char* out, const size_t size) {
  std::snprintf(out, size, "/vanquyen/%s-%d.bmp", name,
                std::min(renderer.getScreenWidth(), renderer.getScreenHeight()));
  return Storage.exists(out);
}

// A background (dong-phu, thien-kiep, dot-pha): in landscape its "-ngang" file.
bool backgroundPath(const GfxRenderer& renderer, const char* name, char* out, const size_t size) {
  char full[32];
  std::snprintf(full, sizeof(full), "%s%s", name, isLandscape(renderer) ? "-ngang" : "");
  return artPath(renderer, full, out, size);
}

// Động phủ's art: its pages exist only with it.
bool caveArtPath(const GfxRenderer& renderer, char* out, const size_t size) {
  return backgroundPath(renderer, "dong-phu", out, size);
}

// Draws a 2-bit art file at (left, top), `shown` rows of it (trimmed evenly at
// the top and bottom when the file is taller), centred when left < 0. Returns
// false when unreadable.
bool drawArt(GfxRenderer& renderer, const char* path, const int top, const int maxRows, int& shownRows,
             const int artLeft = -1) {
  FsFile file;
  if (!Storage.openFileForRead("VQART", path, file)) return false;
  Bitmap bitmap(file, true, imageToneProfile(renderer.supportsAbsoluteGrayscale()));
  bool ok = bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getHeight() > 0;
  if (ok) {
    const int screenWidth = renderer.getScreenWidth();
    const int shown = std::min(bitmap.getHeight(), maxRows);
    const float cropY = 1.0f - static_cast<float>(shown) / static_cast<float>(bitmap.getHeight());
    const int left = artLeft >= 0 ? artLeft : std::max(0, (screenWidth - bitmap.getWidth()) / 2);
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

// A yêu thú's small 1-bit art at the form for the cultivator's realm:
// 1 to Kết Đan, 2 to Luyện Hư, 3 from Hợp Thể.
bool enemyArtPath(const GfxRenderer& renderer, const uint8_t species, const uint8_t realm, char* out,
                  const size_t size) {
  char name[48];
  const unsigned form = realm <= 2 ? 1U : realm <= 5 ? 2U : 3U;
  std::snprintf(name, sizeof(name), "thu-%s-%u-nho1b", vanquyen::speciesSlug(species), form);
  return artPath(renderer, name, out, size);
}

void drawHpBar(GfxRenderer& renderer, const int font, const int x, const int y, const int width, const char* label,
               const uint32_t hp, const uint32_t max) {
  char numbers[32];
  std::snprintf(numbers, sizeof(numbers), "%lu/%lu", static_cast<unsigned long>(hp), static_cast<unsigned long>(max));
  renderer.drawText(font, x, y, label, true, EpdFontFamily::BOLD);
  const int w = renderer.getTextWidth(font, numbers);
  renderer.drawText(font, x + width - w, y, numbers, true);
  drawBar(renderer, x, y + renderer.getLineHeight(font) + 2, width, 12, hp, max);
}

bool eggArtPath(const GfxRenderer& renderer, const vanquyen::Grade grade, char* out, const size_t size) {
  char name[32];
  std::snprintf(name, sizeof(name), "trung-%s-nho1b", vanquyen::gradeSlug(grade));
  return artPath(renderer, name, out, size);
}

// Art names of the item icons (scripts/generate_vanquyen_art.py): "-icon" is
// 48 px, "-icon32" 32 px.
const char* elementSlug(const vanquyen::Element element) {
  static constexpr const char* SLUGS[vanquyen::ELEMENT_COUNT] = {"kim", "moc", "thuy", "hoa", "tho"};
  return SLUGS[static_cast<uint8_t>(element) % vanquyen::ELEMENT_COUNT];
}

std::string herbIcon(const vanquyen::Element element) {
  return std::string("thao-duoc-") + elementSlug(element) + "-icon";
}

std::string pillIcon(const vanquyen::Pill pill) {
  static constexpr const char* SLUGS[vanquyen::PILL_COUNT] = {"tu-khi", "linh-thu", "ho-mach", "boi-nguyen", "tay-tuy"};
  return std::string("dan-") + SLUGS[static_cast<uint8_t>(pill) % vanquyen::PILL_COUNT] + "-icon";
}

std::string pbIcon(const uint8_t item) {
  static constexpr const char* KINDS[vanquyen::PHAP_BAO_KINDS] = {"kiem", "an", "thuan", "giap", "ngoa", "chau"};
  return std::string("phap-bao-") + elementSlug(vanquyen::phapBaoElement(item)) + "-" +
         KINDS[static_cast<uint8_t>(vanquyen::phapBaoKind(item)) % vanquyen::PHAP_BAO_KINDS] + "-icon";
}

std::string elementIcon(const vanquyen::Element element, const bool small) {
  return std::string("he-") + elementSlug(element) + (small ? "-icon32" : "-icon");
}

}  // namespace

void VanQuyenActivity::onEnter() {
  Activity::onEnter();
  page_ = Page::Cave;
  view_ = BeastView::Main;
  reload();
  exploring_ = false;
  hatchAfterMessage_ = false;
  // The day's cơ duyên opens with the game (its egg or pháp bảo is seen with it).
  const bool coDuyen = !error_ && !fresh_ && coDuyenMessage();
  // Opening the game sees the eggs found: the card on Hôm nay stops saying so.
  if (!error_ && (state_.newEggs > 0 || state_.newPhapBao > 0)) {
    vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearNewEggs, 0, state_);
  }
  if (coDuyen) {
    hatchAfterMessage_ = true;
  } else if (!error_) {
    hatchMessage();
  }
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
  // The screens around the game (and the sleep screen) are portrait.
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
}

uint8_t VanQuyenActivity::wantedOrientation() const {
  const uint8_t reader = SETTINGS.orientation;
  const bool readerLandscape =
      reader == CrossPointSettings::LANDSCAPE_CW || reader == CrossPointSettings::LANDSCAPE_CCW;
  switch (SETTINGS.vanQuyenOrientation) {
    case 1:
      return CrossPointSettings::PORTRAIT;
    case 2:  // the reader's landscape side when it reads in landscape
      return readerLandscape ? reader : static_cast<uint8_t>(CrossPointSettings::LANDSCAPE_CW);
    default:
      if (sensorOrientation_ >= 0) return static_cast<uint8_t>(sensorOrientation_);
      return reader < CrossPointSettings::ORIENTATION_COUNT ? reader
                                                            : static_cast<uint8_t>(CrossPointSettings::PORTRAIT);
  }
}

bool VanQuyenActivity::landscape() const { return isLandscape(renderer); }

namespace {

bool inRect(const Rect& r, const int x, const int y) {
  return r.width > 0 && x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}

// Button and tab height, and the gap around buttons (scaled on the Plus).
int touchButtonHeight() { return TouchActionButtons::defaultHeight(); }
int touchGap() { return std::max(8, TouchActionButtons::defaultGap() / 2); }

}  // namespace

bool VanQuyenActivity::touch() const { return mappedInput.hasTouchHardware(); }

bool VanQuyenActivity::tabsShown() const {
  if (!touch() || battling_ || exploring_ || error_ || !message_.empty()) return false;
  BeastView parent = BeastView::Main;
  return !(listPage() && parentView(parent));
}

Rect VanQuyenActivity::tabCell(const int index, const int count) const {
  const int w = renderer.getScreenWidth();
  const int h = touchButtonHeight();
  const int left = index * w / count;
  return Rect{left, renderer.getScreenHeight() - h, (index + 1) * w / count - left, h};
}

void VanQuyenActivity::drawTabs() {
  if (!tabsShown()) return;
  Page pages[PAGE_MAX];
  const int count = pageOrder(pages);
  const int w = renderer.getScreenWidth();
  const int top = renderer.getScreenHeight() - touchButtonHeight();
  renderer.fillRect(0, top, w, touchButtonHeight(), false);
  renderer.drawLine(0, top, w, top, 2, true);
  const int textTop = top + (touchButtonHeight() - renderer.getLineHeight(SMALL_FONT_ID)) / 2;
  for (int i = 0; i < count; ++i) {
    const Rect c = tabCell(i, count);
    const bool on = pages[i] == page_;
    if (on) {
      renderer.fillRect(c.x, c.y + 2, c.width, c.height - 2, true);
    } else if (i > 0 && pages[i - 1] != page_) {
      renderer.drawLine(c.x, c.y + 14, c.x, c.y + c.height - 14, 1, true);
    }
    const auto style = on ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const std::string label = renderer.truncatedText(SMALL_FONT_ID, pageLabel(pages[i]), c.width - 6, style);
    const int lw = renderer.getTextWidth(SMALL_FONT_ID, label.c_str(), style);
    renderer.drawText(SMALL_FONT_ID, c.x + (c.width - lw) / 2, textTop, label.c_str(), !on, style);
  }
}

int VanQuyenActivity::bottomReserve() const {
  if (!touch()) return UITheme::getInstance().getMetrics().buttonHintsHeight;
  return tabsShown() ? touchButtonHeight() : 0;
}

const char* VanQuyenActivity::caveAction() const {
  if (error_) return nullptr;
  if (!message_.empty()) return tr(STR_OK);
  if (page_ != Page::Cave) return nullptr;
  if (vanquyen::canBreakthrough(state_)) return tr(STR_VQ_BREAKTHROUGH);
  if (!fresh_ && vanquyen::encounterCount(state_) > 0) return tr(STR_VQ_FIGHT);
  if (!fresh_ && vanquyen::canChuyenThe(state_)) return tr(STR_VQ_REBIRTH);
  return nullptr;
}

int VanQuyenActivity::actionReserve() const {
  return touch() && caveAction() != nullptr ? touchButtonHeight() + 2 * touchGap() : 0;
}

// The action button over the tabs (on the cave's right column in landscape); while a chuyển thế waits for its
// confirmation, Hủy takes its left third.
Rect VanQuyenActivity::actionRect(const bool cancel) const {
  const int w = renderer.getScreenWidth();
  int left = 16;
  const int right = w - 16;
  if (landscape() && message_.empty() && page_ == Page::Cave) left = w * LAND_ART_PERCENT / 100 + 16;
  const int h = touchButtonHeight();
  const int top = renderer.getScreenHeight() - bottomReserve() - touchGap() - h;
  if (askRebirth_ && message_.empty()) {
    const int split = left + (right - left) / 3;
    return cancel ? Rect{left, top, split - left - touchGap(), h} : Rect{split, top, right - split, h};
  }
  return cancel ? Rect{} : Rect{left, top, right - left, h};
}

void VanQuyenActivity::drawTouchButton(const Rect& r, const char* title, const char* sub, const bool primary) {
  if (r.width <= 0 || title == nullptr || title[0] == '\0') return;
  renderer.fillRoundedRect(r.x, r.y, r.width, r.height, 10, primary ? Color::Black : Color::White);
  renderer.drawRoundedRect(r.x, r.y, r.width, r.height, 2, 10, true);
  const auto style = EpdFontFamily::BOLD;
  const int titleH = renderer.getLineHeight(UI_12_FONT_ID);
  const bool hasSub = sub != nullptr && sub[0] != '\0';
  const int subH = hasSub ? renderer.getLineHeight(SMALL_FONT_ID) : 0;
  const int top = r.y + (r.height - titleH - subH) / 2;
  const std::string t = renderer.truncatedText(UI_12_FONT_ID, title, r.width - 16, style);
  renderer.drawText(UI_12_FONT_ID, r.x + (r.width - renderer.getTextWidth(UI_12_FONT_ID, t.c_str(), style)) / 2, top,
                    t.c_str(), !primary, style);
  if (hasSub) {
    const std::string u = renderer.truncatedText(SMALL_FONT_ID, sub, r.width - 16);
    renderer.drawText(SMALL_FONT_ID, r.x + (r.width - renderer.getTextWidth(SMALL_FONT_ID, u.c_str())) / 2,
                      top + titleH, u.c_str(), !primary);
  }
}

MappedInputManager::SwipeDir VanQuyenActivity::swipe() const {
  using Dir = MappedInputManager::SwipeDir;
  if (!touch()) return Dir::None;
  Dir dir = Dir::None;
  int sx = 0, sy = 0, ex = 0, ey = 0;
  if (!mappedInput.wasSwipeWithPoints(dir, sx, sy, ex, ey)) return Dir::None;
  if (dir == Dir::Right && sx < renderer.getScreenWidth() * 6 / 100) return Dir::None;
  return dir;
}

bool VanQuyenActivity::edgeBack() const {
  using Dir = MappedInputManager::SwipeDir;
  if (!touch()) return false;
  Dir dir = Dir::None;
  int sx = 0, sy = 0, ex = 0, ey = 0;
  return mappedInput.wasSwipeWithPoints(dir, sx, sy, ex, ey) && dir == Dir::Right &&
         sx < renderer.getScreenWidth() * 6 / 100;
}

// Tabs and swipes on the pages; true when one was used.
bool VanQuyenActivity::touchNavigation() {
  using Dir = MappedInputManager::SwipeDir;
  if (!touch()) return false;
  const Dir dir = swipe();
  if (tabsShown()) {
    if (dir == Dir::Left || dir == Dir::Right) {
      stepPage(dir == Dir::Left ? 1 : -1);
      return true;
    }
    Page pages[PAGE_MAX];
    const int count = pageOrder(pages);
    for (int i = 0; i < count; ++i) {
      const Rect c = tabCell(i, count);
      if (mappedInput.wasTapInRect(c.x, c.y, c.width, c.height)) {
        if (pages[i] != page_) setPage(i);
        return true;
      }
    }
  }
  if (listPage() && (dir == Dir::Up || dir == Dir::Down)) {
    RenderLock lock(*this);
    const int count = static_cast<int>(rows_.size());
    const int step = std::max(1, rowsShown_ - 1);
    firstRow_ =
        dir == Dir::Up ? std::min(firstRow_ + step, std::max(0, count - rowsShown_)) : std::max(0, firstRow_ - step);
    selected_ = std::min(firstRow_, std::max(0, count - 1));
    confirmRow_ = -1;
    requestUpdate();
    return true;
  }
  return false;
}

bool VanQuyenActivity::released(const MappedInputManager::Button button) const {
  return mappedInput.wasReleased(button);
}

bool VanQuyenActivity::screenTapped(int& x, int& y) const { return mappedInput.wasScreenTapped(x, y); }

void VanQuyenActivity::drawButtons(const MappedInputManager::Label back, const MappedInputManager::Label confirm,
                                   const MappedInputManager::Label previous, const MappedInputManager::Label next) {
  if (touch()) return;  // touch readers: tabs and buttons on the screen instead
  const auto labels = mappedInput.mapLabels(back, confirm, previous, next);
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, true);
}

// Auto: the tilt sensor (where it turns screens other than a reader) turns the game.
bool VanQuyenActivity::handleAutoOrientation(const uint8_t orientation) {
  if (SETTINGS.vanQuyenOrientation != 0 || orientation > CrossPointSettings::LANDSCAPE_CCW ||
      orientation == wantedOrientation()) {
    return false;
  }
  sensorOrientation_ = orientation;
  requestUpdate();
  return true;
}

int VanQuyenActivity::autoRotateFrom() const { return SETTINGS.vanQuyenOrientation == 0 ? wantedOrientation() : -1; }

void VanQuyenActivity::reload() {
  const auto status = vanquyen::deviceVanQuyenService().load(state_);
  error_ = status == vanquyen::LoadStatus::Error;
  fresh_ = status == vanquyen::LoadStatus::Fresh;
}

void VanQuyenActivity::loop() {
  if (battling_) {
    battleLoop();
    return;
  }
  if (exploring_) {
    mapLoop();
    return;
  }
  if (touchNavigation()) return;
  int x = 0;
  int y = 0;
  const bool beasts = listPage();
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) || released(MappedInputManager::Button::Back) ||
      edgeBack()) {
    if (askRebirth_) {
      askRebirth_ = false;
      requestUpdate();
      return;
    }
    if (beasts) {
      // Back climbs Linh thú's lists, then returns to the cave.
      RenderLock lock(*this);
      BeastView parent = BeastView::Main;
      if (confirmRow_ >= 0) {
        confirmRow_ = -1;
      } else if (parentView(parent)) {
        const uint8_t arg = parent == BeastView::CraftList || parent == BeastView::PbBag ? 0 : viewArg_;
        openView(parent, arg);
      } else {
        page_ = Page::Cave;
      }
      requestUpdate();
      return;
    }
    finish();
    return;
  }
  const bool tapped = screenTapped(x, y);
  const bool confirm = released(MappedInputManager::Button::Confirm);
  if (beasts) {
    // On a page's main list Left/Right step through the pages, as on Động phủ
    // (the side buttons move the selection); in the lists under it they move
    // the selection.
    BeastView parent = BeastView::Main;
    if (!parentView(parent) &&
        (released(MappedInputManager::Button::Left) || released(MappedInputManager::Button::Right))) {
      stepPage(released(MappedInputManager::Button::Right) ? 1 : -1);
      return;
    }
    RenderLock lock(*this);  // rows_ is drawn on the render task
    beastsLoop(confirm, x, y, tapped);
    return;
  }
  if (message_.empty() && (released(MappedInputManager::Button::Left) || released(MappedInputManager::Button::Right))) {
    stepPage(released(MappedInputManager::Button::Right) ? 1 : -1);
    return;
  }
  // Touch: the cave acts on its button only; a tap anywhere closes a message.
  bool act = confirm;
  if (tapped) {
    if (!touch() || !message_.empty()) {
      act = true;
    } else if (askRebirth_ && inRect(actionRect(true), x, y)) {
      askRebirth_ = false;
      requestUpdate();
      return;
    } else if (caveAction() != nullptr && inRect(actionRect(false), x, y)) {
      act = true;
    }
  }
  if (!act) return;
  if (!message_.empty()) {
    message_.clear();
    if (clearNewOnOk_) {
      clearNewOnOk_ = false;
      if (!vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearNew, 0, state_)) error_ = true;
    }
    if (hatchAfterMessage_) {
      hatchAfterMessage_ = false;
      if (!error_) hatchMessage();
    }
    requestUpdate();
    return;
  }
  // Đột phá is the thiên kiếp boss fight; Nghênh chiến meets the first yêu thú waiting.
  if (!error_ && (vanquyen::canBreakthrough(state_) || (!fresh_ && vanquyen::encounterCount(state_) > 0))) {
    RenderLock lock(*this);
    startBattle(vanquyen::canBreakthrough(state_));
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
  y += drawLines(NOTOSANS_16_FONT_ID, x, y, width, line, 2, true) + (compact ? 6 : GAP);

  formatNumber(state_.linhKhi, number, sizeof(number));
  std::snprintf(line, sizeof(line), "%s: %s", tr(STR_VQ_LINH_KHI), number);
  renderer.drawText(UI_12_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
  const bool hasNext = state_.realm < vanquyen::LAST_REALM;
  const uint32_t size = hasNext ? vanquyen::subStageSize(state_) : 0;
  const uint32_t done = hasNext ? std::min(vanquyen::subStageProgress(state_), size) : 0;
  formatNumber(done, number, sizeof(number));
  formatNumber(size, number2, sizeof(number2));
  if (compact) {
    // The progress right of linh khí, or under it when the column is too narrow.
    const int linhKhiWidth = renderer.getTextWidth(UI_12_FONT_ID, line, EpdFontFamily::BOLD);
    y += renderer.getLineHeight(UI_12_FONT_ID) + 2;
    if (hasNext) {
      std::snprintf(line, sizeof(line), "%s / %s", number, number2);
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, line);
      if (linhKhiWidth + 12 + textWidth <= width) {
        renderer.drawText(SMALL_FONT_ID, x + width - textWidth, y - renderer.getLineHeight(UI_12_FONT_ID), line, true);
      } else {
        renderer.drawText(SMALL_FONT_ID, x + width - textWidth, y, line, true);
        y += renderer.getLineHeight(SMALL_FONT_ID) + 2;
      }
    }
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
  const unsigned tang = vanquyen::congPhapTang(state_, service.lastBookHash());
  // A long title is cut ("…") so the tầng always shows.
  std::snprintf(line, sizeof(line), tr(STR_VQ_CONG_PHAP), "", tang);
  const int room = width - renderer.getTextWidth(SMALL_FONT_ID, line) - 4;
  const std::string title = renderer.truncatedText(SMALL_FONT_ID, service.lastBookTitle().c_str(), std::max(0, room));
  std::snprintf(line, sizeof(line), tr(STR_VQ_CONG_PHAP), title.c_str(), tang);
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
  if (touch()) {
    const char* action = caveAction();
    if (action != nullptr) {
      drawTouchButton(actionRect(false), action, nullptr, true);
      if (askRebirth_ && message_.empty()) drawTouchButton(actionRect(true), tr(STR_CANCEL), nullptr, false);
    }
    drawTabs();
    return;
  }
  const bool canBreak = !error_ && message_.empty() && vanquyen::canBreakthrough(state_);
  const bool canFight = !error_ && !fresh_ && message_.empty() && vanquyen::encounterCount(state_) > 0;
  const bool canRebirth = !error_ && !fresh_ && message_.empty() && vanquyen::canChuyenThe(state_);
  const char* confirmLabel = !message_.empty() ? tr(STR_OK)
                             : canBreak        ? tr(STR_VQ_BREAKTHROUGH)
                             : canFight        ? tr(STR_VQ_FIGHT)
                             : canRebirth      ? tr(STR_VQ_REBIRTH)
                                               : "";
  // Left/Right step through the pages; the labels name the pages they go to.
  Page pages[PAGE_MAX];
  const int count = pageOrder(pages);
  int index = 0;
  for (int i = 0; i < count; ++i) {
    if (pages[i] == page_) index = i;
  }
  const char* previous = message_.empty() ? pageLabel(pages[(index + count - 1) % count]) : "";
  const char* next = message_.empty() ? pageLabel(pages[(index + 1) % count]) : "";
  drawButtons(askRebirth_ ? tr(STR_CANCEL) : mappedInput.withBackArrow(tr(STR_BACK)), confirmLabel, previous, next);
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
  int x = safe.x + 20;
  int width = safe.width - 40;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 8;
  // Landscape: the reading on the left, linh căn and công pháp on the right.
  const bool land = landscape();
  const int top = y;
  const int fullWidth = width;
  if (land) width = (fullWidth - 2 * GAP) / 2;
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
  if (land) {
    x += width + 2 * GAP;
    width = fullWidth - width - 2 * GAP;
    y = top;
  } else {
    y += GAP;
  }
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
  const int panelBottom = renderer.getScreenHeight() - bottomReserve() - actionReserve() - 4;
  // Landscape: the art on the left, the figures on its right (the panel).
  const bool land = landscape();
  const int artWidth = land ? screenWidth * LAND_ART_PERCENT / 100 : screenWidth;
  const int artHeight = std::max(0, panelBottom - artTop - (land ? 0 : MIN_PANEL_HEIGHT));
  const int x = land ? artWidth + 16 : 16;
  const int width = land ? screenWidth - artWidth - 32 : screenWidth - 32;
  artShown_ = true;

  int panelTop = artTop + artHeight;
  const auto drawFrame = [&](bool /*grayscale*/, const bool completeFrame) {
    // The art is made to fit (scripts/generate_vanquyen_art.py).
    int shown = artHeight;
    if (!drawArt(renderer, artPath, artTop, artHeight, shown, land ? 0 : -1)) return false;
    panelTop = land ? artTop : artTop + shown;
    if (!completeFrame) return true;
    // Panel and chrome: drawn on the B/W page (and the planes when the panel is absolute).
    if (land) {
      renderer.fillRect(artWidth, artTop, screenWidth - artWidth, renderer.getScreenHeight() - artTop, false);
      renderer.fillRect(0, artTop + shown, artWidth, renderer.getScreenHeight() - artTop - shown, false);
      renderer.drawLine(artWidth, artTop, artWidth, artTop + shown, 2, true);
    } else {
      renderer.fillRect(0, panelTop, screenWidth, renderer.getScreenHeight() - panelTop, false);
      renderer.drawLine(0, panelTop, screenWidth, panelTop, 2, true);
    }
    drawHeader(tr(STR_VANQUYEN));
    int y = panelTop + (land ? 14 : 8);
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
      y += drawLines(SMALL_FONT_ID, x, y, width, line, land ? 2 : 1) + 2;
      const int congPhap = drawCongPhap(x, y, width);
      y += congPhap + (congPhap > 0 ? 6 : 4);
      // The goal in the lines left over the action button.
      const int room = (panelBottom - y) / renderer.getLineHeight(SMALL_FONT_ID);
      const int lines = std::min(land ? 5 : 3, room);
      if (lines > 0) drawGoal(x, y, width, lines, SMALL_FONT_ID);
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
  // Landscape: the beast on the left half, the words on the right.
  const bool land = landscape();
  const int half = screenWidth / 2;
  const int spriteTop = land ? std::max(titleTop, (renderer.getScreenHeight() - SPRITE_LARGE) / 2)
                             : titleTop + renderer.getLineHeight(NOTOSANS_16_FONT_ID) + 24;
  const int spriteLeft = land ? (half - SPRITE_LARGE) / 2 : (screenWidth - SPRITE_LARGE) / 2;
  artShown_ = true;
  const auto drawFrame = [&](bool /*grayscale*/, const bool completeFrame) {
    if (!drawSprite(renderer, artPath, spriteLeft, spriteTop)) return false;
    if (!completeFrame) return true;
    const char* title = messageTitle_.c_str();
    const int titleWidth = renderer.getTextWidth(NOTOSANS_16_FONT_ID, title, EpdFontFamily::BOLD);
    if (land) {
      renderer.drawText(NOTOSANS_16_FONT_ID, half, spriteTop, title, true, EpdFontFamily::BOLD);
      drawLines(UI_12_FONT_ID, half, spriteTop + renderer.getLineHeight(NOTOSANS_16_FONT_ID) + 16,
                screenWidth - half - 24, message_.c_str(), 8);
    } else {
      renderer.drawText(NOTOSANS_16_FONT_ID, (screenWidth - titleWidth) / 2, titleTop, title, true,
                        EpdFontFamily::BOLD);
      drawLines(UI_12_FONT_ID, 24, spriteTop + SPRITE_LARGE + 24, screenWidth - 48, message_.c_str(), 6);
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

void VanQuyenActivity::render(RenderLock&&) {
  GfxRenderer::Orientation want = GfxRenderer::Orientation::Portrait;
  switch (wantedOrientation()) {
    case CrossPointSettings::LANDSCAPE_CW:
      want = GfxRenderer::Orientation::LandscapeClockwise;
      break;
    case CrossPointSettings::INVERTED:
      want = GfxRenderer::Orientation::PortraitInverted;
      break;
    case CrossPointSettings::LANDSCAPE_CCW:
      want = GfxRenderer::Orientation::LandscapeCounterClockwise;
      break;
    default:
      break;
  }
  if (renderer.getOrientation() != want) {
    renderer.setOrientation(want);
    grayShown_ = true;  // a turned screen: the next B/W frame half-refreshes
  }
  if (battling_) {
    renderBattle();
    return;
  }
  if (exploring_) {
    renderMap();
    return;
  }
  if (listPage()) {
    renderBeasts();
    return;
  }
  char path[48];
  const bool art = caveArtPath(renderer, path, sizeof(path));
  if (art && !message_.empty() && !error_ && stormMessage_) {
    char storm[48];
    if (backgroundPath(renderer, "dot-pha", storm, sizeof(storm)) && renderBreakthrough(storm)) return;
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
                     vanquyen::trialOpen(state_) && backgroundPath(renderer, "thien-kiep", storm, sizeof(storm));
  if (art && renderCave(trial ? storm : path)) return;
  const bool clearGray = artShown_;  // leaving the gray art for the text page
  artShown_ = false;
  renderText(clearGray);
}

// --- Pages ---

int VanQuyenActivity::pageOrder(Page (&pages)[PAGE_MAX]) const {
  char path[48];
  int count = 0;
  pages[count++] = Page::Cave;
  if (caveArtPath(renderer, path, sizeof(path))) pages[count++] = Page::Details;
  pages[count++] = Page::Beasts;
  pages[count++] = Page::Items;
  if (!fresh_ && !error_ && vanquyen::biCanhOpen(state_)) pages[count++] = Page::BiCanh;
  return count;
}

const char* VanQuyenActivity::pageLabel(const Page page) const {
  switch (page) {
    case Page::Cave:
      return tr(STR_VQ_PAGE_CAVE);
    case Page::Details:
      return tr(STR_VQ_PAGE_DETAILS);
    case Page::Beasts:
      return tr(STR_VQ_PAGE_BEASTS);
    case Page::Items:
      return tr(STR_VQ_PAGE_ITEMS);
    case Page::BiCanh:
      return tr(STR_VQ_PAGE_BI_CANH);
  }
  return "";
}

void VanQuyenActivity::stepPage(const int direction) {
  Page pages[PAGE_MAX];
  const int count = pageOrder(pages);
  int index = 0;
  for (int i = 0; i < count; ++i) {
    if (pages[i] == page_) index = i;
  }
  setPage((index + direction + count) % count);
}

void VanQuyenActivity::setPage(const int index) {
  Page pages[PAGE_MAX];
  const int count = pageOrder(pages);
  if (index < 0 || index >= count) return;
  {
    RenderLock lock(*this);
    page_ = pages[index];
    askRebirth_ = false;
    if (page_ == Page::Beasts) openView(BeastView::Main, 0);
    if (page_ == Page::Items) openView(BeastView::ItemsMain, 0);
    if (page_ == Page::BiCanh) openView(BeastView::BiCanhMain, 0);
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
  const bool rare = vanquyen::isRareSpecies(first->species);
  int n = std::snprintf(text, sizeof(text), rare ? tr(STR_VQ_HATCHED_RARE) : tr(STR_VQ_HATCHED),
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
  if (vanquyen::isRareSpecies(beast.species)) {
    if (!out.empty()) out += " · ";
    out += tr(STR_VQ_TAG_RARE);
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

// The job of the first ten species (lib/VanQuyen: KIM_THU..KY_LAN): its name and effect.
bool beastJob(const uint8_t species, const char*& name, const char*& effect) {
  static const StrId NAMES[10] = {StrId::STR_VQ_JOB_0, StrId::STR_VQ_JOB_1, StrId::STR_VQ_JOB_2, StrId::STR_VQ_JOB_3,
                                  StrId::STR_VQ_JOB_4, StrId::STR_VQ_JOB_5, StrId::STR_VQ_JOB_6, StrId::STR_VQ_JOB_7,
                                  StrId::STR_VQ_JOB_8, StrId::STR_VQ_JOB_9};
  static const StrId EFFECTS[10] = {StrId::STR_VQ_JOB_0_DO, StrId::STR_VQ_JOB_1_DO, StrId::STR_VQ_JOB_2_DO,
                                    StrId::STR_VQ_JOB_3_DO, StrId::STR_VQ_JOB_4_DO, StrId::STR_VQ_JOB_5_DO,
                                    StrId::STR_VQ_JOB_6_DO, StrId::STR_VQ_JOB_7_DO, StrId::STR_VQ_JOB_8_DO,
                                    StrId::STR_VQ_JOB_9_DO};
  if (species > vanquyen::KY_LAN) return false;
  name = I18n::getInstance().get(NAMES[species]);
  effect = I18n::getInstance().get(EFFECTS[species]);
  return true;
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
  notice_.clear();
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
      add(beastTitle(beast), beastSubtitle(state_, i), RowKind::Info, i);
      const char* jobName = nullptr;
      const char* jobEffect = nullptr;
      if (beastJob(beast.species, jobName, jobEffect)) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_JOB_TITLE), jobName);
        std::string effect = jobEffect;
        if (!contracted) effect += tr(STR_VQ_JOB_IN_VIEN);
        add(title, effect, RowKind::Info, i);
        rows_.back().dim = true;
      }
      if (contracted && state_.hoPhap != i + 1) {
        add(tr(STR_VQ_ACT_HO_PHAP), "", RowKind::Action, i, vanquyen::BeastAction::SetHoPhap);
      }
      if (!contracted && vanquyen::contractedCount(state_) < vanquyen::contractSlots(state_)) {
        add(tr(STR_VQ_ACT_CONTRACT), "", RowKind::Action, i, vanquyen::BeastAction::Contract);
      }
      if (contracted && vanquyen::vienCount(state_) < vanquyen::VIEN_MAX) {
        add(tr(STR_VQ_ACT_TO_VIEN), "", RowKind::Action, i, vanquyen::BeastAction::SendToVien);
      }
      std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_RELEASE),
                    static_cast<unsigned long>(vanquyen::releaseLinhKhi(beast)),
                    static_cast<unsigned>(vanquyen::releaseYeuDan(beast)));
      add(title, "", RowKind::Action, i, vanquyen::BeastAction::Release, true);
      if (rows_.size() == 1 || (rows_.size() == 2 && rows_[1].dim)) add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
      break;
    }
    case BeastView::BiCanhMain:
      buildBiCanhRows();
      break;
    default:
      buildItemRows();
      break;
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
    case RowKind::Open:
      openView(row.target, row.arg);
      return;
    case RowKind::Explore:
      exploring_ = true;
      mapLog_[0].clear();
      mapLog_[1].clear();
      return;
    case RowKind::Action:
      break;
  }
  if (row.confirm && confirmRow_ != index) {
    confirmRow_ = index;
    return;
  }
  confirmRow_ = -1;
  auto& service = vanquyen::deviceVanQuyenService();
  if (!service.beastAction(row.action, row.arg, state_)) {
    LOG_ERR("VanQuyen", "Beast action %u on %u failed", static_cast<unsigned>(row.action),
            static_cast<unsigned>(row.arg));
    openView(page_ == Page::Items    ? BeastView::ItemsMain
             : page_ == Page::BiCanh ? BeastView::BiCanhMain
                                     : BeastView::Main,
             0);
    return;
  }
  if (page_ == Page::BiCanh) {
    openView(BeastView::BiCanhMain, 0);
    if (row.action == vanquyen::BeastAction::EnterBiCanh) {
      exploring_ = true;
      char text[160];
      std::snprintf(text, sizeof(text), tr(STR_VQ_BC_ENTERED), vanquyen::biCanhName(vanquyen::biCanhElement(state_)));
      mapLog_[0].clear();
      mapLog_[1] = text;
    }
    return;
  }
  if (page_ == Page::Items) {
    // Đan dược and pháp bảo: stay in the list (to make or take another), and say what happened.
    char text[160];
    text[0] = '\0';
    switch (row.action) {
      case vanquyen::BeastAction::CraftPill:
        if (service.lastCraft() == vanquyen::CraftResult::Made) {
          std::snprintf(text, sizeof(text), tr(STR_VQ_CRAFT_MADE),
                        vanquyen::pillName(static_cast<vanquyen::Pill>(row.arg / 8)));
        } else {
          std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_CRAFT_FAILED));
        }
        break;
      case vanquyen::BeastAction::UsePill:
        std::snprintf(text, sizeof(text), tr(STR_VQ_PILL_USED),
                      vanquyen::pillName(static_cast<vanquyen::Pill>(row.arg)));
        break;
      case vanquyen::BeastAction::UseLinhThuDan:
        std::snprintf(text, sizeof(text), tr(STR_VQ_PILL_USED), vanquyen::pillName(vanquyen::Pill::LinhThu));
        break;
      case vanquyen::BeastAction::BuyYeuDan:
      case vanquyen::BeastAction::BuyEgg:
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_BOUGHT));
        break;
      default:
        break;
    }
    const int keep = selected_;
    const BeastView before = view_;
    const BeastView view =
        row.action == vanquyen::BeastAction::EquipPhapBao || row.action == vanquyen::BeastAction::UnequipPhapBao
            ? BeastView::ItemsMain
        : row.action == vanquyen::BeastAction::FusePhapBao ? BeastView::PbBag
                                                           : view_;
    openView(view, view == view_ ? viewArg_ : 0);
    bool any = false;
    for (const Row& r : rows_) any = any || r.kind != RowKind::Info;
    if (!any) {
      BeastView parent = BeastView::ItemsMain;
      parentView(parent);
      openView(parent, parent == BeastView::CraftList || parent == BeastView::PbBag ? 0 : viewArg_);
    } else if (view == before) {
      selected_ = std::min(keep, static_cast<int>(rows_.size()) - 1);
      if (rows_[selected_].kind == RowKind::Info) openView(view_, viewArg_);
    }
    notice_ = text;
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
  if (released(MappedInputManager::Button::Down) || released(MappedInputManager::Button::Right)) {
    if (count > 0) selected_ = (selected_ + 1) % count;
    confirmRow_ = -1;
    requestUpdate();
    return true;
  }
  if (released(MappedInputManager::Button::Up) || released(MappedInputManager::Button::Left)) {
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
    case BeastView::ItemsMain:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_ITEMS));
      break;
    case BeastView::CraftList:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_ALCHEMY));
      break;
    case BeastView::CraftElement:
      std::snprintf(title, sizeof(title), tr(STR_VQ_CRAFT_TITLE),
                    vanquyen::pillName(static_cast<vanquyen::Pill>(viewArg_)));
      break;
    case BeastView::PillMenu:
      std::snprintf(title, sizeof(title), "%s", vanquyen::pillName(static_cast<vanquyen::Pill>(viewArg_)));
      break;
    case BeastView::PbBag:
    case BeastView::PbMenu:
    case BeastView::PbSlotMenu:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PB_TITLE));
      break;
    case BeastView::Shop:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_SHOP));
      break;
    case BeastView::BiCanhMain:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_BI_CANH));
      break;
  }
  drawHeader(title);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int x = safe.x + 20;
  int width = safe.width - 40;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 8;
  const int small = renderer.getLineHeight(SMALL_FONT_ID) + 3;
  char line[192];
  // The art, when it is on the SD card: the hộ pháp's card on the main page,
  // the beast large in its menu, the egg in the egg and slot menus.
  char art[64];
  const int screenWidth = renderer.getScreenWidth();
  // Landscape: the art takes a column on the left, the rest moves to its right.
  const bool land = landscape();
  const int top = y;
  const auto artColumn = [&](const int columnWidth) {
    x += columnWidth + GAP;
    width -= columnWidth + GAP;
    y = top;
  };
  if (view_ == BeastView::Main) {
    const vanquyen::Beast* guard = vanquyen::hoPhapBeast(state_);
    const int column = SPRITE_SMALL + 72;
    if (guard != nullptr && beastArtPath(renderer, *guard, "-nho1b", art, sizeof(art)) &&
        drawSprite(renderer, art, land ? x + (column - SPRITE_SMALL) / 2 : x, y)) {
      const int textX = land ? x : x + SPRITE_SMALL + GAP;
      const int textWidth = land ? column : width - SPRITE_SMALL - GAP;
      int textY = land ? y + SPRITE_SMALL + 6 : y + 6;
      textY += drawLines(UI_12_FONT_ID, textX, textY, textWidth, tr(STR_VQ_HO_PHAP), 1, true) + 4;
      textY += drawLines(SMALL_FONT_ID, textX, textY, textWidth, beastTitle(*guard).c_str(), 2) + 2;
      drawLines(SMALL_FONT_ID, textX, textY, textWidth,
                beastSubtitle(state_, static_cast<uint8_t>(guard - state_.beasts)).c_str(), land ? 5 : 3);
      if (land) {
        artColumn(column);
      } else {
        y += SPRITE_SMALL + 8;
      }
    }
  } else if (view_ == BeastView::BeastMenu) {
    if (viewArg_ < state_.beastCount && beastArtPath(renderer, state_.beasts[viewArg_], "-1b", art, sizeof(art)) &&
        drawSprite(renderer, art, land ? x : (screenWidth - SPRITE_LARGE) / 2, y - 8)) {
      if (land) {
        artColumn(SPRITE_LARGE);
      } else {
        y += SPRITE_LARGE - 8;
      }
    }
  } else if (view_ == BeastView::EggMenu || view_ == BeastView::SlotMenu) {
    int grade = view_ == BeastView::EggMenu ? viewArg_ : -1;
    if (view_ == BeastView::SlotMenu && viewArg_ < vanquyen::INCUBATOR_SLOTS) {
      grade = state_.incubators[viewArg_].grade - 1;
    }
    if (grade >= 0 && eggArtPath(renderer, gradeOf(static_cast<uint8_t>(grade)), art, sizeof(art)) &&
        drawSprite(renderer, art, land ? x : (screenWidth - SPRITE_SMALL) / 2, y)) {
      if (land) {
        artColumn(SPRITE_SMALL);
      } else {
        y += SPRITE_SMALL + 4;
      }
    }
  } else if (view_ == BeastView::CraftList || view_ == BeastView::Shop) {
    if (artPath(renderer, view_ == BeastView::CraftList ? "lo-dan-nho1b" : "phuong-thi-nho1b", art, sizeof(art)) &&
        drawSprite(renderer, art, land ? x : (screenWidth - SPRITE_SMALL) / 2, y)) {
      if (land) {
        artColumn(SPRITE_SMALL);
      } else {
        y += SPRITE_SMALL + 4;
      }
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
  if (page_ == Page::Items) y += drawItemsInfo(x, y, width);
  if (page_ == Page::BiCanh) y += drawBiCanhInfo(x, y, width);
  if (!notice_.empty()) y += drawLines(SMALL_FONT_ID, x, y, width, notice_.c_str(), 2, true) + 2;
  if (confirmRow_ >= 0) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_CONFIRM_AGAIN), 2, true) + 2;
  (void)small;
  y += 6;

  // The rows: title and subtitle, the selection inverted.
  const int bottom = renderer.getScreenHeight() - bottomReserve() - 4;
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int subHeight = renderer.getLineHeight(SMALL_FONT_ID);
  rowHeight_ = titleHeight + subHeight + 12;
  rowsTop_ = y;
  rowsShown_ = std::max(1, (bottom - y) / rowHeight_);
  const int count = static_cast<int>(rows_.size());
  if (selected_ < firstRow_) firstRow_ = selected_;
  if (selected_ >= firstRow_ + rowsShown_) firstRow_ = selected_ - rowsShown_ + 1;
  firstRow_ = std::max(0, std::min(firstRow_, std::max(0, count - rowsShown_)));
  // Touch: a short list sits on the tabs, where the thumb is.
  if (touch() && count > 0 && count < rowsShown_) rowsTop_ = bottom - count * rowHeight_;
  for (int i = firstRow_; i < count && i < firstRow_ + rowsShown_; ++i) {
    Row& row = rows_[i];
    const int top = rowsTop_ + (i - firstRow_) * rowHeight_;
    // Touch: a tap opens the row, so only one waiting for its second tap is marked.
    const bool sel = i == selected_ && row.kind != RowKind::Info && (!touch() || i == confirmRow_);
    if (sel) {
      renderer.fillRect(x - 8, top, width + 16, rowHeight_ - 4, true);
    } else {
      renderer.drawLine(x - 8, top + rowHeight_ - 3, x + width + 8, top + rowHeight_ - 3, 1, true);
    }
    // The item's icon when on the SD card (looked for once per row), on a
    // white square in the selected row.
    int textX = x;
    int textWidth = width;
    if (!row.icon.empty() && row.iconState != 2 && rowHeight_ - 4 >= ICON) {
      if (row.iconState == 0) {
        char path[80];
        row.iconState = artPath(renderer, row.icon.c_str(), path, sizeof(path)) ? 1 : 2;
        if (row.iconState == 1) row.icon = path;
      }
      const int iconTop = top + (rowHeight_ - 4 - ICON) / 2;
      if (row.iconState == 1) {
        if (sel) renderer.fillRect(x - 2, iconTop - 2, ICON + 4, ICON + 4, false);
        if (drawSprite(renderer, row.icon.c_str(), x, iconTop)) {
          textX = x + ICON + 10;
          textWidth = width - ICON - 10;
        }
      }
    }
    const auto style = row.kind == RowKind::Info && !row.dim ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const auto titleLines = renderer.wrappedText(UI_12_FONT_ID, row.title.c_str(), textWidth, 1, style);
    if (!titleLines.empty()) renderer.drawText(UI_12_FONT_ID, textX, top + 4, titleLines[0].c_str(), !sel, style);
    if (!row.subtitle.empty()) {
      const auto subLines = renderer.wrappedText(SMALL_FONT_ID, row.subtitle.c_str(), textWidth, 1);
      if (!subLines.empty()) {
        renderer.drawText(SMALL_FONT_ID, textX, top + 4 + titleHeight, subLines[0].c_str(), !sel);
      }
    }
  }
  if (count > rowsShown_) {
    std::snprintf(line, sizeof(line), "%d/%d", selected_ + 1, count);
    const int w = renderer.getTextWidth(SMALL_FONT_ID, line);
    renderer.drawText(SMALL_FONT_ID, x + width - w, bottom - subHeight, line, true);
  }

  const char* confirmLabel = selected_ < count && rows_[selected_].kind != RowKind::Info ? tr(STR_SELECT) : "";
  // A page's main list: Left/Right name the pages they step to.
  const char* previous = tr(STR_DIR_UP);
  const char* next = tr(STR_DIR_DOWN);
  BeastView parent = BeastView::Main;
  if (!parentView(parent)) {
    Page pages[PAGE_MAX];
    const int pageCount = pageOrder(pages);
    int index = 0;
    for (int i = 0; i < pageCount; ++i) {
      if (pages[i] == page_) index = i;
    }
    previous = pageLabel(pages[(index + pageCount - 1) % pageCount]);
    next = pageLabel(pages[(index + 1) % pageCount]);
  }
  drawButtons(mappedInput.withBackArrow(tr(STR_BACK)), confirmLabel, previous, next);
  drawTabs();
  renderer.displayBuffer(grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
}

// --- Bảo khố ---

namespace {

constexpr vanquyen::Pill PILLS[vanquyen::PILL_COUNT] = {vanquyen::Pill::TuKhi, vanquyen::Pill::LinhThu,
                                                        vanquyen::Pill::HoMach, vanquyen::Pill::BoiNguyen,
                                                        vanquyen::Pill::TayTuy};

const char* pillEffect(const vanquyen::Pill pill, char* buffer, const size_t size) {
  switch (pill) {
    case vanquyen::Pill::TuKhi:
      std::snprintf(buffer, size, tr(STR_VQ_PILL_TU_KHI_FX), static_cast<unsigned>(vanquyen::TU_KHI_LINH_KHI),
                    static_cast<unsigned>(vanquyen::TU_KHI_PER_DAY));
      return buffer;
    case vanquyen::Pill::LinhThu:
      return tr(STR_VQ_PILL_LINH_THU_FX);
    case vanquyen::Pill::HoMach:
      return tr(STR_VQ_PILL_HO_MACH_FX);
    case vanquyen::Pill::BoiNguyen:
      return tr(STR_VQ_PILL_BOI_NGUYEN_FX);
    case vanquyen::Pill::TayTuy:
      return tr(STR_VQ_PILL_TAY_TUY_FX);
  }
  return "";
}

// "3 cây cùng hệ + 1 yêu đan"
std::string recipeText(const vanquyen::Pill pill) {
  const vanquyen::Recipe& r = vanquyen::recipeFor(pill);
  char line[96];
  std::snprintf(line, sizeof(line),
                r.each         ? tr(STR_VQ_RECIPE_EACH)
                : r.anyElement ? tr(STR_VQ_RECIPE_ANY)
                               : tr(STR_VQ_RECIPE_ONE),
                static_cast<unsigned>(r.herbs));
  std::string out = line;
  if (r.yeuDan > 0) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_RECIPE_YEU_DAN), static_cast<unsigned>(r.yeuDan));
    out += line;
  }
  return out;
}

// "Liệt Hỏa Kiếm"
std::string pbName(const uint8_t item) {
  char name[48];
  vanquyen::phapBaoName(item, name, sizeof(name));
  return name;
}

// "Hạ phẩm · +4% linh khí khi đọc sách hệ Hỏa"
std::string pbBonus(const uint8_t item) {
  char line[128];
  const uint8_t grade = vanquyen::phapBaoGrade(item);
  std::snprintf(line, sizeof(line), tr(STR_VQ_PB_BONUS), vanquyen::phapBaoGradeName(grade),
                static_cast<unsigned>(vanquyen::phapBaoBonusPercent(grade)),
                vanquyen::elementName(vanquyen::phapBaoElement(item)));
  return line;
}

// "Khi chiến đấu: Công +4% · Tốc +2%"
std::string pbCombat(const uint8_t item) {
  const vanquyen::CombatBonus b = vanquyen::phapBaoCombat(item);
  std::string parts;
  const auto add = [&parts](const char* name, const uint8_t v) {
    if (v == 0) return;
    char part[32];
    std::snprintf(part, sizeof(part), "%s%s +%u%%", parts.empty() ? "" : " · ", name, static_cast<unsigned>(v));
    parts += part;
  };
  add(tr(STR_VQ_STAT_HP), b.hp);
  add(tr(STR_VQ_STAT_CONG), b.cong);
  add(tr(STR_VQ_STAT_THU), b.thu);
  add(tr(STR_VQ_STAT_TOC), b.toc);
  char line[128];
  std::snprintf(line, sizeof(line), tr(STR_VQ_PB_COMBAT), parts.c_str());
  return line;
}

bool freePbSlot(const vanquyen::State& state) {
  for (uint8_t slot = 0; slot < vanquyen::phapBaoSlots(state); ++slot) {
    if (state.equipped[slot] == 0) return true;
  }
  return false;
}

}  // namespace

bool VanQuyenActivity::parentView(BeastView& out) const {
  switch (view_) {
    case BeastView::Main:
    case BeastView::ItemsMain:
    case BeastView::BiCanhMain:
      return false;
    case BeastView::EggMenu:
      out = BeastView::Bag;
      return true;
    case BeastView::CraftElement:
      out = BeastView::CraftList;
      return true;
    case BeastView::PbMenu:
      out = BeastView::PbBag;
      return true;
    case BeastView::Bag:
    case BeastView::SlotMenu:
    case BeastView::BeastMenu:
      out = BeastView::Main;
      return true;
    default:
      out = BeastView::ItemsMain;
      return true;
  }
}

void VanQuyenActivity::buildItemRows() {
  char title[160];
  char buffer[128];
  const auto add = [this](const std::string& t, const std::string& s, const RowKind kind, const uint8_t arg,
                          const vanquyen::BeastAction action = vanquyen::BeastAction::ClearNew,
                          const BeastView target = BeastView::Main, const bool confirm = false) {
    Row row;
    row.title = t;
    row.subtitle = s;
    row.kind = kind;
    row.arg = arg;
    row.action = action;
    row.target = target;
    row.confirm = confirm;
    rows_.push_back(std::move(row));
  };
  const auto none = vanquyen::BeastAction::ClearNew;
  switch (view_) {
    case BeastView::ItemsMain: {
      std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_ALCHEMY_SUB),
                    static_cast<unsigned>(vanquyen::pillSuccessPercent(state_)));
      add(tr(STR_VQ_ALCHEMY), buffer, RowKind::Open, 0, none, BeastView::CraftList);
      rows_.back().icon = "lo-dan-icon";
      for (const vanquyen::Pill pill : PILLS) {
        const uint8_t held = vanquyen::pillCount(state_, pill);
        if (held == 0) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_PILL_ROW), vanquyen::pillName(pill), static_cast<unsigned>(held));
        add(title, pillEffect(pill, buffer, sizeof(buffer)), RowKind::Open, static_cast<uint8_t>(pill), none,
            BeastView::PillMenu);
        rows_.back().icon = pillIcon(pill);
      }
      for (uint8_t slot = 0; slot < vanquyen::phapBaoSlots(state_); ++slot) {
        const uint8_t e = state_.equipped[slot];
        if (e == 0) {
          std::snprintf(title, sizeof(title), tr(STR_VQ_PB_SLOT_EMPTY), static_cast<unsigned>(slot) + 1U);
          add(title, "", RowKind::Open, 0, none, BeastView::PbBag);
          continue;
        }
        const uint8_t item = static_cast<uint8_t>(e - 1);
        std::snprintf(title, sizeof(title), tr(STR_VQ_PB_SLOT), static_cast<unsigned>(slot) + 1U, pbName(item).c_str());
        add(title, pbBonus(item), RowKind::Open, slot, none, BeastView::PbSlotMenu);
        rows_.back().icon = pbIcon(item);
      }
      unsigned bag = 0;
      for (const uint8_t n : state_.phapBao) bag += n;
      std::snprintf(title, sizeof(title), tr(STR_VQ_PB_BAG), bag);
      std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_PB_PHO),
                    static_cast<unsigned>(vanquyen::phapBaoSeenCount(state_)),
                    static_cast<unsigned>(vanquyen::PHAP_BAO_TYPES));
      add(title, buffer, RowKind::Open, 0, none, BeastView::PbBag);
      std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_LINH_THACH), static_cast<unsigned long>(state_.linhThach));
      add(tr(STR_VQ_SHOP), buffer, RowKind::Open, 0, none, BeastView::Shop);
      rows_.back().icon = "phuong-thi-icon";
      break;
    }
    case BeastView::Shop: {
      std::snprintf(title, sizeof(title), tr(STR_VQ_LINH_THACH), static_cast<unsigned long>(state_.linhThach));
      add(title, tr(STR_VQ_SHOP_SUB), RowKind::Info, 0);
      rows_.back().icon = "linh-thach-icon";
      std::snprintf(title, sizeof(title), tr(STR_VQ_BUY_YEU_DAN), static_cast<unsigned>(vanquyen::SHOP_YEU_DAN_PRICE));
      std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_YEU_DAN), static_cast<unsigned>(state_.yeuDan));
      const bool danOk = state_.linhThach >= vanquyen::SHOP_YEU_DAN_PRICE;
      add(title, buffer, danOk ? RowKind::Action : RowKind::Info, 0, vanquyen::BeastAction::BuyYeuDan);
      rows_.back().dim = !danOk;
      rows_.back().icon = "yeu-dan-icon";
      std::snprintf(title, sizeof(title), tr(STR_VQ_BUY_EGG), static_cast<unsigned>(vanquyen::SHOP_EGG_PRICE));
      std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_EGG_HELD),
                    static_cast<unsigned>(state_.eggBag[static_cast<int>(vanquyen::Grade::Pham)]));
      const bool eggOk = state_.linhThach >= vanquyen::SHOP_EGG_PRICE;
      add(title, buffer, eggOk ? RowKind::Action : RowKind::Info, 0, vanquyen::BeastAction::BuyEgg);
      rows_.back().dim = !eggOk;
      rows_.back().icon = "trung-pham-icon";
      break;
    }
    case BeastView::CraftList:
      for (const vanquyen::Pill pill : PILLS) {
        const bool byElement = pill == vanquyen::Pill::TuKhi || pill == vanquyen::Pill::LinhThu;
        std::string sub = recipeText(pill);
        if (byElement) {
          add(vanquyen::pillName(pill), sub, RowKind::Open, static_cast<uint8_t>(pill), none, BeastView::CraftElement);
          rows_.back().icon = pillIcon(pill);
          continue;
        }
        const bool can = vanquyen::canCraft(state_, pill, vanquyen::Element::Kim);
        if (!can) sub += std::string(" · ") + tr(STR_VQ_CRAFT_MISSING);
        add(vanquyen::pillName(pill), sub, can ? RowKind::Action : RowKind::Info,
            vanquyen::craftArg(pill, vanquyen::Element::Kim), vanquyen::BeastAction::CraftPill);
        rows_.back().dim = !can;
        rows_.back().icon = pillIcon(pill);
      }
      break;
    case BeastView::CraftElement: {
      const auto pill = static_cast<vanquyen::Pill>(viewArg_ % vanquyen::PILL_COUNT);
      for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
        const auto element = static_cast<vanquyen::Element>(e);
        std::snprintf(title, sizeof(title), tr(STR_VQ_CRAFT_WITH), vanquyen::herbName(element),
                      static_cast<unsigned>(state_.herbs[e]));
        const bool can = vanquyen::canCraft(state_, pill, element);
        add(title, can ? recipeText(pill) : recipeText(pill) + " · " + tr(STR_VQ_CRAFT_MISSING),
            can ? RowKind::Action : RowKind::Info, vanquyen::craftArg(pill, element), vanquyen::BeastAction::CraftPill);
        rows_.back().dim = !can;
        rows_.back().icon = herbIcon(element);
      }
      break;
    }
    case BeastView::PillMenu: {
      const auto pill = static_cast<vanquyen::Pill>(viewArg_ % vanquyen::PILL_COUNT);
      if (pill != vanquyen::Pill::LinhThu) {
        if (vanquyen::pillCount(state_, pill) == 0) break;
        const uint32_t today = vanquyen::VanQuyenService::localDay();
        const bool can = pill == vanquyen::Pill::TuKhi       ? vanquyen::tuKhiLeftToday(state_, today) > 0
                         : pill == vanquyen::Pill::HoMach    ? today != 0 && state_.hoMachDay != today
                         : pill == vanquyen::Pill::BoiNguyen ? state_.bua < vanquyen::MAX_BUA
                                                             : true;
        add(tr(STR_VQ_ACT_USE), pillEffect(pill, buffer, sizeof(buffer)), can ? RowKind::Action : RowKind::Info,
            static_cast<uint8_t>(pill), vanquyen::BeastAction::UsePill);
        rows_.back().dim = !can;
        rows_.back().icon = pillIcon(pill);
        break;
      }
      for (uint8_t i = 0; i < state_.beastCount; ++i) {
        const vanquyen::Beast& beast = state_.beasts[i];
        if (state_.linhThuDan[static_cast<uint8_t>(vanquyen::speciesElement(beast.species))] == 0 ||
            beast.level >= vanquyen::levelCap(static_cast<vanquyen::Grade>(beast.grade))) {
          continue;
        }
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_USE_ON), vanquyen::speciesName(beast.species));
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_BEAST_LINE), vanquyen::speciesName(beast.species),
                      vanquyen::gradeName(static_cast<vanquyen::Grade>(beast.grade)),
                      static_cast<unsigned>(beast.level));
        add(title, buffer, RowKind::Action, i, vanquyen::BeastAction::UseLinhThuDan);
      }
      if (rows_.empty()) add(tr(STR_VQ_NO_PILL_TARGET), "", RowKind::Info, 0);
      break;
    }
    case BeastView::PbBag:
      for (uint8_t item = 0; item < vanquyen::PHAP_BAO_ITEMS; ++item) {
        if (state_.phapBao[item] == 0) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_PB_ROW), pbName(item).c_str(),
                      vanquyen::phapBaoGradeName(vanquyen::phapBaoGrade(item)),
                      static_cast<unsigned>(state_.phapBao[item]));
        add(title, pbBonus(item), RowKind::Open, item, none, BeastView::PbMenu);
        rows_.back().icon = pbIcon(item);
      }
      if (rows_.empty()) add(tr(STR_VQ_PB_EMPTY), "", RowKind::Info, 0);
      break;
    case BeastView::PbMenu: {
      const uint8_t item = viewArg_;
      if (item >= vanquyen::PHAP_BAO_ITEMS || state_.phapBao[item] == 0) break;
      add(pbName(item) + " · " + vanquyen::phapBaoGradeName(vanquyen::phapBaoGrade(item)), pbCombat(item),
          RowKind::Info, item);
      rows_.back().icon = pbIcon(item);
      if (freePbSlot(state_)) {
        add(tr(STR_VQ_ACT_EQUIP), pbBonus(item), RowKind::Action, item, vanquyen::BeastAction::EquipPhapBao);
      }
      const uint8_t grade = vanquyen::phapBaoGrade(item);
      if (grade + 1 < vanquyen::PHAP_BAO_GRADES && state_.phapBao[item] >= vanquyen::PHAP_BAO_FUSE_COUNT) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_FUSE_PB), vanquyen::phapBaoGradeName(grade + 1));
        add(title, "", RowKind::Action, item, vanquyen::BeastAction::FusePhapBao);
      }
      if (rows_.size() == 1) add(tr(STR_VQ_NO_FREE_PB_SLOT), "", RowKind::Info, 0);
      break;
    }
    case BeastView::PbSlotMenu: {
      const uint8_t slot = viewArg_;
      if (slot >= vanquyen::PHAP_BAO_SLOTS || state_.equipped[slot] == 0) break;
      const uint8_t item = static_cast<uint8_t>(state_.equipped[slot] - 1);
      add(pbName(item) + " · " + vanquyen::phapBaoGradeName(vanquyen::phapBaoGrade(item)), pbCombat(item),
          RowKind::Info, item);
      rows_.back().icon = pbIcon(item);
      add(tr(STR_VQ_ACT_UNEQUIP), pbBonus(item), RowKind::Action, slot, vanquyen::BeastAction::UnequipPhapBao);
      break;
    }
    default:
      break;
  }
  if (rows_.empty()) add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
}

// Herbs, yêu đan, the next herb roll and the lò luyện, over Bảo khố's lists.
int VanQuyenActivity::drawItemsInfo(const int x, const int top, const int width) {
  if (view_ != BeastView::ItemsMain && view_ != BeastView::CraftList && view_ != BeastView::CraftElement) return 0;
  int y = top;
  std::string herbs = tr(STR_VQ_HERBS);
  herbs += ":";
  for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
    char part[32];
    std::snprintf(part, sizeof(part), "%s %s %u", e == 0 ? "" : " ·",
                  vanquyen::elementName(static_cast<vanquyen::Element>(e)), static_cast<unsigned>(state_.herbs[e]));
    herbs += part;
  }
  y += drawLines(SMALL_FONT_ID, x, y, width, herbs.c_str(), 2, true) + 2;
  char line[160];
  if (view_ != BeastView::ItemsMain) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_YEU_DAN), static_cast<unsigned>(state_.yeuDan));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 1) + 2;
    return y - top + 4;
  }
  std::snprintf(line, sizeof(line), tr(STR_VQ_NEXT_HERB),
                static_cast<unsigned>(vanquyen::HERB_ROLL_MINUTES - state_.herbRollMinutes));
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
  // The lò luyện, for the book of this boot's last reading session.
  const uint32_t book = vanquyen::deviceVanQuyenService().lastBookHash();
  for (const vanquyen::CongPhap& c : state_.congPhap) {
    if (book == 0 || c.bookHash != book) continue;
    bool finished = false;
    for (const uint32_t seen : state_.finishedBooks) finished = finished || seen == book;
    if ((c.flags & vanquyen::CONG_PHAP_FORGED) == 0) {
      std::snprintf(
          line, sizeof(line), tr(STR_VQ_FORGE_NEXT),
          static_cast<unsigned>(c.minutes < vanquyen::FORGE_MINUTES ? vanquyen::FORGE_MINUTES - c.minutes : 0));
      y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
    } else if (!finished) {
      y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_FORGE_FINISH), 2) + 2;
    }
  }
  const uint32_t today = vanquyen::VanQuyenService::localDay();
  if (today != 0 && state_.hoMachDay == today) {
    y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_HO_MACH_ON), 2, true) + 2;
  }
  if (state_.pills[static_cast<uint8_t>(vanquyen::Pill::TuKhi)] > 0) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TU_KHI_LEFT),
                  static_cast<unsigned>(vanquyen::tuKhiLeftToday(state_, today)));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 1) + 2;
  }
  return y - top + 4;
}

// --- Combat (phase 4b) ---

void VanQuyenActivity::startBattle(const bool trial) {
  if (!vanquyen::cultivatorCanFight(state_)) {
    message_ = tr(STR_VQ_TOO_WOUNDED);
    stormMessage_ = false;
    return;
  }
  const bool ok = trial ? vanquyen::startTribulation(state_, battle_) : vanquyen::startEncounter(state_, 0, battle_);
  if (!ok) return;
  openBattle(trial ? tr(STR_VQ_TRIAL_APPEARS) : tr(STR_VQ_ENEMY_APPEARS));
}

void VanQuyenActivity::openBattle(const char* appears) {
  battling_ = true;
  battleStep_ = 0;
  battleSel_ = 0;
  battleMove_ = 0;
  battleOver_ = false;
  askFlee_ = false;
  brokeThrough_ = false;
  biCanhDone_ = false;
  battleResult_.clear();
  char line[160];
  std::snprintf(line, sizeof(line), appears, enemyName());
  battleLog_[0] = line;
  battleLog_[1] = battle_.hasBeast ? "" : tr(STR_VQ_NO_BEAST_FIGHT);
}

const char* VanQuyenActivity::enemyName() const {
  switch (battle_.kind) {
    case vanquyen::BattleKind::Tribulation:
      return tr(STR_VQ_TRIBULATION);
    case vanquyen::BattleKind::YeuVuong:
      return vanquyen::yeuVuongName(battle_.enemy.element);
    default:
      return vanquyen::speciesName(battle_.enemySpecies);
  }
}

const char* VanQuyenActivity::battleBeastName() const {
  return battle_.hasBeast && battle_.beastIndex < state_.beastCount
             ? vanquyen::speciesName(state_.beasts[battle_.beastIndex].species)
             : "";
}

int VanQuyenActivity::battleCommands(vanquyen::Command (&out)[4]) const {
  int n = 0;
  if (!vanquyen::beastAlive(battle_)) return 0;
  if (vanquyen::captureAllowed(state_, battle_)) out[n++] = vanquyen::Command::ThuPhuc;
  if (vanquyen::hopKichReady(battle_, battleMove_)) out[n++] = vanquyen::Command::HopKich;
  out[n++] = vanquyen::Command::TroCong;
  out[n++] = vanquyen::Command::HoThe;
  return n;
}

// The turn in two lines: what the cultivator (and the beast) did, then the enemy.
void VanQuyenActivity::describeTurn() {
  const vanquyen::TurnLog& log = battle_.log;
  char line[192];
  char move[40];
  vanquyen::moveName(battle_.moves[battleMove_], move, sizeof(move));
  if (log.captureTried) {
    std::snprintf(
        line, sizeof(line), "%s",
        battle_.outcome == vanquyen::Outcome::Captured ? tr(STR_VQ_LOG_CAPTURED) : tr(STR_VQ_LOG_CAPTURE_FAIL));
  } else if (log.hopKich) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_LOG_HOP_KICH), move, static_cast<unsigned long>(log.cultivatorDamage));
  } else {
    const char* edge = log.movePercent > 100 ? tr(STR_VQ_LOG_STRONG) : log.movePercent < 100 ? tr(STR_VQ_LOG_WEAK) : "";
    int n = std::snprintf(line, sizeof(line), tr(STR_VQ_LOG_HIT), move,
                          static_cast<unsigned long>(log.cultivatorDamage), edge);
    if (log.beastDamage > 0 && n > 0 && static_cast<size_t>(n) < sizeof(line)) {
      std::snprintf(line + n, sizeof(line) - n, tr(STR_VQ_LOG_ASSIST), battleBeastName(),
                    static_cast<unsigned long>(log.beastDamage));
    }
  }
  std::string first = line;
  line[0] = '\0';
  if (log.enemyDamage > 0) {
    int n = 0;
    if (log.blocked) {
      n = std::snprintf(line, sizeof(line), tr(STR_VQ_LOG_GUARD), battleBeastName(),
                        static_cast<unsigned long>(log.enemyDamage));
    } else if (log.enemyHitBeast) {
      n = std::snprintf(line, sizeof(line), tr(STR_VQ_LOG_ENEMY_BEAST), enemyName(), battleBeastName(),
                        static_cast<unsigned long>(log.enemyDamage));
    } else {
      n = std::snprintf(line, sizeof(line), tr(STR_VQ_LOG_ENEMY_YOU), enemyName(),
                        static_cast<unsigned long>(log.enemyDamage));
    }
    if (log.beastFainted && n > 0 && static_cast<size_t>(n) < sizeof(line)) {
      std::snprintf(line + n, sizeof(line) - n, tr(STR_VQ_LOG_FAINTED), battleBeastName());
    }
  }
  // The faster side's line first.
  if (log.enemyFirst && line[0] != '\0') {
    battleLog_[0] = line;
    battleLog_[1] = first;
  } else {
    battleLog_[0] = first;
    battleLog_[1] = line;
  }
}

void VanQuyenActivity::battleLoop() {
  int tx = 0;
  int ty = 0;
  const bool tap = mappedInput.wasScreenTapped(tx, ty);
  bool back = TouchHeaderBackButton::wasTapped(mappedInput, renderer) || released(MappedInputManager::Button::Back) ||
              edgeBack();
  bool confirm = released(MappedInputManager::Button::Confirm);
  const bool down = released(MappedInputManager::Button::Down) || released(MappedInputManager::Button::Right);
  const bool up = released(MappedInputManager::Button::Up) || released(MappedInputManager::Button::Left);
  // Touch: a move or command button plays it; the bottom one flees or changes the move.
  int pick = -1;
  if (tap && !back) {
    if (!touch() || battleOver_) {
      confirm = true;
    } else if (inRect(battleBottomRect(), tx, ty)) {
      back = true;
    } else {
      vanquyen::Command commands[4];
      const int count = battleStep_ == 0 ? battle_.moveCount : battleCommands(commands);
      for (int i = 0; i < count; ++i) {
        if (inRect(battleCell(i, count), tx, ty)) {
          pick = i;
          confirm = true;
          break;
        }
      }
    }
  }
  if (!back && !confirm && !down && !up) return;
  RenderLock lock(*this);
  if (battleOver_) {
    if (back || confirm) closeBattle();
    requestUpdate();
    return;
  }
  vanquyen::Command commands[4];
  const int count = battleStep_ == 0 ? battle_.moveCount : battleCommands(commands);
  if (back) {
    if (battleStep_ == 1) {
      battleStep_ = 0;
      battleSel_ = battleMove_;
    } else if (battle_.kind == vanquyen::BattleKind::Tribulation && !askFlee_) {
      askFlee_ = true;
    } else {
      vanquyen::flee(battle_);
      endBattle();
    }
    requestUpdate();
    return;
  }
  askFlee_ = false;
  if (pick >= 0) battleSel_ = pick;
  if (up || down) {
    if (count > 0) battleSel_ = (battleSel_ + (down ? 1 : count - 1)) % count;
    requestUpdate();
    return;
  }
  if (battleStep_ == 0) {
    battleMove_ = static_cast<uint8_t>(std::min(battleSel_, battle_.moveCount - 1));
    if (battleCommands(commands) > 0) {
      battleStep_ = 1;
      battleSel_ = 0;
      requestUpdate();
      return;
    }
    vanquyen::playTurn(battle_, state_, battleMove_, vanquyen::Command::TroCong);
  } else {
    if (battleSel_ >= count) battleSel_ = 0;
    vanquyen::playTurn(battle_, state_, battleMove_, commands[battleSel_]);
    battleStep_ = 0;
    battleSel_ = battleMove_;
  }
  describeTurn();
  if (battle_.outcome != vanquyen::Outcome::Ongoing) endBattle();
  requestUpdate();
}

void VanQuyenActivity::endBattle() {
  vanquyen::BattleReward reward;
  const std::string enemy = enemyName();
  const std::string beast = battleBeastName();
  const bool trial = battle_.kind == vanquyen::BattleKind::Tribulation;
  if (!vanquyen::deviceVanQuyenService().finishBattle(battle_, reward, state_)) {
    battling_ = false;
    error_ = true;
    return;
  }
  battleOver_ = true;
  brokeThrough_ = reward.brokeThrough;
  biCanhDone_ = reward.biCanhDone;
  char text[320];
  switch (battle_.outcome) {
    case vanquyen::Outcome::Won:
      if (trial) {
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_TRIAL_WON));
      } else {
        int n = std::snprintf(text, sizeof(text), tr(STR_VQ_WON), enemy.c_str(),
                              static_cast<unsigned long>(reward.linhThach));
        if (reward.beastExp > 0 && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
          n += std::snprintf(text + n, sizeof(text) - n, tr(STR_VQ_WON_EXP), beast.c_str(),
                             static_cast<unsigned long>(reward.beastExp));
        }
        if (reward.beastLevels > 0 && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
          n += std::snprintf(text + n, sizeof(text) - n, tr(STR_VQ_WON_LEVEL), beast.c_str(),
                             static_cast<unsigned>(state_.beasts[battle_.beastIndex].level));
        }
        // The yêu vương: yêu đan, a Thượng phẩm pháp bảo, and the map is done.
        if (reward.yeuDan > 0 && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
          n += std::snprintf(text + n, sizeof(text) - n, tr(STR_VQ_BC_BOSS_WON), static_cast<unsigned>(reward.yeuDan));
        }
        if (reward.phapBao > 0 && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
          char name[48];
          const uint8_t item = static_cast<uint8_t>(reward.phapBao - 1);
          vanquyen::phapBaoName(item, name, sizeof(name));
          n += std::snprintf(text + n, sizeof(text) - n, tr(STR_VQ_BC_BOSS_PB), name,
                             vanquyen::phapBaoGradeName(vanquyen::phapBaoGrade(item)));
        }
        if (reward.biCanhDone && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
          std::snprintf(text + n, sizeof(text) - n, "%s", tr(STR_VQ_BC_DONE));
        }
      }
      break;
    case vanquyen::Outcome::Captured:
      std::snprintf(text, sizeof(text), reward.captured ? tr(STR_VQ_CAPTURED) : tr(STR_VQ_FLED), enemy.c_str());
      break;
    case vanquyen::Outcome::Fled:
      std::snprintf(text, sizeof(text), tr(STR_VQ_FLED), enemy.c_str());
      break;
    default:
      std::snprintf(text, sizeof(text), "%s", trial ? tr(STR_VQ_TRIAL_LOST) : tr(STR_VQ_LOST));
      break;
  }
  battleResult_ = text;
}

void VanQuyenActivity::closeBattle() {
  battling_ = false;
  battleOver_ = false;
  const bool biCanh = battle_.kind == vanquyen::BattleKind::BiCanh || battle_.kind == vanquyen::BattleKind::YeuVuong;
  if (biCanh) {
    // Back to the map with the result in its log; the yêu vương beaten, to the list.
    if (biCanhDone_ || !vanquyen::inBiCanh(state_)) {
      exploring_ = false;
      page_ = Page::BiCanh;
      openView(BeastView::BiCanhMain, 0);
      notice_ = battleResult_;
    } else {
      mapLog(battleResult_);
    }
    biCanhDone_ = false;
    return;
  }
  page_ = Page::Cave;
  if (brokeThrough_) {
    char text[160];
    std::snprintf(text, sizeof(text), tr(STR_VQ_BREAK_DONE), vanquyen::realmName(state_.realm));
    message_ = text;
    messageTitle_ = vanquyen::realmName(state_.realm);
    stormMessage_ = true;
  }
  brokeThrough_ = false;
}

void VanQuyenActivity::battleColumn(int& x, int& width) const {
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  x = safe.x + 20;
  width = safe.width - 40;
  if (landscape()) {
    const int left = width * 45 / 100;
    x += left + 2 * GAP;
    width -= left + 2 * GAP;
  }
}

Rect VanQuyenActivity::battleBottomRect() const {
  int x = 0;
  int w = 0;
  battleColumn(x, w);
  const int h = touchButtonHeight();
  return Rect{x, renderer.getScreenHeight() - touchGap() - h, w, h};
}

// Two columns over the bottom button; an odd last one takes its row.
Rect VanQuyenActivity::battleCell(const int index, const int count) const {
  int x = 0;
  int w = 0;
  battleColumn(x, w);
  const int h = touchButtonHeight() + renderer.getLineHeight(SMALL_FONT_ID) / 2;  // a title and its figures
  const int gap = touchGap();
  const int rows = (count + 1) / 2;
  const int top = battleBottomRect().y - rows * (h + gap);
  const int cw = (w - gap) / 2;
  const bool lone = count % 2 == 1 && index == count - 1;
  return Rect{lone ? x : x + (index % 2) * (cw + gap), top + (index / 2) * (h + gap), lone ? w : cw, h};
}

void VanQuyenActivity::renderBattle() {
  renderer.clearScreen();
  drawHeader(enemyName());
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int x = safe.x + 20;
  int width = safe.width - 40;
  const int screenWidth = renderer.getScreenWidth();
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 4;
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  const int ui = renderer.getLineHeight(UI_12_FONT_ID);
  char line[192];
  // Landscape: the enemy and the log on the left, our side and the list on the right.
  const bool land = landscape();
  const int top = y;
  const int fullWidth = width;
  if (land) width = width * 45 / 100;

  // The enemy: grade and element, HP, its art when on the SD card.
  if (battle_.kind == vanquyen::BattleKind::Tribulation) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL_INTO), vanquyen::realmName(state_.realm + 1));
  } else if (battle_.kind == vanquyen::BattleKind::YeuVuong) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BC_BOSS_LINE), vanquyen::elementName(battle_.enemy.element));
  } else {
    std::snprintf(line, sizeof(line), tr(STR_VQ_ENEMY_LINE),
                  vanquyen::gradeName(static_cast<vanquyen::Grade>(battle_.enemyGrade)),
                  vanquyen::elementName(battle_.enemy.element));
  }
  drawHpBar(renderer, SMALL_FONT_ID, x, y, width, line, battle_.enemy.hp, battle_.enemy.stats.hp);
  y += small + 2 + 12 + 6;
  char art[64];
  bool enemyArt = false;
  if (battle_.kind == vanquyen::BattleKind::Encounter || battle_.kind == vanquyen::BattleKind::BiCanh) {
    enemyArt = enemyArtPath(renderer, battle_.enemySpecies, state_.realm, art, sizeof(art));
  } else if (battle_.kind == vanquyen::BattleKind::YeuVuong) {
    char name[48];
    std::snprintf(name, sizeof(name), "yeuvuong-%s-nho1b", vanquyen::yeuVuongSlug(battle_.enemy.element));
    enemyArt = artPath(renderer, name, art, sizeof(art));
  } else if (battle_.kind == vanquyen::BattleKind::Tribulation) {
    enemyArt = artPath(renderer, "loi-kiep-nho1b", art, sizeof(art));
  }
  if (enemyArt &&
      drawSprite(renderer, art, land ? x + (width - SPRITE_SMALL) / 2 : (screenWidth - SPRITE_SMALL) / 2, y)) {
    y += SPRITE_SMALL + 4;
  }

  // Two lines of what just happened.
  const int logHeight = 2 * small + 12;
  renderer.drawRect(x, y, width, logHeight, true);
  for (int i = 0; i < 2; ++i) {
    if (!battleLog_[i].empty()) {
      const std::string fit = renderer.truncatedText(SMALL_FONT_ID, battleLog_[i].c_str(), width - 12);
      renderer.drawText(SMALL_FONT_ID, x + 6, y + 6 + i * small, fit.c_str(), true);
    }
  }
  y += logHeight + 8;
  if (land) {
    x += width + 2 * GAP;
    width = fullWidth - width - 2 * GAP;
    y = top;
  }

  // Our side.
  drawHpBar(renderer, SMALL_FONT_ID, x, y, width, tr(STR_VQ_CULTIVATOR), battle_.cultivator.hp,
            battle_.cultivator.stats.hp);
  y += small + 2 + 12 + 6;
  if (battle_.hasBeast) {
    drawHpBar(renderer, SMALL_FONT_ID, x, y, width, battleBeastName(), battle_.beast.hp, battle_.beast.stats.hp);
    y += small + 2 + 12 + 10;
  } else {
    renderer.drawText(SMALL_FONT_ID, x, y, tr(STR_VQ_NO_BEAST_FIGHT), true);
    y += small + 10;
  }

  const char* backLabel = "";
  const char* confirmLabel = "";
  if (battleOver_) {
    drawLines(UI_12_FONT_ID, x, y, width, battleResult_.c_str(), 6, true);
    confirmLabel = tr(STR_OK);
  } else {
    // The list: the moves, then the beast's commands for the move picked.
    const int rowHeight = std::max(ui + 8, ICON_SMALL + 4);
    // The rows' icons (the move's element, the command), when the SD card has
    // that set: then every row's text moves right, so the names line up.
    int indent = 0;
    const auto useIcons = [&](const char* probe) {
      char path[80];
      indent = artPath(renderer, probe, path, sizeof(path)) ? ICON_SMALL + 8 : 0;
    };
    int rowCount = 0;  // touch: the buttons in this list
    const auto drawRow = [&](const int index, const char* title, const char* right, const bool dim,
                             const std::string& icon) {
      if (touch()) {
        drawTouchButton(battleCell(index, rowCount), title, right, false);
        return;
      }
      const bool selected = index == battleSel_;
      if (selected) renderer.fillRect(x - 6, y - 3, width + 12, rowHeight, true);
      if (indent > 0 && !icon.empty()) {
        char path[80];
        const int iconTop = y - 3 + (rowHeight - ICON_SMALL) / 2;
        if (artPath(renderer, icon.c_str(), path, sizeof(path))) {
          if (selected) renderer.fillRect(x - 2, iconTop - 1, ICON_SMALL + 4, ICON_SMALL + 2, false);
          drawSprite(renderer, path, x, iconTop);
        }
      }
      // The title keeps clear of the figures on the right (a narrow landscape column).
      const int rightWidth = right != nullptr && right[0] != '\0' ? renderer.getTextWidth(SMALL_FONT_ID, right) + 8 : 0;
      const auto style = dim ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
      const std::string fit = renderer.truncatedText(UI_12_FONT_ID, title, width - indent - rightWidth, style);
      renderer.drawText(UI_12_FONT_ID, x + indent, y, fit.c_str(), !selected, style);
      if (rightWidth > 0) {
        renderer.drawText(SMALL_FONT_ID, x + width - rightWidth + 8, y + (ui - small) / 2, right, !selected);
      }
      y += rowHeight;
    };
    if (askFlee_) {
      drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_FLEE_TRIAL_ASK), 2, true);
      y += 2 * small + 6;
    }
    if (battleStep_ == 0) {
      rowCount = battle_.moveCount;
      useIcons("he-kim-icon32");
      for (uint8_t i = 0; i < battle_.moveCount; ++i) {
        const vanquyen::Move& m = battle_.moves[i];
        char name[40];
        char right[48];
        vanquyen::moveName(m, name, sizeof(name));
        if (m.hasElement) {
          std::snprintf(right, sizeof(right), tr(STR_VQ_MOVE_INFO), static_cast<unsigned>(m.power),
                        vanquyen::elementName(m.element));
        } else {
          std::snprintf(right, sizeof(right), tr(STR_VQ_MOVE_POWER), static_cast<unsigned>(m.power));
        }
        drawRow(i, name, right, false, m.hasElement ? elementIcon(m.element, true) : std::string());
      }
      backLabel = askFlee_ ? tr(STR_VQ_FLEE_CONFIRM) : tr(STR_VQ_FLEE);
      confirmLabel = tr(STR_SELECT);
    } else {
      vanquyen::Command commands[4];
      const int count = battleCommands(commands);
      rowCount = count;
      useIcons("lenh-ho-the-icon32");
      for (int i = 0; i < count; ++i) {
        char right[48] = "";
        const char* title = "";
        const char* icon = "";
        switch (commands[i]) {
          case vanquyen::Command::HoThe:
            title = tr(STR_VQ_CMD_HO_THE);
            icon = "lenh-ho-the-icon32";
            break;
          case vanquyen::Command::TroCong:
            title = tr(STR_VQ_CMD_TRO_CONG);
            icon = "lenh-tro-cong-icon32";
            break;
          case vanquyen::Command::HopKich:
            title = tr(STR_VQ_CMD_HOP_KICH);
            icon = "lenh-hop-kich-icon32";
            std::snprintf(right, sizeof(right), "x%u%%", static_cast<unsigned>(vanquyen::HOP_KICH_PERCENT));
            break;
          case vanquyen::Command::ThuPhuc:
            title = tr(STR_VQ_CMD_THU_PHUC);
            icon = "lenh-thu-phuc-icon32";
            std::snprintf(right, sizeof(right), "%u%%", static_cast<unsigned>(vanquyen::captureChance(battle_)));
            break;
        }
        drawRow(i, title, right, false, icon);
      }
      // Hợp kích not open: say why (waiting, or the move's element).
      if (!vanquyen::hopKichReady(battle_, battleMove_)) {
        if (battle_.hopKichWait > 0) {
          std::snprintf(line, sizeof(line), tr(STR_VQ_HOP_KICH_WAIT), static_cast<unsigned>(battle_.hopKichWait));
        } else {
          std::snprintf(line, sizeof(line), "%s", tr(STR_VQ_HOP_KICH_ELEMENT));
        }
        drawLines(SMALL_FONT_ID, x, y + 2, width, line, 2);
      }
      backLabel = tr(STR_VQ_CHANGE_MOVE);
      confirmLabel = tr(STR_VQ_STRIKE);
    }
  }
  if (touch()) {
    if (battleOver_) {
      drawTouchButton(battleBottomRect(), confirmLabel, nullptr, true);
    } else {
      drawTouchButton(battleBottomRect(), backLabel, nullptr, false);
    }
  }
  drawButtons(battleOver_ ? "" : mappedInput.withBackArrow(backLabel), confirmLabel, battleOver_ ? "" : tr(STR_VQ_UP),
              battleOver_ ? "" : tr(STR_VQ_DOWN));
  renderer.displayBuffer(grayShown_ || artShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
  artShown_ = false;
}

// --- Bí cảnh (phase 4c) ---

namespace {

// A tile's mark on the map, centred in a size × size square at (left, top).
void drawTileMark(const GfxRenderer& renderer, const vanquyen::Tile tile, const int left, const int top, const int size,
                  const bool black) {
  const int m = left + size / 2;
  const int n = top + size / 2;
  const int r = std::max(3, size / 4);
  const int w = std::max(2, size / 14);
  switch (tile) {
    case vanquyen::Tile::YeuThu:  // two crossed claws
      renderer.drawLine(m - r, n - r, m + r, n + r, w, black);
      renderer.drawLine(m + r, n - r, m - r, n + r, w, black);
      break;
    case vanquyen::Tile::Herb:  // a sprout
      renderer.drawLine(m, n + r, m, n - r / 3, w, black);
      renderer.drawLine(m, n, m - r, n - r, w, black);
      renderer.drawLine(m, n, m + r, n - r, w, black);
      break;
    case vanquyen::Tile::Chest:
      renderer.drawRect(m - r, n - r * 2 / 3, 2 * r, r * 3 / 2, w, black);
      renderer.drawLine(m - r, n - r / 6, m + r, n - r / 6, w, black);
      break;
    case vanquyen::Tile::Spring:  // two waves
      for (int k = 0; k < 2; ++k) {
        const int y0 = n - r / 3 + k * (2 * r / 3);
        const int step = r / 2;
        for (int s = 0; s < 4; ++s) {
          const int x0 = m - r + s * step;
          const int up = s % 2 == 0 ? -r / 4 : r / 4;
          renderer.drawLine(x0, y0 - up, x0 + step, y0 + up, w, black);
        }
      }
      break;
    case vanquyen::Tile::Boss: {  // a crown
      const int xs[7] = {m - r, m - r, m - r / 2, m, m + r / 2, m + r, m + r};
      const int ys[7] = {n + r / 2, n - r / 2, n, n - r, n, n - r / 2, n + r / 2};
      renderer.fillPolygon(xs, ys, 7, black);
      break;
    }
    default:
      break;
  }
}

uint8_t visitedCount(const vanquyen::State& state) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < vanquyen::BI_CANH_TILES; ++i) n = static_cast<uint8_t>(n + vanquyen::tileVisited(state, i));
  return n;
}

}  // namespace

void VanQuyenActivity::buildBiCanhRows() {
  char title[128];
  char subtitle[160];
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
  if (vanquyen::inBiCanh(state_)) {
    const vanquyen::Element e = vanquyen::biCanhElement(state_);
    std::snprintf(title, sizeof(title), tr(STR_VQ_BC_CONTINUE), vanquyen::biCanhName(e));
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BC_PROGRESS), static_cast<unsigned>(visitedCount(state_)),
                  static_cast<unsigned>(vanquyen::BI_CANH_TILES), vanquyen::yeuVuongName(e));
    add(title, subtitle, RowKind::Explore, 0);
    rows_.back().icon = elementIcon(e, false);
    add(tr(STR_VQ_BC_ABANDON), tr(STR_VQ_BC_ABANDON_SUB), RowKind::Action, 0, vanquyen::BeastAction::AbandonBiCanh,
        true);
    return;
  }
  for (uint8_t i = 0; i < vanquyen::ELEMENT_COUNT; ++i) {
    const auto e = static_cast<vanquyen::Element>(i);
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BC_MAP_SUB), vanquyen::elementName(e),
                  vanquyen::yeuVuongName(e));
    add(vanquyen::biCanhName(e), subtitle, RowKind::Action, i, vanquyen::BeastAction::EnterBiCanh);
    rows_.back().icon = elementIcon(e, false);
  }
}

int VanQuyenActivity::drawBiCanhInfo(const int x, const int top, const int width) {
  char line[160];
  int y = top;
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  std::snprintf(line, sizeof(line), tr(STR_VQ_BC_INFO), static_cast<unsigned>(state_.theLuc),
                static_cast<unsigned>(vanquyen::theLucMax(state_)), static_cast<unsigned>(vanquyen::stepCost(state_)));
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
  drawBar(renderer, x, y, width, 10, state_.theLuc, vanquyen::theLucMax(state_));
  y += 10 + 6;
  if (!vanquyen::inBiCanh(state_)) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_BC_PICK), 2) + 2;
  if (state_.biCanhWins > 0) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BC_WINS), static_cast<unsigned>(state_.biCanhWins));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 1) + 2;
  }
  (void)small;
  return y - top;
}

void VanQuyenActivity::mapLog(const std::string& line) {
  if (line.empty()) return;
  ++mapLogCount_;
  mapLog_[0] = mapLog_[1];
  mapLog_[1] = line;
}

void VanQuyenActivity::mapLoop() {
  int tx = 0;
  int ty = 0;
  const bool tap = mappedInput.wasScreenTapped(tx, ty);
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) || released(MappedInputManager::Button::Back) ||
      edgeBack() || (tap && inRect(mapLeaveRect(), tx, ty))) {
    RenderLock lock(*this);
    exploring_ = false;
    openView(BeastView::BiCanhMain, 0);
    requestUpdate();
    return;
  }
  using vanquyen::Direction;
  using Dir = MappedInputManager::SwipeDir;
  Direction direction = Direction::Up;
  bool move = true;
  const Dir dir = swipe();
  if (released(MappedInputManager::Button::Up) || dir == Dir::Up) {
    direction = Direction::Up;
  } else if (released(MappedInputManager::Button::Down) || dir == Dir::Down) {
    direction = Direction::Down;
  } else if (released(MappedInputManager::Button::Left) || dir == Dir::Left) {
    direction = Direction::Left;
  } else if (released(MappedInputManager::Button::Right) || dir == Dir::Right) {
    direction = Direction::Right;
  } else if (tap && cell_ > 0 && tx >= mapX_ && ty >= mapY_) {
    // A tap on a tile walks there.
    const int col = (tx - mapX_) / cell_;
    const int row = (ty - mapY_) / cell_;
    if (col >= vanquyen::BI_CANH_COLS || row >= vanquyen::BI_CANH_ROWS) return;
    RenderLock lock(*this);
    walkTo(row * vanquyen::BI_CANH_COLS + col);
    requestUpdate();
    return;
  } else {
    move = false;
  }
  if (!move) return;
  RenderLock lock(*this);
  mapStep(direction);
  requestUpdate();
}

// Walks to `target` one step at a time, around the marks in sight (through the fog when it must: only what the
// cultivator sees steers the path), stopping at the first thing met: a fight, a find, no thể lực.
void VanQuyenActivity::walkTo(const int target) {
  constexpr int COLS = vanquyen::BI_CANH_COLS;
  constexpr int ROWS = vanquyen::BI_CANH_ROWS;
  constexpr int N = vanquyen::BI_CANH_TILES;
  const int start = state_.biCanhPos;
  if (target < 0 || target >= N || target == start) return;
  int prev[N];
  // First around every mark in sight; with none such, straight over them (each one stops the walk).
  for (int pass = 0; pass < 2; ++pass) {
    for (int& p : prev) p = -2;
    int queue[N];
    int head = 0;
    int tail = 0;
    prev[start] = -1;
    queue[tail++] = start;
    while (head < tail && prev[target] == -2) {
      const int at = queue[head++];
      const int c = at % COLS;
      const int r = at / COLS;
      const int next[4] = {r > 0 ? at - COLS : -1, c < COLS - 1 ? at + 1 : -1, r < ROWS - 1 ? at + COLS : -1,
                           c > 0 ? at - 1 : -1};
      for (const int n : next) {
        if (n < 0 || prev[n] != -2) continue;
        const vanquyen::Tile tile = vanquyen::biCanhTile(state_, static_cast<uint8_t>(n));
        const uint8_t u = static_cast<uint8_t>(n);
        const bool marked = vanquyen::tileVisible(state_, u) && !vanquyen::tileVisited(state_, u) &&
                            tile != vanquyen::Tile::Empty && tile != vanquyen::Tile::Start;
        if (marked && n != target && pass == 0) continue;
        prev[n] = at;
        queue[tail++] = n;
      }
    }
    if (prev[target] != -2) break;
  }
  if (prev[target] == -2) return;
  int path[N];
  int length = 0;
  for (int at = target; at != start; at = prev[at]) path[length++] = at;
  for (int i = length - 1; i >= 0; --i) {
    const int from = state_.biCanhPos;
    const int to = path[i];
    const vanquyen::Direction d = to == from - COLS   ? vanquyen::Direction::Up
                                  : to == from + 1    ? vanquyen::Direction::Right
                                  : to == from + COLS ? vanquyen::Direction::Down
                                                      : vanquyen::Direction::Left;
    const uint16_t logged = mapLogCount_;
    mapStep(d);
    if (battling_ || error_ || !exploring_ || state_.biCanhPos != to || mapLogCount_ != logged) return;
  }
}

Rect VanQuyenActivity::mapLeaveRect() const {
  if (!touch()) return Rect{};
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int x = safe.x + 20;
  int w = safe.width - 40;
  if (landscape()) {
    const int sx = x + cell_ * vanquyen::BI_CANH_COLS + 2 * GAP;
    w = x + w - sx;
    x = sx;
  }
  const int h = touchButtonHeight();
  return Rect{x, renderer.getScreenHeight() - touchGap() - h, w, h};
}

void VanQuyenActivity::mapStep(const vanquyen::Direction direction) {
  vanquyen::StepOutcome o;
  if (!vanquyen::deviceVanQuyenService().stepBiCanh(direction, o, state_)) {
    exploring_ = false;
    error_ = true;
    return;
  }
  char line[192];
  line[0] = '\0';
  const vanquyen::Element e = vanquyen::biCanhElement(state_);
  switch (o.result) {
    case vanquyen::StepResult::Blocked:
      std::snprintf(line, sizeof(line), "%s", tr(STR_VQ_BC_BLOCKED));
      break;
    case vanquyen::StepResult::NoTheLuc:
      std::snprintf(line, sizeof(line), tr(STR_VQ_BC_TIRED), static_cast<unsigned>(vanquyen::stepCost(state_)));
      break;
    case vanquyen::StepResult::Fight:
    case vanquyen::StepResult::Boss: {
      const bool boss = o.result == vanquyen::StepResult::Boss;
      if (!vanquyen::cultivatorCanFight(state_)) {
        mapLog(tr(STR_VQ_TOO_WOUNDED));
        return;
      }
      const bool ok =
          boss ? vanquyen::startYeuVuong(state_, battle_) : vanquyen::startBiCanhFight(state_, o.target, battle_);
      if (ok) openBattle(boss ? tr(STR_VQ_BC_BOSS_APPEARS) : tr(STR_VQ_ENEMY_APPEARS));
      return;
    }
    case vanquyen::StepResult::Moved:
      if (o.herbs > 0) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_HERB), static_cast<unsigned>(o.herbs), vanquyen::herbName(e));
      } else if (o.linhThach > 0) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_CHEST_STONES), static_cast<unsigned long>(o.linhThach));
      } else if (o.phapBao > 0) {
        char name[48];
        const uint8_t item = static_cast<uint8_t>(o.phapBao - 1);
        vanquyen::phapBaoName(item, name, sizeof(name));
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_CHEST_PB), name,
                      vanquyen::phapBaoGradeName(vanquyen::phapBaoGrade(item)));
      } else if (o.egg > 0) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_CHEST_EGG),
                      vanquyen::gradeName(static_cast<vanquyen::Grade>(o.egg - 1)));
      } else if (o.healed) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_SPRING), static_cast<unsigned>(vanquyen::SPRING_HEAL_PERCENT));
      }
      break;
  }
  mapLog(line);
}

void VanQuyenActivity::renderMap() {
  renderer.clearScreen();
  const vanquyen::Element e = vanquyen::biCanhElement(state_);
  drawHeader(vanquyen::biCanhName(e));
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int x = safe.x + 20;
  const int width = safe.width - 40;
  // Landscape: the grid on the left, as tall as fits; the rest in a column on its right.
  const bool land = landscape();
  const int bottom = renderer.getScreenHeight() - bottomReserve() - 4;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) +
          UITheme::getInstance().getMetrics().verticalSpacing + 4;
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  char line[160];

  int sx = x;  // the column with thể lực, the legend and the log
  int sw = width;
  const int gridTop = y;
  if (land) {
    cell_ = std::max(8, std::min(width * 55 / 100 / vanquyen::BI_CANH_COLS, (bottom - y) / vanquyen::BI_CANH_ROWS));
    mapX_ = x;
    sx = x + cell_ * vanquyen::BI_CANH_COLS + 2 * GAP;
    sw = x + width - sx;
  }
  const int logHeight = (land ? 4 : 2) * small + 12;
  const int legendHeight = small + 8;

  // Thể lực, and the cultivator's wound when there is one; returns the y under it.
  const auto drawTheLuc = [&](const int top) {
    int ty = top;
    std::snprintf(line, sizeof(line), tr(STR_VQ_BC_THE_LUC), static_cast<unsigned>(state_.theLuc),
                  static_cast<unsigned>(vanquyen::theLucMax(state_)),
                  static_cast<unsigned>(vanquyen::stepCost(state_)));
    ty += drawLines(SMALL_FONT_ID, sx, ty, sw, line, land ? 2 : 1, true);
    if (state_.wound > 0) {
      std::snprintf(line, sizeof(line), tr(STR_VQ_BC_WOUND), static_cast<unsigned>(state_.wound));
      if (land) {
        renderer.drawText(SMALL_FONT_ID, sx, ty, line, true);
        ty += small;
      } else {
        const int w = renderer.getTextWidth(SMALL_FONT_ID, line);
        renderer.drawText(SMALL_FONT_ID, x + width - w, ty - small, line, true);
      }
    }
    ty += 2;
    drawBar(renderer, sx, ty, sw, 10, state_.theLuc, vanquyen::theLucMax(state_));
    return ty + 10 + 8;
  };
  const auto drawGrid = [&]() {
    for (uint8_t i = 0; i < vanquyen::BI_CANH_TILES; ++i) {
      const int cx = mapX_ + (i % vanquyen::BI_CANH_COLS) * cell_;
      const int cy = mapY_ + (i / vanquyen::BI_CANH_COLS) * cell_;
      const bool here = i == state_.biCanhPos;
      if (here) {
        renderer.fillRect(cx, cy, cell_, cell_, true);
        const int d = cell_ / 2;
        renderer.fillRoundedRect(cx + (cell_ - d) / 2, cy + (cell_ - d) / 2, d, d, d / 2, Color::White);
      } else if (!vanquyen::tileVisible(state_, i)) {
        renderer.fillRectDither(cx, cy, cell_, cell_, Color::LightGray);
      } else if (!vanquyen::tileVisited(state_, i)) {
        drawTileMark(renderer, vanquyen::biCanhTile(state_, i), cx, cy, cell_, true);
      }
      renderer.drawRect(cx, cy, cell_, cell_, true);
    }
  };
  // The legend: each mark and its name, on one line when it fits (a list in landscape); returns the y under it.
  const auto drawLegend = [&](const int top) {
    const vanquyen::Tile marks[5] = {vanquyen::Tile::YeuThu, vanquyen::Tile::Herb, vanquyen::Tile::Chest,
                                     vanquyen::Tile::Spring, vanquyen::Tile::Boss};
    const char* names[5] = {tr(STR_VQ_BC_L_YEU_THU), tr(STR_VQ_BC_L_HERB), tr(STR_VQ_BC_L_CHEST),
                            tr(STR_VQ_BC_L_SPRING), tr(STR_VQ_BC_L_BOSS)};
    int ty = top;
    if (land) {
      for (int i = 0; i < 5; ++i) {
        drawTileMark(renderer, marks[i], sx, ty, small, true);
        renderer.drawText(SMALL_FONT_ID, sx + small + 6, ty, names[i], true);
        ty += small + 4;
      }
      return ty + 6;
    }
    int total = 0;
    for (int i = 0; i < 5; ++i) total += small + 4 + renderer.getTextWidth(SMALL_FONT_ID, names[i]) + 12;
    int lx = x + std::max(0, (width - total) / 2);
    for (int i = 0; i < 5; ++i) {
      drawTileMark(renderer, marks[i], lx, ty, small, true);
      lx += small + 4;
      renderer.drawText(SMALL_FONT_ID, lx, ty, names[i], true);
      lx += renderer.getTextWidth(SMALL_FONT_ID, names[i]) + 12;
    }
    return ty + legendHeight;
  };
  // The last two things that happened (each on up to two lines in landscape).
  const auto drawLog = [&](const int top) {
    renderer.drawRect(sx, top, sw, logHeight, true);
    int ly = top + 6;
    for (int i = 0; i < 2; ++i) {
      if (mapLog_[i].empty()) continue;
      const auto style = i == 1 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
      if (land) {
        for (const auto& part : renderer.wrappedText(SMALL_FONT_ID, mapLog_[i].c_str(), sw - 12, 2, style)) {
          renderer.drawText(SMALL_FONT_ID, sx + 6, ly, part.c_str(), true, style);
          ly += small;
        }
      } else {
        const std::string fit = renderer.truncatedText(SMALL_FONT_ID, mapLog_[i].c_str(), sw - 12);
        renderer.drawText(SMALL_FONT_ID, sx + 6, top + 6 + i * small, fit.c_str(), true, style);
      }
    }
  };

  if (touch() && !land) {
    // Touch, portrait: the map under the title; the log, thể lực and Rời near the thumb.
    const Rect leave = mapLeaveRect();
    const int theLucTop = leave.y - touchGap() - (small + 2 + 10 + 8);
    const int logTop = theLucTop - logHeight - 8;
    const int room = logTop - 8 - legendHeight - 6 - y;
    cell_ = std::max(8, std::min(width / vanquyen::BI_CANH_COLS, room / vanquyen::BI_CANH_ROWS));
    mapX_ = x + (width - cell_ * vanquyen::BI_CANH_COLS) / 2;
    mapY_ = y;
    drawGrid();
    drawLegend(y + cell_ * vanquyen::BI_CANH_ROWS + 6);
    drawLog(logTop);
    drawTheLuc(theLucTop);
    drawTouchButton(leave, tr(STR_VQ_BC_LEAVE), nullptr, false);
  } else {
    y = drawTheLuc(y);
    if (!land) {
      // The grid: as large as fits over the legend, the log and the hints.
      const int room = bottom - y - legendHeight - logHeight - 8;
      cell_ = std::max(8, std::min(width / vanquyen::BI_CANH_COLS, room / vanquyen::BI_CANH_ROWS));
      mapX_ = x + (width - cell_ * vanquyen::BI_CANH_COLS) / 2;
      mapY_ = y;
    } else {
      mapY_ = gridTop;
    }
    drawGrid();
    if (!land) y += cell_ * vanquyen::BI_CANH_ROWS + 6;
    y = drawLegend(y);
    drawLog(y);
    if (touch()) drawTouchButton(mapLeaveRect(), tr(STR_VQ_BC_LEAVE), nullptr, false);
  }

  // Left/Right on the front, Up/Down on the side: the four steps.
  drawButtons(mappedInput.withBackArrow(tr(STR_VQ_BC_LEAVE)), "", tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
  renderer.displayBuffer(grayShown_ || artShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
  artShown_ = false;
}

bool VanQuyenActivity::coDuyenMessage() {
  if (state_.coDuyen == vanquyen::CO_DUYEN_NONE) return false;
  vanquyen::CoDuyenReward r;
  if (!vanquyen::deviceVanQuyenService().claimCoDuyen(r, state_)) return false;
  char text[192];
  char name[48];
  switch (r.kind) {
    case vanquyen::CoDuyenKind::Herbs:
      std::snprintf(text, sizeof(text), tr(STR_VQ_CD_HERBS), static_cast<unsigned>(r.count),
                    vanquyen::herbName(r.element));
      break;
    case vanquyen::CoDuyenKind::Egg:
      std::snprintf(text, sizeof(text), r.count > 0 ? tr(STR_VQ_CD_EGG) : tr(STR_VQ_CD_EGG_FULL),
                    vanquyen::gradeName(static_cast<vanquyen::Grade>(r.grade)));
      break;
    case vanquyen::CoDuyenKind::PhapBao:
      vanquyen::phapBaoName(r.item, name, sizeof(name));
      std::snprintf(text, sizeof(text), r.count > 0 ? tr(STR_VQ_CD_PHAP_BAO) : tr(STR_VQ_CD_PHAP_BAO_FULL), name,
                    vanquyen::phapBaoGradeName(r.grade));
      break;
    case vanquyen::CoDuyenKind::LinhThach:
      std::snprintf(text, sizeof(text), tr(STR_VQ_CD_STONES), static_cast<unsigned long>(r.linhThach));
      break;
  }
  messageTitle_ = r.big ? tr(STR_VQ_CD_BIG_TITLE) : tr(STR_VQ_CD_TITLE);
  message_ = messageTitle_ + "! " + text;
  stormMessage_ = false;
  clearNewOnOk_ = false;
  page_ = Page::Cave;
  return true;
}

#endif
