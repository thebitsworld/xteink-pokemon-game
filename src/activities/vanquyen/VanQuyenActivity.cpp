#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenActivity.h"

#include <Bitmap.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>
#include <ImageToneProfile.h>
#include <Logging.h>
#include <VanQuyenDisciple.h>
#include <VanQuyenFormation.h>
#include <VanQuyenTower.h>

#include <algorithm>
#include <cstdio>
#include <new>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/util/ImageViewerGrayscale.h"
#include "components/TouchActionButtons.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "vanquyen/VanQuyenNames.h"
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

// "1.234.567" in Vietnamese, "1,234,567" in English (STR_VQ_DIGIT_GROUP).
void formatNumber(const uint32_t value, char* out, const size_t size) {
  const char group = tr(STR_VQ_DIGIT_GROUP)[0] ? tr(STR_VQ_DIGIT_GROUP)[0] : ',';
  char digits[16];
  const int n = std::snprintf(digits, sizeof(digits), "%lu", static_cast<unsigned long>(value));
  size_t o = 0;
  for (int i = 0; i < n && o + 1 < size; ++i) {
    if (i > 0 && (n - i) % 3 == 0 && o + 1 < size) out[o++] = group;
    if (o + 1 < size) out[o++] = digits[i];
  }
  out[o] = '\0';
}

// A progress bar with round ends: a 2 px outline (1.5 on thin bars), filled from the left.
void drawBar(const GfxRenderer& renderer, const int x, const int y, const int width, const int height,
             const uint32_t value, const uint32_t total) {
  const int radius = std::max(2, height / 2);
  const int line = height >= 10 ? 2 : 1;
  renderer.fillRoundedRect(x, y, width, height, radius, Color::White);
  renderer.drawRoundedRect(x, y, width, height, line, radius, true);
  if (total == 0) return;
  const int inner = width - 2 * line;
  const uint64_t filled = static_cast<uint64_t>(inner) * std::min(value, total) / total;
  if (filled <= 0) return;
  const int fh = height - 2 * line;
  const int fw = std::max(static_cast<int>(filled), std::min(inner, fh));
  renderer.fillRoundedRect(x + line, y + line, fw, fh, std::max(1, fh / 2), Color::Black);
}

// A section label: the text on a black rounded pill (white on black), or outlined when !filled.
// Returns its width; its height is pillHeight().
int pillHeight(const GfxRenderer& renderer, const int font) { return renderer.getLineHeight(font) + 4; }

int drawPill(const GfxRenderer& renderer, const int font, const int x, const int y, const char* text,
             const bool filled = true, const int minWidth = 0, const EpdFontFamily::Style style = EpdFontFamily::BOLD) {
  const int h = pillHeight(renderer, font);
  const int tw = renderer.getTextWidth(font, text, style);
  const int w = minWidth > 0 ? minWidth : tw + h;
  if (filled) {
    renderer.fillRoundedRect(x, y, w, h, h / 2, Color::Black);
  } else {
    renderer.fillRoundedRect(x, y, w, h, h / 2, Color::White);
    renderer.drawRoundedRect(x, y, w, h, 1, h / 2, true);
  }
  renderer.drawText(font, x + (w - tw) / 2, y + 2, text, !filled, style);
  return w;
}

// A card: a 2 px rounded outline, its inside white (black when filled).
void drawCard(const GfxRenderer& renderer, const int x, const int y, const int width, const int height,
              const bool filled = false) {
  renderer.fillRoundedRect(x, y, width, height, 8, filled ? Color::Black : Color::White);
  renderer.drawRoundedRect(x, y, width, height, 2, 8, true);
}

// A small diamond (the ornament beside the realm's name), centred at (cx, cy).
void drawDiamond(const GfxRenderer& renderer, const int cx, const int cy, const int r, const bool black = true) {
  const int xs[4] = {cx, cx + r, cx, cx - r};
  const int ys[4] = {cy - r, cy, cy + r, cy};
  renderer.fillPolygon(xs, ys, 4, black);
}

// A round mark: a filled disc with a tick when done, an outlined circle with a cross when not.
void drawCheck(const GfxRenderer& renderer, const int x, const int y, const int size, const bool done) {
  const int r = size / 2;
  const int cx = x + r;
  const int cy = y + r;
  if (done) {
    renderer.fillRoundedRect(x, y, size, size, r, Color::Black);
    renderer.drawLine(cx - r / 2, cy, cx - r / 8, cy + r / 3, 2, false);
    renderer.drawLine(cx - r / 8, cy + r / 3, cx + r / 2, cy - r / 3, 2, false);
  } else {
    renderer.drawRoundedRect(x, y, size, size, 2, r, true);
    renderer.drawLine(cx - r / 3, cy - r / 3, cx + r / 3, cy + r / 3, 2, true);
    renderer.drawLine(cx + r / 3, cy - r / 3, cx - r / 3, cy + r / 3, 2, true);
  }
}

// Share of the screen height the breakthrough art leaves white at the bottom
// (BAND_SHARE in scripts/generate_vanquyen_art.py).
constexpr int BAND_PERCENT = 24;

// Landscape Động phủ: the art's share of the screen width (LAND_ART_SHARE in
// scripts/generate_vanquyen_art.py), the figures on the right.
constexpr int LAND_ART_PERCENT = 59;

bool isLandscape(const GfxRenderer& renderer) { return renderer.getScreenWidth() > renderer.getScreenHeight(); }

// Finding a file by name scans /vanquyen's directory on FAT, and the full art pack holds
// ~1,500 files (three screen sizes): over the X3's SPI card a scan costs tens of ms, and a
// Động phủ frame asked 13 times (9 lookups, 4 gray passes reopening the same picture).
// While the game is open each answer is remembered and the last six art files stay open
// (Bitmap::parseHeaders seeks to 0). Allocated in onEnter, freed in onExit.
struct ArtCache {
  static constexpr int LOOKUPS = 48;
  static constexpr int FILES = 6;
  uint32_t lookupHash[LOOKUPS] = {};
  bool lookupFound[LOOKUPS] = {};
  int lookupCount = 0;
  int lookupNext = 0;  // replaced in turn once full
  uint32_t fileHash[FILES] = {};
  FsFile file[FILES];
  int fileNext = 0;
};
ArtCache* artCache = nullptr;

uint32_t artHash(const char* path) {
  uint32_t h = 2166136261U;  // FNV-1a
  for (const char* c = path; *c; ++c) h = (h ^ static_cast<uint8_t>(*c)) * 16777619U;
  return h | 1U;  // never 0, the empty slot
}

bool artExists(const char* path) {
  if (artCache == nullptr) return Storage.exists(path);
  ArtCache& c = *artCache;
  const uint32_t h = artHash(path);
  for (int i = 0; i < c.lookupCount; ++i) {
    if (c.lookupHash[i] == h) return c.lookupFound[i];
  }
  const bool found = Storage.exists(path);
  const int slot = c.lookupCount < ArtCache::LOOKUPS ? c.lookupCount++ : c.lookupNext++ % ArtCache::LOOKUPS;
  c.lookupHash[slot] = h;
  c.lookupFound[slot] = found;
  return found;
}

// The art file at `path`, open and ready for Bitmap (which seeks to 0), or nullptr. Without the
// cache it opens into `own`, which the caller closes.
FsFile* openArt(const char* path, FsFile& own) {
  if (artCache == nullptr) return Storage.openFileForRead("VQART", path, own) ? &own : nullptr;
  ArtCache& c = *artCache;
  const uint32_t h = artHash(path);
  for (int i = 0; i < ArtCache::FILES; ++i) {
    if (c.fileHash[i] == h && c.file[i]) return &c.file[i];
  }
  const int slot = c.fileNext++ % ArtCache::FILES;
  if (c.file[slot]) c.file[slot].close();
  c.fileHash[slot] = 0;
  if (!Storage.openFileForRead("VQART", path, c.file[slot])) return nullptr;
  c.fileHash[slot] = h;
  return &c.file[slot];
}

void openArtCache() {
  if (artCache == nullptr) artCache = new (std::nothrow) ArtCache();
}

void closeArtCache() {
  if (artCache == nullptr) return;
  for (FsFile& f : artCache->file) {
    if (f) f.close();
  }
  delete artCache;
  artCache = nullptr;
}

// One of the art files for this screen, or false (not on the SD card). Files
// are named by the portrait width (the short side) in both orientations. See
// scripts/generate_vanquyen_art.py.
bool artPath(const GfxRenderer& renderer, const char* name, char* out, const size_t size) {
  std::snprintf(out, size, "/vanquyen/%s-%d.bmp", name,
                std::min(renderer.getScreenWidth(), renderer.getScreenHeight()));
  return artExists(out);
}

// `own` when the art pack has it, else `fallback` (an icon drawn later than the pack the reader has).
std::string iconOr(const GfxRenderer& renderer, const std::string& own, std::string fallback) {
  char path[80];
  return artPath(renderer, own.c_str(), path, sizeof(path)) ? own : std::move(fallback);
}

// The lò đan's icon: its own picture, or the shared lò when the art pack predates it.
std::string loDanIcon(const GfxRenderer& renderer, const uint8_t lo) {
  static constexpr const char* SLUGS[] = {"tho-thiet", "thanh-dong", "tu-kim"};
  static_assert(sizeof(SLUGS) / sizeof(SLUGS[0]) == vanquyen::LO_DAN_COUNT, "one slug per lò đan");
  return iconOr(renderer, std::string("lo-dan-") + SLUGS[lo % vanquyen::LO_DAN_COUNT] + "-icon", "lo-dan-icon");
}

// A background (dong-phu, thien-kiep, dot-pha): in landscape its "-ngang" file.
bool backgroundPath(const GfxRenderer& renderer, const char* name, char* out, const size_t size) {
  char full[32];
  std::snprintf(full, sizeof(full), "%s%s", name, isLandscape(renderer) ? "-ngang" : "");
  return artPath(renderer, full, out, size);
}

// Art that shows the cultivator (PLAN 199): with Settings' female look, "<base>-nu<tail>" when the card has it; else
// (or when an older art pack lacks it) the male "<base><tail>".
bool lookArtPath(const GfxRenderer& renderer, const char* base, const char* tail, char* out, const size_t size) {
  char name[48];
  if (SETTINGS.vanQuyenLook == 1) {
    std::snprintf(name, sizeof(name), "%s-nu%s", base, tail);
    if (artPath(renderer, name, out, size)) return true;
  }
  std::snprintf(name, sizeof(name), "%s%s", base, tail);
  return artPath(renderer, name, out, size);
}

// A background with the cultivator in it (dong-phu, thien-kiep, dot-pha), as lookArtPath: "<base>-nu[-ngang]" first.
bool lookBackgroundPath(const GfxRenderer& renderer, const char* base, char* out, const size_t size) {
  if (SETTINGS.vanQuyenLook == 1) {
    char name[32];
    std::snprintf(name, sizeof(name), "%s-nu", base);
    if (backgroundPath(renderer, name, out, size)) return true;
  }
  return backgroundPath(renderer, base, out, size);
}

// Động phủ's art: its pages exist only with it.
bool caveArtPath(const GfxRenderer& renderer, char* out, const size_t size) {
  return lookBackgroundPath(renderer, "dong-phu", out, size);
}

// Draws a 2-bit art file at (left, top), `shown` rows of it (trimmed evenly at
// the top and bottom when the file is taller), centred when left < 0. Returns
// false when unreadable.
bool drawArt(GfxRenderer& renderer, const char* path, const int top, const int maxRows, int& shownRows,
             const int artLeft = -1) {
  FsFile own;
  FsFile* opened = openArt(path, own);
  if (opened == nullptr) return false;
  FsFile& file = *opened;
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
  if (own) own.close();
  return ok;
}

// A beast or egg sprite (its white is see-through) with its top-left corner
// at (left, top), shrunk to fit a maxSize square when maxSize > 0. Returns
// false when the file is missing or unreadable.
bool drawSprite(GfxRenderer& renderer, const char* path, const int left, const int top, const int maxSize = 0) {
  FsFile own;
  FsFile* opened = openArt(path, own);
  if (opened == nullptr) return false;
  FsFile& file = *opened;
  Bitmap bitmap(file, true, imageToneProfile(renderer.supportsAbsoluteGrayscale()));
  bool ok = bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getHeight() > 0;
  if (ok) {
    ok = renderer.drawBitmap(bitmap, left, top, maxSize, maxSize);
    if (ok && renderer.getRenderMode() == GfxRenderer::BW) {
      const int w = maxSize > 0 ? std::min(maxSize, bitmap.getWidth()) : bitmap.getWidth();
      const int h = maxSize > 0 ? std::min(maxSize, bitmap.getHeight()) : bitmap.getHeight();
      renderer.preserveImagePolarity(left, top, w, h);
    }
  }
  if (own) own.close();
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

const char* errandName(const uint8_t errand) {
  static constexpr StrId NAMES[vanquyen::ERRAND_COUNT] = {StrId::STR_VQ_ERRAND_1, StrId::STR_VQ_ERRAND_2,
                                                          StrId::STR_VQ_ERRAND_3, StrId::STR_VQ_ERRAND_4};
  return I18N.get(NAMES[errand % vanquyen::ERRAND_COUNT]);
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

// Tông môn quest items: khoang-thach-1-icon .. linh-moc-3-icon (docs/development/vanquyen-art-todo.md).
std::string questItemIcon(const uint8_t item) {
  static constexpr const char* KINDS[vanquyen::QUEST_ITEM_KINDS] = {"khoang-thach", "yeu-cot", "linh-moc"};
  char name[32];
  std::snprintf(name, sizeof(name), "%s-%u-icon", KINDS[(item / vanquyen::QUEST_ITEM_GRADES) % vanquyen::QUEST_ITEM_KINDS],
                static_cast<unsigned>(item % vanquyen::QUEST_ITEM_GRADES) + 1U);
  return name;
}

// Row::icon of an empty slot: a dotted square, drawn, not a file.
constexpr const char* EMPTY_SLOT_ICON = "@slot";

std::string elementIcon(const vanquyen::Element element, const bool small) {
  return std::string("he-") + elementSlug(element) + (small ? "-icon32" : "-icon");
}

}  // namespace

void VanQuyenActivity::onEnter() {
  Activity::onEnter();
  openArtCache();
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
    nextOpeningMessage();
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
  closeArtCache();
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

// Splits `width` among the pages by the width of their labels (in `style`, plus `pad`), so short labels leave
// room for long ones: edges[i]..edges[i + 1] is page i, from 0.
void VanQuyenActivity::pageEdges(const int count, const int width, const int pad, const EpdFontFamily::Style style,
                                 int (&edges)[PAGE_MAX + 1]) const {
  Page pages[PAGE_MAX];
  pageOrder(pages);
  int natural[PAGE_MAX];
  int sum = 0;
  for (int i = 0; i < count; ++i) {
    natural[i] = renderer.getTextWidth(SMALL_FONT_ID, pageLabel(pages[i]), style) + pad;
    sum += natural[i];
  }
  edges[0] = 0;
  int at = 0;
  for (int i = 0; i < count; ++i) {
    at += sum <= width ? natural[i] + (width - sum) / count : natural[i] * width / std::max(1, sum);
    edges[i + 1] = i + 1 == count ? width : at;
  }
}

Rect VanQuyenActivity::tabCell(const int index, const int count) const {
  const int w = renderer.getScreenWidth();
  const int h = touchButtonHeight();
  int edges[PAGE_MAX + 1];
  pageEdges(count, w, 8, EpdFontFamily::REGULAR, edges);  // the label is truncated to the cell less 6
  return Rect{edges[index], renderer.getScreenHeight() - h, edges[index + 1] - edges[index], h};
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
    const std::string text = pageLabel(pages[i]);
    constexpr int AIR = 16;
    const size_t space = text.find(' ');
    const int lineH = renderer.getLineHeight(SMALL_FONT_ID);
    if (renderer.getTextWidth(SMALL_FONT_ID, text.c_str(), EpdFontFamily::REGULAR) > c.width - AIR &&
        space != std::string::npos && 2 * lineH <= touchButtonHeight() - 4) {
      const std::string parts[2] = {text.substr(0, space), text.substr(space + 1)};
      const int partsTop = top + (touchButtonHeight() - 2 * lineH) / 2;
      for (int k = 0; k < 2; ++k) {
        const bool bold = on && renderer.getTextWidth(SMALL_FONT_ID, parts[k].c_str(), EpdFontFamily::BOLD) <= c.width - 6;
        const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
        const std::string label = renderer.truncatedText(SMALL_FONT_ID, parts[k].c_str(), c.width - 6, style);
        const int lw = renderer.getTextWidth(SMALL_FONT_ID, label.c_str(), style);
        renderer.drawText(SMALL_FONT_ID, c.x + (c.width - lw) / 2, partsTop + k * lineH, label.c_str(), !on, style);
      }
      continue;
    }
    // The page shown in bold when it fits (the cells are sized for regular text).
    const bool bold = on && renderer.getTextWidth(SMALL_FONT_ID, text.c_str(), EpdFontFamily::BOLD) <= c.width - 6;
    const auto style = bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    const std::string label = renderer.truncatedText(SMALL_FONT_ID, text.c_str(), c.width - 6, style);
    const int lw = renderer.getTextWidth(SMALL_FONT_ID, label.c_str(), style);
    renderer.drawText(SMALL_FONT_ID, c.x + (c.width - lw) / 2, textTop, label.c_str(), !on, style);
  }
}

int VanQuyenActivity::bottomReserve() const {
  // The hints sit over the screen calibration's bottom inset: reserve both, or the
  // cave tiles ran under the hints on an X4 calibrated with a bottom inset (2026-12-17).
  if (!touch()) return UITheme::getButtonHintsReserve(renderer);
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
  const int font = renderer.getTextWidth(UI_12_FONT_ID, title, style) <= r.width - 16 ? UI_12_FONT_ID : SMALL_FONT_ID;
  const int titleH = renderer.getLineHeight(font);
  const bool hasSub = sub != nullptr && sub[0] != '\0';
  const int subH = hasSub ? renderer.getLineHeight(SMALL_FONT_ID) : 0;
  const int top = r.y + (r.height - titleH - subH) / 2;
  const std::string t = renderer.truncatedText(font, title, r.width - 16, style);
  renderer.drawText(font, r.x + (r.width - renderer.getTextWidth(font, t.c_str(), style)) / 2, top, t.c_str(), !primary,
                    style);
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
  auto& service = vanquyen::deviceVanQuyenService();
  const auto status = service.load(state_);
  error_ = status == vanquyen::LoadStatus::Error;
  fresh_ = status == vanquyen::LoadStatus::Fresh;
  if (status == vanquyen::LoadStatus::Ok) service.refreshSect(state_);  // this week's quest board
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
      } else if (parentView(parent) && !(parent == BeastView::ItemsMain && caveFacility(view_))) {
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
  if (caveTilesShown() && !askRebirth_ &&
      (released(MappedInputManager::Button::Up) || released(MappedInputManager::Button::Down))) {
    RenderLock lock(*this);
    caveFocus_ += released(MappedInputManager::Button::Down) ? 1 : -1;
    if (caveFocus_ >= CAVE_TILES) caveFocus_ = -1;
    if (caveFocus_ < -1) caveFocus_ = CAVE_TILES - 1;
    requestUpdate();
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
    } else if (caveTilesShown()) {
      for (int i = 0; i < CAVE_TILES; ++i) {
        if (inRect(caveTiles_[i], x, y)) {
          openCaveTile(i);
          return;
        }
      }
    }
  }
  if (!act) return;
  if (confirm && caveFocus_ >= 0 && caveTilesShown()) {
    openCaveTile(caveFocus_);
    return;
  }
  if (!message_.empty()) {
    message_.clear();
    if (clearNewOnOk_) {
      clearNewOnOk_ = false;
      if (!vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearNew, 0, state_)) error_ = true;
    }
    if (hatchAfterMessage_) {
      hatchAfterMessage_ = false;
      if (!error_) nextOpeningMessage();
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
        messageTitle_ = vqtext::lifeTitle(state_.lives);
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
  if (state_.lives == 0 && state_.towerBest == 0 && state_.graduated == 0) return false;
  int n = 0;
  out[0] = '\0';
  if (state_.lives > 0) {
    n = std::snprintf(out, size, tr(STR_VQ_LIFE), static_cast<unsigned>(state_.lives) + 1U,
                      vqtext::lifeTitle(state_.lives));
  }
  if (state_.towerBest > 0 && n >= 0 && static_cast<size_t>(n) < size) {
    n += std::snprintf(out + n, size - n, n > 0 ? tr(STR_VQ_TOWER_SHORT) : tr(STR_VQ_TOWER_ALONE),
                       static_cast<unsigned>(state_.towerBest));
  }
  if (state_.graduated > 0 && n >= 0 && static_cast<size_t>(n) < size) {
    // " · 4 đệ tử xuất sư" (without the leading dot when it is alone).
    const char* text = tr(STR_VQ_LIFE_GRADUATED);
    std::snprintf(out + n, size - n, n > 0 ? text : text + 4, static_cast<unsigned>(state_.graduated));
  }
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
  vqtext::subStageName(state_.realm, vanquyen::subStage(state_), stage, sizeof(stage));
  std::snprintf(line, sizeof(line), stage[0] ? "%s · %s" : "%s", vqtext::realmName(state_.realm), stage);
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
  // Today's lễ, else rằm / mùng một; then the tiết khí and its season.
  const vanquyen::DayContext& day = state_.today;
  const int lunar = vanquyen::VanQuyenService::lunarDayOf(today);
  if (day.known && day.festival != vanquyen::Festival::None) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_FEST_LINE), vqtext::festivalName(day.festival),
                  vqtext::festivalEffect(day.festival));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2, true) + 3;
  } else if (lunar == 1 || lunar == 15) {
    renderer.drawText(SMALL_FONT_ID, x, y, lunar == 1 ? tr(STR_VQ_LUNAR_FIRST) : tr(STR_VQ_LUNAR_FULL), true,
                      EpdFontFamily::BOLD);
    y += small;
  }
  if (day.known) {
    const char* element = vqtext::elementName(day.season);
    std::snprintf(line, sizeof(line), tr(STR_VQ_SEASON_LINE), vqtext::termName(day.term), element, element,
                  static_cast<unsigned>(vanquyen::SEASON_BONUS_PERCENT - 100));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 3;
    if (day.termDay) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_GIAO_TIET), 1, true) + 3;
  }
  return y - top;
}

