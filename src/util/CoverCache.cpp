#include "util/CoverCache.h"

#include <AppVersion.h>
#include <Arduino.h>
#include <Bitmap.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalStorage.h>
#include <JpegToBmpConverter.h>
#include <PngToBmpConverter.h>
#include <Logging.h>
#include <Memory.h>
#include <Xtc.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include "CrossPointSettings.h"
#include "components/UITheme.h"
#include "library/LibraryScan.h"

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <esp_heap_caps.h>
#endif

namespace cover_cache {
namespace {

constexpr char LOG_PATH[] = "/.crosspoint/cover-ram-log.txt";
constexpr char LOG_OLD_PATH[] = "/.crosspoint/cover-ram-log.old.txt";
constexpr char LOG_HEADER[] = "# ms,version,device,place,event,free,block,psram_block,ms_taken,detail\n";
constexpr size_t MAX_LOG_BYTES = 32u * 1024u;

const char* deviceName() {
#if defined(BOARD_HAS_PSRAM)
  return "psram";
#else
  return gpio.deviceIsX3() ? "x3" : "x4";
#endif
}

uint32_t psramBlock() {
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  if (psramHeapAvailable()) return static_cast<uint32_t>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
#endif
  return 0;
}

const char* baseName(const std::string& path) {
  const auto slash = path.find_last_of('/');
  return slash == std::string::npos ? path.c_str() : path.c_str() + slash + 1;
}

const char* resultName(const Result r) {
  switch (r) {
    case Result::Made:
      return "made";
    case Result::AlreadyThere:
      return "there";
    case Result::NoRoom:
      return "no_room";
    case Result::Cancelled:
      return "cancelled";
    case Result::Later:
      return "later";
    case Result::Failed:
      break;
  }
  return "failed";
}

// The pixels a cover put on the screen, kept so the next draw of the same cover in the same box skips the card and
// the shrinking (PLAN 157: the Plus spent ~0.6 s on the Carousel's five covers, every time Today was shown). Only on
// readers with PSRAM; a bit per pixel of the drawn box.
struct Drawn {
  std::string key;
  int offX = 0, offY = 0, w = 0, h = 0;  // the drawn box, relative to the box asked for
  int hL = 0, hR = 0;                    // tilted covers: the edges' heights (0 for a flat one)
  uint8_t* bits = nullptr;
  uint32_t lastUse = 0;
};

#if defined(BOARD_HAS_PSRAM) && defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
constexpr size_t DRAWN_MAX = 24;
constexpr size_t DRAWN_MAX_BYTES = 512 * 1024;
std::vector<Drawn> drawnCovers;
uint32_t drawnClock = 0;

uint8_t* allocDrawnBits(const size_t bytes) {
  if (!psramHeapAvailable()) return nullptr;
  return static_cast<uint8_t*>(heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}
void freeDrawnBits(uint8_t* bits) { heap_caps_free(bits); }
#else
constexpr size_t DRAWN_MAX = 0;
constexpr size_t DRAWN_MAX_BYTES = 0;
std::vector<Drawn> drawnCovers;
uint32_t drawnClock = 0;
uint8_t* allocDrawnBits(size_t) { return nullptr; }
void freeDrawnBits(uint8_t*) {}
#endif

size_t drawnBytes(const int w, const int h) { return static_cast<size_t>((w + 7) / 8) * static_cast<size_t>(h); }

const Drawn* findDrawn(const std::string& key) {
  for (auto& d : drawnCovers) {
    if (d.key == key) {
      d.lastUse = ++drawnClock;
      return &d;
    }
  }
  return nullptr;
}

// Takes `bits` (drawnBytes(w, h)); drops the least recently drawn covers to stay under the limits.
void keepDrawn(std::string key, uint8_t* bits, const int offX, const int offY, const int w, const int h, const int hL,
               const int hR) {
  if (!bits) return;
  const size_t bytes = drawnBytes(w, h);
  size_t total = bytes;
  for (const auto& d : drawnCovers) total += drawnBytes(d.w, d.h);
  while (!drawnCovers.empty() && (drawnCovers.size() >= DRAWN_MAX || total > DRAWN_MAX_BYTES)) {
    auto oldest = std::min_element(drawnCovers.begin(), drawnCovers.end(),
                                   [](const Drawn& a, const Drawn& b) { return a.lastUse < b.lastUse; });
    total -= drawnBytes(oldest->w, oldest->h);
    freeDrawnBits(oldest->bits);
    drawnCovers.erase(oldest);
  }
  if (DRAWN_MAX == 0 || total > DRAWN_MAX_BYTES) {
    freeDrawnBits(bits);
    return;
  }
  Drawn d;
  d.key = std::move(key);
  d.offX = offX;
  d.offY = offY;
  d.w = w;
  d.h = h;
  d.hL = hL;
  d.hR = hR;
  d.bits = bits;
  d.lastUse = ++drawnClock;
  drawnCovers.push_back(std::move(d));
}

// Draws a kept cover at the box (x, y): its black pixels, then what the first draw did around them.
void replayDrawn(const GfxRenderer& renderer, const Drawn& d, const int x, const int y) {
  const int bx = x + d.offX, by = y + d.offY;
  const int stride = (d.w + 7) / 8;
  for (int ry = 0; ry < d.h; ++ry) {
    const uint8_t* row = d.bits + static_cast<size_t>(ry) * stride;
    for (int byte = 0; byte < stride; ++byte) {
      uint8_t v = row[byte];
      while (v) {
        const int bit = __builtin_ctz(v);
        renderer.drawPixel(bx + byte * 8 + bit, by + ry, true);
        v &= static_cast<uint8_t>(v - 1);
      }
    }
  }
}

inline void markDrawn(uint8_t* bits, const int w, const int rx, const int ry) {
  if (bits) bits[static_cast<size_t>(ry) * ((w + 7) / 8) + (rx >> 3)] |= static_cast<uint8_t>(1u << (rx & 7));
}

// A 1-bit cover drawn smaller: the renderer's own scaling keeps any black pixel of a block, which darkens a dithered
// picture. Here each screen pixel takes the share of black in its block, dithered again with a 4x4 Bayer matrix.
// Memory: one accumulator per screen column.
bool drawShrunk1Bit(const GfxRenderer& renderer, const Bitmap& bitmap, const int x, const int y, const int dw,
                    const int dh, uint8_t* record = nullptr) {
  static constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const int bw = bitmap.getWidth(), bh = bitmap.getHeight();
  auto out = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>((bw + 3) / 4));
  auto raw = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(bitmap.getRowBytes()));
  auto black = makeUniqueNoThrow<uint16_t[]>(static_cast<size_t>(dw));
  auto cols = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(dw));
  // The screen column of each stored column, worked out once (a 64-bit division per pixel took ~0.2 s a cover on
  // the Plus; PLAN 157).
  auto colOf = makeUniqueNoThrow<uint16_t[]>(static_cast<size_t>(bw));
  if (!out || !raw || !black || !cols || !colOf) return false;
  for (int ox = 0; ox < dw; ++ox) {
    black[ox] = 0;
    cols[ox] = 0;
  }
  for (int sx = 0; sx < bw; ++sx) {
    colOf[sx] = static_cast<uint16_t>(static_cast<int64_t>(sx) * dw / bw);
    ++cols[colOf[sx]];
  }

