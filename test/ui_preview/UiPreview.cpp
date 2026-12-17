// Renders the new UI's screens with the real renderer and built-in fonts to PNG files, so the kit (lib/InkUi) can be
// checked on a desktop at each device's pixel size. Usage: UiPreview <output dir>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <InkUi.h>
#include <builtinFonts/notosans_10_bold.h>
#include <builtinFonts/notosans_10_regular.h>
#include <builtinFonts/notosans_12_bold.h>
#include <builtinFonts/notosans_12_regular.h>
#include <builtinFonts/notosans_14_bold.h>
#include <builtinFonts/notosans_14_regular.h>
#include <builtinFonts/notosans_16_bold.h>
#include <builtinFonts/notosans_16_regular.h>
#include <builtinFonts/notoui_18_bold.h>
#include <builtinFonts/notoui_22_bold.h>
#include <zlib.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

enum FontId { F10 = 10, F12 = 12, F14 = 14, F16 = 16, F18 = 18, F22 = 22 };

EpdFont l10r(&notosans_10_regular), l10b(&notosans_10_bold);
EpdFont l12r(&notosans_12_regular), l12b(&notosans_12_bold);
EpdFont l14r(&notosans_14_regular), l14b(&notosans_14_bold);
EpdFont l16r(&notosans_16_regular), l16b(&notosans_16_bold);
// notoui_* faces are compressed whole (compress_whole.py; the firmware inflates them with ResidentFont at boot).
EpdFontData unpackWhole(const EpdFontData& src, std::vector<uint8_t>& store) {
  EpdFontData data = src;
  if (!src.groups || src.is2Bit) return data;
  store.resize(src.groups[0].uncompressedSize);
  z_stream z{};
  inflateInit2(&z, -15);
  z.next_in = const_cast<Bytef*>(src.bitmap);
  z.avail_in = src.groups[0].compressedSize;
  z.next_out = store.data();
  z.avail_out = static_cast<uInt>(store.size());
  inflate(&z, Z_FINISH);
  inflateEnd(&z);
  data.bitmap = store.data();
  data.groups = nullptr;
  data.groupCount = 0;
  return data;
}
std::vector<uint8_t> l18store;
const EpdFontData l18data = unpackWhole(notoui_18_bold, l18store);
EpdFont l18b(&l18data);
EpdFont l22b(&notoui_22_bold);

void put32(std::vector<uint8_t>& v, uint32_t x) {
  for (int s = 24; s >= 0; s -= 8) v.push_back(static_cast<uint8_t>(x >> s));
}

void chunk(std::vector<uint8_t>& out, const char* type, const std::vector<uint8_t>& data) {
  put32(out, data.size());
  std::vector<uint8_t> body(type, type + 4);
  body.insert(body.end(), data.begin(), data.end());
  out.insert(out.end(), body.begin(), body.end());
  put32(out, crc32(0, body.data(), body.size()));
}

bool writePng(const std::string& path, const GfxRenderer& r) {
  const int w = r.getScreenWidth(), h = r.getScreenHeight();
  std::vector<uint8_t> raw;
  raw.reserve((w + 1) * h);
  for (int y = 0; y < h; ++y) {
    raw.push_back(0);
    for (int x = 0; x < w; ++x) raw.push_back(r.isPixelBlack(x, y) ? 0x11 : 0xFF);
  }
  uLongf zlen = compressBound(raw.size());
  std::vector<uint8_t> z(zlen);
  if (compress2(z.data(), &zlen, raw.data(), raw.size(), 9) != Z_OK) return false;
  z.resize(zlen);
  std::vector<uint8_t> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  std::vector<uint8_t> ihdr;
  put32(ihdr, w);
  put32(ihdr, h);
  ihdr.insert(ihdr.end(), {8, 0, 0, 0, 0});  // 8-bit greyscale
  chunk(png, "IHDR", ihdr);
  chunk(png, "IDAT", z);
  chunk(png, "IEND", {});
  FILE* f = fopen(path.c_str(), "wb");
  if (!f) return false;
  fwrite(png.data(), 1, png.size(), f);
  fclose(f);
  printf("wrote %s (%dx%d)\n", path.c_str(), w, h);
  return true;
}