// Nhịp đọc as cards two by two: the streak, the week, rằm / mùng một (filled), the reading time. A figure large,
// what it is under it. An odd last card takes the whole row.
int VanQuyenActivity::drawRhythmCards(const int x, const int top, const int width) {
  struct Card {
    char big[24];
    char sub[96];
    bool filled;
  };
  Card cards[6];
  int count = 0;
  int y = top;
  const uint32_t today = vanquyen::VanQuyenService::localDay();
  if (today == 0) {
    y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_NO_CLOCK), 2) + 6;
  } else {
    const uint32_t missed = state_.lastReadingDay == 0 || today <= state_.lastReadingDay + 1
                                ? 0
                                : today - std::max(state_.lastReadingDay, state_.coveredThrough) - 1;
    const unsigned streak = missed > state_.bua ? 0U : state_.streak;
    Card& s = cards[count++];
    std::snprintf(s.big, sizeof(s.big), tr(STR_VQ_DAYS), streak);
    std::snprintf(s.sub, sizeof(s.sub), tr(STR_VQ_STREAK_SUB), static_cast<unsigned>(state_.bua),
                  static_cast<unsigned>(vanquyen::MAX_BUA));
    s.filled = false;
    const unsigned weekDays = state_.week == vanquyen::weekOf(today) ? state_.weekDays : 0U;
    Card& w = cards[count++];
    std::snprintf(w.big, sizeof(w.big), "%u / %u", std::min(weekDays, 5U),
                  static_cast<unsigned>(vanquyen::WEEKLY_DAYS));
    std::snprintf(w.sub, sizeof(w.sub), "%s", tr(STR_VQ_WEEK_SUB));
    w.filled = weekDays >= vanquyen::WEEKLY_DAYS;
    // Today's lễ (filled), else rằm / mùng một; then the tiết khí (filled on its first day).
    const vanquyen::DayContext& day = state_.today;
    const int lunar = vanquyen::VanQuyenService::lunarDayOf(today);
    if (day.known && day.festival != vanquyen::Festival::None) {
      Card& f = cards[count++];
      std::snprintf(f.big, sizeof(f.big), "%s", vqtext::festivalName(day.festival));
      std::snprintf(f.sub, sizeof(f.sub), "%s", vqtext::festivalEffect(day.festival));
      f.filled = true;
    } else if (lunar == 1 || lunar == 15) {
      Card& l = cards[count++];
      std::snprintf(l.big, sizeof(l.big), "%s", tr(STR_VQ_LUNAR_BIG));
      std::snprintf(l.sub, sizeof(l.sub), "%s", lunar == 1 ? tr(STR_VQ_LUNAR_FIRST_SUB) : tr(STR_VQ_LUNAR_FULL_SUB));
      l.filled = true;
    }
    if (day.known) {
      Card& k = cards[count++];
      std::snprintf(k.big, sizeof(k.big), "%s", vqtext::termName(day.term));
      const char* element = vqtext::elementName(day.season);
      if (day.termDay) {
        std::snprintf(k.sub, sizeof(k.sub), "%s", tr(STR_VQ_GIAO_TIET_SUB));
      } else {
        std::snprintf(k.sub, sizeof(k.sub), tr(STR_VQ_SEASON_SUB), element, element,
                      static_cast<unsigned>(vanquyen::SEASON_BONUS_PERCENT - 100));
      }
      k.filled = day.termDay;
    }
  }
  // Đạo tâm: filled once today brought a đốn ngộ.
  Card& d = cards[count++];
  std::snprintf(d.big, sizeof(d.big), "%u / %u", static_cast<unsigned>(state_.daoTam),
                static_cast<unsigned>(vanquyen::DAO_TAM_MAX));
  d.filled = today != 0 && state_.donNgoDay == today;
  std::snprintf(d.sub, sizeof(d.sub), "%s", d.filled ? tr(STR_VQ_DAO_TAM_DON_NGO) : tr(STR_VQ_DAO_TAM_SUB));

  const int big = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  constexpr int CGAP = 8;
  const int half = (width - CGAP) / 2;
  const auto cardWidth = [&](const int i) { return count % 2 == 1 && i == count - 1 ? width : half; };
  // A caption too long for a narrow card (landscape) takes two lines; every card is as tall as the tallest.
  int subLines = 1;
  for (int i = 0; i < count; ++i) {
    const auto lines = renderer.wrappedText(SMALL_FONT_ID, cards[i].sub, cardWidth(i) - 24, 2);
    subLines = std::max(subLines, static_cast<int>(lines.size()));
  }
  const int cardH = 6 + big + subLines * small + 8;
  for (int i = 0; i < count; ++i) {
    const bool lone = count % 2 == 1 && i == count - 1;
    const int cx = lone || i % 2 == 0 ? x : x + half + CGAP;
    const int cw = cardWidth(i);
    const int cy = y + (i / 2) * (cardH + CGAP);
    const Card& c = cards[i];
    drawCard(renderer, cx, cy, cw, cardH, c.filled);
    renderer.drawText(NOTOSANS_16_FONT_ID, cx + 12, cy + 6, c.big, !c.filled, EpdFontFamily::BOLD);
    int sy = cy + 6 + big;
    for (const auto& l : renderer.wrappedText(SMALL_FONT_ID, c.sub, cw - 24, 2)) {
      renderer.drawText(SMALL_FONT_ID, cx + 12, sy, l.c_str(), !c.filled);
      sy += small;
    }
  }
  y += ((count + 1) / 2) * (cardH + CGAP) - CGAP;
  return y - top;
}

// Linh căn: one row per element (its icon when on the SD card, the name, a bar scaled to the strongest, the
// linh khí), the strongest in bold.
int VanQuyenActivity::drawRoots(const int x, const int top, const int width, const int maxHeight) {
  int y = top;
  drawPill(renderer, SMALL_FONT_ID, x, y, tr(STR_VQ_ROOTS));
  y += pillHeight(renderer, SMALL_FONT_ID) + 8;
  uint32_t strongest = 0;
  for (const uint32_t v : state_.rootLinhKhi) strongest = std::max(strongest, v);
  char path[48];
  const bool icons = artPath(renderer, "he-kim-icon32", path, sizeof(path));
  int rowFont = UI_12_FONT_ID;
  int ui = renderer.getLineHeight(UI_12_FONT_ID);
  int rowH = std::max(icons ? ICON_SMALL : 0, ui) + 6;
  if (maxHeight > 0) {
    const int extra = state_.thienLinhCan > 0 ? renderer.getLineHeight(SMALL_FONT_ID) + 2 : 0;
    const int fit = (maxHeight - (y - top) - extra) / vanquyen::ELEMENT_COUNT;
    if (fit < ui) {
      // Too tight for the regular face: the small one, no icons.
      rowFont = SMALL_FONT_ID;
      ui = renderer.getLineHeight(SMALL_FONT_ID);
    }
    rowH = std::max(ui + 2, std::min(rowH, fit));
  }
  int nameW = 0;
  int valueW = 0;
  char value[24];
  for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
    nameW = std::max(nameW, renderer.getTextWidth(rowFont, vqtext::elementName(static_cast<vanquyen::Element>(e)),
                                                  EpdFontFamily::BOLD));
    formatNumber(state_.rootLinhKhi[e], value, sizeof(value));
    valueW = std::max(valueW, renderer.getTextWidth(rowFont, value, EpdFontFamily::BOLD));
  }
  for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
    const auto element = static_cast<vanquyen::Element>(e);
    const bool top1 = strongest > 0 && state_.rootLinhKhi[e] == strongest;
    const auto style = top1 ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    int textX = x;
    if (icons && artPath(renderer, elementIcon(element, true).c_str(), path, sizeof(path)) &&
        rowH >= ICON_SMALL && drawSprite(renderer, path, x, y + (rowH - ICON_SMALL) / 2)) {
      textX = x + ICON_SMALL + 10;
    }
    const int textY = y + (rowH - ui) / 2;
    renderer.drawText(rowFont, textX, textY, vqtext::elementName(element), true, style);
    formatNumber(state_.rootLinhKhi[e], value, sizeof(value));
    const int vw = renderer.getTextWidth(rowFont, value, style);
    renderer.drawText(rowFont, x + width - vw, textY, value, true, style);
    const int barX = textX + nameW + 10;
    const int barW = x + width - valueW - 12 - barX;
    if (barW > 20) drawBar(renderer, barX, y + (rowH - 12) / 2, barW, 12, state_.rootLinhKhi[e], strongest);
    y += rowH;
  }
  if (state_.thienLinhCan > 0) {
    char line[64];
    std::snprintf(line, sizeof(line), tr(STR_VQ_THIEN_LINH_CAN),
                  vqtext::elementName(static_cast<vanquyen::Element>(state_.thienLinhCan - 1)));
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
  int used = drawLines(SMALL_FONT_ID, x, top, width, line, 1);
  // Its move rests while the linh căn is short (tông môn phase 3).
  if (!vanquyen::congPhapMoveReady(state_, service.lastBookHash(), static_cast<uint8_t>(tang))) {
    const vanquyen::Element element = vanquyen::elementForHash(service.lastBookHash());
    char have[16];
    char need[16];
    formatNumber(state_.rootLinhKhi[static_cast<uint8_t>(element)], have, sizeof(have));
    formatNumber(vanquyen::congPhapRootNeed(static_cast<uint8_t>(tang)), need, sizeof(need));
    std::snprintf(line, sizeof(line), tr(STR_VQ_CP_LOCKED), vqtext::elementName(element), have, need);
    used += 2 + drawLines(SMALL_FONT_ID, x, top + used + 2, width, line, 1, true);
  }
  return used;
}

bool VanQuyenActivity::lastBookLocked() const {
  const auto& service = vanquyen::deviceVanQuyenService();
  if (service.lastBookHash() == 0 || service.lastBookTitle().empty()) return false;
  return !vanquyen::congPhapMoveReady(state_, service.lastBookHash(),
                                      vanquyen::congPhapTang(state_, service.lastBookHash()));
}

// What comes next: no save yet, the peak, the trial, the breakthrough, or what it needs.
int VanQuyenActivity::drawGoal(const int x, const int top, const int width, const int maxLines, const int fontId) {
  char line[192];
  char number[24];
  if (!message_.empty()) return drawLines(fontId, x, top, width, message_.c_str(), maxLines, true);
  if (askRebirth_) return drawLines(fontId, x, top, width, tr(STR_VQ_REBIRTH_ASK), maxLines, true);
  if (fresh_) return drawLines(fontId, x, top, width, tr(STR_VQ_NO_SAVE), maxLines);
  if (state_.realm >= vanquyen::LAST_REALM) return drawLines(fontId, x, top, width, tr(STR_VQ_PEAK), maxLines);
  if (vanquyen::tamMaDue(state_)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TAM_MA_DUE), vqtext::realmName(state_.realm + 1),
                  static_cast<unsigned>(state_.daoTam));
    return drawLines(fontId, x, top, width, line, maxLines, true);
  }
  if (vanquyen::canBreakthrough(state_)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL_DONE), vqtext::realmName(state_.realm + 1));
    return drawLines(fontId, x, top, width, line, maxLines, true);
  }
  if (vanquyen::trialOpen(state_)) {
    // Thiên kiếp: the reading trial runs.
    const auto& trial = vanquyen::trialFor(state_.realm + 1);
    const uint32_t today = vanquyen::VanQuyenService::localDay();
    const unsigned minutesToday = today != 0 && state_.dayIndex == today ? state_.minutesToday : 0U;
    std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL), vqtext::realmName(state_.realm + 1),
                  static_cast<unsigned>(trial.minutesPerDay), static_cast<unsigned>(state_.trialDays),
                  static_cast<unsigned>(trial.days), minutesToday);
    const int textH = drawLines(fontId, x, top, width, line, maxLines, true);
    // The days bar goes under the text only inside the caller's room (maxLines lines): on the Plus's Động phủ the
    // text took both lines and the bar was drawn over the tiles below (owner's photo, 2026-12-18). The text already
    // says the days.
    constexpr int BAR_H = 14;
    if (textH + 4 + BAR_H > maxLines * renderer.getLineHeight(fontId)) return textH;
    drawBar(renderer, x, top + textH + 4, width, BAR_H, state_.trialDays, trial.days);
    return textH + 4 + BAR_H;
  }
  const uint8_t next = state_.realm + 1;
  formatNumber(vanquyen::realmThreshold(state_, next), number, sizeof(number));
  // The threshold goes in as grouped text: its "%u" becomes the digits.
  std::string text = tr(STR_VQ_BREAK_NEEDS);
  const size_t first = text.find("%u");
  if (first != std::string::npos) text.replace(first, 2, number);
  std::snprintf(line, sizeof(line), text.c_str(), vqtext::realmName(state_.realm + 1),
                static_cast<unsigned>(vanquyen::quyenNeeded(state_, next)));
  return drawLines(fontId, x, top, width, line, maxLines);
}

int VanQuyenActivity::drawRealmTitle(const int x, const int y, const int width) {
  char line[96];
  char stage[32];
  vqtext::subStageName(state_.realm, vanquyen::subStage(state_), stage, sizeof(stage));
  std::snprintf(line, sizeof(line), stage[0] ? "%s · %s" : "%s", vqtext::realmName(state_.realm), stage);
  const int font = NOTOSANS_16_FONT_ID;
  const auto style = EpdFontFamily::BOLD;
  const int lh = renderer.getLineHeight(font);
  const int tw = renderer.getTextWidth(font, line, style);
  constexpr int R = 5;          // the diamond's half size
  constexpr int ORNAMENT = 40;  // the least room for a ruled line and its diamond on each side
  if (tw + 2 * ORNAMENT > width) return drawLines(font, x, y, width, line, 2, true);
  const int textX = x + (width - tw) / 2;
  const int mid = y + lh / 2 + 1;
  drawDiamond(renderer, textX - 10 - R, mid, R);
  drawDiamond(renderer, textX + tw + 10 + R, mid, R);
  renderer.drawLine(x, mid, textX - 18 - 2 * R, mid, 2, true);
  renderer.drawLine(textX + tw + 18 + 2 * R, mid, x + width, mid, 2, true);
  renderer.drawText(font, textX, y, line, true, style);
  return lh;
}

int VanQuyenActivity::drawBreakCard(const int x, const int top, const int width, const int room) {
  const uint8_t next = state_.realm + 1;
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  const int pillH = pillHeight(renderer, SMALL_FONT_ID);
  const int rowH = std::max(20, small + 4);
  constexpr int PAD = 10;
  const int height = PAD + pillH + 6 + 2 * rowH + PAD - 2;
  if (height > room) return 0;
  drawCard(renderer, x, top, width, height);
  int y = top + PAD;
  char line[96];
  std::snprintf(line, sizeof(line), tr(STR_VQ_BREAK_TO), vqtext::realmName(next));
  const int pw = drawPill(renderer, SMALL_FONT_ID, x + PAD, y, line);
  // How a quyển is earned, right of the pill when it fits.
  const char* rule = tr(STR_VQ_QUYEN_RULE);
  const int ruleW = renderer.getTextWidth(SMALL_FONT_ID, rule);
  if (rule[0] != '\0' && PAD + pw + 12 + ruleW + PAD <= width) {
    renderer.drawText(SMALL_FONT_ID, x + width - PAD - ruleW, y + 2, rule, true);
  }
  y += pillH + 6;
  const uint32_t needLk = vanquyen::realmThreshold(state_, next);
  const uint16_t needQ = vanquyen::quyenNeeded(state_, next);
  const char* labels[2] = {tr(STR_VQ_LINH_KHI), tr(STR_VQ_QUYEN)};
  const int labelW = std::max(renderer.getTextWidth(SMALL_FONT_ID, labels[0]),
                              renderer.getTextWidth(SMALL_FONT_ID, labels[1])) +
                     8;
  char have[24];
  char need[24];
  for (int i = 0; i < 2; ++i) {
    const uint32_t v = i == 0 ? state_.linhKhi : state_.booksFinished;
    const uint32_t n = i == 0 ? needLk : needQ;
    formatNumber(v, have, sizeof(have));
    formatNumber(n, need, sizeof(need));
    std::snprintf(line, sizeof(line), "%s / %s", have, need);
    const int check = 18;
    const int rowMid = y + rowH / 2;
    drawCheck(renderer, x + PAD, rowMid - check / 2, check, v >= n);
    const int labelX = x + PAD + check + 8;
    renderer.drawText(SMALL_FONT_ID, labelX, rowMid - small / 2, labels[i], true);
    const int vw = renderer.getTextWidth(SMALL_FONT_ID, line, EpdFontFamily::BOLD);
    renderer.drawText(SMALL_FONT_ID, x + width - PAD - vw, rowMid - small / 2, line, true, EpdFontFamily::BOLD);
    const int barX = labelX + labelW;
    const int barW = x + width - PAD - vw - 10 - barX;
    if (barW >= 30) drawBar(renderer, barX, rowMid - 4, barW, 8, v, n);
    y += rowH;
  }
  return height;
}

void VanQuyenActivity::drawCavePanel(const int x, const int top, const int width, const int bottom, const bool land) {
  int y = top;
  char line[192];
  char number[24];
  char number2[24];
  y += drawRealmTitle(x, y, width) + 8;

  // Linh khí, the progress to the next stage right of it (or under it on a narrow column), the bar.
  formatNumber(state_.linhKhi, number, sizeof(number));
  std::snprintf(line, sizeof(line), "%s: %s", tr(STR_VQ_LINH_KHI), number);
  renderer.drawText(UI_12_FONT_ID, x, y, line, true, EpdFontFamily::BOLD);
  const int lkW = renderer.getTextWidth(UI_12_FONT_ID, line, EpdFontFamily::BOLD);
  const int ui = renderer.getLineHeight(UI_12_FONT_ID);
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  y += ui + 2;
  const bool hasNext = state_.realm < vanquyen::LAST_REALM;
  if (hasNext) {
    const uint32_t size = vanquyen::subStageSize(state_);
    const uint32_t done = std::min(vanquyen::subStageProgress(state_), size);
    formatNumber(done, number, sizeof(number));
    formatNumber(size, number2, sizeof(number2));
    std::snprintf(line, sizeof(line), "%s / %s", number, number2);
    const int tw = renderer.getTextWidth(SMALL_FONT_ID, line);
    if (lkW + 12 + tw <= width) {
      renderer.drawText(SMALL_FONT_ID, x + width - tw, y - 2 - ui + (ui - small) / 2, line, true);
    } else {
      renderer.drawText(SMALL_FONT_ID, x + width - tw, y, line, true);
      y += small + 2;
    }
    drawBar(renderer, x, y, width, 12, done, size);
    y += 12 + 10;
  }

  // Sinh lực now (PLAN 198): the cultivator's, the hộ pháp's, and the reading to full health when hurt.
  if (!fresh_ && !error_) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_HP_NOW), static_cast<unsigned long>(vanquyen::cultivatorHp(state_)),
                  static_cast<unsigned long>(vanquyen::cultivatorStats(state_).hp));
    std::string hp = line;
    uint8_t wound = state_.wound;
    if (const vanquyen::Beast* guard = vanquyen::hoPhapBeast(state_)) {
      hp += " · ";
      hp += vqtext::speciesName(guard->species);
      hp += " ";
      if ((guard->flags & vanquyen::BEAST_FAINTED) != 0 || guard->wound >= 100) {
        hp += tr(STR_VQ_TAG_FAINTED);
      } else {
        std::snprintf(line, sizeof(line), "%lu/%lu", static_cast<unsigned long>(vanquyen::beastHp(state_, *guard)),
                      static_cast<unsigned long>(vanquyen::beastStats(state_, *guard).hp));
        hp += line;
      }
      wound = std::max(wound, guard->wound);
    }
    if (wound > 0) {
      std::snprintf(line, sizeof(line), tr(STR_VQ_HP_HEAL),
                    static_cast<unsigned long>(vanquyen::minutesToHeal(state_, wound)));
      const std::string withHeal = hp + " · " + line;
      // Landscape's column is short: one line, without the minutes when they do not fit (the goal keeps its room).
      if (!land || renderer.getTextWidth(SMALL_FONT_ID, withHeal.c_str()) <= width) hp = withHeal;
    }
    const int lines = std::min(land ? 1 : 2, (bottom - y) / small);
    if (lines > 0) y += drawLines(SMALL_FONT_ID, x, y, width, hp.c_str(), lines) + 6;
  }

  // The breakthrough card when the next realm only needs linh khí and quyển; otherwise the goal in words.
  const bool needs = !askRebirth_ && !fresh_ && hasNext && !vanquyen::canBreakthrough(state_) &&
                     !vanquyen::trialOpen(state_);
  char life[128];
  const bool hasLife = lifeLine(life, sizeof(life));
  if (needs) {
    if (hasLife) y += drawLines(SMALL_FONT_ID, x, y, width, life, 2, true) + 4;
    const int congPhap = drawCongPhap(x, y, width);
    y += congPhap + (congPhap > 0 ? 6 : 0);
    const int card = drawBreakCard(x, y, width, bottom - y);
    if (card > 0) return;
  } else {
    if (hasLife) {
      std::snprintf(line, sizeof(line), "%s: %u · %s", tr(STR_VQ_BOOKS_DONE),
                    static_cast<unsigned>(state_.booksFinished), life);
    } else {
      std::snprintf(line, sizeof(line), "%s: %u", tr(STR_VQ_BOOKS_DONE), static_cast<unsigned>(state_.booksFinished));
    }
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
    const int congPhap = drawCongPhap(x, y, width);
    y += congPhap + (congPhap > 0 ? 6 : 4);
  }
  // The goal in the lines left over the action button.
  const int room = (bottom - y) / small;
  const int lines = std::min(land ? 5 : 3, room);
  if (lines > 0) drawGoal(x, y, width, lines, SMALL_FONT_ID);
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

bool VanQuyenActivity::stripShown() const {
  if (touch() || battling_ || exploring_ || error_ || !message_.empty()) return false;
  BeastView parent = BeastView::Main;
  return !(listPage() && parentView(parent));
}

int VanQuyenActivity::stripHeight() const {
  return stripShown() ? STRIP_GAP + pillHeight(renderer, SMALL_FONT_ID) + STRIP_PAD + 2 : 0;
}