  int rowOut = -1, rows = 0;
  const auto flush = [&]() {
    if (rowOut < 0 || rows == 0) return;
    const int sy = y + rowOut;
    for (int ox = 0; ox < dw; ++ox) {
      const int area = cols[ox] * rows;
      if (area > 0 && black[ox] * 16 > BAYER[rowOut & 3][ox & 3] * area + area / 2) {
        renderer.drawPixel(x + ox, sy, true);
        markDrawn(record, dw, ox, rowOut);
      }
      black[ox] = 0;
    }
    rows = 0;
  };
  for (int r = 0; r < bh; ++r) {
    if (bitmap.readNextRow(out.get(), raw.get()) != BmpReaderError::Ok) return false;
    const int srcY = bitmap.isTopDown() ? r : bh - 1 - r;
    const int oy = static_cast<int>(static_cast<int64_t>(srcY) * dh / bh);
    if (oy != rowOut) {
      flush();
      rowOut = oy;
    }
    ++rows;
    for (int sx = 0; sx < bw; ++sx) {
      const uint8_t val = (out[sx >> 2] >> (6 - (sx & 3) * 2)) & 0x3;
      if (val < 3) ++black[colOf[sx]];
    }
  }
  flush();
  renderer.preserveImagePolarity(x, y, dw, dh);
  return true;
}

