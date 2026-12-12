#include "ComicConvert.h"

#include <algorithm>
#include <vector>
#include <cmath>
#include <cstring>

namespace comic::convert {
namespace {

void put16(uint8_t* out, const uint32_t value) {
  out[0] = static_cast<uint8_t>(value);
  out[1] = static_cast<uint8_t>(value >> 8);
}
void put32(uint8_t* out, const uint32_t value) {
  put16(out, value);
  put16(out + 2, value >> 16);
}
void put64(uint8_t* out, const uint64_t value) {
  put32(out, static_cast<uint32_t>(value));
  put32(out + 4, static_cast<uint32_t>(value >> 32));
}

YieldHook yieldHook = nullptr;
inline void yieldNow() {
  if (yieldHook) yieldHook();
}

// The same ordered dither as the image decoders (DitherUtils.h), so converted screens look like the CBZ reader's.
constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
uint8_t ditherLevel(const uint8_t gray, const int x, const int y) {  // 0 black ... 3 white
  int adjusted = gray + (BAYER[y & 3][x & 3] - 8) * 5;
  adjusted = std::clamp(adjusted, 0, 255);
  return adjusted < 64 ? 0 : adjusted < 128 ? 1 : adjusted < 192 ? 2 : 3;
}

// `rect` of the gray scaled to outWidth x outHeight: area average when shrinking, bilinear when enlarging.
void resample(const uint8_t* gray, const int sourceWidth, const Rect& rect, const int outWidth, const int outHeight,
              uint8_t* out) {
  const double sx = static_cast<double>(rect.width) / outWidth;
  const double sy = static_cast<double>(rect.height) / outHeight;
  if (sx >= 1.0 && sy >= 1.0) {
    std::vector<int> xs(outWidth + 1);
    for (int x = 0; x <= outWidth; x++) xs[x] = rect.x + std::min(rect.width, static_cast<int>(x * sx));
    for (int y = 0; y < outHeight; y++) {
      const int y0 = rect.y + static_cast<int>(y * sy);
      const int y1 = std::max(y0 + 1, rect.y + std::min(rect.height, static_cast<int>((y + 1) * sy)));
      for (int x = 0; x < outWidth; x++) {
        const int x0 = xs[x], x1 = std::max(xs[x] + 1, xs[x + 1]);
        uint32_t sum = 0;
        for (int yy = y0; yy < y1; yy++) {
          const uint8_t* row = gray + static_cast<size_t>(yy) * sourceWidth;
          for (int xx = x0; xx < x1; xx++) sum += row[xx];
        }
        out[static_cast<size_t>(y) * outWidth + x] = static_cast<uint8_t>(sum / ((y1 - y0) * (x1 - x0)));
      }
      if ((y & 15) == 15) yieldNow();
    }
    return;
  }
  // Bilinear in 8-bit fixed point: the positions and weights worked out once per column and per row. A double per
  // pixel is done in software on the S31 and took seconds a screen for a small panel enlarged to the screen.
  struct Tap {
    int x0, x1, w;  // the two source columns and the second one's weight in 1/256
  };
  std::vector<Tap> taps(outWidth);
  for (int x = 0; x < outWidth; x++) {
    const double fx = std::clamp((x + 0.5) * sx - 0.5, 0.0, rect.width - 1.0);
    const int x0 = static_cast<int>(fx);
    taps[x] = Tap{x0, std::min(x0 + 1, rect.width - 1), static_cast<int>((fx - x0) * 256.0 + 0.5)};
  }
  for (int y = 0; y < outHeight; y++) {
    const double fy = std::clamp((y + 0.5) * sy - 0.5, 0.0, rect.height - 1.0);
    const int y0 = static_cast<int>(fy), y1 = std::min(y0 + 1, rect.height - 1);
    const int wy = static_cast<int>((fy - y0) * 256.0 + 0.5);
    const uint8_t* row0 = gray + static_cast<size_t>(rect.y + y0) * sourceWidth + rect.x;
    const uint8_t* row1 = gray + static_cast<size_t>(rect.y + y1) * sourceWidth + rect.x;
    uint8_t* line = out + static_cast<size_t>(y) * outWidth;
    for (int x = 0; x < outWidth; x++) {
      const Tap& t = taps[x];
      const int top = row0[t.x0] * (256 - t.w) + row0[t.x1] * t.w;
      const int bottom = row1[t.x0] * (256 - t.w) + row1[t.x1] * t.w;
      line[x] = static_cast<uint8_t>((top * (256 - wy) + bottom * wy + 32768) >> 16);
    }
    if ((y & 15) == 15) yieldNow();
  }
}

Rect clampRect(Rect r, const int width, const int height) {
  const int x0 = std::clamp(r.x, 0, width), y0 = std::clamp(r.y, 0, height);
  const int x1 = std::clamp(r.x + r.width, x0, width), y1 = std::clamp(r.y + r.height, y0, height);
  return Rect{x0, y0, x1 - x0, y1 - y0};
}

}  // namespace

std::vector<Screen> planPage(const int sourceWidth, const int sourceHeight, const std::vector<Rect>& panels,
                             const Layout layout, const bool rightToLeft) {
  const Rect whole{0, 0, sourceWidth, sourceHeight};
  const bool turned = layout == Layout::Landscape;
  if (isDoublePage(sourceWidth, sourceHeight)) {
    if (layout != Layout::Portrait) return {Screen{whole, true}};
    const int half = sourceWidth / 2;
    const Screen left{Rect{0, 0, half, sourceHeight}, false};
    const Screen right{Rect{half, 0, sourceWidth - half, sourceHeight}, false};
    return rightToLeft ? std::vector<Screen>{right, left} : std::vector<Screen>{left, right};
  }
  std::vector<Screen> screens;
  for (const Rect& panel : panels) {
    const Rect r = clampRect(panel, sourceWidth, sourceHeight);
    if (r.width > 0 && r.height > 0) screens.push_back(Screen{r, turned});
  }
  if (screens.empty()) screens.push_back(Screen{whole, turned});
  return screens;
}

void panelValues(const uint8_t* gray, const int sourceWidth, const int sourceHeight, const int width, const int height,
                 uint8_t* values) {
  resample(gray, sourceWidth, Rect{0, 0, sourceWidth, sourceHeight}, width, height, values);
  const size_t pixels = static_cast<size_t>(width) * height;
  for (size_t i = 0; i < pixels; i++) {
    const uint8_t g = values[i];
    values[i] = g < 64 ? 0 : g < 128 ? 1 : g < 200 ? 2 : 3;
  }
}

void drawScreen(const uint8_t* gray, const int sourceWidth, const int sourceHeight, const Screen& screen,
                const int screenWidth, const int screenHeight, uint8_t* out) {
  memset(out, 0xFF, static_cast<size_t>(screenWidth) * screenHeight);
  const Rect r = clampRect(screen.source, sourceWidth, sourceHeight);
  if (r.width <= 0 || r.height <= 0) return;
  // The area the part is fitted into: the screen, or the screen turned (landscape) for a turned screen.
  const int boxWidth = screen.turned ? screenHeight : screenWidth;
  const int boxHeight = screen.turned ? screenWidth : screenHeight;
  const double scale = std::min({static_cast<double>(boxWidth) / r.width, static_cast<double>(boxHeight) / r.height,
                                 static_cast<double>(MAX_UPSCALE)});
  const int width = std::clamp(static_cast<int>(std::lround(r.width * scale)), 1, boxWidth);
  const int height = std::clamp(static_cast<int>(std::lround(r.height * scale)), 1, boxHeight);
  std::vector<uint8_t> scaled(static_cast<size_t>(width) * height);
  resample(gray, sourceWidth, r, width, height, scaled.data());
  const int left = (boxWidth - width) / 2, top = (boxHeight - height) / 2;
  for (int y = 0; y < height; y++) {
    const uint8_t* row = scaled.data() + static_cast<size_t>(y) * width;
    if (!screen.turned) {
      memcpy(out + static_cast<size_t>(top + y) * screenWidth + left, row, width);
      continue;
    }
    // Landscape point (lx, ly) on the portrait buffer, turned the way GfxRenderer's LandscapeClockwise draws it.
    const int ly = top + y;
    for (int x = 0; x < width; x++) {
      const int lx = left + x;
      out[static_cast<size_t>(boxWidth - 1 - lx) * screenWidth + ly] = row[x];
    }
    if ((y & 31) == 31) yieldNow();
  }
}

void setYieldHook(const YieldHook hook) { yieldHook = hook; }

size_t xthBytes(const int width, const int height) {
  return ((static_cast<size_t>(width) * height + 7) / 8) * 2;
}

// The planes are column-major (a byte holds eight rows of one column), so they are filled eight rows at a time:
// each byte is put together in registers and stored once. Bit by bit straight into PSRAM took about 3 s a screen on
// the Plus (684x1216) and starved the idle task (task watchdog, 2026-12-12).
void packXth(const uint8_t* gray, const int width, const int height, uint8_t* planes) {
  const size_t planeBytes = xthBytes(width, height) / 2;
  memset(planes, 0, planeBytes * 2);
  uint8_t* plane1 = planes;
  uint8_t* plane2 = planes + planeBytes;
  const size_t columnBytes = (static_cast<size_t>(height) + 7) / 8;
  // Dither level (0 black ... 3 white) to the XTH value (0 white, 1 dark gray, 2 light gray, 3 black).
  constexpr uint8_t XTH_VALUE[4] = {3, 1, 2, 0};
  for (int y0 = 0; y0 < height; y0 += 8) {
    const int rows = std::min(8, height - y0);
    for (int x = 0; x < width; x++) {
      uint8_t bits1 = 0, bits2 = 0;
      for (int k = 0; k < rows; k++) {
        const int y = y0 + k;
        const uint8_t value = XTH_VALUE[ditherLevel(gray[static_cast<size_t>(y) * width + x], x, y)];
        const uint8_t mask = static_cast<uint8_t>(0x80 >> k);
        if (value & 2) bits1 |= mask;
        if (value & 1) bits2 |= mask;
      }
      const size_t at = static_cast<size_t>(width - 1 - x) * columnBytes + y0 / 8;
      plane1[at] |= bits1;
      plane2[at] |= bits2;
    }
    if ((y0 & 63) == 56) yieldNow();
  }
}

size_t levelBytes(const int width, const int height) { return (static_cast<size_t>(width) * height + 1) / 2; }

uint8_t grayLevel16(const uint8_t gray, const int x, const int y) {
  static constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const int threshold = (BAYER[y & 3][x & 3] * 2 + 1) * 255 / 32;
  const int level = (gray * 15 + threshold) / 255;
  return static_cast<uint8_t>(level > 15 ? 15 : level);
}

void packLevels(const uint8_t* gray, const int width, const int height, uint8_t* planes, uint8_t* levels) {
  const size_t planeBytes = xthBytes(width, height) / 2;
  memset(planes, 0, planeBytes * 2);
  memset(levels, 0, levelBytes(width, height));
  uint8_t* plane1 = planes;
  uint8_t* plane2 = planes + planeBytes;
  const size_t columnBytes = (static_cast<size_t>(height) + 7) / 8;
  constexpr uint8_t XTH_VALUE[4] = {3, 1, 2, 0};
  // grayLevel16 for each of the 16 Bayer cells and 256 grays, worked out once a screen (no division per pixel).
  std::vector<uint8_t> table(16 * 256);
  for (int cell = 0; cell < 16; cell++) {
    for (int g = 0; g < 256; g++) {
      table[cell * 256 + g] = grayLevel16(static_cast<uint8_t>(g), cell & 3, cell >> 2);
    }
  }
  // Eight rows at a time, as packXth: each plane byte stored once.
  for (int y0 = 0; y0 < height; y0 += 8) {
    const int rows = std::min(8, height - y0);
    for (int x = 0; x < width; x++) {
      uint8_t bits1 = 0, bits2 = 0;
      for (int k = 0; k < rows; k++) {
        const int y = y0 + k;
        const size_t index = static_cast<size_t>(y) * width + x;
        const uint8_t level = table[((y & 3) * 4 + (x & 3)) * 256 + gray[index]];
        levels[index / 2] |= static_cast<uint8_t>((index & 1) ? level : level << 4);
        const uint8_t value = XTH_VALUE[levelCode(level)];
        const uint8_t mask = static_cast<uint8_t>(0x80 >> k);
        if (value & 2) bits1 |= mask;
        if (value & 1) bits2 |= mask;
      }
      const size_t at = static_cast<size_t>(width - 1 - x) * columnBytes + y0 / 8;
      plane1[at] |= bits1;
      plane2[at] |= bits2;
    }
    if ((y0 & 63) == 56) yieldNow();
  }
}

void header(uint8_t* out, const uint32_t pageCount, const bool rightToLeft, const uint64_t pageTableOffset,
            const uint64_t chapterOffset) {
  memset(out, 0, HEADER_BYTES);
  put32(out, 0x48435458);  // "XTCH"
  out[4] = 1;              // version 1.0
  put16(out + 6, pageCount);
  out[8] = rightToLeft ? 1 : 0;
  out[9] = 1;  // metadata: title and author follow the header
  out[11] = chapterOffset != 0 ? 1 : 0;
  put64(out + 0x10, HEADER_BYTES);
  put64(out + 0x18, pageTableOffset);
  put64(out + 0x20, FIRST_PAGE_OFFSET);
  put64(out + 0x30, chapterOffset);  // read as 64 bits (with the padding after it)
}

namespace {
// Copies at most capacity - 1 bytes of text, not splitting a UTF-8 sequence; the rest stays zero.
void putText(uint8_t* out, const size_t capacity, const std::string_view text) {
  size_t length = std::min(text.size(), capacity - 1);
  while (length > 0 && length < text.size() && (static_cast<uint8_t>(text[length]) & 0xC0) == 0x80) length--;
  memset(out, 0, capacity);
  memcpy(out, text.data(), length);
}
}  // namespace

void metadata(uint8_t* out, const std::string_view title, const std::string_view author) {
  putText(out, TITLE_BYTES, title);
  putText(out + TITLE_BYTES, AUTHOR_BYTES, author);
}

void pageHeader(uint8_t* out, const int width, const int height) {
  memset(out, 0, PAGE_HEADER_BYTES);
  put32(out, 0x00485458);  // "XTH\0"
  put16(out + 4, static_cast<uint32_t>(width));
  put16(out + 6, static_cast<uint32_t>(height));
  put32(out + 10, static_cast<uint32_t>(xthBytes(width, height)));
}

void tableEntry(uint8_t* out, const uint64_t offset, const uint32_t size, const int width, const int height) {
  put64(out, offset);
  put32(out + 8, size);
  put16(out + 12, static_cast<uint32_t>(width));
  put16(out + 14, static_cast<uint32_t>(height));
}

void chapterRow(uint8_t* out, const std::string_view name, const uint32_t firstScreen, const uint32_t lastScreen) {
  memset(out, 0, CHAPTER_ROW_BYTES);
  putText(out, 80, name.empty() ? std::string_view("-") : name);
  put16(out + 0x50, firstScreen + 1);
  put16(out + 0x52, lastScreen + 1);
}

}  // namespace comic::convert