// Key readers: the pages as a row of pills under the title, this one filled (touch readers have the tabs).
int VanQuyenActivity::drawPageStrip(const int top) {
  if (!stripShown()) return 0;
  Page pages[PAGE_MAX];
  const int count = pageOrder(pages);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int left = safe.x + 12;
  const int width = safe.width - 24;
  const int gap = 4;
  const int h = stripHeight();
  renderer.fillRect(0, top, renderer.getScreenWidth(), h, false);
  // Bold labels with room around them; where they do not all fit (six pages on the X4's 480 px), regular ones with
  // less room, so the names stay whole ("Động p..." before, 2026-12-17).
  int natural = 0;
  for (int i = 0; i < count; ++i) {
    natural += renderer.getTextWidth(SMALL_FONT_ID, pageLabel(pages[i]), EpdFontFamily::BOLD) + 10 + gap + 2;
  }
  const bool tight = natural > width + gap;
  const auto style = tight ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
  const int inner = tight ? 4 : 10;  // the pill's width less its label's
  int edges[PAGE_MAX + 1];
  pageEdges(count, width + gap, inner + gap + 2, style, edges);
  for (int i = 0; i < count; ++i) {
    const int x0 = left + edges[i];
    const int x1 = left + edges[i + 1] - gap;
    const bool on = pages[i] == page_;
    const std::string label = renderer.truncatedText(SMALL_FONT_ID, pageLabel(pages[i]), x1 - x0 - inner, style);
    drawPill(renderer, SMALL_FONT_ID, x0, top + STRIP_GAP, label.c_str(), on, x1 - x0, style);
  }
  renderer.drawLine(0, top + h - 2, renderer.getScreenWidth(), top + h - 2, 2, true);
  return h;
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
  const char* confirmLabel = !message_.empty()                  ? tr(STR_OK)
                             : caveFocus_ >= 0 && caveTilesShown() ? tr(STR_OPEN)
                             : canBreak        ? tr(STR_VQ_BREAKTHROUGH)
                             : canFight        ? tr(STR_VQ_FIGHT_SHORT)
                             : canRebirth      ? tr(STR_VQ_REBIRTH_SHORT)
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
    const int tilesTop = renderer.getScreenHeight() - bottomReserve() - actionReserve() - 4 -
                         (caveTilesShown() ? caveTilesHeight() : 0);
    // A short page has no room for all of it: the first part that would run under the tiles is taken off again,
    // and what follows it is left out (Tu luyện shows both).
    bool full = false;
    const auto part = [&](const int height, const int gap) {
      if (y + height > tilesTop) {
        renderer.fillRect(0, y, renderer.getScreenWidth(), renderer.getScreenHeight() - y, false);
        full = true;
        return;
      }
      y += height + gap;
    };
    // A new game: how to start comes first, or a full page would leave it out.
    if (fresh_) part(drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_NO_SAVE), 3), GAP);
    part(drawStage(x, y, width, false), 0);
    if (full) {
      full = false;
      part(drawStage(x, y, width, true), 0);
    }
    char life[128];
    if (!full && lifeLine(life, sizeof(life))) part(drawLines(SMALL_FONT_ID, x, y, width, life, 2, true), 3);
    if (!full) part(drawRhythm(x, y, width), 0);
    if (!full) part(drawCongPhap(x, y, width), GAP - 3);
    if (!full) part(drawRoots(x, y, width), GAP);
    const int lines = full ? 0 : std::min(3, (tilesTop - 8 - y) / std::max(1, renderer.getLineHeight(UI_12_FONT_ID)));
    if (lines > 0 && !fresh_) drawGoal(x, y, width, lines, UI_12_FONT_ID);
    if (caveTilesShown()) drawCaveTiles(x, tilesTop, width);
  }
  drawHints();
  renderer.displayBuffer(clearGray || grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
}

// Tu luyện: the reading rhythm, linh căn and công pháp, beside the cave page.
void VanQuyenActivity::renderDetails(const bool art) {
  renderer.clearScreen();
  drawHeader(tr(STR_VQ_PAGE_DETAILS));
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int x = safe.x + 16;
  int width = safe.width - 32;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
  const int strip = drawPageStrip(y);
  y += strip > 0 ? strip + 10 : UITheme::getInstance().getMetrics().verticalSpacing + 8;
  if (error_ || fresh_) {
    // No figures to show: zeros would look like lost progress.
    drawLines(UI_12_FONT_ID, x, y, width, error_ ? tr(STR_VQ_SAVE_ERROR) : tr(STR_VQ_NO_SAVE), 4);
    drawHints();
    renderer.displayBuffer(grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
    grayShown_ = false;
    artShown_ = art;
    return;
  }
  // Landscape: the reading on the left, linh căn and công pháp on the right.
  const bool land = landscape();
  const int top = y;
  const int fullWidth = width;
  if (land) width = (fullWidth - 2 * GAP) / 2;
  char line[128];
  drawPill(renderer, SMALL_FONT_ID, x, y, tr(STR_VQ_RHYTHM));
  y += pillHeight(renderer, SMALL_FONT_ID) + 8;
  y += drawRhythmCards(x, y, width) + 4;
  {
    // The reading time and the life line in words under the cards.
    char words[192];
    int n = std::snprintf(words, sizeof(words), tr(STR_VQ_TIME_LINE),
                          static_cast<unsigned long>(state_.lifetimeMinutes / 60),
                          static_cast<unsigned long>(state_.lifetimeMinutes % 60),
                          static_cast<unsigned>(state_.booksFinished));
    char life[128];
    if (lifeLine(life, sizeof(life)) && n > 0 && static_cast<size_t>(n) < sizeof(words)) {
      char joined[sizeof(words) + sizeof(life) + 8];
      std::snprintf(joined, sizeof(joined), "%s · %s", words, life);
      if (renderer.getTextWidth(SMALL_FONT_ID, joined, EpdFontFamily::BOLD) <= width) {
        std::snprintf(words, sizeof(words), "%s", joined);
      }
    }
    y += drawLines(SMALL_FONT_ID, x, y, width, words, 2, true) + 4;
  }
  if (land) {
    x += width + 2 * GAP;
    width = fullWidth - width - 2 * GAP;
    y = top;
  } else {
    y += 8;
  }
  // Công pháp: the pill and "3 công pháp đại thành", the book read last under them.
  unsigned mastered = 0;
  for (const auto& c : state_.congPhap) {
    if (c.bookHash != 0 && c.tang >= vanquyen::CONG_PHAP_TANG) ++mastered;
  }
  const int big = renderer.getLineHeight(NOTOSANS_16_FONT_ID);
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  const auto& service = vanquyen::deviceVanQuyenService();
  const bool hasBook = service.lastBookHash() != 0 && !service.lastBookTitle().empty();
  const int cardH = 8 + big + 8 + (hasBook ? small + 6 : 0) + (hasBook && lastBookLocked() ? small + 2 : 0);
  // The linh căn take what is left above the card (portrait), so nothing runs under the tabs or keys; when
  // even their small rows and the card do not fit, the công pháp is one line of words.
  const int contentBottom = renderer.getScreenHeight() - bottomReserve() - 4;
  const int rootsSmallest = pillHeight(renderer, SMALL_FONT_ID) + 8 + vanquyen::ELEMENT_COUNT * (small + 2) +
                            (state_.thienLinhCan > 0 ? small + 2 : 0);
  const bool cardFits = contentBottom - y - cardH - 12 >= rootsSmallest;
  y += drawRoots(x, y, width, contentBottom - y - (cardFits ? cardH + 12 : 4)) + (cardFits ? 12 : 4);
  if (!cardFits) {
    // The linh căn first; the công pháp's count only where a line is left.
    std::snprintf(line, sizeof(line), tr(STR_VQ_MASTERED_COUNT), mastered);
    std::string words = std::string(tr(STR_VQ_CONG_PHAP_TITLE)) + ": " + line;
    if (y + small <= contentBottom) drawLines(SMALL_FONT_ID, x, y, width, words.c_str(), 1, true);
    drawHints();
    renderer.displayBuffer(grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
    grayShown_ = false;
    artShown_ = art;
    return;
  }
  drawCard(renderer, x, y, width, cardH);
  const int rowMid = y + 8 + big / 2;
  const int pw = drawPill(renderer, SMALL_FONT_ID, x + 10, rowMid - pillHeight(renderer, SMALL_FONT_ID) / 2,
                          tr(STR_VQ_CONG_PHAP_TITLE));
  std::snprintf(line, sizeof(line), tr(STR_VQ_MASTERED_COUNT), mastered);
  const int labelRoom = std::max(0, width - pw - 32);
  const int labelFont =
      renderer.getTextWidth(UI_12_FONT_ID, line, EpdFontFamily::BOLD) <= labelRoom ? UI_12_FONT_ID : SMALL_FONT_ID;
  const std::string label = renderer.truncatedText(labelFont, line, labelRoom, EpdFontFamily::BOLD);
  renderer.drawText(labelFont, x + 10 + pw + 10, rowMid - renderer.getLineHeight(labelFont) / 2, label.c_str(), true,
                    EpdFontFamily::BOLD);
  if (hasBook) drawCongPhap(x + 10, y + 8 + big + 4, width - 20);
  drawHints();
  renderer.displayBuffer(grayShown_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  grayShown_ = false;
  artShown_ = art;  // still the art's pages: onExit clears with a half refresh
}

// Động phủ: the cave in 4-level gray, the main figures in a panel under it.
bool VanQuyenActivity::renderCave(const char* artPath) {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const int stripTop = header.y + header.height;
  const int artTop = stripTop + stripHeight();
  const int screenWidth = renderer.getScreenWidth();
  const int panelBottom = renderer.getScreenHeight() - bottomReserve() - actionReserve() - 4;
  const int tilesRoom = caveTilesShown() ? caveTilesHeight() + 8 : 0;
  // Landscape: the art on the left, the figures on its right (the panel).
  const bool land = landscape();
  const int artWidth = land ? screenWidth * LAND_ART_PERCENT / 100 : screenWidth;
  // Portrait: the panel keeps room for the realm, linh khí and the breakthrough card in this reader's fonts.
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  const int panelNeed = 10 + renderer.getLineHeight(NOTOSANS_16_FONT_ID) + 8 +
                        renderer.getLineHeight(UI_12_FONT_ID) + 2 + 12 + 10 +
                        (24 + pillHeight(renderer, SMALL_FONT_ID) + 2 * std::max(20, small + 4)) + 6 + tilesRoom;
  const int artHeight =
      std::max(0, panelBottom - artTop - (land ? 0 : std::max(MIN_PANEL_HEIGHT, panelNeed)));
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
    drawPageStrip(stripTop);
    int y = panelTop + (land ? 14 : 10);
    if (error_) {
      drawLines(UI_12_FONT_ID, x, y, width, tr(STR_VQ_SAVE_ERROR), 4);
    } else if (!message_.empty()) {
      drawLines(UI_12_FONT_ID, x, y, width, message_.c_str(), 4, true);
    } else {
      drawCavePanel(x, y, width, panelBottom - tilesRoom, land);
      if (tilesRoom > 0) drawCaveTiles(x, panelBottom - caveTilesHeight(), width);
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
      const int cardX = 20;
      const int cardW = screenWidth - 40;
      const int cardY = spriteTop + SPRITE_LARGE + 16;
      const auto lines = renderer.wrappedText(UI_12_FONT_ID, message_.c_str(), cardW - 28, 6);
      const int lh = renderer.getLineHeight(UI_12_FONT_ID);
      drawCard(renderer, cardX, cardY, cardW, static_cast<int>(lines.size()) * lh + 24);
      int ly = cardY + 12;
      for (const auto& l : lines) {
        renderer.drawText(UI_12_FONT_ID, cardX + 14, ly, l.c_str(), true);
        ly += lh;
      }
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
    if (lookBackgroundPath(renderer, "dot-pha", storm, sizeof(storm)) && renderBreakthrough(storm)) return;
  }
  if (!message_.empty() && !error_ && clearNewOnOk_ && hatchBeast_ >= 0 && hatchBeast_ < state_.beastCount) {
    char hatch[64];
    if (beastArtPath(renderer, state_.beasts[hatchBeast_], "", hatch, sizeof(hatch)) && renderHatch(hatch)) return;
  }
  if (page_ == Page::Details) {
    renderDetails(art);
    return;
  }
  // While the thiên kiếp trial runs (or is passed), the cave gives way to the storm.
  char storm[48];
  const bool trial = !fresh_ && !error_ && message_.empty() && state_.realm < vanquyen::LAST_REALM &&
                     vanquyen::trialOpen(state_) && lookBackgroundPath(renderer, "thien-kiep", storm, sizeof(storm));
  if (art && renderCave(trial ? storm : path)) return;
  const bool clearGray = artShown_;  // leaving the gray art for the text page
  artShown_ = false;
  renderText(clearGray);
}

// --- Pages ---

int VanQuyenActivity::pageOrder(Page (&pages)[PAGE_MAX]) const {
  int count = 0;
  pages[count++] = Page::Cave;
  pages[count++] = Page::Details;  // without art too: the cave page leaves out what has no room
  pages[count++] = Page::Beasts;
  pages[count++] = Page::Items;
  if (!fresh_ && !error_ && vanquyen::biCanhOpen(state_)) pages[count++] = Page::BiCanh;
  if (!fresh_ && !error_ && (vanquyen::inSect(state_) || vanquyen::canJoinSect(state_))) pages[count++] = Page::Sect;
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
    case Page::Sect:
      return tr(STR_VQ_PAGE_SECT);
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
    if (page_ == Page::Sect) {
      // The news it held is seen now (Hôm nay stops telling it).
      if (state_.sectNews != 0) {
        vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearSectNews, 0, state_);
      }
      openView(BeastView::SectMain, 0);
    }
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
  int n =
      std::snprintf(text, sizeof(text), rare ? tr(STR_VQ_HATCHED_RARE) : tr(STR_VQ_HATCHED),
                    vqtext::speciesName(first->species), vqtext::gradeName(static_cast<vanquyen::Grade>(first->grade)));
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
  std::snprintf(line, sizeof(line), tr(STR_VQ_BEAST_LINE), vqtext::speciesName(beast.species),
                vqtext::gradeName(gradeOf(beast.grade)), static_cast<unsigned>(beast.level));
  return line;
}

// A beast's health (PLAN 198): "Sinh lực 50/78", "Kiệt sức" when it cannot fight, and the reading to full health.
std::string beastHealth(const vanquyen::State& state, const vanquyen::Beast& beast) {
  char line[96];
  if ((beast.flags & vanquyen::BEAST_FAINTED) != 0 || beast.wound >= 100) {
    std::snprintf(line, sizeof(line), "%s", tr(STR_VQ_TAG_FAINTED));
  } else {
    std::snprintf(line, sizeof(line), tr(STR_VQ_HP_NOW), static_cast<unsigned long>(vanquyen::beastHp(state, beast)),
                  static_cast<unsigned long>(vanquyen::beastStats(state, beast).hp));
  }
  std::string out = line;
  if (beast.wound > 0) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_HP_HEAL),
                  static_cast<unsigned long>(vanquyen::minutesToHeal(state, beast.wound)));
    out += " (";
    out += line;
    out += ")";
  }
  return out;
}

// "Sinh lực 50/78 · Hộ pháp · Bản mệnh · kinh nghiệm 12/280"
std::string beastSubtitle(const vanquyen::State& state, const uint8_t index) {
  const vanquyen::Beast& beast = state.beasts[index];
  std::string out = beastHealth(state, beast);
  if (state.hoPhap == index + 1) (out += " · ") += tr(STR_VQ_HO_PHAP);
  if (vanquyen::isRareSpecies(beast.species)) (out += " · ") += tr(STR_VQ_TAG_RARE);
  if ((beast.flags & vanquyen::BEAST_CONTRACTED) == 0) (out += " · ") += tr(STR_VQ_TAG_VIEN);
  out += " · ";
  char line[64];
  const vanquyen::Grade grade = gradeOf(beast.grade);
  if (beast.level >= vanquyen::levelCap(grade)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BEAST_MAX), vqtext::gradeName(grade));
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