// A cover turned away from the viewer: as drawShrunk1Bit, each screen pixel takes the share of ink in its block of
// the stored cover (a grey counts by its level, so 2-bit covers do not turn black), but every column has its own
// height, from hL at the left edge to hR at the right, centred on the taller edge.
bool drawTiltedBitmap(const GfxRenderer& renderer, const Bitmap& bitmap, const int x, const int y, const int dw,
                      const int hL, const int hR, uint8_t* record = nullptr) {
  static constexpr uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
  const int bw = bitmap.getWidth(), bh = bitmap.getHeight();
  const int hMax = std::max(hL, hR);
  auto out = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>((bw + 3) / 4));
  auto raw = makeUniqueNoThrow<uint8_t[]>(static_cast<size_t>(bitmap.getRowBytes()));
  auto ink = makeUniqueNoThrow<uint32_t[]>(static_cast<size_t>(dw));
  auto cols = makeUniqueNoThrow<uint16_t[]>(static_cast<size_t>(dw));
  auto rows = makeUniqueNoThrow<uint16_t[]>(static_cast<size_t>(dw));
  auto colH = makeUniqueNoThrow<int16_t[]>(static_cast<size_t>(dw));
  auto rowOut = makeUniqueNoThrow<int16_t[]>(static_cast<size_t>(dw));
  auto colOf = makeUniqueNoThrow<uint16_t[]>(static_cast<size_t>(bw));  // as in drawShrunk1Bit
  if (!out || !raw || !ink || !cols || !rows || !colH || !rowOut || !colOf) return false;
  for (int ox = 0; ox < dw; ++ox) {
    ink[ox] = 0;
    cols[ox] = 0;
    rows[ox] = 0;
    rowOut[ox] = -1;
    colH[ox] = static_cast<int16_t>(dw == 1 ? hL : hL + (hR - hL) * ox / (dw - 1));
  }
  for (int sx = 0; sx < bw; ++sx) {
    colOf[sx] = static_cast<uint16_t>(static_cast<int64_t>(sx) * dw / bw);
    ++cols[colOf[sx]];
  }

  const auto flush = [&](const int ox) {
    if (rowOut[ox] >= 0 && rows[ox] > 0) {
      const uint32_t area = static_cast<uint32_t>(cols[ox]) * rows[ox] * 3;
      const int sy = y + (hMax - colH[ox]) / 2 + rowOut[ox];
      if (area > 0 && ink[ox] * 16 > BAYER[sy & 3][ox & 3] * area + area / 2) {
        renderer.drawPixel(x + ox, sy, true);
        markDrawn(record, dw, ox, sy - y);
      }
    }
    ink[ox] = 0;
    rows[ox] = 0;
  };
  for (int r = 0; r < bh; ++r) {
    if (bitmap.readNextRow(out.get(), raw.get()) != BmpReaderError::Ok) return false;
    const int srcY = bitmap.isTopDown() ? r : bh - 1 - r;
    for (int ox = 0; ox < dw; ++ox) {
      const int oy = srcY * colH[ox] / bh;  // both under 2^12: no overflow in 32 bits
      if (oy != rowOut[ox]) {
        flush(ox);
        rowOut[ox] = static_cast<int16_t>(oy);
      }
      ++rows[ox];
    }
    for (int sx = 0; sx < bw; ++sx) {
      const uint8_t val = (out[sx >> 2] >> (6 - (sx & 3) * 2)) & 0x3;
      ink[colOf[sx]] += 3 - val;
    }
  }
  for (int ox = 0; ox < dw; ++ox) {
    flush(ox);
    renderer.preserveImagePolarity(x + ox, y + (hMax - colH[ox]) / 2, 1, colH[ox]);
  }
  return true;
}