ink::TabSet TABS(int sel) {
  ink::TabSet set;
  const ink::Icon icons[] = {ink::Icon::Today, ink::Icon::Library, ink::Icon::Pokemon, ink::Icon::VanQuyen,
                             ink::Icon::Photo, ink::Icon::Apps, ink::Icon::Settings};
  const char* labels[] = {"Today", "Library", "Pokémon", "Vạn Quyển", "Slideshow", "Apps", "Settings"};
  set.count = 7;
  for (int i = 0; i < set.count; ++i) set.items[i] = ink::TabItem{icons[i], labels[i], i == 2 ? 2 : (i == 3 ? ink::BADGE_NEWS : 0)};
  set.selected = sel;
  return set;
}

// Area between the header and the bottom bar.
struct Frame {
  int top;
  int bottom;
};

Frame chrome(const GfxRenderer& r, const ink::Theme& t, int tab, const char* const hints[4]) {
  ink::statusBar(r, t, "08:42 · Mon 30 Nov", t.touch ? "Wi-Fi · 82%" : "82%");
  int top = t.statusH;
  int bottom;
  if (t.touch) {
    bottom = ink::tabBar(r, t, TABS(tab));
  } else {
    ink::keyHints(r, t, hints);
    bottom = ink::tabStripTop(r, t);
    ink::tabStrip(r, t, bottom, TABS(tab));
    bottom -= t.gap / 2;
    top += t.gap / 2;
  }
  return {top, bottom};
}

void cover(const GfxRenderer& r, const ink::Theme& t, int x, int y, int w, int h, Color shade, const char* title) {
  r.fillRectDither(x, y, w, h, shade);
  const bool dark = shade != Color::LightGray;
  if (!dark) r.drawRect(x, y, w, h, t.hairline, true);
  // Title at the bottom of the cover, on a solid band so it stays readable over the dither.
  const int lh = r.getLineHeight(t.caption.id);
  const auto lines = r.wrappedText(t.caption.id, title, w - t.pad, 2);
  const int band = lh * static_cast<int>(lines.size()) + t.pad / 2;
  r.fillRect(x, y + h - band, w, band, dark);
  int ty = y + h - band + t.pad / 4;
  for (const auto& l : lines) {
    r.drawText(t.caption.id, x + t.pad / 2, ty, l.c_str(), !dark);
    ty += lh;
  }
}

void home(const GfxRenderer& r, const ink::Theme& t) {
  const char* hints[4] = {"Back", "Open", "<", ">"};
  const Frame f = chrome(r, t, 0, hints);
  const int x = t.margin, w = r.getScreenWidth() - 2 * t.margin;
  int y = f.top + (t.touch ? t.gap / 2 : t.focusGap + t.focus);

  // Continue reading.
  const int coverW = ink::mm(t, t.touch ? 11.0f : 9.4f);
  const int coverH = coverW * 3 / 2;
  const int cardH = coverH + 2 * t.pad;
  ink::card(r, t, x, y, w, cardH, !t.touch);
  cover(r, t, x + t.pad, y + t.pad, coverW, coverH, Color::DarkGray, "Atomic Habits");
  {
    const int tx = x + t.pad + coverW + t.gap, tw = x + w - t.pad - tx;
    int ty = ink::overline(r, t, tx, y + t.pad, "CONTINUE READING");
    ink::textFit(r, t.cardTitle, tx, ty, "Atomic Habits", tw);
    ty += r.getLineHeight(t.cardTitle.id);
    ink::textFit(r, t.secondary, tx, ty, "Chapter 3 · 42% · 14 min left", tw);
    const char* goal = "25/30 min";
    const int gw = ink::textWidth(r, t.secondary, goal);
    const int barH = ink::mm(t, 1.2f);
    const int by = y + cardH - t.pad - r.getLineHeight(t.secondary.id) / 2;
    ink::progressBar(r, t, tx, by - barH / 2, tw - gw - t.pad, barH, 830);
    ink::text(r, t.secondary, tx + tw - gw, ink::textTopForCentre(r, t.secondary, by), goal);
  }
  y += cardH + t.gap + (t.touch ? 0 : t.focusGap + t.focus);

  // Companion.
  const int petSize = ink::mm(t, 8.0f);
  const int petText = r.getLineHeight(t.caption.id) + r.getLineHeight(t.cardTitle.id) +
                      r.getLineHeight(t.secondary.id);
  const int petH = std::max(petSize, petText) + 2 * t.pad;
  ink::card(r, t, x, y, w, petH);
  ink::icon(r, ink::Icon::Pokemon, x + t.pad + petSize / 2, y + petH / 2, petSize, t.border);
  {
    const int tx = x + t.pad + petSize + t.gap, tw = x + w - t.pad - tx;
    int ty = ink::overline(r, t, tx, y + (petH - petText) / 2, "COMPANION");
    ink::textFit(r, t.cardTitle, tx, ty, "Pikachu · Lv 18", tw);
    const char* left = "12 min to go";
    const int lw = ink::textWidth(r, t.secondary, left);
    const int by = ty + r.getLineHeight(t.cardTitle.id) + r.getLineHeight(t.secondary.id) / 2;
    const int barH = ink::mm(t, 1.2f);
    ink::progressBar(r, t, tx, by - barH / 2, tw - lw - t.pad, barH, 640);
    ink::text(r, t.secondary, tx + tw - lw, ink::textTopForCentre(r, t.secondary, by), left);
  }
  y += petH + t.gap / 2;
  ink::row(r, t, x, y, w, "2 trainers waiting", nullptr, {false, true, true});
  y += t.rowH + t.gap;

  // Recent books.
  y = ink::overline(r, t, x, y, "RECENT") + t.gap / 2;
  const int cols = 3;
  const int cw = (w - (cols - 1) * t.gap) / cols;
  const int ch = std::min(cw * 8 / 5, f.bottom - t.gap - y);
  const Color shades[3] = {Color::Black, Color::DarkGray, Color::LightGray};
  const char* titles[3] = {"The Name of the Wind", "Project Hail Mary", "Pride and Prejudice"};
  for (int i = 0; i < cols; ++i) cover(r, t, x + i * (cw + t.gap), y, cw, ch, shades[i], titles[i]);
}