namespace {

constexpr const char* FORMATION_ICONS[vanquyen::FORMATION_COUNT] = {"tran-tu-linh-icon", "tran-ho-son-icon",
                                                                    "tran-thanh-tam-icon"};

std::string grouped(const uint32_t value) {
  char out[24];
  formatNumber(value, out, sizeof(out));
  return out;
}

// Trấn Yêu Tháp: the trấn thủ's trận (1-5, TowerTrap) and what it does.
const char* trapName(const uint8_t trap) {
  static const StrId NAMES[5] = {StrId::STR_VQ_TRAP_1, StrId::STR_VQ_TRAP_2, StrId::STR_VQ_TRAP_3,
                                     StrId::STR_VQ_TRAP_4, StrId::STR_VQ_TRAP_5};
  return trap >= 1 && trap <= 5 ? I18n::getInstance().get(NAMES[trap - 1]) : "";
}

const char* trapEffect(const uint8_t trap) {
  static const StrId EFFECTS[5] = {StrId::STR_VQ_TRAP_DO_1, StrId::STR_VQ_TRAP_DO_2, StrId::STR_VQ_TRAP_DO_3,
                                       StrId::STR_VQ_TRAP_DO_4, StrId::STR_VQ_TRAP_DO_5};
  return trap >= 1 && trap <= 5 ? I18n::getInstance().get(EFFECTS[trap - 1]) : "";
}

const char* formationName(const uint8_t f) {
  static const StrId NAMES[vanquyen::FORMATION_COUNT] = {StrId::STR_VQ_FORMATION_0, StrId::STR_VQ_FORMATION_1,
                                                         StrId::STR_VQ_FORMATION_2};
  return I18n::getInstance().get(NAMES[f % vanquyen::FORMATION_COUNT]);
}

// What formation `f` does at `level` (0: nothing yet), in `out`.
const char* formationEffect(const uint8_t f, const uint8_t level, char* out, const size_t size) {
  const uint8_t l = level > vanquyen::FORMATION_LEVELS ? vanquyen::FORMATION_LEVELS : level;
  switch (f % vanquyen::FORMATION_COUNT) {
    case 0:
      std::snprintf(out, size, tr(STR_VQ_FORMATION_DO_0), static_cast<unsigned>(vanquyen::TU_LINH_PERCENT[l]));
      break;
    case 1:
      std::snprintf(out, size, l >= vanquyen::HO_SON_FIELD_LEVEL ? tr(STR_VQ_FORMATION_DO_1_FIELD) : tr(STR_VQ_FORMATION_DO_1),
                    static_cast<unsigned>(vanquyen::HO_SON_PERCENT[l]));
      break;
    default:
      std::snprintf(out, size, l >= vanquyen::THANH_TAM_DAO_LEVEL ? tr(STR_VQ_FORMATION_DO_2_DAO) : tr(STR_VQ_FORMATION_DO_2),
                    static_cast<unsigned>(vanquyen::THANH_TAM_PERCENT[l]));
      break;
  }
  return out;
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
                      vqtext::gradeName(grade), static_cast<unsigned>(slot.minutes), due);
        add(title, slot.minutes >= due ? tr(STR_VQ_INCUBATOR_WAIT) : tr(STR_VQ_INCUBATOR_READ), RowKind::Incubator, i);
        rows_.back().barValue = static_cast<uint16_t>(std::min<unsigned>(slot.minutes, due));
        rows_.back().barTotal = static_cast<uint16_t>(due);
      }
      unsigned eggs = 0;
      std::string counts;
      for (uint8_t g = 0; g < vanquyen::GRADE_COUNT; ++g) {
        eggs += state_.eggBag[g];
        std::snprintf(subtitle, sizeof(subtitle), "%s%s %u", g == 0 ? "" : " · ", vqtext::gradeName(gradeOf(g)),
                      static_cast<unsigned>(state_.eggBag[g]));
        counts += subtitle;
      }
      std::snprintf(title, sizeof(title), tr(STR_VQ_EGG_BAG_LINE), eggs);
      add(title, counts, RowKind::Bag, 0);
      // The beasts in hatching order, the hộ pháp left out (its card over the list opens it on a tap);
      // each with its small 1-bit art, shrunk to the row's icon.
      const auto addBeast = [&](const uint8_t i) {
        add(beastTitle(state_.beasts[i]), beastSubtitle(state_, i), RowKind::Beast, i);
        char name[48];
        std::snprintf(name, sizeof(name), "thu-%s-%u-nho1b", vanquyen::speciesSlug(state_.beasts[i].species),
                      static_cast<unsigned>(vanquyen::beastForm(state_.beasts[i].level)) + 1U);
        rows_.back().icon = name;
        rows_.back().iconSize = ICON;
      };
      const bool card = vanquyen::hoPhapBeast(state_) != nullptr && touch();
      for (uint8_t i = 0; i < state_.beastCount; ++i) {
        if (card && state_.hoPhap == i + 1) continue;
        addBeast(i);
      }
      break;
    }
    case BeastView::Bag:
      for (uint8_t g = 0; g < vanquyen::GRADE_COUNT; ++g) {
        if (state_.eggBag[g] == 0) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_EGG_ROW), vqtext::gradeName(gradeOf(g)),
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
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_FUSE), vqtext::gradeName(gradeOf(g + 1)));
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
    case BeastView::Tower:
      buildTowerRows();
      break;
    case BeastView::SectMain:
    case BeastView::SectDonate:
    case BeastView::SectLibrary:
      buildSectRows();
      break;
    case BeastView::DiscipleList:
    case BeastView::DiscipleOne:
      buildDiscipleRows();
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
    case RowKind::Climb:
      startTowerBattle();
      return;
    case RowKind::SendGame:
    case RowKind::ReceiveGame:
      activityManager.goToVanQuyenSaveTransfer(row.kind == RowKind::SendGame);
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
  // A harvest empties the plot: its plant, for the notice.
  const vanquyen::Element harvested = vanquyen::plotElement(state_, row.arg % vanquyen::FIELD_PLOTS);
  // A disciple who joins or leaves: its name, for the notice.
  char shownName[48];
  shownName[0] = '\0';
  if (row.action == vanquyen::BeastAction::AcceptDisciple && state_.candidate != 0) {
    vanquyen::discipleName(static_cast<uint8_t>(state_.candidate - 1), shownName, sizeof(shownName));
  } else if (row.action == vanquyen::BeastAction::DismissDisciple) {
    vanquyen::discipleName(state_.disciples[row.arg % vanquyen::DISCIPLE_SLOTS].name, shownName, sizeof(shownName));
  }
  if (!service.beastAction(row.action, row.arg, state_)) {
    LOG_ERR("VanQuyen", "Beast action %u on %u failed", static_cast<unsigned>(row.action),
            static_cast<unsigned>(row.arg));
    openView(page_ == Page::Items    ? BeastView::ItemsMain
             : page_ == Page::BiCanh ? BeastView::BiCanhMain
             : page_ == Page::Sect   ? BeastView::SectMain
                                     : BeastView::Main,
             0);
    return;
  }
  if (page_ == Page::Sect) {
    // Stay in the list and say what happened.
    char text[160];
    text[0] = '\0';
    switch (row.action) {
      case vanquyen::BeastAction::AcceptDisciple:
        std::snprintf(text, sizeof(text), tr(STR_VQ_DT_ACCEPTED), shownName);
        break;
      case vanquyen::BeastAction::DeclineDisciple:
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_DT_DECLINED));
        break;
      case vanquyen::BeastAction::SetErrand:
        std::snprintf(text, sizeof(text), tr(STR_VQ_DT_ERRAND_SET), errandName(row.arg % 8));
        break;
      case vanquyen::BeastAction::GuideDisciple:
        std::snprintf(text, sizeof(text), tr(STR_VQ_DT_GUIDED),
                      static_cast<unsigned>(vanquyen::DISCIPLE_GUIDE_LINH_KHI));
        break;
      case vanquyen::BeastAction::DismissDisciple:
        std::snprintf(text, sizeof(text), tr(STR_VQ_DT_DISMISSED), shownName);
        break;
      case vanquyen::BeastAction::JoinSect:
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_SECT_JOINED));
        break;
      case vanquyen::BeastAction::SubmitQuest:
        std::snprintf(text, sizeof(text), tr(STR_VQ_QUEST_SUBMITTED),
                      static_cast<unsigned>(vanquyen::questReward(state_.quests[row.arg % vanquyen::QUEST_SLOTS])));
        break;
      case vanquyen::BeastAction::DonateItem:
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_DONATED));
        break;
      case vanquyen::BeastAction::LearnBiTich:
        std::snprintf(text, sizeof(text), tr(STR_VQ_BT_LEARNED), vqtext::biTichName(row.arg));
        break;
      default:
        break;
    }
    // A disciple who left (trục xuất, or xuất sư after a chỉ điểm): back to the list.
    if (view_ == BeastView::DiscipleOne && !vanquyen::discipleActive(state_, viewArg_)) {
      openView(BeastView::DiscipleList, 0);
      notice_ = text;
      if (state_.discipleNews.graduateName != 0) hatchAfterMessage_ = discipleMessage();
      return;
    }
    const int keep = selected_;
    openView(view_, viewArg_);  // selects the first row that does something
    if (keep < static_cast<int>(rows_.size()) && rows_[keep].kind != RowKind::Info) selected_ = keep;
    notice_ = text;
    return;
  }
  if (page_ == Page::BiCanh) {
    openView(BeastView::BiCanhMain, 0);
    if (row.action == vanquyen::BeastAction::EnterBiCanh) {
      exploring_ = true;
      char text[160];
      std::snprintf(text, sizeof(text), tr(STR_VQ_BC_ENTERED), vqtext::biCanhName(vanquyen::biCanhElement(state_)));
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
                        vqtext::pillName(static_cast<vanquyen::Pill>(row.arg / 8)));
        } else {
          std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_CRAFT_FAILED));
        }
        break;
      case vanquyen::BeastAction::UsePill:
        std::snprintf(text, sizeof(text), tr(STR_VQ_PILL_USED), vqtext::pillName(static_cast<vanquyen::Pill>(row.arg)));
        break;
      case vanquyen::BeastAction::UseLinhThuDan:
        std::snprintf(text, sizeof(text), tr(STR_VQ_PILL_USED), vqtext::pillName(vanquyen::Pill::LinhThu));
        break;
      case vanquyen::BeastAction::BuyYeuDan:
      case vanquyen::BeastAction::BuyEgg:
      case vanquyen::BeastAction::BuyLoDan:
      case vanquyen::BeastAction::BuyQuestItem:
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_BOUGHT));
        break;
      case vanquyen::BeastAction::PlantField:
        std::snprintf(text, sizeof(text), tr(STR_VQ_FIELD_PLANTED),
                      vqtext::herbName(static_cast<vanquyen::Element>((row.arg % 8) % vanquyen::ELEMENT_COUNT)));
        break;
      case vanquyen::BeastAction::HarvestField: {
        const vanquyen::FieldHarvest& h = service.lastHarvest();
        if (h.questItem != 0) {
          std::snprintf(text, sizeof(text), tr(STR_VQ_FIELD_HARVESTED_ITEM), static_cast<unsigned>(h.herbs),
                        vqtext::herbName(harvested), questItemName(static_cast<uint8_t>(h.questItem - 1)).c_str());
        } else {
          std::snprintf(text, sizeof(text), tr(STR_VQ_FIELD_HARVESTED), static_cast<unsigned>(h.herbs),
                        vqtext::herbName(harvested));
        }
        break;
      }
      case vanquyen::BeastAction::UprootField:
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_FIELD_UPROOTED));
        break;
      case vanquyen::BeastAction::BuyFormation:
        std::snprintf(text, sizeof(text), tr(STR_VQ_FORMATION_DONE), formationName(row.arg),
                      static_cast<unsigned>(vanquyen::formationLevel(state_, static_cast<vanquyen::Formation>(row.arg))));
        break;
      default:
        break;
    }
    const int keep = selected_;
    const BeastView before = view_;
    const bool fieldAction = row.action == vanquyen::BeastAction::PlantField ||
                             row.action == vanquyen::BeastAction::HarvestField ||
                             row.action == vanquyen::BeastAction::UprootField;
    const BeastView view =
        fieldAction ? BeastView::FieldMain
        : row.action == vanquyen::BeastAction::EquipPhapBao || row.action == vanquyen::BeastAction::UnequipPhapBao
            ? BeastView::ItemsMain
        : row.action == vanquyen::BeastAction::FusePhapBao ? BeastView::PbBag
                                                           : view_;
    openView(view, view == view_ ? viewArg_ : 0);
    bool any = false;
    for (const Row& r : rows_) any = any || r.kind != RowKind::Info;
    if (!any) {
      BeastView parent = BeastView::ItemsMain;
      parentView(parent);
      if (parent == BeastView::ItemsMain && caveFacility(view_)) {
        page_ = Page::Cave;
        notice_.clear();
        return;
      }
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
    if (view_ == BeastView::Main && state_.hoPhap != 0 && state_.hoPhap <= state_.beastCount &&
        inRect(guardCard_, tapX, tapY)) {
      openView(BeastView::BeastMenu, static_cast<uint8_t>(state_.hoPhap - 1));
      requestUpdate();
      return true;
    }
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
  char title[96] = "";
  switch (view_) {
    case BeastView::Main:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_BEASTS));
      break;
    case BeastView::Bag:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_EGG_BAG));
      break;
    case BeastView::EggMenu:
      std::snprintf(title, sizeof(title), tr(STR_VQ_EGG_TITLE), vqtext::gradeName(gradeOf(viewArg_)));
      break;
    case BeastView::SlotMenu:
      std::snprintf(title, sizeof(title), tr(STR_VQ_SLOT_TITLE), static_cast<unsigned>(viewArg_) + 1U);
      break;
    case BeastView::BeastMenu:
      std::snprintf(title, sizeof(title), "%s",
                    viewArg_ < state_.beastCount ? vqtext::speciesName(state_.beasts[viewArg_].species) : "");
      break;
    case BeastView::ItemsMain:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_ITEMS));
      break;
    case BeastView::CraftList:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_ALCHEMY));
      break;
    case BeastView::CraftElement:
      std::snprintf(title, sizeof(title), tr(STR_VQ_CRAFT_TITLE),
                    vqtext::pillName(static_cast<vanquyen::Pill>(viewArg_)));
      break;
    case BeastView::PillMenu:
      std::snprintf(title, sizeof(title), "%s", vqtext::pillName(static_cast<vanquyen::Pill>(viewArg_)));
      break;
    case BeastView::PbBag:
    case BeastView::PbMenu:
    case BeastView::PbSlotMenu:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PB_TITLE));
      break;
    case BeastView::Transfer:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_TRANSFER));
      break;
    case BeastView::Shop:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_SHOP));
      break;
    case BeastView::BiCanhMain:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_BI_CANH));
      break;
    case BeastView::SectMain:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_PAGE_SECT));
      break;
    case BeastView::SectDonate:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_DONATE));
      break;
    case BeastView::SectLibrary:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_LIBRARY));
      break;
    case BeastView::FieldMain:
    case BeastView::FieldPlot:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_FIELD));
      break;
    case BeastView::FormationMain:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_FORMATIONS));
      break;
    case BeastView::FormationOne:
      std::snprintf(title, sizeof(title), "%s", formationName(viewArg_));
      break;
    case BeastView::Tower:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_TOWER));
      break;
    case BeastView::DiscipleList:
      std::snprintf(title, sizeof(title), "%s", tr(STR_VQ_DISCIPLES));
      break;
    case BeastView::DiscipleOne:
      vanquyen::discipleName(state_.disciples[viewArg_ % vanquyen::DISCIPLE_SLOTS].name, title, sizeof(title));
      break;
  }
  drawHeader(title);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  int x = safe.x + 16;
  int width = safe.width - 32;
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
  const int strip = drawPageStrip(y);
  y += strip > 0 ? strip + 10 : UITheme::getInstance().getMetrics().verticalSpacing + 8;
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
    // The hộ pháp's card: its art, the pill, its name large, its line and what it does.
    guardCard_ = Rect{};
    const vanquyen::Beast* guard = vanquyen::hoPhapBeast(state_);
    const int column = SPRITE_SMALL + 72;
    constexpr int GUARD = 96;  // the art shrunk on the portrait card
    if (guard != nullptr && beastArtPath(renderer, *guard, "-nho1b", art, sizeof(art))) {
      const std::string sub = beastSubtitle(state_, static_cast<uint8_t>(guard - state_.beasts));
      if (land) {
        if (drawSprite(renderer, art, x + (column - SPRITE_SMALL) / 2, y)) {
          int textY = y + SPRITE_SMALL + 6;
          drawPill(renderer, SMALL_FONT_ID, x, textY, tr(STR_VQ_HO_PHAP));
          textY += pillHeight(renderer, SMALL_FONT_ID) + 4;
          textY += drawLines(SMALL_FONT_ID, x, textY, column, beastTitle(*guard).c_str(), 2, true) + 2;
          drawLines(SMALL_FONT_ID, x, textY, column, sub.c_str(), 5);
          guardCard_ = Rect{x, y, column, textY - y + SPRITE_SMALL};
          artColumn(column);
        }
      } else {
        const int textH = pillHeight(renderer, SMALL_FONT_ID) + 4 + renderer.getLineHeight(UI_12_FONT_ID) + 2 +
                          2 * renderer.getLineHeight(SMALL_FONT_ID);
        const int cardH = std::max(GUARD, textH + 8) + 12;
        drawCard(renderer, x, y, width, cardH);
        guardCard_ = Rect{x, y, width, cardH};
        if (drawSprite(renderer, art, x + 6, y + (cardH - GUARD) / 2, GUARD)) {
          const int textX = x + 6 + GUARD + 10;
          const int textWidth = width - (textX - x) - 10;
          int textY = y + 10;
          drawPill(renderer, SMALL_FONT_ID, textX, textY, tr(STR_VQ_HO_PHAP));
          textY += pillHeight(renderer, SMALL_FONT_ID) + 4;
          textY += drawLines(UI_12_FONT_ID, textX, textY, textWidth, beastTitle(*guard).c_str(), 1, true) + 2;
          drawLines(SMALL_FONT_ID, textX, textY, textWidth, sub.c_str(), 2);
        }
        y += cardH + 8;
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
  } else if (view_ == BeastView::CraftList || view_ == BeastView::Shop || view_ == BeastView::SectMain ||
             view_ == BeastView::SectLibrary || view_ == BeastView::FormationMain || view_ == BeastView::Tower ||
             view_ == BeastView::DiscipleList || view_ == BeastView::FieldMain) {
    // The scene over the list: lò đan, Phường thị, the sect's gate or the Tàng Kinh Các.
    const char* scene = view_ == BeastView::CraftList       ? "lo-dan"
                        : view_ == BeastView::FieldMain     ? "linh-dien"
                        : view_ == BeastView::FormationMain ? "tran-phap"
                        : view_ == BeastView::Tower         ? "tran-yeu-thap"
                        : view_ == BeastView::DiscipleList  ? "de-tu"
                        : view_ == BeastView::Shop    ? "phuong-thi"
                        : view_ == BeastView::SectMain ? "tong-mon"
                                                       : "tang-kinh-cac";
    const bool shortList = view_ != BeastView::Shop && view_ != BeastView::SectMain && view_ != BeastView::SectLibrary;
    // The Plus's wide screen: the 256-px scene (scripts/generate_vanquyen_art.py writes it for 684 px only).
    int size = SPRITE_SMALL;
    std::string name = std::string(scene) + "-nho1b";
    if (!land && shortList && screenWidth >= 600 &&
        artPath(renderer, (std::string(scene) + "-lon1b").c_str(), art, sizeof(art))) {
      size = SPRITE_LARGE;
      name = std::string(scene) + "-lon1b";
    }
    if (artPath(renderer, name.c_str(), art, sizeof(art)) &&
        drawSprite(renderer, art, land ? x : (screenWidth - size) / 2, y)) {
      if (land) {
        artColumn(size);
      } else {
        y += size + 4;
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
  y += drawItemHead(x, y, width);
  if (page_ == Page::Items) y += drawItemsInfo(x, y, width);
  if (page_ == Page::BiCanh) y += drawBiCanhInfo(x, y, width);
  if (page_ == Page::Sect && view_ == BeastView::SectMain) y += drawSectInfo(x, y, width);
  if (page_ == Page::Sect && (view_ == BeastView::DiscipleList || view_ == BeastView::DiscipleOne)) {
    y += drawDiscipleInfo(x, y, width);
  }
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
  if (count > rowsShown_) rowsShown_ = std::max(1, (bottom - subHeight - y) / rowHeight_);
  if (selected_ < firstRow_) firstRow_ = selected_;
  if (selected_ >= firstRow_ + rowsShown_) firstRow_ = selected_ - rowsShown_ + 1;
  firstRow_ = std::max(0, std::min(firstRow_, std::max(0, count - rowsShown_)));
  for (int i = firstRow_; i < count && i < firstRow_ + rowsShown_; ++i) {
    Row& row = rows_[i];
    const int top = rowsTop_ + (i - firstRow_) * rowHeight_;
    // Touch: a tap opens the row, so only one waiting for its second tap is marked.
    const bool sel = i == selected_ && row.kind != RowKind::Info && (!touch() || i == confirmRow_);
    if (sel) {
      renderer.fillRoundedRect(x - 6, top, width + 12, rowHeight_ - 4, 8, Color::Black);
    } else {
      renderer.drawLine(x - 6, top + rowHeight_ - 3, x + width + 6, top + rowHeight_ - 3, 1, true);
    }
    // The item's icon when on the SD card (looked for once per row), on a
    // white rounded square in the selected row.
    int textX = x;
    int textWidth = width;
    const int iconSize = row.iconSize > 0 ? row.iconSize : ICON;
    if (row.icon == EMPTY_SLOT_ICON && rowHeight_ - 4 >= iconSize) {
      const int iconTop = top + (rowHeight_ - 4 - iconSize) / 2;
      const int inset = iconSize / 8;
      const int s = iconSize - 2 * inset;
      for (int d = 0; d < s; d += 6) {
        const int len = std::min(3, s - d);
        renderer.drawLine(x + inset + d, iconTop + inset, x + inset + d + len, iconTop + inset, 1, !sel);
        renderer.drawLine(x + inset + d, iconTop + inset + s, x + inset + d + len, iconTop + inset + s, 1, !sel);
        renderer.drawLine(x + inset, iconTop + inset + d, x + inset, iconTop + inset + d + len, 1, !sel);
        renderer.drawLine(x + inset + s, iconTop + inset + d, x + inset + s, iconTop + inset + d + len, 1, !sel);
      }
      textX = x + iconSize + 10;
      textWidth = width - iconSize - 10;
    } else if (!row.icon.empty() && row.iconState != 2 && rowHeight_ - 4 >= iconSize) {
      if (row.iconState == 0) {
        char path[80];
        row.iconState = artPath(renderer, row.icon.c_str(), path, sizeof(path)) ? 1 : 2;
        if (row.iconState == 1) row.icon = path;
      }
      const int iconTop = top + (rowHeight_ - 4 - iconSize) / 2;
      if (row.iconState == 1) {
        if (sel) renderer.fillRoundedRect(x - 2, iconTop - 2, iconSize + 4, iconSize + 4, 6, Color::White);
        if (drawSprite(renderer, row.icon.c_str(), x, iconTop, row.iconSize)) {
          textX = x + iconSize + 10;
          textWidth = width - iconSize - 10;
        }
      }
    }
    const int textTop = top + 4;
    const auto style = row.kind == RowKind::Info && !row.dim ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    if (row.subtitle.empty() && row.barTotal == 0) {
      // No subtitle: a long title wraps onto the second line (in the small face).
      const auto lines = renderer.wrappedText(UI_12_FONT_ID, row.title.c_str(), textWidth, 2, style);
      if (!lines.empty()) renderer.drawText(UI_12_FONT_ID, textX, textTop, lines[0].c_str(), !sel, style);
      if (lines.size() > 1) {
        renderer.drawText(SMALL_FONT_ID, textX, textTop + titleHeight, lines[1].c_str(), !sel, style);
      }
      continue;
    }
    const auto titleLines = renderer.wrappedText(UI_12_FONT_ID, row.title.c_str(), textWidth, 1, style);
    if (!titleLines.empty()) renderer.drawText(UI_12_FONT_ID, textX, textTop, titleLines[0].c_str(), !sel, style);
    int subWidth = textWidth;
    if (row.barTotal > 0) {
      // The egg's minutes as a short bar at the right of the subtitle line.
      const int barW = std::max(40, textWidth / 4);
      subWidth = textWidth - barW - 10;
      const int barY = textTop + titleHeight + (subHeight - 8) / 2;
      if (sel) renderer.fillRoundedRect(textX + textWidth - barW - 2, barY - 2, barW + 4, 12, 6, Color::White);
      drawBar(renderer, textX + textWidth - barW, barY, barW, 8, row.barValue, row.barTotal);
    }
    if (!row.subtitle.empty() && subWidth > 20) {
      const auto subLines = renderer.wrappedText(SMALL_FONT_ID, row.subtitle.c_str(), subWidth, 1);
      if (!subLines.empty()) {
        renderer.drawText(SMALL_FONT_ID, textX, textTop + titleHeight, subLines[0].c_str(), !sel);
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
  vqtext::phapBaoName(item, name, sizeof(name));
  return name;
}

// "Hạ phẩm · +4% linh khí khi đọc sách hệ Hỏa"
std::string pbBonus(const uint8_t item) {
  char line[128];
  const uint8_t grade = vanquyen::phapBaoGrade(item);
  std::snprintf(line, sizeof(line), tr(STR_VQ_PB_BONUS), vqtext::phapBaoGradeName(grade),
                static_cast<unsigned>(vanquyen::phapBaoBonusPercent(grade)),
                vqtext::elementName(vanquyen::phapBaoElement(item)));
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
    case BeastView::SectMain:
      return false;
    case BeastView::SectDonate:
    case BeastView::SectLibrary:
    case BeastView::DiscipleList:
      out = BeastView::SectMain;
      return true;
    case BeastView::DiscipleOne:
      out = BeastView::DiscipleList;
      return true;
    case BeastView::FieldPlot:
      out = BeastView::FieldMain;
      return true;
    case BeastView::FormationOne:
      out = BeastView::FormationMain;
      return true;
    case BeastView::Tower:
      out = BeastView::BiCanhMain;
      return true;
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
      // Linh điền and Luyện đan are tiles on Động phủ (drawCaveTiles).
      for (const vanquyen::Pill pill : PILLS) {
        const uint8_t held = vanquyen::pillCount(state_, pill);
        if (held == 0) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_PILL_ROW), vqtext::pillName(pill), static_cast<unsigned>(held));
        add(title, pillEffect(pill, buffer, sizeof(buffer)), RowKind::Open, static_cast<uint8_t>(pill), none,
            BeastView::PillMenu);
        rows_.back().icon = pillIcon(pill);
      }
      for (uint8_t slot = 0; slot < vanquyen::phapBaoSlots(state_); ++slot) {
        const uint8_t e = state_.equipped[slot];
        if (e == 0) {
          std::snprintf(title, sizeof(title), tr(STR_VQ_PB_SLOT_EMPTY), static_cast<unsigned>(slot) + 1U);
          add(title, tr(STR_VQ_PB_SLOT_EMPTY_SUB), RowKind::Open, 0, none, BeastView::PbBag);
          rows_.back().icon = EMPTY_SLOT_ICON;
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
      add(tr(STR_VQ_TRANSFER), tr(STR_VQ_TRANSFER_SUB), RowKind::Open, 0, none, BeastView::Transfer);
      break;
    }
    case BeastView::Transfer:
      // A game not begun has nothing to send, but can receive one.
      if (!fresh_) add(tr(STR_POKEMON_SEND_SAVE), tr(STR_VQ_TRANSFER_SEND_SUB), RowKind::SendGame, 0);
      add(tr(STR_POKEMON_RECEIVE_SAVE), fresh_ ? "" : tr(STR_VQ_TRANSFER_RECEIVE_SUB), RowKind::ReceiveGame, 0);
      break;
    case BeastView::Shop: {
      std::snprintf(title, sizeof(title), tr(STR_VQ_LINH_THACH), static_cast<unsigned long>(state_.linhThach));
      add(title, tr(STR_VQ_SHOP_SUB), RowKind::Info, 0);
      rows_.back().icon = "linh-thach-icon";
      std::snprintf(title, sizeof(title), tr(STR_VQ_BUY_YEU_DAN), static_cast<unsigned>(vanquyen::SHOP_YEU_DAN_PRICE));
      {
        char held[64];
        std::snprintf(held, sizeof(held), tr(STR_VQ_YEU_DAN), static_cast<unsigned>(state_.yeuDan));
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_PRICE_LINE),
                      static_cast<unsigned>(vanquyen::SHOP_YEU_DAN_PRICE), held);
      }
      const bool danOk = state_.linhThach >= vanquyen::SHOP_YEU_DAN_PRICE;
      add(title, buffer, danOk ? RowKind::Action : RowKind::Info, 0, vanquyen::BeastAction::BuyYeuDan);
      rows_.back().dim = !danOk;
      rows_.back().icon = "yeu-dan-icon";
      std::snprintf(title, sizeof(title), tr(STR_VQ_BUY_EGG), static_cast<unsigned>(vanquyen::SHOP_EGG_PRICE));
      {
        char held[64];
        std::snprintf(held, sizeof(held), tr(STR_VQ_EGG_HELD),
                      static_cast<unsigned>(state_.eggBag[static_cast<int>(vanquyen::Grade::Pham)]));
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_PRICE_LINE), static_cast<unsigned>(vanquyen::SHOP_EGG_PRICE),
                      held);
      }
      const bool eggOk = state_.linhThach >= vanquyen::SHOP_EGG_PRICE;
      add(title, buffer, eggOk ? RowKind::Action : RowKind::Info, 0, vanquyen::BeastAction::BuyEgg);
      rows_.back().dim = !eggOk;
      rows_.back().icon = "trung-pham-icon";
      // The lò đan better than the one held; a locked one says the realm it waits for.
      for (uint8_t lo = static_cast<uint8_t>(state_.loDan + 1); lo < vanquyen::LO_DAN_COUNT; ++lo) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_BUY_LO), vqtext::loDanName(lo),
                      static_cast<unsigned>(vanquyen::LO_DAN_PRICE[lo]));
        const unsigned percent = vanquyen::pillSuccessPercent(state_, lo);  // đan hỏa included
        char held[96];
        if (state_.realm < vanquyen::LO_DAN_REALM[lo]) {
          std::snprintf(held, sizeof(held), tr(STR_VQ_LO_NEEDS), percent, vqtext::realmName(vanquyen::LO_DAN_REALM[lo]));
        } else {
          std::snprintf(held, sizeof(held), tr(STR_VQ_LO_SUB), percent);
        }
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_PRICE_LINE), static_cast<unsigned>(vanquyen::LO_DAN_PRICE[lo]),
                      held);
        const bool loOk = vanquyen::canBuyLoDan(state_, lo);
        add(title, buffer, loOk ? RowKind::Action : RowKind::Info, lo, vanquyen::BeastAction::BuyLoDan);
        rows_.back().dim = !loOk;
        rows_.back().icon = loDanIcon(renderer, lo);
      }
      // Tông môn: the quest items, each grade from the rank that may buy it.
      for (uint8_t item = 0; vanquyen::inSect(state_) && item < vanquyen::QUEST_ITEM_COUNT; ++item) {
        const uint8_t grade = item % vanquyen::QUEST_ITEM_GRADES;
        if (state_.sectRank < vanquyen::QUEST_ITEM_SHOP_RANK[grade]) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_BUY_QUEST_ITEM), questItemName(item).c_str(),
                      static_cast<unsigned>(vanquyen::questItemPrice(item)));
        {
          char held[48];
          std::snprintf(held, sizeof(held), tr(STR_VQ_QUEST_ITEM_HELD),
                        static_cast<unsigned>(vanquyen::questItemCount(state_, item)));
          std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_PRICE_LINE),
                        static_cast<unsigned>(vanquyen::questItemPrice(item)), held);
        }
        const bool ok = vanquyen::canBuyQuestItem(state_, item);
        add(title, buffer, ok ? RowKind::Action : RowKind::Info, item, vanquyen::BeastAction::BuyQuestItem);
        rows_.back().dim = !ok;
        rows_.back().icon = questItemIcon(item);
      }
      break;
    }
    case BeastView::CraftList:
      for (const vanquyen::Pill pill : PILLS) {
        const bool byElement = pill == vanquyen::Pill::TuKhi || pill == vanquyen::Pill::LinhThu;
        std::string sub = recipeText(pill);
        if (byElement) {
          add(vqtext::pillName(pill), sub, RowKind::Open, static_cast<uint8_t>(pill), none, BeastView::CraftElement);
          rows_.back().icon = pillIcon(pill);
          continue;
        }
        const bool can = vanquyen::canCraft(state_, pill, vanquyen::Element::Kim);
        if (!can) sub += std::string(" · ") + tr(STR_VQ_CRAFT_MISSING);
        add(vqtext::pillName(pill), sub, can ? RowKind::Action : RowKind::Info,
            vanquyen::craftArg(pill, vanquyen::Element::Kim), vanquyen::BeastAction::CraftPill);
        rows_.back().dim = !can;
        rows_.back().icon = pillIcon(pill);
      }
      break;
    case BeastView::CraftElement: {
      const auto pill = static_cast<vanquyen::Pill>(viewArg_ % vanquyen::PILL_COUNT);
      for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
        const auto element = static_cast<vanquyen::Element>(e);
        std::snprintf(title, sizeof(title), tr(STR_VQ_CRAFT_WITH), vqtext::herbName(element),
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
        add(tr(STR_VQ_ACT_USE), "", can ? RowKind::Action : RowKind::Info, static_cast<uint8_t>(pill),
            vanquyen::BeastAction::UsePill);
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
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_USE_ON), vqtext::speciesName(beast.species));
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_BEAST_LINE), vqtext::speciesName(beast.species),
                      vqtext::gradeName(static_cast<vanquyen::Grade>(beast.grade)), static_cast<unsigned>(beast.level));
        add(title, buffer, RowKind::Action, i, vanquyen::BeastAction::UseLinhThuDan);
      }
      if (rows_.empty()) add(tr(STR_VQ_NO_PILL_TARGET), "", RowKind::Info, 0);
      break;
    }
    case BeastView::PbBag:
      for (uint8_t item = 0; item < vanquyen::PHAP_BAO_ITEMS; ++item) {
        if (state_.phapBao[item] == 0) continue;
        std::snprintf(title, sizeof(title), tr(STR_VQ_PB_ROW), pbName(item).c_str(),
                      vqtext::phapBaoGradeName(vanquyen::phapBaoGrade(item)),
                      static_cast<unsigned>(state_.phapBao[item]));
        add(title, pbBonus(item), RowKind::Open, item, none, BeastView::PbMenu);
        rows_.back().icon = pbIcon(item);
      }
      if (rows_.empty()) add(tr(STR_VQ_PB_EMPTY), "", RowKind::Info, 0);
      break;
    case BeastView::PbMenu: {
      const uint8_t item = viewArg_;
      if (item >= vanquyen::PHAP_BAO_ITEMS || state_.phapBao[item] == 0) break;
      if (freePbSlot(state_)) {
        add(tr(STR_VQ_ACT_EQUIP), pbBonus(item), RowKind::Action, item, vanquyen::BeastAction::EquipPhapBao);
      }
      const uint8_t grade = vanquyen::phapBaoGrade(item);
      if (grade + 1 < vanquyen::PHAP_BAO_GRADES && state_.phapBao[item] >= vanquyen::PHAP_BAO_FUSE_COUNT) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_ACT_FUSE_PB), vqtext::phapBaoGradeName(grade + 1));
        add(title, "", RowKind::Action, item, vanquyen::BeastAction::FusePhapBao);
      }
      if (rows_.empty()) add(tr(STR_VQ_NO_FREE_PB_SLOT), "", RowKind::Info, 0);
      break;
    }
    case BeastView::FieldMain:
      for (uint8_t plot = 0; plot < vanquyen::FIELD_PLOTS; ++plot) {
        if (plot >= vanquyen::fieldPlots(state_)) {
          std::snprintf(title, sizeof(title), tr(STR_VQ_FIELD_LOCKED), static_cast<unsigned>(plot) + 1U,
                        vqtext::realmName(vanquyen::FIELD_PLOT_REALM[plot]));
          add(title, "", RowKind::Info, plot);
          rows_.back().dim = true;
          continue;
        }
        if (!vanquyen::plotPlanted(state_, plot)) {
          std::snprintf(title, sizeof(title), tr(STR_VQ_FIELD_EMPTY), static_cast<unsigned>(plot) + 1U);
          add(title, tr(STR_VQ_FIELD_SOW_SUB), RowKind::Open, plot, none, BeastView::FieldPlot);
          continue;
        }
        const vanquyen::Element plant = vanquyen::plotElement(state_, plot);
        std::snprintf(title, sizeof(title), tr(STR_VQ_FIELD_PLOT), static_cast<unsigned>(plot) + 1U,
                      vqtext::herbName(plant));
        add(title, plotStatus(plot), RowKind::Open, plot, none, BeastView::FieldPlot);
        rows_.back().icon = herbIcon(plant);
        if (!vanquyen::plotWilted(state_, plot) && !vanquyen::plotAtRisk(state_, plot)) {
          rows_.back().barValue = static_cast<uint16_t>(state_.field[plot].growth / 2);
          rows_.back().barTotal = vanquyen::FIELD_GROW_MINUTES;
        }
      }
      break;
    case BeastView::FieldPlot: {
      const uint8_t plot = viewArg_;
      if (plot >= vanquyen::fieldPlots(state_)) break;
      if (!vanquyen::plotPlanted(state_, plot)) {
        for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
          const auto element = static_cast<vanquyen::Element>(e);
          std::snprintf(title, sizeof(title), tr(STR_VQ_FIELD_SOW_WITH), vqtext::herbName(element),
                        static_cast<unsigned>(state_.herbs[e]));
          const bool can = state_.herbs[e] > 0;
          add(title, fieldSeasonLine(element), can ? RowKind::Action : RowKind::Info, vanquyen::fieldArg(plot, element),
              vanquyen::BeastAction::PlantField);
          rows_.back().dim = !can;
          rows_.back().icon = herbIcon(element);
        }
        break;
      }
      const vanquyen::Element plant = vanquyen::plotElement(state_, plot);
      std::snprintf(title, sizeof(title), tr(STR_VQ_FIELD_PLOT), static_cast<unsigned>(plot) + 1U,
                    vqtext::herbName(plant));
      if (vanquyen::plotRipe(state_, plot)) {
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FIELD_RIPE),
                      static_cast<unsigned>(vanquyen::plotYield(state_, plot)));
      } else {
        std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FIELD_GROWING),
                      static_cast<unsigned>(state_.field[plot].growth / 2),
                      static_cast<unsigned>(vanquyen::FIELD_GROW_MINUTES));
      }
      add(title, buffer, RowKind::Info, plot);
      rows_.back().icon = herbIcon(plant);
      rows_.back().barValue = static_cast<uint16_t>(state_.field[plot].growth / 2);
      rows_.back().barTotal = vanquyen::FIELD_GROW_MINUTES;
      if (vanquyen::plotRipe(state_, plot)) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_FIELD_HARVEST),
                      static_cast<unsigned>(vanquyen::plotYield(state_, plot)));
        add(title, "", RowKind::Action, plot, vanquyen::BeastAction::HarvestField);
      }
      add(tr(STR_VQ_FIELD_UPROOT), tr(STR_VQ_FIELD_UPROOT_SUB), RowKind::Action, plot,
          vanquyen::BeastAction::UprootField, BeastView::Main, true);
      break;
    }
    case BeastView::FormationMain:
      for (uint8_t f = 0; f < vanquyen::FORMATION_COUNT; ++f) {
        const auto formation = static_cast<vanquyen::Formation>(f);
        const uint8_t level = vanquyen::formationLevel(state_, formation);
        if (level == 0) {
          std::snprintf(title, sizeof(title), "%s", formationName(f));
          std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FORMATION_NOT_SET),
                        vqtext::realmName(vanquyen::FORMATION_REALM[f][0]),
                        grouped(vanquyen::FORMATION_PRICE[f][0]).c_str());
        } else {
          std::snprintf(title, sizeof(title), tr(STR_VQ_FORMATION_LEVEL), formationName(f), static_cast<unsigned>(level));
          formationEffect(f, vanquyen::formationActive(state_, formation), buffer, sizeof(buffer));
        }
        add(title, buffer, RowKind::Open, f, none, BeastView::FormationOne);
        rows_.back().icon = FORMATION_ICONS[f];
      }
      break;
    case BeastView::FormationOne: {
      const uint8_t f = viewArg_ % vanquyen::FORMATION_COUNT;
      const auto formation = static_cast<vanquyen::Formation>(f);
      const uint8_t level = vanquyen::formationLevel(state_, formation);
      for (uint8_t l = 1; l <= vanquyen::FORMATION_LEVELS; ++l) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_FORMATION_LV), static_cast<unsigned>(l),
                      formationEffect(f, l, buffer, sizeof(buffer)));
        if (l <= level) {
          std::snprintf(buffer, sizeof(buffer), "%s", tr(STR_VQ_FORMATION_BOUGHT));
        } else {
          std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FORMATION_PRICE),
                        vqtext::realmName(vanquyen::FORMATION_REALM[f][l - 1]),
                        grouped(vanquyen::FORMATION_PRICE[f][l - 1]).c_str());
        }
        add(title, buffer, RowKind::Info, f);
        rows_.back().dim = l > level;
      }
      if (level < vanquyen::FORMATION_LEVELS) {
        const uint32_t price = vanquyen::formationNextPrice(state_, formation);
        if (level == 0) {
          std::snprintf(title, sizeof(title), tr(STR_VQ_FORMATION_SET_UP), grouped(price).c_str());
        } else {
          std::snprintf(title, sizeof(title), tr(STR_VQ_FORMATION_UPGRADE), static_cast<unsigned>(level) + 1U,
                        grouped(price).c_str());
        }
        const bool can = vanquyen::canBuyFormation(state_, formation);
        if (state_.realm < vanquyen::formationNextRealm(state_, formation)) {
          std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FIELD_OPENS),
                        vqtext::realmName(vanquyen::formationNextRealm(state_, formation)));
        } else if (!can) {
          std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FORMATION_SHORT),
                        grouped(price - state_.linhThach).c_str());
        } else {
          std::snprintf(buffer, sizeof(buffer), tr(STR_VQ_FORMATION_UPKEEP_ADD),
                        static_cast<unsigned>(vanquyen::FORMATION_UPKEEP_PERCENT));
        }
        add(title, buffer, can ? RowKind::Action : RowKind::Info, f, vanquyen::BeastAction::BuyFormation,
            BeastView::Main, true);
        rows_.back().dim = !can;
      }
      break;
    }
    case BeastView::PbSlotMenu: {
      const uint8_t slot = viewArg_;
      if (slot >= vanquyen::PHAP_BAO_SLOTS || state_.equipped[slot] == 0) break;
      const uint8_t item = static_cast<uint8_t>(state_.equipped[slot] - 1);
      add(tr(STR_VQ_ACT_UNEQUIP), pbBonus(item), RowKind::Action, slot, vanquyen::BeastAction::UnequipPhapBao);
      break;
    }
    default:
      break;
  }
  if (rows_.empty()) add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
}