bool drawFile(const GfxRenderer& renderer, const std::string& path, const int x, const int y, const int w,
              const int h) {
  if (path.empty()) return false;
  char sizes[32];
  snprintf(sizes, sizeof(sizes), "|%dx%d", w, h);
  std::string key = path + sizes;
  if (const Drawn* kept = findDrawn(key)) {
    replayDrawn(renderer, *kept, x, y);
    const int dx = x + kept->offX, dy = y + kept->offY;
    renderer.preserveImagePolarity(dx, dy, kept->w, kept->h);
    renderer.drawRect(dx, dy, kept->w, kept->h, 1, true);
    return true;
  }
  if (!Storage.exists(path.c_str())) return false;
  FsFile file;
  if (!Storage.openFileForRead("CVR", path, file)) return false;
  Bitmap bitmap(file);
  bool drawn = false;
  if (bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getWidth() > 0 && bitmap.getHeight() > 0) {
    // Fit and centre: the stored cover is 2:3, a box may be a little narrower or wider.
    const int bw = bitmap.getWidth(), bh = bitmap.getHeight();
    int dw = w, dh = h;
    if (bw > w || bh > h) {
      if (static_cast<int64_t>(w) * bh <= static_cast<int64_t>(h) * bw) {
        dh = std::max(1, static_cast<int>(static_cast<int64_t>(bh) * w / bw));
      } else {
        dw = std::max(1, static_cast<int>(static_cast<int64_t>(bw) * h / bh));
      }
    } else {
      dw = bw;
      dh = bh;
    }
    const int dx = x + (w - dw) / 2, dy = y + (h - dh) / 2;
    // A 1-bit cover at its own size goes the same way when it can be kept (each black pixel drawn as it is).
    uint8_t* record = bitmap.is1Bit() ? allocDrawnBits(drawnBytes(dw, dh)) : nullptr;
    drawn = (bitmap.is1Bit() && (dw < bw || dh < bh || record))
                ? drawShrunk1Bit(renderer, bitmap, dx, dy, dw, dh, record)
                : renderer.drawBitmap(bitmap, dx, dy, dw, dh);
    if (drawn) {
      renderer.drawRect(dx, dy, dw, dh, 1, true);
      keepDrawn(std::move(key), record, dx - x, dy - y, dw, dh, 0, 0);
    } else {
      freeDrawnBits(record);
    }
  }
  file.close();
  return drawn;
}

}  // namespace

Size storedSize(const GfxRenderer& renderer) {
  const int shortSide = std::min(renderer.getScreenWidth(), renderer.getScreenHeight());
  const int w = shortSide * 55 / 100;
  return {w, w * 3 / 2};
}

std::string storedPath(const std::string& coverTemplate, const GfxRenderer& renderer) {
  if (coverTemplate.empty()) return {};
  const Size s = storedSize(renderer);
  return UITheme::getCoverThumbPath(coverTemplate, s.w, s.h, false);
}

uint32_t largestBlock() { return std::max<uint32_t>(ESP.getMaxAllocHeap(), psramBlock()); }

bool roomForDecode() { return largestBlock() >= MIN_BLOCK_FOR_DECODE; }

// ".nocover", not the first build's ".none": that build marked books whose cover it decoded with the wrong decoder.
bool knownWithoutCover(const std::string& storedCoverPath) {
  return !storedCoverPath.empty() && Storage.exists((storedCoverPath + ".nocover").c_str());
}

namespace {
bool (*s_cancelCheck)(void*) = nullptr;
void* s_cancelContext = nullptr;
}  // namespace

void setCancelCheck(bool (*check)(void* context), void* context) {
  s_cancelCheck = check;
  s_cancelContext = context;
}