void settingsCategories(const GfxRenderer& r, const ink::Theme& t) {
  const char* hints[4] = {"Back", "Open", "< tab", "tab >"};
  const Frame f = chrome(r, t, 6, hints);
  const int x = t.margin, w = r.getScreenWidth() - 2 * t.margin;
  int y = f.top;
  if (t.touch) y = ink::screenTitle(r, t, y, "Settings");
  r.fillRect(x, y, w, t.border, true);
  y += t.border;
  struct Cat {
    ink::Icon icon;
    const char* label;
    const char* summary;
  } cats[] = {
      {ink::Icon::Book, "Reading", "size 18 · Bitter · justified · footer %"},
      {ink::Icon::Display, "Display, light and power", "light 55% warm 40 · off after 30 min asleep"},
      {ink::Icon::Gesture, t.touch ? "Buttons and gestures" : "Buttons", "volume keys turn pages · edge swipe sets light"},
      {ink::Icon::Pokemon, "Pokémon", "on · notify on level up"},
      {ink::Icon::Wifi, "Connections", "Wi-Fi Home · KOReader · OPDS libraries"},
      {ink::Icon::Device, "System", "English · clock · update 2.1.0 · about"},
  };
  for (int i = 0; i < 6 && y + t.bigRowH <= f.bottom; ++i) {
    ink::categoryRow(r, t, x, y, w, cats[i].icon, cats[i].label, cats[i].summary, !t.touch && i == 1);
    y += t.bigRowH;
  }
}