int VanQuyenActivity::drawItemHead(const int x, const int top, const int width) {
  std::string title;
  std::string icon;
  std::vector<std::string> lines;
  uint16_t barValue = 0;
  uint16_t barTotal = 0;
  char buf[192];
  switch (view_) {
    case BeastView::PillMenu: {
      const auto pill = static_cast<vanquyen::Pill>(viewArg_ % vanquyen::PILL_COUNT);
      title = vqtext::pillName(pill);
      icon = pillIcon(pill);
      std::snprintf(buf, sizeof(buf), tr(STR_VQ_QUEST_ITEM_HELD), static_cast<unsigned>(vanquyen::pillCount(state_, pill)));
      lines.emplace_back(buf);
      char effect[128];
      lines.emplace_back(pillEffect(pill, effect, sizeof(effect)));
      break;
    }
    case BeastView::PbMenu:
    case BeastView::PbSlotMenu: {
      uint8_t item = viewArg_;
      if (view_ == BeastView::PbSlotMenu) {
        if (viewArg_ >= vanquyen::PHAP_BAO_SLOTS || state_.equipped[viewArg_] == 0) return 0;
        item = static_cast<uint8_t>(state_.equipped[viewArg_] - 1);
      } else if (item >= vanquyen::PHAP_BAO_ITEMS || state_.phapBao[item] == 0) {
        return 0;
      }
      title = pbName(item) + " · " + vqtext::phapBaoGradeName(vanquyen::phapBaoGrade(item));
      icon = pbIcon(item);
      if (view_ == BeastView::PbMenu) {
        std::snprintf(buf, sizeof(buf), tr(STR_VQ_QUEST_ITEM_HELD), static_cast<unsigned>(state_.phapBao[item]));
        lines.emplace_back(buf);
      }
      lines.push_back(pbBonus(item));
      lines.push_back(pbCombat(item));
      break;
    }
    case BeastView::EggMenu: {
      const uint8_t g = viewArg_ % vanquyen::GRADE_COUNT;
      std::snprintf(buf, sizeof(buf), tr(STR_VQ_EGG_ROW), vqtext::gradeName(gradeOf(g)),
                    static_cast<unsigned>(state_.eggBag[g]));
      title = buf;
      std::snprintf(buf, sizeof(buf), tr(STR_VQ_EGG_ROW_SUB), static_cast<unsigned>(vanquyen::hatchMinutes(gradeOf(g))),
                    static_cast<unsigned long>(vanquyen::refineLinhKhi(gradeOf(g))));
      lines.emplace_back(buf);
      break;
    }
    case BeastView::SlotMenu: {
      const vanquyen::Incubator& slot = state_.incubators[viewArg_ % vanquyen::INCUBATOR_SLOTS];
      if (slot.grade == 0) return 0;
      const vanquyen::Grade grade = gradeOf(slot.grade - 1);
      const unsigned due = vanquyen::hatchMinutes(grade);
      std::snprintf(buf, sizeof(buf), tr(STR_VQ_INCUBATOR), static_cast<unsigned>(viewArg_) + 1U, vqtext::gradeName(grade),
                    static_cast<unsigned>(slot.minutes), due);
      title = buf;
      lines.emplace_back(slot.minutes >= due ? tr(STR_VQ_INCUBATOR_WAIT) : tr(STR_VQ_INCUBATOR_READ));
      barValue = static_cast<uint16_t>(std::min<unsigned>(slot.minutes, due));
      barTotal = static_cast<uint16_t>(due);
      break;
    }
    default:
      return 0;
  }
  const int ui = renderer.getLineHeight(UI_12_FONT_ID);
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  char path[80];
  const bool hasIcon = !icon.empty() && artPath(renderer, icon.c_str(), path, sizeof(path));
  const int textX = x + 12 + (hasIcon ? ICON + 12 : 0);
  const int textW = x + width - 12 - textX;
  std::vector<std::string> wrapped;
  for (const auto& l : lines) {
    for (auto& w : renderer.wrappedText(SMALL_FONT_ID, l.c_str(), textW, 2)) wrapped.push_back(std::move(w));
  }
  const int textH = ui + static_cast<int>(wrapped.size()) * small + (barTotal > 0 ? 18 : 0);
  const int cardH = std::max(hasIcon ? ICON : 0, textH) + 20;
  drawCard(renderer, x, top, width, cardH);
  if (hasIcon) drawSprite(renderer, path, x + 12, top + (cardH - ICON) / 2);
  int ty = top + 10;
  renderer.drawText(UI_12_FONT_ID, textX, ty,
                    renderer.truncatedText(UI_12_FONT_ID, title.c_str(), textW, EpdFontFamily::BOLD).c_str(), true,
                    EpdFontFamily::BOLD);
  ty += ui;
  for (const auto& l : wrapped) {
    renderer.drawText(SMALL_FONT_ID, textX, ty, l.c_str(), true);
    ty += small;
  }
  if (barTotal > 0) drawBar(renderer, textX, ty + 6, textW, 12, barValue, barTotal);
  return cardH + 10;
}

// Herbs, yêu đan, the next herb roll and the lò luyện, over Bảo khố's lists.
int VanQuyenActivity::drawItemsInfo(const int x, const int top, const int width) {
  if (view_ == BeastView::FormationMain || view_ == BeastView::FormationOne) return drawFormationInfo(x, top, width);
  if (view_ != BeastView::ItemsMain && view_ != BeastView::CraftList && view_ != BeastView::CraftElement &&
      view_ != BeastView::FieldMain && view_ != BeastView::FieldPlot) {
    return 0;
  }
  int y = top;
  char line[160];
  // Thảo dược: five cells, each the herb's icon over its element and count (none: outlined thin);
  // one line of text when the icons are not on the SD card.
  char path[64];
  const bool icons = artPath(renderer, herbIcon(vanquyen::Element::Kim).c_str(), path, sizeof(path));
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  constexpr int CGAP = 6;
  const int cellW = (width - (vanquyen::ELEMENT_COUNT - 1) * CGAP) / vanquyen::ELEMENT_COUNT;
  if (icons && cellW >= ICON) {
    drawPill(renderer, SMALL_FONT_ID, x, y, tr(STR_VQ_HERBS));
    y += pillHeight(renderer, SMALL_FONT_ID) + 6;
    const int cellH = 4 + ICON + small + 4;
    for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
      const auto element = static_cast<vanquyen::Element>(e);
      const int cx = x + e * (cellW + CGAP);
      const bool none = state_.herbs[e] == 0;
      renderer.fillRoundedRect(cx, y, cellW, cellH, 8, Color::White);
      renderer.drawRoundedRect(cx, y, cellW, cellH, none ? 1 : 2, 8, true);
      if (artPath(renderer, herbIcon(element).c_str(), path, sizeof(path))) {
        drawSprite(renderer, path, cx + (cellW - ICON) / 2, y + 4);
      }
      std::snprintf(line, sizeof(line), "%s %u", vqtext::elementName(element), static_cast<unsigned>(state_.herbs[e]));
      const std::string fit = renderer.truncatedText(SMALL_FONT_ID, line, cellW - 4);
      const auto style = none ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
      const int tw = renderer.getTextWidth(SMALL_FONT_ID, fit.c_str(), style);
      renderer.drawText(SMALL_FONT_ID, cx + (cellW - tw) / 2, y + 4 + ICON, fit.c_str(), true, style);
    }
    y += cellH + 6;
  } else {
    std::string herbs = tr(STR_VQ_HERBS);
    herbs += ":";
    for (uint8_t e = 0; e < vanquyen::ELEMENT_COUNT; ++e) {
      char part[32];
      std::snprintf(part, sizeof(part), "%s %s %u", e == 0 ? "" : " ·",
                    vqtext::elementName(static_cast<vanquyen::Element>(e)), static_cast<unsigned>(state_.herbs[e]));
      herbs += part;
    }
    y += drawLines(SMALL_FONT_ID, x, y, width, herbs.c_str(), 2, true) + 2;
  }
  if (view_ == BeastView::FieldPlot && vanquyen::plotPlanted(state_, viewArg_)) {
    // The plot's care, the season and the Huyền Quy, in full.
    const uint8_t plot = viewArg_;
    const vanquyen::Element plant = vanquyen::plotElement(state_, plot);
    if (vanquyen::plotWilted(state_, plot) || vanquyen::plotBadToday(state_, plot)) {
      y += drawLines(SMALL_FONT_ID, x, y, width, plotStatus(plot).c_str(), 3, true) + 2;
    }
    const std::string season = fieldSeasonLine(plant);
    if (!season.empty()) y += drawLines(SMALL_FONT_ID, x, y, width, season.c_str(), 2) + 2;
    if (vanquyen::formationActive(state_, vanquyen::Formation::HoSon) >= vanquyen::HO_SON_FIELD_LEVEL) {
      y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_FIELD_HO_SON), 2) + 2;
    } else if (vanquyen::plotGuarded(state_, plot)) {
      std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_HUYEN_QUY), vqtext::speciesName(vanquyen::HUYEN_QUY));
      y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
    }
  }
  if (view_ == BeastView::FieldMain || view_ == BeastView::FieldPlot) return y - top + 4;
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