Result make(const std::string& bookPath, const std::string& coverTemplate, GfxRenderer& renderer, const char* place,
            const Epub* loaded, bool (*cancel)(void* context), void* cancelContext) {
  // The decoders' cancel hooks and timings are shared: one make at a time (the background task and the reader).
  static std::mutex makeMutex;
  std::lock_guard<std::mutex> makeLock(makeMutex);
  const bool background = cancel != nullptr;
  // Checked first: no card access while waiting.
  if (std::strcmp(place, "reader") != 0) {
    bool busy = millis() < BOOT_SETTLE_MS;
    // The X3 / X4: no cover while a scan has the RAM. Not in the simulator: its scan behaves as the S3's and waits for
    // the page's covers (cover_worker::wantsCard()), which would then never come.
#if !defined(BOARD_HAS_PSRAM) && !defined(SIMULATOR)
    busy = busy || library_scan::running();
#endif
    if (busy) return Result::Later;
  }
  const std::string path = storedPath(coverTemplate, renderer);
  if (path.empty()) return Result::Failed;
  if (Storage.exists(path.c_str())) return Result::AlreadyThere;
  if (knownWithoutCover(path)) return Result::Failed;
  if (!roomForDecode()) {
    logRam(place, "no_room", baseName(bookPath));
    return Result::NoRoom;
  }
  const Size s = storedSize(renderer);
  const uint32_t blockBefore = largestBlock();
  const unsigned long start = millis();
  bool made = false;
  // The screen's input test for this make only (the reader passes none).
  bool (*check)(void*) = background ? cancel
                         : (s_cancelCheck && std::strcmp(place, "reader") != 0) ? s_cancelCheck
                                                                                : nullptr;
  void* checkContext = background ? cancelContext : s_cancelContext;
  JpegToBmpConverter::setCancelCheck(check, checkContext);
  PngToBmpConverter::setCancelCheck(check, checkContext);
  Epub::setThumbCancelCheck(check, checkContext);
  // A background make leaves the screen's font caches alone (they belong to the main loop).
  const GfxRenderer* fontOwner = background ? nullptr : &renderer;
  Epub::lastThumbCancelled = false;
  Epub::lastThumbNoCover = false;
  if (FsHelpers::hasEpubExtension(bookPath)) {
    if (loaded) {
      made = loaded->generateThumbBmp(s.w, s.h, fontOwner, SETTINGS.getReaderFontId());
    } else {
      auto epub = makeUniqueNoThrow<Epub>(bookPath, "/.crosspoint");
      made = epub && epub->generateThumbBmpFromSource(s.w, s.h, fontOwner, SETTINGS.getReaderFontId());
    }
  } else if (FsHelpers::hasXtcExtension(bookPath)) {
    auto xtc = makeUniqueNoThrow<Xtc>(bookPath, "/.crosspoint");
    made = xtc && xtc->load() && xtc->generateThumbBmp(static_cast<uint16_t>(s.w), static_cast<uint16_t>(s.h));
  }
  const bool cancelled =
      JpegToBmpConverter::wasCancelled() || PngToBmpConverter::wasCancelled() || Epub::lastThumbCancelled;
  JpegToBmpConverter::setCancelCheck(nullptr, nullptr);
  PngToBmpConverter::setCancelCheck(nullptr, nullptr);
  Epub::setThumbCancelCheck(nullptr, nullptr);
  Result result = made ? Result::Made : Result::Failed;
  if (!made && cancelled) result = Result::Cancelled;
  if (result == Result::Failed && FsHelpers::hasEpubExtension(bookPath) && Epub::lastThumbNoCover) {
    // The book names no cover picture: trying again cannot help (a big package took ~3 s a try on the X3).
    FsFile marker;
    if (Storage.openFileForWrite("CVR", path + ".nocover", marker)) marker.close();
  } else if (result == Result::Failed && blockBefore >= MIN_BLOCK_FOR_DECODE + 16u * 1024u) {
    // Room to spare for the decode, so the file is likely at fault. The second such failure marks the book for good
    // (a single one may still be memory taken during the decode); until then each visit retries once.
    const std::string first = path + ".failed1";
    const bool again = Storage.exists(first.c_str());
    FsFile marker;
    if (Storage.openFileForWrite("CVR", again ? path + ".nocover" : first, marker)) marker.close();
  }
  // Phases (EPUB): package read, cover copied out / sniffed, decode.
  const Epub::ThumbTimings phases = FsHelpers::hasEpubExtension(bookPath) ? Epub::lastThumbTimings : Epub::ThumbTimings{};
  char detail[176];
  snprintf(detail, sizeof(detail), "opf=%u src=%u dec=%u %s before_block=%u", static_cast<unsigned>(phases.parseMs),
           static_cast<unsigned>(phases.sourceMs), static_cast<unsigned>(phases.decodeMs), baseName(bookPath),
           static_cast<unsigned>(blockBefore));
  logRam(place, resultName(result), detail, static_cast<long>(millis() - start));
  return result;
}