void settingsReading(const GfxRenderer& r, const ink::Theme& t) {
  const char* hints[4] = {"Back", "Change", "<", ">"};
  const Frame f = chrome(r, t, 6, hints);
  const int x = t.margin, w = r.getScreenWidth() - 2 * t.margin;
  int y = ink::subScreenTitle(r, t, f.top, "Settings", t.touch ? "Reading" : "Settings › Reading");
  r.fillRect(x, y, w, t.border, true);
  y += t.border;
  const int sel = t.touch ? -1 : 2;
  const int right = x + w;
  auto rowAt = [&](int i, const char* label, const char* value, bool chevron) {
    ink::row(r, t, x, y, w, label, value, {i == sel, chevron, true});
    const int cy = y + t.rowH / 2;
    y += t.rowH;
    return cy;
  };
  int cy = rowAt(0, "Font size", nullptr, false);
  ink::stepper(r, t, right, cy, "18", sel == 0);
  rowAt(1, "Font", "Bitter", true);
  cy = rowAt(2, "Line spacing", nullptr, false);
  ink::stepper(r, t, right, cy, "1.4", sel == 2);
  const char* align[] = {"Justify", "Left"};
  cy = rowAt(3, "Alignment", nullptr, false);
  ink::segmented(r, t, right, cy, align, 2, 0, sel == 3);
  const char* margins[] = {"Narrow", "Medium", "Wide"};
  cy = rowAt(4, "Margins", nullptr, false);
  ink::segmented(r, t, right, cy, margins, 3, 1, sel == 4);
  cy = rowAt(5, "Hyphenation", nullptr, false);
  ink::toggle(r, t, right, cy, true, sel == 5);
  cy = rowAt(6, "Bolder text", nullptr, false);
  ink::toggle(r, t, right, cy, false, sel == 6);
  rowAt(7, "Footer", "% · chapter title", true);
  if (y + t.rowH <= f.bottom) {
    cy = rowAt(8, "Daily goal", nullptr, false);
    ink::stepper(r, t, right, cy, "30 min", sel == 8);
  }
}

// Boot and sleep screens with the proposed mark (dark = the default dark sleep screen).
void logoScreen(const GfxRenderer& r, const ink::Theme& t, bool dark, const char* status) {
  const int sw = r.getScreenWidth(), sh = r.getScreenHeight();
  if (dark) r.fillRect(0, 0, sw, sh, true);
  const bool ink = !dark;
  const int size = ink::mm(t, 30.0f);
  const int cy = sh / 2 - ink::mm(t, 6.0f);
  ink::brandMark(r, sw / 2, cy, size, ink);
  const int nameY = cy + size / 2 + ink::mm(t, 5.0f);
  ink::textCentred(r, t.title, 0, sw, nameY, "Inkdex", ink);
  ink::textCentred(r, t.caption, 0, sw, sh - ink::mm(t, 8.0f), status, ink);
}
void bootScreen(const GfxRenderer& r, const ink::Theme& t) { logoScreen(r, t, false, "BOOTING  ·  1.9.1"); }
void sleepScreen(const GfxRenderer& r, const ink::Theme& t) { logoScreen(r, t, true, "SLEEPING"); }

struct DeviceSpec {
  const char* name;
  ink::Device device;
  bool touch;
  int panelW, panelH;
};

}  // namespace

int main(int argc, char** argv) {
  const std::string out = argc > 1 ? argv[1] : ".";
  const DeviceSpec devices[] = {
      {"x4", ink::Device::X4, false, 800, 480},
      {"x4pro", ink::Device::X4, true, 800, 480},
      {"plus", ink::Device::Plus, true, 1216, 684},
  };
  FontDecompressor decompressor;
  if (!decompressor.init()) {
    fprintf(stderr, "font decompressor init failed\n");
    return 1;
  }
  for (const auto& d : devices) {
    HalDisplay display(d.panelW, d.panelH);
    GfxRenderer r(display);
    r.begin();
    FontCacheManager cache(r.getFontMap(), r.getSdCardFonts());
    cache.setFontDecompressor(&decompressor);
    r.setFontCacheManager(&cache);
    r.insertFont(F10, EpdFontFamily(&l10r, &l10b));
    r.insertFont(F12, EpdFontFamily(&l12r, &l12b));
    r.insertFont(F14, EpdFontFamily(&l14r, &l14b));
    r.insertFont(F16, EpdFontFamily(&l16r, &l16b));
    r.insertFont(F18, EpdFontFamily(&l18b, &l18b));
    r.insertFont(F22, EpdFontFamily(&l22b, &l22b));
    r.setOrientation(GfxRenderer::Portrait);
    ink::FontIds ids{F10, F12, F14, F16, F18, F22};
    const ink::Theme t = ink::themeFor(d.device, d.touch, ids);
    struct Screen {
      const char* name;
      void (*draw)(const GfxRenderer&, const ink::Theme&);
    } screens[] = {{"home", home}, {"settings", settingsCategories}, {"reading", settingsReading},
                   {"boot", bootScreen}, {"sleep", sleepScreen}};
    for (const auto& s : screens) {
      r.clearScreen(0xFF);
      s.draw(r, t);
      if (!writePng(out + "/" + d.name + "-" + s.name + ".png", r)) return 1;
    }
    r.setFontCacheManager(nullptr);
  }
  return 0;
}