int VanQuyenActivity::drawFormationInfo(const int x, const int top, const int width) {
  int y = top;
  char line[192];
  char number[24];
  formatNumber(state_.linhThach, number, sizeof(number));
  std::snprintf(line, sizeof(line), tr(STR_VQ_FORMATION_HELD), number);
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 1, true) + 2;
  std::snprintf(line, sizeof(line), tr(STR_VQ_FORMATION_UPKEEP),
                static_cast<unsigned>(vanquyen::formationUpkeepPercent(state_)));
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
  if (view_ == BeastView::FormationOne) {
    const auto f = static_cast<vanquyen::Formation>(viewArg_ % vanquyen::FORMATION_COUNT);
    const uint8_t bought = vanquyen::formationLevel(state_, f);
    const uint8_t runs = vanquyen::formationActive(state_, f);
    if (runs < bought) {
      std::snprintf(line, sizeof(line), tr(STR_VQ_FORMATION_CAPPED), static_cast<unsigned>(bought),
                    static_cast<unsigned>(runs), vqtext::realmName(vanquyen::FORMATION_REALM[viewArg_ % vanquyen::FORMATION_COUNT][runs]));
      y += drawLines(SMALL_FONT_ID, x, y, width, line, 3, true) + 2;
    }
  }
  return y - top + 4;
}

bool VanQuyenActivity::caveFacility(const BeastView view) {
  return view == BeastView::FieldMain || view == BeastView::FormationMain || view == BeastView::CraftList;
}

bool VanQuyenActivity::caveTilesShown() const {
  return page_ == Page::Cave && !fresh_ && !error_ && message_.empty() && !battling_ && !exploring_;
}

int VanQuyenActivity::caveTilesHeight() const {
  return 8 + renderer.getLineHeight(UI_12_FONT_ID) + renderer.getLineHeight(SMALL_FONT_ID) + 8;
}

// Three tiles: the name and one short line each; the one Up/Down chose inverted.
void VanQuyenActivity::drawCaveTiles(const int x, const int top, const int width) {
  constexpr int TGAP = 8;
  const int h = caveTilesHeight();
  const int w = (width - (CAVE_TILES - 1) * TGAP) / CAVE_TILES;
  char sub[96];
  for (int i = 0; i < CAVE_TILES; ++i) {
    const char* name = i == 0 ? tr(STR_VQ_FIELD) : i == 1 ? tr(STR_VQ_FORMATIONS) : tr(STR_VQ_ALCHEMY);
    bool locked = false;
    bool alert = false;
    if (i == 0) {
      const uint8_t plots = vanquyen::fieldPlots(state_);
      unsigned growing = 0, ripe = 0;
      for (uint8_t plot = 0; plot < plots; ++plot) {
        if (!vanquyen::plotPlanted(state_, plot)) continue;
        alert = alert || vanquyen::plotAtRisk(state_, plot) || vanquyen::plotWilted(state_, plot);
        if (vanquyen::plotRipe(state_, plot)) {
          ++ripe;
        } else {
          ++growing;
        }
      }
      if (plots == 0) {
        locked = true;
        std::snprintf(sub, sizeof(sub), "%s", vqtext::realmName(vanquyen::FIELD_FIRST_REALM));
      } else if (alert) {
        std::snprintf(sub, sizeof(sub), "%s", tr(STR_VQ_TILE_CARE));
      } else if (ripe > 0) {
        std::snprintf(sub, sizeof(sub), tr(STR_VQ_TILE_RIPE), ripe);
      } else if (growing > 0) {
        std::snprintf(sub, sizeof(sub), tr(STR_VQ_TILE_GROWING), growing);
      } else {
        std::snprintf(sub, sizeof(sub), "%s", tr(STR_VQ_TILE_EMPTY));
      }
      alert = alert || ripe > 0;
    } else if (i == 1) {
      unsigned levels = 0;
      for (uint8_t f = 0; f < vanquyen::FORMATION_COUNT; ++f) {
        levels += vanquyen::formationLevel(state_, static_cast<vanquyen::Formation>(f));
      }
      if (state_.realm < vanquyen::FORMATION_FIRST_REALM && levels == 0) {
        locked = true;
        std::snprintf(sub, sizeof(sub), "%s", vqtext::realmName(vanquyen::FORMATION_FIRST_REALM));
      } else {
        std::snprintf(sub, sizeof(sub), tr(STR_VQ_TILE_LEVELS), levels,
                      static_cast<unsigned>(vanquyen::FORMATION_COUNT * vanquyen::FORMATION_LEVELS));
      }
    } else {
      std::snprintf(sub, sizeof(sub), tr(STR_VQ_TILE_SUCCESS),
                    static_cast<unsigned>(vanquyen::pillSuccessPercent(state_)));
    }
    const Rect r{x + i * (w + TGAP), top, w, h};
    caveTiles_[i] = r;
    const bool on = caveFocus_ == i && !touch();
    renderer.fillRoundedRect(r.x, r.y, r.width, r.height, 8, on ? Color::Black : Color::White);
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, locked ? 1 : 2, 8, true);
    const auto style = locked ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
    const int titleFont =
        renderer.getTextWidth(UI_12_FONT_ID, name, style) <= r.width - 12 ? UI_12_FONT_ID : SMALL_FONT_ID;
    const std::string t = renderer.truncatedText(titleFont, name, r.width - 12, style);
    renderer.drawText(titleFont, r.x + (r.width - renderer.getTextWidth(titleFont, t.c_str(), style)) / 2,
                      r.y + 8 + (renderer.getLineHeight(UI_12_FONT_ID) - renderer.getLineHeight(titleFont)) / 2,
                      t.c_str(), !on, style);
    const auto subStyle = alert ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    std::string fitSub = sub;
    if (renderer.getTextWidth(SMALL_FONT_ID, sub, subStyle) > r.width - 12) {
      const char* lastSpace = std::strrchr(sub, ' ');
      if (lastSpace != nullptr) fitSub = lastSpace + 1;
    }
    const std::string u = renderer.truncatedText(SMALL_FONT_ID, fitSub.c_str(), r.width - 12, subStyle);
    renderer.drawText(SMALL_FONT_ID,
                      r.x + (r.width - renderer.getTextWidth(SMALL_FONT_ID, u.c_str(), subStyle)) / 2,
                      r.y + 8 + renderer.getLineHeight(UI_12_FONT_ID), u.c_str(), !on, subStyle);
  }
}

void VanQuyenActivity::openCaveTile(const int tile) {
  if (tile < 0 || tile >= CAVE_TILES) return;
  if (tile == 0 && vanquyen::fieldPlots(state_) == 0) return;  // opens at Trúc Cơ
  {
    RenderLock lock(*this);
    page_ = Page::Items;
    askRebirth_ = false;
    openView(tile == 0 ? BeastView::FieldMain : tile == 1 ? BeastView::FormationMain : BeastView::CraftList, 0);
  }
  requestUpdate();
}

std::string VanQuyenActivity::plotStatus(const uint8_t plot) const {
  char line[160];
  const vanquyen::Element plant = vanquyen::plotElement(state_, plot);
  const char* element = vqtext::elementName(plant);
  if (vanquyen::plotWilted(state_, plot)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_WILTED),
                  static_cast<unsigned>(vanquyen::FIELD_CURE_MINUTES - state_.field[plot].cure), element,
                  static_cast<unsigned>(
                      vanquyen::plotDaysLeft(state_, plot, vanquyen::VanQuyenService::localDay())));
    return line;
  }
  if (vanquyen::plotAtRisk(state_, plot)) {
    const unsigned read = state_.fieldGuard[static_cast<uint8_t>(plant) % vanquyen::ELEMENT_COUNT];
    std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_RISK), vqtext::weatherName(plant),
                  static_cast<unsigned>(vanquyen::FIELD_GUARD_MINUTES) - read, element);
    return line;
  }
  std::string out;
  if (vanquyen::plotRipe(state_, plot)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_RIPE), static_cast<unsigned>(vanquyen::plotYield(state_, plot)));
  } else {
    std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_GROWING), static_cast<unsigned>(state_.field[plot].growth / 2),
                  static_cast<unsigned>(vanquyen::FIELD_GROW_MINUTES));
  }
  out = line;
  if (vanquyen::plotBadToday(state_, plot)) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_KEPT), vqtext::weatherName(plant));
    out += " · ";
    out += line;
  }
  return out;
}

std::string VanQuyenActivity::fieldSeasonLine(const vanquyen::Element plant) const {
  if (!state_.today.known) return "";
  char line[160];
  const char* season = vqtext::elementName(state_.today.season);
  switch (vanquyen::fieldSeasonFor(state_.today.season, plant)) {
    case vanquyen::FieldSeason::Feeds:
      std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_SEASON_FEEDS), season);
      break;
    case vanquyen::FieldSeason::Same:
      std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_SEASON_SAME), season);
      break;
    case vanquyen::FieldSeason::Overcomes:
      std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_SEASON_BAD), season, vqtext::weatherName(plant));
      break;
    case vanquyen::FieldSeason::Plain:
      std::snprintf(line, sizeof(line), tr(STR_VQ_FIELD_SEASON_PLAIN), season);
      break;
  }
  return line;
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
  battleLogOld_[0].clear();
  battleLogOld_[1].clear();
}

const char* VanQuyenActivity::enemyName() const {
  switch (battle_.kind) {
    case vanquyen::BattleKind::Tribulation:
      return tr(STR_VQ_TRIBULATION);
    case vanquyen::BattleKind::TamMa:
      return tr(STR_VQ_TAM_MA);
    case vanquyen::BattleKind::YeuVuong:
      return vqtext::yeuVuongName(battle_.enemy.element);
    case vanquyen::BattleKind::Tower:
      return battle_.towerTrap != 0 ? vqtext::yeuVuongName(battle_.enemy.element)
                                    : vqtext::speciesName(battle_.enemySpecies);
    default:
      return vqtext::speciesName(battle_.enemySpecies);
  }
}

const char* VanQuyenActivity::battleBeastName() const {
  return battle_.hasBeast && battle_.beastIndex < state_.beastCount
             ? vqtext::speciesName(state_.beasts[battle_.beastIndex].species)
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
  vqtext::moveName(battle_.moves[battleMove_], move, sizeof(move));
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
      n += std::snprintf(line + n, sizeof(line) - n, tr(STR_VQ_LOG_FAINTED), battleBeastName());
    }
  }
  // Trấn Yêu Tháp: the trấn thủ's trận at the turn's end.
  {
    int n = static_cast<int>(std::strlen(line));
    if (log.enemyHealed > 0 && static_cast<size_t>(n) < sizeof(line)) {
      n += std::snprintf(line + n, sizeof(line) - n, tr(STR_VQ_LOG_TRAP_HEAL), enemyName(),
                         static_cast<unsigned long>(log.enemyHealed));
    }
    if (log.burn > 0 && n >= 0 && static_cast<size_t>(n) < sizeof(line)) {
      std::snprintf(line + n, sizeof(line) - n, tr(STR_VQ_LOG_TRAP_BURN), static_cast<unsigned long>(log.burn));
    }
  }
  battleLogOld_[0] = battleLog_[0];
  battleLogOld_[1] = battleLog_[1];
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
    } else if ((battle_.kind == vanquyen::BattleKind::Tribulation || battle_.kind == vanquyen::BattleKind::TamMa) &&
               !askFlee_) {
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
  const bool tamMa = battle_.kind == vanquyen::BattleKind::TamMa;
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
      if (tamMa) {
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_TAM_MA_WON));
      } else if (trial) {
        std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_TRIAL_WON));
      } else {
        int n = reward.towerFloor > 0
                    ? std::snprintf(text, sizeof(text), tr(STR_VQ_TOWER_WON), static_cast<unsigned>(reward.towerFloor),
                                    static_cast<unsigned long>(reward.linhThach))
                    : std::snprintf(text, sizeof(text), tr(STR_VQ_WON), enemy.c_str(),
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
          vqtext::phapBaoName(item, name, sizeof(name));
          n += std::snprintf(text + n, sizeof(text) - n, tr(STR_VQ_BC_BOSS_PB), name,
                             vqtext::phapBaoGradeName(vanquyen::phapBaoGrade(item)));
        }
        if (reward.questItem > 0 && n > 0 && static_cast<size_t>(n) < sizeof(text)) {
          n += std::snprintf(text + n, sizeof(text) - n, tr(STR_VQ_GOT_QUEST_ITEM),
                             questItemName(static_cast<uint8_t>(reward.questItem - 1)).c_str());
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
      std::snprintf(text, sizeof(text), "%s",
                    tamMa ? tr(STR_VQ_TAM_MA_LOST) : trial ? tr(STR_VQ_TRIAL_LOST) : tr(STR_VQ_LOST));
      break;
  }
  battleResult_ = text;
}

void VanQuyenActivity::closeBattle() {
  battling_ = false;
  battleOver_ = false;
  if (battle_.kind == vanquyen::BattleKind::Tower) {
    page_ = Page::BiCanh;
    openView(BeastView::Tower, 0);
    notice_ = battleResult_;
    return;
  }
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
    std::snprintf(text, sizeof(text), tr(STR_VQ_BREAK_DONE), vqtext::realmName(state_.realm));
    message_ = text;
    messageTitle_ = vqtext::realmName(state_.realm);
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
    // Once won, the realm has already moved up: name the one this kiếp led into.
    const auto into = static_cast<uint8_t>(brokeThrough_ ? state_.realm : state_.realm + 1);
    std::snprintf(line, sizeof(line), tr(STR_VQ_TRIAL_INTO), vqtext::realmName(into));
  } else if (battle_.kind == vanquyen::BattleKind::TamMa) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TAM_MA_LINE), static_cast<unsigned>(state_.daoTam));
  } else if (battle_.kind == vanquyen::BattleKind::YeuVuong) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BC_BOSS_LINE), vqtext::elementName(battle_.enemy.element));
  } else if (battle_.kind == vanquyen::BattleKind::Tower && battle_.towerTrap != 0) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_WARDEN_LINE), static_cast<unsigned>(battle_.towerFloor),
                  trapName(battle_.towerTrap));
  } else if (battle_.kind == vanquyen::BattleKind::Tower) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_LINE), static_cast<unsigned>(battle_.towerFloor),
                  vqtext::gradeName(static_cast<vanquyen::Grade>(battle_.enemyGrade)),
                  vqtext::elementName(battle_.enemy.element));
  } else {
    std::snprintf(line, sizeof(line), tr(STR_VQ_ENEMY_LINE),
                  vqtext::gradeName(static_cast<vanquyen::Grade>(battle_.enemyGrade)),
                  vqtext::elementName(battle_.enemy.element));
  }
  char art[64];
  bool enemyArt = false;
  const bool towerWarden = battle_.kind == vanquyen::BattleKind::Tower && battle_.towerTrap != 0;
  if (battle_.kind == vanquyen::BattleKind::Encounter || battle_.kind == vanquyen::BattleKind::BiCanh ||
      (battle_.kind == vanquyen::BattleKind::Tower && !towerWarden)) {
    enemyArt = enemyArtPath(renderer, battle_.enemySpecies, state_.realm, art, sizeof(art));
  } else if (battle_.kind == vanquyen::BattleKind::YeuVuong || towerWarden) {
    char name[48];
    std::snprintf(name, sizeof(name), "yeuvuong-%s-nho1b", vanquyen::yeuVuongSlug(battle_.enemy.element));
    enemyArt = artPath(renderer, name, art, sizeof(art));
  } else if (battle_.kind == vanquyen::BattleKind::Tribulation) {
    enemyArt = artPath(renderer, "loi-kiep-nho1b", art, sizeof(art));
  } else if (battle_.kind == vanquyen::BattleKind::TamMa) {
    enemyArt = lookArtPath(renderer, "tam-ma", "-nho1b", art, sizeof(art));
  }
  // The enemy's card: its line (grade and element, or the trial), its HP and bar. In portrait the art stands
  // right of the card; in landscape over it.
  constexpr int PAD = 10;
  const auto enemyLines = [&](const int w) {
    return renderer.wrappedText(SMALL_FONT_ID, line, w - 2 * PAD, 2, EpdFontFamily::BOLD);
  };
  const auto drawEnemyCard = [&](const int cx, const int cy, const int cw, const int minH) {
    const auto lines = enemyLines(cw);
    const int content = static_cast<int>(lines.size()) * small + 4 + small + 2 + 12;
    const int ch = std::max(minH, content + 2 * PAD);
    drawCard(renderer, cx, cy, cw, ch);
    int ty = cy + (ch - content) / 2;
    for (const auto& l : lines) {
      renderer.drawText(SMALL_FONT_ID, cx + PAD, ty, l.c_str(), true, EpdFontFamily::BOLD);
      ty += small;
    }
    drawHpBar(renderer, SMALL_FONT_ID, cx + PAD, ty + 4, cw - 2 * PAD, tr(STR_VQ_STAT_HP), battle_.enemy.hp,
              battle_.enemy.stats.hp);
    return ch;
  };
  // Portrait: what the list under our side takes, so the art goes only where there is room (UI review 7, 13).
  constexpr int PAD_SIDE = 10;
  const int hpRowH = small + 2 + 12;
  const int sideCardH = PAD_SIDE + hpRowH + 8 + (battle_.hasBeast ? hpRowH : small) + PAD_SIDE;
  vanquyen::Command probe[4];
  const int listCount = battleOver_ ? 0 : battleStep_ == 0 ? battle_.moveCount : battleCommands(probe);
  int limit = 0;
  if (touch()) {
    limit = (battleOver_ || listCount == 0 ? battleBottomRect().y - 4 * ui : battleCell(0, listCount).y) - 8;
  } else {
    const int cellRowH = std::max(ICON_SMALL, ui + small) + 12 + 8;
    const int listRows = battleStep_ == 0 ? listCount : (listCount + 1) / 2;
    limit = renderer.getScreenHeight() - bottomReserve() - 8 -
            (battleOver_ ? 4 * ui : listRows * cellRowH + (askFlee_ ? 2 * small + 6 : 0));
  }
  const int cardContent = static_cast<int>(enemyLines(width - SPRITE_SMALL - 8).size()) * small + 4 + small + 2 + 12;
  const int smallBlock = std::max(std::max(SPRITE_SMALL - 8, cardContent + 2 * PAD), enemyArt ? SPRITE_SMALL : 0) + 8;
  int free = limit - y - smallBlock - (2 * small + 12 + 8) - (sideCardH + 10);
  // Our side's art: the cultivator ra chiêu and the beast that fights.
  char ourArt[64];
  char beastArt[64];
  const bool cultivatorArt = lookArtPath(renderer, "tusi-ra-chieu", "-nho1b", ourArt, sizeof(ourArt));
  const bool beastHasArt = battle_.hasBeast && battle_.beastIndex < state_.beastCount &&
                           beastArtPath(renderer, state_.beasts[battle_.beastIndex], "-nho1b", beastArt, sizeof(beastArt));
  const bool showOurs = !land && (cultivatorArt || beastHasArt) && free >= SPRITE_SMALL + 8;
  if (showOurs) free -= SPRITE_SMALL + 8;
  const bool longLog = !land && free >= 2 * small;
  if (longLog) free -= 2 * small;
  // The Plus: the enemy at 256 px over its card (the beast's -1b art, the trial's -lon1b).
  char bigArt[64];
  bool big = false;
  if (!land && enemyArt) {
    if (battle_.kind == vanquyen::BattleKind::Encounter || battle_.kind == vanquyen::BattleKind::BiCanh ||
        (battle_.kind == vanquyen::BattleKind::Tower && !towerWarden)) {
      char name[48];
      const unsigned form = state_.realm <= 2 ? 1U : state_.realm <= 5 ? 2U : 3U;
      std::snprintf(name, sizeof(name), "thu-%s-%u-1b", vanquyen::speciesSlug(battle_.enemySpecies), form);
      big = artPath(renderer, name, bigArt, sizeof(bigArt));
    } else if (battle_.kind == vanquyen::BattleKind::YeuVuong || towerWarden) {
      char name[48];
      std::snprintf(name, sizeof(name), "yeuvuong-%s-1b", vanquyen::yeuVuongSlug(battle_.enemy.element));
      big = artPath(renderer, name, bigArt, sizeof(bigArt));
    } else if (battle_.kind == vanquyen::BattleKind::Tribulation) {
      big = artPath(renderer, "loi-kiep-lon1b", bigArt, sizeof(bigArt));
    } else if (battle_.kind == vanquyen::BattleKind::TamMa) {
      big = lookArtPath(renderer, "tam-ma", "-lon1b", bigArt, sizeof(bigArt));
    }
    const int fullCard = static_cast<int>(enemyLines(width).size()) * small + 4 + small + 2 + 12 + 2 * PAD;
    big = big && free >= SPRITE_LARGE + 4 + fullCard + 8 - smallBlock;
  }
  if (big && drawSprite(renderer, bigArt, x + (width - SPRITE_LARGE) / 2, y)) {
    y += SPRITE_LARGE + 4;
    y += drawEnemyCard(x, y, width, 0) + 8;
  } else if (enemyArt && !land) {
    const int cw = width - SPRITE_SMALL - 8;
    const int ch = drawEnemyCard(x, y, cw, SPRITE_SMALL - 8);
    drawSprite(renderer, art, x + width - SPRITE_SMALL, y + (ch - SPRITE_SMALL) / 2);
    y += std::max(ch, SPRITE_SMALL) + 8;
  } else {
    if (enemyArt && drawSprite(renderer, art, x + (width - SPRITE_SMALL) / 2, y)) y += SPRITE_SMALL + 4;
    y += drawEnemyCard(x, y, width, 0) + 8;
  }
  (void)screenWidth;

  // What just happened, in a rounded box: this turn, and the one before when there is room.
  // The lines that say something, from the top: the turn before (regular) then this turn (bold when both show).
  struct LogLine {
    const std::string* text;
    bool now;
  };
  LogLine logLines[4];
  int logUsed = 0;
  if (longLog) {
    for (const auto& l : battleLogOld_) {
      if (!l.empty()) logLines[logUsed++] = {&l, false};
    }
  }
  const bool before = logUsed > 0;
  for (const auto& l : battleLog_) {
    if (!l.empty()) logLines[logUsed++] = {&l, true};
  }
  const int logCount = longLog ? 4 : 2;
  const int logHeight = logCount * small + 12;
  renderer.drawRoundedRect(x, y, width, logHeight, 2, 8, true);
  for (int i = 0; i < logUsed && i < logCount; ++i) {
    const std::string fit = renderer.truncatedText(SMALL_FONT_ID, logLines[i].text->c_str(), width - 20);
    const auto style = before && logLines[i].now ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
    renderer.drawText(SMALL_FONT_ID, x + 10, y + 6 + i * small, fit.c_str(), true, style);
  }
  y += logHeight + 8;
  if (showOurs) {
    // The cultivator on the left, the beast on the right, over their HP.
    if (cultivatorArt) drawSprite(renderer, ourArt, x + width / 4 - SPRITE_SMALL / 2, y);
    if (beastHasArt) drawSprite(renderer, beastArt, x + width * 3 / 4 - SPRITE_SMALL / 2, y);
    y += SPRITE_SMALL + 8;
  }
  if (land) {
    x += width + 2 * GAP;
    width = fullWidth - width - 2 * GAP;
    y = top;
  }

  // Our side, in a card: the cultivator, then the beast (or why there is none).
  const int hpRow = small + 2 + 12;
  const int sideH = PAD + hpRow + 8 + (battle_.hasBeast ? hpRow : small) + PAD;
  drawCard(renderer, x, y, width, sideH);
  int sy = y + PAD;
  drawHpBar(renderer, SMALL_FONT_ID, x + PAD, sy, width - 2 * PAD, tr(STR_VQ_CULTIVATOR), battle_.cultivator.hp,
            battle_.cultivator.stats.hp);
  sy += hpRow + 8;
  if (battle_.hasBeast) {
    drawHpBar(renderer, SMALL_FONT_ID, x + PAD, sy, width - 2 * PAD, battleBeastName(), battle_.beast.hp,
              battle_.beast.stats.hp);
  } else {
    renderer.drawText(SMALL_FONT_ID, x + PAD, sy, tr(STR_VQ_NO_BEAST_FIGHT), true);
  }
  y += sideH + 10;

  const char* backLabel = "";
  const char* confirmLabel = "";
  if (battleOver_) {
    drawLines(UI_12_FONT_ID, x, y, width, battleResult_.c_str(), 6, true);
    confirmLabel = tr(STR_OK);
  } else {
    // The list: the moves, then the beast's commands for the move picked.
    // The rows' icons (the move's element, the command), when the SD card has
    // that set: then every row's text moves right, so the names line up.
    int indent = 0;
    const auto useIcons = [&](const char* probe) {
      char path[80];
      indent = artPath(renderer, probe, path, sizeof(path)) ? ICON_SMALL + 8 : 0;
    };
    int rowCount = 0;  // the cells in this list
    // Key readers: the moves (or commands) as rounded cells two by two, the one picked filled; an odd last one
    // takes its row. Each: the icon, the name, its figures under it.
    const int cellH = std::max(ICON_SMALL, ui + small) + 12;
    constexpr int CGAP = 8;
    int listTop = y;  // set under the flee question
    const auto drawRow = [&](const int index, const char* title, const char* right, const bool dim,
                             const std::string& icon) {
      if (touch()) {
        drawTouchButton(battleCell(index, rowCount), title, right, false);
        return;
      }
      const bool selected = index == battleSel_;
      // The moves' long names take whole rows; the short commands go two by two.
      const int cols = battleStep_ == 0 ? 1 : 2;
      const bool lone = cols == 1 || (rowCount % 2 == 1 && index == rowCount - 1);
      const int half = (width - CGAP) / 2;
      const int cx = lone || index % 2 == 0 ? x : x + half + CGAP;
      const int cw = lone ? width : half;
      const int cy = listTop + (index / cols) * (cellH + CGAP);
      drawCard(renderer, cx, cy, cw, cellH, selected);
      int tx = cx + 10;
      if (indent > 0 && !icon.empty()) {
        char path[80];
        const int iconTop = cy + (cellH - ICON_SMALL) / 2;
        if (artPath(renderer, icon.c_str(), path, sizeof(path))) {
          if (selected) renderer.fillRoundedRect(tx - 2, iconTop - 2, ICON_SMALL + 4, ICON_SMALL + 4, 6, Color::White);
          drawSprite(renderer, path, tx, iconTop);
        }
        tx += ICON_SMALL + 8;
      }
      const bool hasRight = right != nullptr && right[0] != '\0';
      const int textTop = cy + (cellH - ui - (hasRight ? small : 0)) / 2;
      const auto style = dim ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD;
      const std::string fit = renderer.truncatedText(UI_12_FONT_ID, title, cx + cw - 8 - tx, style);
      renderer.drawText(UI_12_FONT_ID, tx, textTop, fit.c_str(), !selected, style);
      if (hasRight) {
        const std::string r = renderer.truncatedText(SMALL_FONT_ID, right, cx + cw - 8 - tx);
        renderer.drawText(SMALL_FONT_ID, tx, textTop + ui, r.c_str(), !selected);
      }
      y = std::max(y, cy + cellH + CGAP);
    };
    if (askFlee_) {
      drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_FLEE_TRIAL_ASK), 2, true);
      y += 2 * small + 6;
    }
    listTop = y;
    if (battleStep_ == 0) {
      rowCount = battle_.moveCount;
      useIcons("he-kim-icon32");
      for (uint8_t i = 0; i < battle_.moveCount; ++i) {
        const vanquyen::Move& m = battle_.moves[i];
        char name[40];
        char right[48];
        vqtext::moveName(m, name, sizeof(name));
        if (m.hasElement) {
          std::snprintf(right, sizeof(right), tr(STR_VQ_MOVE_INFO), static_cast<unsigned>(m.power),
                        vqtext::elementName(m.element));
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
    std::snprintf(title, sizeof(title), tr(STR_VQ_BC_CONTINUE), vqtext::biCanhName(e));
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BC_PROGRESS), static_cast<unsigned>(visitedCount(state_)),
                  static_cast<unsigned>(vanquyen::BI_CANH_TILES), vqtext::yeuVuongName(e));
    add(title, subtitle, RowKind::Explore, 0);
    rows_.back().icon = elementIcon(e, false);
    add(tr(STR_VQ_BC_ABANDON), tr(STR_VQ_BC_ABANDON_SUB), RowKind::Action, 0, vanquyen::BeastAction::AbandonBiCanh,
        true);
    addTowerRow();
    return;
  }
  for (uint8_t i = 0; i < vanquyen::ELEMENT_COUNT; ++i) {
    const auto e = static_cast<vanquyen::Element>(i);
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BC_MAP_SUB), vqtext::elementName(e), vqtext::yeuVuongName(e));
    add(vqtext::biCanhName(e), subtitle, RowKind::Action, i, vanquyen::BeastAction::EnterBiCanh);
    // The yêu vương's head, drawn for this size; the element's icon with an older art pack.
    rows_.back().icon =
        iconOr(renderer, std::string("yeuvuong-") + vanquyen::yeuVuongSlug(e) + "-dau-icon", elementIcon(e, false));
  }
  addTowerRow();
}

