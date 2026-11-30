// Renders the new UI's screens with the real renderer and built-in fonts to PNG files, so the kit (lib/InkUi) can be
// checked on a desktop at each device's pixel size. Usage: UiPreview <output dir>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <GfxRenderer.h>
#include <InkUi.h>
#include <builtinFonts/lexenddeca_10_bold.h>
#include <builtinFonts/lexenddeca_10_regular.h>
#include <builtinFonts/lexenddeca_12_bold.h>
#include <builtinFonts/lexenddeca_12_regular.h>
#include <builtinFonts/lexenddeca_14_bold.h>
#include <builtinFonts/lexenddeca_14_regular.h>
#include <builtinFonts/lexenddeca_16_bold.h>
#include <builtinFonts/lexenddeca_16_regular.h>
#include <builtinFonts/lexenddeca_18_bold.h>
#include <builtinFonts/lexenddeca_18_regular.h>
#include <builtinFonts/lexenddeca_22_bold.h>
#include <zlib.h>

#include <cstdio>
#include <string>
#include <vector>

namespace {

enum FontId { F10 = 10, F12 = 12, F14 = 14, F16 = 16, F18 = 18, F22 = 22 };

EpdFont l10r(&lexenddeca_10_regular), l10b(&lexenddeca_10_bold);
EpdFont l12r(&lexenddeca_12_regular), l12b(&lexenddeca_12_bold);
EpdFont l14r(&lexenddeca_14_regular), l14b(&lexenddeca_14_bold);
EpdFont l16r(&lexenddeca_16_regular), l16b(&lexenddeca_16_bold);
EpdFont l18r(&lexenddeca_18_regular), l18b(&lexenddeca_18_bold);
EpdFont l22b(&lexenddeca_22_bold);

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

const ink::Tabs TABS(int sel) { return {{"Hôm nay", "Thư viện", "Pokémon", "Ứng dụng", "Cài đặt"}, sel}; }

// Area between the header and the bottom bar.
struct Frame {
  int top;
  int bottom;
};

Frame chrome(const GfxRenderer& r, const ink::Theme& t, int tab, const char* const hints[4]) {
  ink::statusBar(r, t, "08:42 · T2 30/11", t.touch ? "Wi-Fi · 82%" : "82%");
  int top = t.statusH;
  int bottom;
  if (t.touch) {
    bottom = ink::tabBar(r, t, TABS(tab));
  } else {
    top = ink::tabStrip(r, t, top, TABS(tab)) + t.gap;
    bottom = ink::keyHints(r, t, hints);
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
  const char* hints[4] = {"Về", "Mở", "<", ">"};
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
    int ty = ink::overline(r, t, tx, y + t.pad, "ĐỌC TIẾP");
    ink::textFit(r, t.cardTitle, tx, ty, "Atomic Habits", tw);
    ty += r.getLineHeight(t.cardTitle.id);
    ink::textFit(r, t.secondary, tx, ty, "Chương 3 · 42% · còn 14 phút", tw);
    const char* goal = "25/30 ph";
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
    int ty = ink::overline(r, t, tx, y + (petH - petText) / 2, "BẠN ĐỒNG HÀNH");
    ink::textFit(r, t.cardTitle, tx, ty, "Pikachu · Lv 18", tw);
    const char* left = "còn 12 ph đọc";
    const int lw = ink::textWidth(r, t.secondary, left);
    const int by = ty + r.getLineHeight(t.cardTitle.id) + r.getLineHeight(t.secondary.id) / 2;
    const int barH = ink::mm(t, 1.2f);
    ink::progressBar(r, t, tx, by - barH / 2, tw - lw - t.pad, barH, 640);
    ink::text(r, t.secondary, tx + tw - lw, ink::textTopForCentre(r, t.secondary, by), left);
  }
  y += petH + t.gap / 2;
  ink::row(r, t, x, y, w, "2 huấn luyện viên đang chờ", nullptr, {false, true, true});
  y += t.rowH + t.gap;

  // Recent books.
  y = ink::overline(r, t, x, y, "GẦN ĐÂY") + t.gap / 2;
  const int cols = 3;
  const int cw = (w - (cols - 1) * t.gap) / cols;
  const int ch = std::min(cw * 8 / 5, f.bottom - t.gap - y);
  const Color shades[3] = {Color::Black, Color::DarkGray, Color::LightGray};
  const char* titles[3] = {"Thiên Đạo Hôm Nay Không Đi Làm", "Vũ Động Càn Khôn", "Truyện Kiều"};
  for (int i = 0; i < cols; ++i) cover(r, t, x + i * (cw + t.gap), y, cw, ch, shades[i], titles[i]);
}

void settingsCategories(const GfxRenderer& r, const ink::Theme& t) {
  const char* hints[4] = {"Về", "Mở", "< tab", "tab >"};
  const Frame f = chrome(r, t, 4, hints);
  const int x = t.margin, w = r.getScreenWidth() - 2 * t.margin;
  int y = f.top;
  if (t.touch) y = ink::screenTitle(r, t, y, "Cài đặt");
  r.fillRect(x, y, w, t.border, true);
  y += t.border;
  struct Cat {
    ink::Icon icon;
    const char* label;
    const char* summary;
  } cats[] = {
      {ink::Icon::Book, "Đọc sách", "cỡ 18 · Bitter · căn đều · chân trang %"},
      {ink::Icon::Display, "Màn hình, đèn và nguồn", "đèn 55% ấm 40 · tắt hẳn sau 30 phút ngủ"},
      {ink::Icon::Gesture, t.touch ? "Phím và cử chỉ" : "Phím bấm", "phím âm lượng lật trang · mép màn chỉnh đèn"},
      {ink::Icon::Pokemon, "Pokémon", "bật · báo khi lên cấp"},
      {ink::Icon::Wifi, "Kết nối", "Wi-Fi NWS · KOReader · thư viện mạng"},
      {ink::Icon::Device, "Hệ thống", "Tiếng Việt · giờ · cập nhật 2.1.0 · giới thiệu"},
  };
  for (int i = 0; i < 6 && y + t.bigRowH <= f.bottom; ++i) {
    ink::categoryRow(r, t, x, y, w, cats[i].icon, cats[i].label, cats[i].summary, !t.touch && i == 1);
    y += t.bigRowH;
  }
}

void settingsReading(const GfxRenderer& r, const ink::Theme& t) {
  const char* hints[4] = {"Về", "Đổi", "<", ">"};
  const Frame f = chrome(r, t, 4, hints);
  const int x = t.margin, w = r.getScreenWidth() - 2 * t.margin;
  int y = ink::subScreenTitle(r, t, f.top, "Cài đặt", t.touch ? "Đọc sách" : "Cài đặt › Đọc sách");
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
  int cy = rowAt(0, "Cỡ chữ", nullptr, false);
  ink::stepper(r, t, right, cy, "18", sel == 0);
  rowAt(1, "Phông chữ", "Bitter", true);
  cy = rowAt(2, "Khoảng cách dòng", nullptr, false);
  ink::stepper(r, t, right, cy, "1,4", sel == 2);
  const char* align[] = {"Đều", "Trái"};
  cy = rowAt(3, "Căn lề", nullptr, false);
  ink::segmented(r, t, right, cy, align, 2, 0, sel == 3);
  const char* margins[] = {"Hẹp", "Vừa", "Rộng"};
  cy = rowAt(4, "Lề trang", nullptr, false);
  ink::segmented(r, t, right, cy, margins, 3, 1, sel == 4);
  cy = rowAt(5, "Gạch nối từ", nullptr, false);
  ink::toggle(r, t, right, cy, true, sel == 5);
  cy = rowAt(6, "Chữ đậm hơn", nullptr, false);
  ink::toggle(r, t, right, cy, false, sel == 6);
  rowAt(7, "Chân trang", "% · tên chương", true);
  if (y + t.rowH <= f.bottom) {
    cy = rowAt(8, "Mục tiêu mỗi ngày", nullptr, false);
    ink::stepper(r, t, right, cy, "30 ph", sel == 8);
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
  ink::textCentred(r, t.title, 0, sw, nameY, "Xteink Pokemon", ink);
  ink::textCentred(r, t.secondary, 0, sw, nameY + r.getLineHeight(t.title.id), "Đọc sách · nuôi Pokémon", ink);
  ink::textCentred(r, t.caption, 0, sw, sh - ink::mm(t, 8.0f), status, ink);
}
void bootScreen(const GfxRenderer& r, const ink::Theme& t) { logoScreen(r, t, false, "Đang khởi động · 1.9.1"); }
void sleepScreen(const GfxRenderer& r, const ink::Theme& t) { logoScreen(r, t, true, "Đang ngủ"); }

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
    r.insertFont(F18, EpdFontFamily(&l18r, &l18b));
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