bool draw(const GfxRenderer& renderer, const std::string& coverTemplate, const int x, const int y, const int w,
          const int h) {
  if (coverTemplate.empty() || w <= 0 || h <= 0) return false;
  if (drawFile(renderer, storedPath(coverTemplate, renderer), x, y, w, h)) return true;
  // A cover an older firmware made at exactly this box: use it rather than decode again.
  return drawFile(renderer, UITheme::getCoverThumbPath(coverTemplate, w, h, false), x, y, w, h);
}

void drawTiltedOutline(const GfxRenderer& renderer, const int x, const int y, const int w, const int hL,
                       const int hR) {
  if (w <= 1 || hL <= 1 || hR <= 1) return;
  const int hMax = std::max(hL, hR);
  const int topL = y + (hMax - hL) / 2, topR = y + (hMax - hR) / 2;
  const int right = x + w - 1;
  renderer.drawLine(x, topL, right, topR, true);
  renderer.drawLine(x, topL + hL - 1, right, topR + hR - 1, true);
  renderer.drawLine(x, topL, x, topL + hL - 1, true);
  renderer.drawLine(right, topR, right, topR + hR - 1, true);
}

bool drawTilted(const GfxRenderer& renderer, const std::string& coverTemplate, const int x, const int y, const int w,
                const int hL, const int hR) {
  if (coverTemplate.empty() || w <= 0 || hL <= 0 || hR <= 0) return false;
  const std::string path = storedPath(coverTemplate, renderer);
  if (path.empty()) return false;
  const int hMax = std::max(hL, hR);
  char sizes[48];
  snprintf(sizes, sizeof(sizes), "|t%dx%d,%d", w, hL, hR);
  std::string key = path + sizes;
  if (const Drawn* kept = findDrawn(key)) {
    replayDrawn(renderer, *kept, x, y);
    for (int ox = 0; ox < w; ++ox) {
      const int ch = w == 1 ? hL : hL + (hR - hL) * ox / (w - 1);
      renderer.preserveImagePolarity(x + ox, y + (hMax - ch) / 2, 1, ch);
    }
    drawTiltedOutline(renderer, x, y, w, hL, hR);
    return true;
  }
  if (!Storage.exists(path.c_str())) return false;
  FsFile file;
  if (!Storage.openFileForRead("CVR", path, file)) return false;
  Bitmap bitmap(file);
  uint8_t* record = allocDrawnBits(drawnBytes(w, hMax));
  const bool drawn = bitmap.parseHeaders() == BmpReaderError::Ok && bitmap.getWidth() > 0 &&
                     bitmap.getHeight() > 0 && drawTiltedBitmap(renderer, bitmap, x, y, w, hL, hR, record);
  file.close();
  if (drawn) {
    drawTiltedOutline(renderer, x, y, w, hL, hR);
    keepDrawn(std::move(key), record, 0, 0, w, hMax, hL, hR);
  } else {
    freeDrawnBits(record);
  }
  return drawn;
}

void logRam(const char* place, const char* event, const char* detail, const long durationMs) {
  const uint32_t freeHeap = ESP.getFreeHeap();
  const uint32_t block = ESP.getMaxAllocHeap();
  const uint32_t pblock = psramBlock();
  char line[320];
  const int len = snprintf(line, sizeof(line), "%lu,%s,%s,%s,%s,%u,%u,%u,%ld,%s\n", millis(), AppVersion::version(),
                           deviceName(), place, event, static_cast<unsigned>(freeHeap), static_cast<unsigned>(block),
                           static_cast<unsigned>(pblock), durationMs, detail ? detail : "");
  if (len <= 0 || static_cast<size_t>(len) >= sizeof(line)) return;
  LOG_INF("CVR", "%s", line);

  Storage.ensureDirectoryExists("/.crosspoint");
  HalFile file = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return;
  if (file.size() >= MAX_LOG_BYTES) {
    file.close();
    Storage.remove(LOG_OLD_PATH);
    Storage.rename(LOG_PATH, LOG_OLD_PATH);
    file = Storage.open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
    if (!file) return;
  }
  if (file.size() == 0) file.write(LOG_HEADER, sizeof(LOG_HEADER) - 1);
  file.write(line, static_cast<size_t>(len));
  file.close();
}

}  // namespace cover_cache