// --- Trấn Yêu Tháp ---

void VanQuyenActivity::addTowerRow() {
  char subtitle[128];
  const bool open = vanquyen::towerOpen(state_);
  const uint8_t next = vanquyen::towerNextFloor(state_);
  if (!open && state_.towerBest > 0) {
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_TOWER_CLOSED_REC), static_cast<unsigned>(state_.towerBest));
  } else if (!open) {
    std::snprintf(subtitle, sizeof(subtitle), "%s", tr(STR_VQ_TOWER_CLOSED));
  } else if (next == 0) {
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_TOWER_DONE), static_cast<unsigned>(vanquyen::TOWER_FLOORS));
  } else {
    std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_TOWER_ROW_SUB), static_cast<unsigned>(next),
                  static_cast<unsigned>(vanquyen::TOWER_FLOORS), static_cast<unsigned>(state_.towerBest));
  }
  Row row;
  row.title = tr(STR_VQ_TOWER);
  row.subtitle = subtitle;
  row.kind = open ? RowKind::Open : RowKind::Info;
  row.target = BeastView::Tower;
  row.dim = !open;
  row.icon = "tran-yeu-thap-nho-icon";  // none until the art pack has it
  rows_.push_back(std::move(row));
}

void VanQuyenActivity::buildTowerRows() {
  char title[96];
  char subtitle[128];
  Row row;
  const vanquyen::TowerBlock block = vanquyen::towerBlock(state_);
  const uint8_t next = vanquyen::towerNextFloor(state_);
  switch (block) {
    case vanquyen::TowerBlock::Closed:
      row.title = tr(STR_VQ_TOWER_CLOSED);
      row.dim = true;
      break;
    case vanquyen::TowerBlock::Done:
      std::snprintf(title, sizeof(title), tr(STR_VQ_TOWER_DONE), static_cast<unsigned>(vanquyen::TOWER_FLOORS));
      row.title = title;
      break;
    default:
      std::snprintf(title, sizeof(title), tr(STR_VQ_TOWER_CLIMB), static_cast<unsigned>(next));
      row.title = title;
      if (block == vanquyen::TowerBlock::NoTheLuc) {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_TOWER_NO_THE_LUC),
                      static_cast<unsigned>(vanquyen::TOWER_THE_LUC - state_.theLuc));
      } else if (block == vanquyen::TowerBlock::Wounded) {
        std::snprintf(subtitle, sizeof(subtitle), "%s", tr(STR_VQ_TOWER_WOUNDED));
      } else {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_TOWER_CLIMB_SUB),
                      static_cast<unsigned>(vanquyen::TOWER_THE_LUC));
      }
      row.subtitle = subtitle;
      row.kind = block == vanquyen::TowerBlock::None ? RowKind::Climb : RowKind::Info;
      row.dim = block != vanquyen::TowerBlock::None;
      break;
  }
  rows_.push_back(std::move(row));
}

int VanQuyenActivity::drawTowerInfo(const int x, const int top, const int width) {
  char line[192];
  int y = top;
  std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_RECORD), static_cast<unsigned>(state_.towerBest),
                static_cast<unsigned>(vanquyen::TOWER_FLOORS));
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 1) + 4;
  const uint8_t next = vanquyen::towerNextFloor(state_);
  if (!vanquyen::towerOpen(state_) || next == 0) return y - top;
  // The next floor: who waits there, its trận, what the first clear gives.
  const vanquyen::TowerFloor f = vanquyen::towerFloor(next);
  std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_NEXT), static_cast<unsigned>(next),
                f.warden ? vqtext::yeuVuongName(f.element) : vqtext::speciesName(f.species));
  y += drawLines(UI_12_FONT_ID, x, y, width, line, 1, true) + 2;
  const auto strength = static_cast<unsigned>((f.permille + 5U) / 10U);
  if (f.warden) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_WARDEN_ENEMY), vqtext::elementName(f.element), strength);
  } else {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_ENEMY), vqtext::gradeName(f.grade), vqtext::elementName(f.element),
                  strength);
  }
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
  if (f.trap != vanquyen::TowerTrap::None) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_TRAP_LINE), trapName(static_cast<uint8_t>(f.trap)),
                  trapEffect(static_cast<uint8_t>(f.trap)));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 2, true) + 2;
  }
  int n = std::snprintf(line, sizeof(line), tr(STR_VQ_TOWER_REWARD),
                        static_cast<unsigned long>(vanquyen::towerLinhThach(next)));
  if (f.warden && n > 0 && static_cast<size_t>(n) < sizeof(line)) {
    n += std::snprintf(line + n, sizeof(line) - n, tr(STR_VQ_TOWER_REWARD_YD),
                       static_cast<unsigned>(vanquyen::TOWER_WARDEN_YEU_DAN));
  }
  if (f.phapBao && n > 0 && static_cast<size_t>(n) < sizeof(line)) {
    std::snprintf(line + n, sizeof(line) - n, "%s", tr(STR_VQ_TOWER_REWARD_PB));
  }
  y += drawLines(SMALL_FONT_ID, x, y, width, line, 2) + 2;
  return y - top;
}

void VanQuyenActivity::startTowerBattle() {
  if (vanquyen::towerBlock(state_) == vanquyen::TowerBlock::Wounded) {
    notice_ = tr(STR_VQ_TOO_WOUNDED);
    return;
  }
  if (!vanquyen::startTowerFloor(state_, battle_)) return;
  notice_.clear();
  openBattle(tr(STR_VQ_TOWER_APPEARS));
}

int VanQuyenActivity::drawBiCanhInfo(const int x, const int top, const int width) {
  char line[160];
  int y = top;
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  // Thể lực in a card: the line, then a full bar.
  const bool tower = view_ == BeastView::Tower;
  std::snprintf(line, sizeof(line), tower ? tr(STR_VQ_TOWER_INFO) : tr(STR_VQ_BC_INFO),
                static_cast<unsigned>(state_.theLuc), static_cast<unsigned>(vanquyen::theLucMax(state_)),
                static_cast<unsigned>(tower ? vanquyen::TOWER_THE_LUC : vanquyen::stepCost(state_)));
  const auto lines = renderer.wrappedText(SMALL_FONT_ID, line, width - 20, 2, EpdFontFamily::BOLD);
  const int cardH = 8 + static_cast<int>(lines.size()) * small + 4 + 12 + 10;
  drawCard(renderer, x, y, width, cardH);
  int ly = y + 8;
  for (const auto& l : lines) {
    renderer.drawText(SMALL_FONT_ID, x + 10, ly, l.c_str(), true, EpdFontFamily::BOLD);
    ly += small;
  }
  drawBar(renderer, x + 10, ly + 4, width - 20, 12, state_.theLuc, vanquyen::theLucMax(state_));
  y += cardH + 8;
  if (tower) return y - top + drawTowerInfo(x, y, width);
  if (!vanquyen::inBiCanh(state_)) y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_BC_PICK), 2) + 2;
  if (state_.biCanhWins > 0) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_BC_WINS), static_cast<unsigned>(state_.biCanhWins));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 1) + 2;
  }
  (void)small;
  return y - top;
}

std::string VanQuyenActivity::questItemName(const uint8_t item) const {
  static constexpr StrId KINDS[vanquyen::QUEST_ITEM_KINDS] = {StrId::STR_VQ_QI_KHOANG_THACH, StrId::STR_VQ_QI_YEU_COT,
                                                              StrId::STR_VQ_QI_LINH_MOC};
  char name[64];
  std::snprintf(name, sizeof(name), "%s %s", I18N.get(KINDS[(item / vanquyen::QUEST_ITEM_GRADES) % vanquyen::QUEST_ITEM_KINDS]),
                vqtext::phapBaoGradeName(item % vanquyen::QUEST_ITEM_GRADES));
  return name;
}

std::string VanQuyenActivity::questTitle(const vanquyen::Quest& q) const {
  char text[128];
  text[0] = '\0';
  switch (static_cast<vanquyen::QuestKind>(q.kind)) {
    case vanquyen::QuestKind::Read:
      std::snprintf(text, sizeof(text), tr(STR_VQ_QUEST_READ), static_cast<unsigned>(q.target),
                    vqtext::elementName(static_cast<vanquyen::Element>(q.arg % vanquyen::ELEMENT_COUNT)));
      break;
    case vanquyen::QuestKind::Win:
      std::snprintf(text, sizeof(text), tr(STR_VQ_QUEST_WIN), static_cast<unsigned>(q.target));
      break;
    case vanquyen::QuestKind::Craft:
      std::snprintf(text, sizeof(text), tr(STR_VQ_QUEST_CRAFT), static_cast<unsigned>(q.target));
      break;
    case vanquyen::QuestKind::Chest:
      std::snprintf(text, sizeof(text), tr(STR_VQ_QUEST_CHEST), static_cast<unsigned>(q.target));
      break;
    case vanquyen::QuestKind::YeuVuong:
      std::snprintf(text, sizeof(text), "%s", tr(STR_VQ_QUEST_YEU_VUONG));
      break;
    case vanquyen::QuestKind::Collect:
      std::snprintf(text, sizeof(text), tr(STR_VQ_QUEST_COLLECT), static_cast<unsigned>(q.target),
                    questItemName(q.arg).c_str());
      break;
    case vanquyen::QuestKind::None:
      break;
  }
  return text;
}

void VanQuyenActivity::buildSectRows() {
  char subtitle[160];
  const auto add = [this](const std::string& t, const std::string& s, const RowKind kind, const uint8_t arg,
                          const vanquyen::BeastAction action = vanquyen::BeastAction::ClearNew) {
    Row row;
    row.title = t;
    row.subtitle = s;
    row.kind = kind;
    row.arg = arg;
    row.action = action;
    rows_.push_back(std::move(row));
  };
  if (view_ == BeastView::SectDonate) {
    for (uint8_t item = 0; item < vanquyen::QUEST_ITEM_COUNT; ++item) {
      const uint8_t held = vanquyen::questItemCount(state_, item);
      if (held == 0) continue;
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DONATE_ROW), static_cast<unsigned>(held),
                    static_cast<unsigned>(vanquyen::DONATE_CONG_HIEN[item % vanquyen::QUEST_ITEM_GRADES]));
      const bool ok = vanquyen::donateLeft(state_) > 0;
      add(questItemName(item), subtitle, ok ? RowKind::Action : RowKind::Info, item, vanquyen::BeastAction::DonateItem);
      rows_.back().dim = !ok;
      rows_.back().icon = questItemIcon(item);
    }
    if (rows_.empty()) add(tr(STR_VQ_DONATE_NONE), "", RowKind::Info, 0);
    return;
  }
  if (view_ == BeastView::SectLibrary) {
    static constexpr StrId RANKS[vanquyen::SECT_RANK_COUNT] = {StrId::STR_VQ_SECT_NAME, StrId::STR_VQ_SECT_RANK_1,
                                                               StrId::STR_VQ_SECT_RANK_2, StrId::STR_VQ_SECT_RANK_3,
                                                               StrId::STR_VQ_SECT_RANK_4};
    for (uint8_t i = 0; i < vanquyen::BI_TICH_COUNT; ++i) {
      const vanquyen::Element element = vanquyen::biTichElement(i);
      const uint8_t tang = vanquyen::biTichTang(i);
      const unsigned cost = vanquyen::BI_TICH_COST[tang - 1];
      const bool learned = vanquyen::biTichLearned(state_, i);
      const bool active = vanquyen::biTichActive(state_, element, tang);
      const uint8_t rank = vanquyen::BI_TICH_RANK[tang - 1];
      const char* effect = vqtext::biTichEffect(i);
      if (active) {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BT_ACTIVE), static_cast<unsigned>(tang), effect);
      } else if (learned) {
        char have[16];
        char need[16];
        formatNumber(state_.rootLinhKhi[static_cast<uint8_t>(element)], have, sizeof(have));
        formatNumber(vanquyen::BI_TICH_ROOT[tang - 1], need, sizeof(need));
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BT_ROOT), static_cast<unsigned>(tang),
                      vqtext::elementName(element), have, need, effect);
      } else if (state_.sectRank >= rank) {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BT_PRICE), static_cast<unsigned>(tang), cost, effect);
      } else {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_BT_RANK), static_cast<unsigned>(tang), cost,
                      I18N.get(RANKS[rank]), effect);
      }
      const bool can = vanquyen::canLearnBiTich(state_, i);
      add(vqtext::biTichName(i), subtitle, can ? RowKind::Action : RowKind::Info, i,
          vanquyen::BeastAction::LearnBiTich);
      rows_.back().dim = learned && !active;
      // The bí tịch's own icon when the art pack has it, else its element's.
      rows_.back().icon =
          iconOr(renderer, std::string("bi-tich-") + elementSlug(element) + "-icon", elementIcon(element, false));
    }
    return;
  }
  if (!vanquyen::inSect(state_)) {
    add(tr(STR_VQ_SECT_JOIN), tr(STR_VQ_SECT_JOIN_SUB), RowKind::Action, 0, vanquyen::BeastAction::JoinSect);
    return;
  }
  for (uint8_t i = 0; i < vanquyen::QUEST_SLOTS; ++i) {
    const vanquyen::Quest& q = state_.quests[i];
    if (q.kind == 0) continue;
    const bool collect = q.kind == static_cast<uint8_t>(vanquyen::QuestKind::Collect);
    const bool done = vanquyen::questDone(q);
    const unsigned reward = vanquyen::questReward(q);
    const unsigned have = collect ? std::min<unsigned>(vanquyen::questItemCount(state_, q.arg), q.target) : q.progress;
    if (done) {
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_QUEST_DONE), reward);
    } else {
      std::snprintf(subtitle, sizeof(subtitle), collect ? tr(STR_VQ_QUEST_HELD) : tr(STR_VQ_QUEST_SUB), have,
                    static_cast<unsigned>(q.target), reward);
    }
    const bool canSubmit = collect && !done && vanquyen::questItemCount(state_, q.arg) >= q.target;
    add(questTitle(q), subtitle, canSubmit ? RowKind::Action : RowKind::Info, i, vanquyen::BeastAction::SubmitQuest);
    rows_.back().dim = done;
    if (!done) {
      rows_.back().barValue = static_cast<uint16_t>(have);
      rows_.back().barTotal = q.target;
    }
    if (collect) rows_.back().icon = questItemIcon(q.arg);
  }
  {
    // Đệ tử: opens once the realm allows one (or one stays from an earlier life).
    const unsigned slots = vanquyen::discipleSlots(state_);
    const unsigned count = vanquyen::discipleCount(state_);
    if (slots == 0 && count == 0) {
      add(tr(STR_VQ_DISCIPLES), tr(STR_VQ_DISCIPLES_LOCKED), RowKind::Info, 0);
      rows_.back().dim = true;
    } else {
      const unsigned shown = std::max(slots, count);
      if (vanquyen::candidateWaits(state_)) {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DISCIPLES_SUB_ASK), count, shown);
      } else {
        std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DISCIPLES_SUB), count, shown,
                      static_cast<unsigned>(state_.graduated));
      }
      add(tr(STR_VQ_DISCIPLES), subtitle, RowKind::Open, 0);
      rows_.back().target = BeastView::DiscipleList;
    }
    rows_.back().icon = "de-tu-icon";
  }
  unsigned learned = 0;
  for (uint8_t i = 0; i < vanquyen::BI_TICH_COUNT; ++i) learned += vanquyen::biTichLearned(state_, i) ? 1U : 0U;
  std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_LIBRARY_SUB), learned,
                static_cast<unsigned long>(state_.congHien));
  add(tr(STR_VQ_LIBRARY), subtitle, RowKind::Open, 0);
  rows_.back().target = BeastView::SectLibrary;
  rows_.back().icon = "tang-kinh-cac-icon";
  std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DONATE_SUB), static_cast<unsigned>(vanquyen::donateLeft(state_)));
  add(tr(STR_VQ_DONATE), subtitle, RowKind::Open, 0);
  rows_.back().target = BeastView::SectDonate;
}

int VanQuyenActivity::drawSectInfo(const int x, const int top, const int width) {
  static constexpr StrId RANKS[vanquyen::SECT_RANK_COUNT] = {StrId::STR_VQ_SECT_NAME, StrId::STR_VQ_SECT_RANK_1,
                                                             StrId::STR_VQ_SECT_RANK_2, StrId::STR_VQ_SECT_RANK_3,
                                                             StrId::STR_VQ_SECT_RANK_4};
  char line[160];
  int y = top;
  if (!vanquyen::inSect(state_)) {
    y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_SECT_ABOUT), 4) + 4;
    return y - top;
  }
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  // The rank and cống hiến in a card, then what the next rank needs.
  std::snprintf(line, sizeof(line), tr(STR_VQ_SECT_RANK_LINE), I18N.get(RANKS[state_.sectRank % vanquyen::SECT_RANK_COUNT]),
                static_cast<unsigned long>(state_.congHien));
  uint8_t realm = 0;
  uint32_t total = 0;
  char next[160];
  if (vanquyen::nextRankNeeds(state_, realm, total)) {
    std::snprintf(next, sizeof(next), tr(STR_VQ_SECT_NEXT), I18N.get(RANKS[(state_.sectRank + 1) % vanquyen::SECT_RANK_COUNT]),
                  vqtext::realmName(realm), static_cast<unsigned long>(std::min(state_.congHienTotal, total)),
                  static_cast<unsigned long>(total));
  } else {
    std::snprintf(next, sizeof(next), "%s", tr(STR_VQ_SECT_TOP));
  }
  const auto nextLines = renderer.wrappedText(SMALL_FONT_ID, next, width - 20, 2);
  const int cardH = 8 + small + static_cast<int>(nextLines.size()) * small + (total > 0 ? 4 + 12 : 0) + 10;
  drawCard(renderer, x, y, width, cardH);
  int ly = y + 8;
  renderer.drawText(SMALL_FONT_ID, x + 10, ly, renderer.truncatedText(SMALL_FONT_ID, line, width - 20, EpdFontFamily::BOLD).c_str(),
                    true, EpdFontFamily::BOLD);
  ly += small;
  for (const auto& l : nextLines) {
    renderer.drawText(SMALL_FONT_ID, x + 10, ly, l.c_str(), true);
    ly += small;
  }
  if (total > 0) drawBar(renderer, x + 10, ly + 4, width - 20, 12, std::min(state_.congHienTotal, total), total);
  y += cardH + 8;
  y += drawLines(SMALL_FONT_ID, x, y, width, tr(STR_VQ_SECT_WEEK), 2) + 2;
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
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_HERB), static_cast<unsigned>(o.herbs), vqtext::herbName(e));
      } else if (o.linhThach > 0) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_CHEST_STONES), static_cast<unsigned long>(o.linhThach));
      } else if (o.phapBao > 0) {
        char name[48];
        const uint8_t item = static_cast<uint8_t>(o.phapBao - 1);
        vqtext::phapBaoName(item, name, sizeof(name));
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_CHEST_PB), name,
                      vqtext::phapBaoGradeName(vanquyen::phapBaoGrade(item)));
      } else if (o.egg > 0) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_CHEST_EGG),
                      vqtext::gradeName(static_cast<vanquyen::Grade>(o.egg - 1)));
      } else if (o.healed) {
        std::snprintf(line, sizeof(line), tr(STR_VQ_BC_SPRING), static_cast<unsigned>(vanquyen::SPRING_HEAL_PERCENT));
      }
      if (o.questItem > 0 && line[0] != '\0') {
        const size_t used = std::strlen(line);
        std::snprintf(line + used, sizeof(line) - used, tr(STR_VQ_GOT_QUEST_ITEM),
                      questItemName(static_cast<uint8_t>(o.questItem - 1)).c_str());
      }
      break;
  }
  mapLog(line);
}

void VanQuyenActivity::renderMap() {
  renderer.clearScreen();
  const vanquyen::Element e = vanquyen::biCanhElement(state_);
  drawHeader(vqtext::biCanhName(e));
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
  // The tiles' icons: 0 yêu thú, 1 herb, 2 chest, 3 spring, 4 boss, 5 the cultivator (looked up once per frame).
  constexpr int TILE_ICONS = 6;
  char tileIcon[TILE_ICONS][80];
  bool tileHas[TILE_ICONS] = {};
  int tileIconSize = 0;
  const auto findTileIcons = [&](const int size, const char* suffix) {
    char name[64];
    const std::string herb = herbIcon(e);  // "thao-duoc-<e>-icon"
    const std::string herbBase = herb.substr(0, herb.size() - 5);
    const char* bases[TILE_ICONS] = {"ban-do-yeu-thu", herbBase.c_str(), "ban-do-ruong", "ban-do-linh-tuyen", nullptr,
                                     "ban-do-dao-huu"};
    for (int k = 0; k < TILE_ICONS; ++k) {
      if (k == 4) {
        std::snprintf(name, sizeof(name), "yeuvuong-%s-dau%s", vanquyen::yeuVuongSlug(e), suffix);
      } else if (k == 5) {  // the cultivator (PLAN 199)
        tileHas[k] = lookArtPath(renderer, bases[k], suffix, tileIcon[k], sizeof(tileIcon[k]));
        continue;
      } else {
        std::snprintf(name, sizeof(name), "%s%s", bases[k], suffix);
      }
      tileHas[k] = artPath(renderer, name, tileIcon[k], sizeof(tileIcon[k]));
    }
    tileIconSize = size;
  };
  const auto tileSlot = [](const vanquyen::Tile tile) {
    switch (tile) {
      case vanquyen::Tile::YeuThu: return 0;
      case vanquyen::Tile::Herb: return 1;
      case vanquyen::Tile::Chest: return 2;
      case vanquyen::Tile::Spring: return 3;
      case vanquyen::Tile::Boss: return 4;
      default: return -1;
    }
  };
  const auto drawGrid = [&]() {
    if (cell_ - 8 >= ICON) {
      findTileIcons(ICON, "-icon");
    } else if (cell_ - 4 >= ICON_SMALL) {
      findTileIcons(ICON_SMALL, "-icon32");
    }
    for (uint8_t i = 0; i < vanquyen::BI_CANH_TILES; ++i) {
      const int cx = mapX_ + (i % vanquyen::BI_CANH_COLS) * cell_;
      const int cy = mapY_ + (i / vanquyen::BI_CANH_COLS) * cell_;
      const int inset = (cell_ - tileIconSize) / 2;
      const bool here = i == state_.biCanhPos;
      if (here && tileIconSize > 0 && tileHas[5]) {
        // The cultivator's head in a cell ringed thick.
        drawSprite(renderer, tileIcon[5], cx + inset, cy + inset);
        renderer.drawRect(cx + 1, cy + 1, cell_ - 2, cell_ - 2, 3, true);
      } else if (here) {
        renderer.fillRect(cx, cy, cell_, cell_, true);
        const int d = cell_ / 2;
        renderer.fillRoundedRect(cx + (cell_ - d) / 2, cy + (cell_ - d) / 2, d, d, d / 2, Color::White);
      } else if (!vanquyen::tileVisible(state_, i)) {
        renderer.fillRectDither(cx, cy, cell_, cell_, Color::LightGray);
      } else if (!vanquyen::tileVisited(state_, i)) {
        const vanquyen::Tile tile = vanquyen::biCanhTile(state_, i);
        const int slot = tileSlot(tile);
        if (slot < 0 || tileIconSize == 0 || !tileHas[slot] || !drawSprite(renderer, tileIcon[slot], cx + inset, cy + inset)) {
          drawTileMark(renderer, tile, cx, cy, cell_, true);
        }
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
    const auto mark = [&](const int i, const int left, const int top2) {
      const int slot = tileSlot(marks[i]);
      if (tileIconSize > 0 && slot >= 0 && tileHas[slot] && drawSprite(renderer, tileIcon[slot], left, top2, small)) return;
      drawTileMark(renderer, marks[i], left, top2, small, true);
    };
    if (land) {
      for (int i = 0; i < 5; ++i) {
        mark(i, sx, ty);
        renderer.drawText(SMALL_FONT_ID, sx + small + 6, ty, names[i], true);
        ty += small + 4;
      }
      return ty + 6;
    }
    int total = 0;
    for (int i = 0; i < 5; ++i) total += small + 4 + renderer.getTextWidth(SMALL_FONT_ID, names[i]) + 12;
    int lx = x + std::max(0, (width - total) / 2);
    for (int i = 0; i < 5; ++i) {
      mark(i, lx, ty);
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
                    vqtext::herbName(r.element));
      break;
    case vanquyen::CoDuyenKind::Egg:
      std::snprintf(text, sizeof(text), r.count > 0 ? tr(STR_VQ_CD_EGG) : tr(STR_VQ_CD_EGG_FULL),
                    vqtext::gradeName(static_cast<vanquyen::Grade>(r.grade)));
      break;
    case vanquyen::CoDuyenKind::PhapBao:
      vqtext::phapBaoName(r.item, name, sizeof(name));
      std::snprintf(text, sizeof(text), r.count > 0 ? tr(STR_VQ_CD_PHAP_BAO) : tr(STR_VQ_CD_PHAP_BAO_FULL), name,
                    vqtext::phapBaoGradeName(r.grade));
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

void VanQuyenActivity::buildDiscipleRows() {
  char title[128];
  char subtitle[192];
  char name[48];
  const auto add = [this](const std::string& t, const std::string& s, const RowKind kind, const uint8_t arg,
                          const vanquyen::BeastAction action = vanquyen::BeastAction::ClearNew) {
    Row row;
    row.title = t;
    row.subtitle = s;
    row.kind = kind;
    row.arg = arg;
    row.action = action;
    rows_.push_back(std::move(row));
  };
  if (view_ == BeastView::DiscipleOne) {
    const uint8_t slot = viewArg_ % vanquyen::DISCIPLE_SLOTS;
    if (!vanquyen::discipleActive(state_, slot)) {
      add(tr(STR_VQ_NO_ACTION), "", RowKind::Info, 0);
      return;
    }
    const vanquyen::Disciple& d = state_.disciples[slot];
    const vanquyen::Element e = vanquyen::discipleElement(d);
    // The errands, what each brings at its realm; the current one is not a choice.
    for (uint8_t k = 0; k < vanquyen::ERRAND_COUNT; ++k) {
      switch (static_cast<vanquyen::Errand>(k)) {
        case vanquyen::Errand::HaiThuoc:
          std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_ERRAND_DO_1),
                        static_cast<unsigned>(vanquyen::DISCIPLE_HERBS + d.realm), vqtext::elementName(e));
          break;
        case vanquyen::Errand::SanYeu:
          std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_ERRAND_DO_2),
                        static_cast<unsigned>(vanquyen::DISCIPLE_YEU_DAN + (d.realm >= 2 ? 1 : 0)));
          break;
        case vanquyen::Errand::KhaiKhoang:
          std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_ERRAND_DO_3),
                        static_cast<unsigned>(vanquyen::DISCIPLE_LINH_THACH +
                                              vanquyen::DISCIPLE_LINH_THACH_PER_REALM * d.realm));
          break;
        case vanquyen::Errand::BeQuan:
          std::snprintf(subtitle, sizeof(subtitle), "%s", tr(STR_VQ_ERRAND_DO_4));
          break;
      }
      const bool doing = d.errand == k;
      if (doing) {
        std::snprintf(title, sizeof(title), tr(STR_VQ_DT_DOING), errandName(k));
      } else {
        std::snprintf(title, sizeof(title), "%s", errandName(k));
      }
      add(title, subtitle, doing ? RowKind::Info : RowKind::Action,
          vanquyen::errandArg(slot, static_cast<vanquyen::Errand>(k)), vanquyen::BeastAction::SetErrand);
      rows_.back().icon = k == 0 ? herbIcon(e) : k == 1 ? "yeu-dan-icon" : k == 2 ? "linh-thach-icon" : "be-quan-icon";
    }
    // Chỉ điểm: one Tụ Khí Đan a day, for all the disciples.
    const uint32_t today = vanquyen::VanQuyenService::localDay();
    const bool can = vanquyen::canGuideDisciple(state_, slot, today);
    const char* pill = vqtext::pillName(vanquyen::Pill::TuKhi);
    if (today != 0 && state_.guideDay == today) {
      std::snprintf(subtitle, sizeof(subtitle), "%s", tr(STR_VQ_DT_GUIDE_DONE));
    } else if (state_.pills[static_cast<uint8_t>(vanquyen::Pill::TuKhi)] == 0) {
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DT_GUIDE_NONE), pill);
    } else {
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DT_GUIDE_SUB), pill,
                    static_cast<unsigned>(vanquyen::DISCIPLE_GUIDE_LINH_KHI));
    }
    add(tr(STR_VQ_DT_GUIDE), subtitle, can ? RowKind::Action : RowKind::Info, slot,
        vanquyen::BeastAction::GuideDisciple);
    rows_.back().dim = !can;
    rows_.back().icon = pillIcon(vanquyen::Pill::TuKhi);
    add(tr(STR_VQ_DT_DISMISS), tr(STR_VQ_DT_DISMISS_SUB), RowKind::Action, slot,
        vanquyen::BeastAction::DismissDisciple);
    rows_.back().confirm = true;
    return;
  }
  // The one asking to join first, then the disciples.
  if (state_.candidate != 0) {
    vanquyen::discipleName(static_cast<uint8_t>(state_.candidate - 1), name, sizeof(name));
    const auto element = static_cast<vanquyen::Element>(state_.candidateElement % vanquyen::ELEMENT_COUNT);
    if (vanquyen::candidateWaits(state_)) {
      std::snprintf(title, sizeof(title), tr(STR_VQ_DT_ACCEPT), name);
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DT_ACCEPT_SUB), vqtext::elementName(element));
      add(title, subtitle, RowKind::Action, 0, vanquyen::BeastAction::AcceptDisciple);
      rows_.back().icon = elementIcon(element, false);
    } else {
      std::snprintf(title, sizeof(title), tr(STR_VQ_DT_ASK), name);
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DT_NO_ROOM), name);
      add(title, subtitle, RowKind::Info, 0);
      rows_.back().icon = elementIcon(element, false);
    }
    add(tr(STR_VQ_DT_DECLINE), tr(STR_VQ_DT_DECLINE_SUB), RowKind::Action, 0, vanquyen::BeastAction::DeclineDisciple);
  }
  for (uint8_t slot = 0; slot < vanquyen::DISCIPLE_SLOTS; ++slot) {
    if (!vanquyen::discipleActive(state_, slot)) continue;
    const vanquyen::Disciple& d = state_.disciples[slot];
    const vanquyen::Element e = vanquyen::discipleElement(d);
    vanquyen::discipleName(d.name, name, sizeof(name));
    std::snprintf(title, sizeof(title), "%s · %s", name, vqtext::realmName(d.realm));
    if (d.errand == static_cast<uint8_t>(vanquyen::Errand::BeQuan)) {
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DT_ROW_SUB_BQ), vqtext::elementName(e));
    } else {
      std::snprintf(subtitle, sizeof(subtitle), tr(STR_VQ_DT_ROW_SUB), vqtext::elementName(e), errandName(d.errand),
                    static_cast<unsigned>(vanquyen::DISCIPLE_ERRAND_MINUTES - d.errandMinutes));
    }
    add(title, subtitle, RowKind::Open, slot);
    rows_.back().target = BeastView::DiscipleOne;
    rows_.back().icon = elementIcon(e, false);
    const uint32_t next = vanquyen::discipleNextLinhKhi(d.realm);
    rows_.back().barValue = static_cast<uint16_t>(std::min(d.linhKhi, next));
    rows_.back().barTotal = static_cast<uint16_t>(next);
  }
  if (state_.candidate == 0 && vanquyen::discipleCount(state_) < vanquyen::discipleSlots(state_)) {
    add(tr(STR_VQ_DT_WAITING), "", RowKind::Info, 0);
  }
  if (rows_.empty()) add(tr(STR_VQ_DISCIPLES_LOCKED), "", RowKind::Info, 0);
}

int VanQuyenActivity::drawDiscipleInfo(const int x, const int top, const int width) {
  char line[320];
  int y = top;
  if (view_ == BeastView::DiscipleList) {
    std::snprintf(line, sizeof(line), tr(STR_VQ_DT_ABOUT), static_cast<unsigned>(vanquyen::DISCIPLE_ERRAND_MINUTES));
    y += drawLines(SMALL_FONT_ID, x, y, width, line, 4) + 4;
    return y - top;
  }
  const uint8_t slot = viewArg_ % vanquyen::DISCIPLE_SLOTS;
  if (!vanquyen::discipleActive(state_, slot)) return 0;
  const vanquyen::Disciple& d = state_.disciples[slot];
  const int small = renderer.getLineHeight(SMALL_FONT_ID);
  // Its root and realm, then its linh khí toward the next realm (or xuất sư) in a card.
  char first[96];
  std::snprintf(first, sizeof(first), tr(STR_VQ_BC_MAP_SUB), vqtext::elementName(vanquyen::discipleElement(d)),
                vqtext::realmName(d.realm));
  const uint32_t next = vanquyen::discipleNextLinhKhi(d.realm);
  char have[16];
  char need[16];
  formatNumber(std::min(d.linhKhi, next), have, sizeof(have));
  formatNumber(next, need, sizeof(need));
  std::snprintf(line, sizeof(line), tr(STR_VQ_DT_PROGRESS), have, need,
                d.realm + 1 < vanquyen::DISCIPLE_GRADUATE_REALM ? vqtext::realmName(static_cast<uint8_t>(d.realm + 1))
                                                                : tr(STR_VQ_DT_GRADUATE_AT));
  const int cardH = 8 + 2 * small + 4 + 12 + 10;
  drawCard(renderer, x, y, width, cardH);
  int ly = y + 8;
  renderer.drawText(SMALL_FONT_ID, x + 10, ly,
                    renderer.truncatedText(SMALL_FONT_ID, first, width - 20, EpdFontFamily::BOLD).c_str(), true,
                    EpdFontFamily::BOLD);
  ly += small;
  renderer.drawText(SMALL_FONT_ID, x + 10, ly, renderer.truncatedText(SMALL_FONT_ID, line, width - 20).c_str(), true);
  ly += small;
  drawBar(renderer, x + 10, ly + 4, width - 20, 12, std::min(d.linhKhi, next), next);
  y += cardH + 8;
  return y - top;
}

bool VanQuyenActivity::discipleMessage() {
  const vanquyen::DiscipleNews n = state_.discipleNews;
  if (n.returns == 0 && n.graduateName == 0) return false;
  std::string text;
  char line[256];
  if (n.graduateName != 0) {
    char name[48];
    vanquyen::discipleName(static_cast<uint8_t>(n.graduateName - 1), name, sizeof(name));
    if (n.graduateItem != 0) {
      const auto item = static_cast<uint8_t>(n.graduateItem - 1);
      char pb[48];
      vqtext::phapBaoName(item, pb, sizeof(pb));
      std::snprintf(line, sizeof(line), tr(STR_VQ_DT_GRAD), name, pb,
                    vqtext::phapBaoGradeName(vanquyen::phapBaoGrade(item)),
                    static_cast<unsigned>(vanquyen::DISCIPLE_GRADUATE_LINH_THACH));
    } else {
      std::snprintf(line, sizeof(line), tr(STR_VQ_DT_GRAD_NO_PB), name,
                    static_cast<unsigned>(vanquyen::DISCIPLE_GRADUATE_LINH_THACH));
    }
    text = line;
    messageTitle_ = tr(STR_VQ_DT_GRAD_TITLE);
  } else {
    // "3 lần lịch luyện: 6 thảo dược, 45 linh thạch, 2 vật phẩm tông môn."
    std::string parts;
    const auto part = [&](const StrId id, const unsigned value) {
      if (value == 0) return;
      char one[48];
      std::snprintf(one, sizeof(one), I18N.get(id), value);
      if (!parts.empty()) parts += ", ";
      parts += one;
    };
    part(StrId::STR_VQ_DT_GIFT_HERBS, n.herbs);
    part(StrId::STR_VQ_DT_GIFT_YEU_DAN, n.yeuDan);
    part(StrId::STR_VQ_DT_GIFT_STONES, n.linhThach);
    part(StrId::STR_VQ_DT_GIFT_ITEMS, n.items);
    if (parts.empty()) parts = tr(STR_VQ_DT_GIFT_NONE);
    std::snprintf(line, sizeof(line), tr(STR_VQ_DT_GIFTS), static_cast<unsigned>(n.returns), parts.c_str());
    text = line;
    messageTitle_ = tr(STR_VQ_DT_GIFTS_TITLE);
  }
  // Told once (the graduation first, the gifts on the next OK): the card on Hôm nay stops saying so.
  vanquyen::deviceVanQuyenService().beastAction(vanquyen::BeastAction::ClearDiscipleNews,
                                                n.graduateName != 0 ? 1 : 0, state_);
  message_ = messageTitle_ + "! " + text;
  stormMessage_ = false;
  clearNewOnOk_ = false;
  page_ = Page::Cave;
  return true;
}

void VanQuyenActivity::nextOpeningMessage() {
  if (discipleMessage()) {
    hatchAfterMessage_ = true;
    return;
  }
  hatchMessage();
}

#endif
