/**
 * XtcReaderActivity.cpp
 *
 * XTC ebook reader activity implementation
 * Displays pre-rendered XTC pages on e-ink display
 */

#include "XtcReaderActivity.h"

#include "comic/ComicConversion.h"

#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <I18n.h>
#include <Memory.h>
#include <OwnedFileRead.h>
#include <OwnedFileSwap.h>

#include <algorithm>
#include <optional>
#include <vector>

#if defined(CROSSINK_COMIC)
#include <Comic.h>
#include <Epub/blocks/ImageBlock.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#endif

#include "BookStatsActivity.h"
#include "BookStatsTracking.h"
#include "ComicBackground.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "FeatureToggles.h"
#include "EpubReaderPercentSelectionActivity.h"
#include "GlobalActions.h"
#include "MappedInputManager.h"
#include "QuickActions.h"
#include "ReaderRefreshScope.h"
#include "ReaderUtils.h"
#include "ReadingSessionStats.h"
#include "RecentBooksStore.h"
#include "XtcReaderChapterSelectionActivity.h"
#include "XtcReaderMenuActivity.h"
#include "XtcReaderNavigation.h"
#include "activities/boot_sleep/SleepCoverAssets.h"
#include "activities/util/ConfirmationActivity.h"
#include "components/UITheme.h"
#include "fontIds.h"
#if defined(CROSSINK_ENABLE_POKEMON)
#include "pokemon/PokemonService.h"
#endif
#include "ReadingCompanions.h"
#include "util/BookCacheUtils.h"
#include "util/CoverCache.h"
#include "util/CoverWorker.h"

#if defined(CROSSINK_COMIC)
std::atomic<bool> comic_background::stopRequested{false};
static bool comicStopPolled() { return comic_background::stopRequested.load(std::memory_order_relaxed); }
#endif

namespace {
constexpr unsigned long MIN_READING_STATS_PAGE_MS = 2000UL;
constexpr uint16_t MIN_TIME_LEFT_PACE_SAMPLE_COUNT = 3;

std::string confirmationHeading(const StrId actionLabelId) {
  return std::string(tr(STR_CONFIRM)) + ": " + std::string(I18N.get(actionLabelId));
}

void drawToast(const GfxRenderer& renderer, const char* msg) {
  constexpr int toastPadX = 20;
  constexpr int toastPadY = 12;
  const bool toastBackgroundBlack = ReaderUtils::readerForegroundBlack();
  const int msgW = renderer.getTextWidth(UI_10_FONT_ID, msg);
  const int msgH = renderer.getLineHeight(UI_10_FONT_ID);
  const int toastW = msgW + toastPadX * 2;
  const int toastH = msgH + toastPadY * 2;
  const int toastX = (renderer.getScreenWidth() - toastW) / 2;
  const int toastY = (renderer.getScreenHeight() - toastH) / 2;
  renderer.fillRect(toastX, toastY, toastW, toastH, toastBackgroundBlack);
  renderer.drawRect(toastX, toastY, toastW, toastH, !toastBackgroundBlack);
  renderer.drawText(UI_10_FONT_ID, toastX + toastPadX, toastY + toastPadY, msg, !toastBackgroundBlack);
  renderer.displayBuffer();
}

// Where an XTC / XTCH page lands on the screen. A page made for this screen is drawn 1:1; a page of another size
// (an XTCH made for the X4's 480x800 shown on the Plus's 684x1216) is scaled to fit, keeping its shape, and centred.
// Source pixel (x, y) covers screen columns xs[x]..xs[x+1]-1 and rows ys[y]..ys[y+1]-1: the ranges split the shown
// area with no overlap, so every screen pixel belongs to one source pixel (a shrink skips source pixels whose range
// is empty). That keeps the XTCH Msb pass's toggles right.
// xteink-pokemon: the 2x2 zoom of an XTC page, as the CBZ reader's (comic::zoomTile): tile `index` 0-3 in reading
// order (right to left: top right first), each a little over half the page each way (10% overlap).
struct XtcZoomTile {
  int x = 0, y = 0, width = 0, height = 0;
};
XtcZoomTile computeXtcZoomTile(const int pageWidth, const int pageHeight, const int index, const bool rightToLeft) {
  XtcZoomTile r;
  r.width = std::min(pageWidth, (pageWidth * 55 + 99) / 100);
  r.height = std::min(pageHeight, (pageHeight * 55 + 99) / 100);
  const bool second = (index % 2) == 1;
  const bool right = rightToLeft ? !second : second;
  r.x = right ? pageWidth - r.width : 0;
  r.y = index >= 2 ? pageHeight - r.height : 0;
  return r;
}
constexpr int XTC_ZOOM_TILES = 4;

class XtcPageFit {
 public:
  // xteink-pokemon: with a crop (cropWidth > 0), only that part of the page is fitted to the screen (the 2x2 zoom);
  // source pixels outside it cover no screen pixel.
  XtcPageFit(const uint16_t pageWidth, const uint16_t pageHeight, const int screenWidth, const int screenHeight,
             const int cropX = 0, const int cropY = 0, const int cropWidth = 0, const int cropHeight = 0) {
    const bool cropped = cropWidth > 0 && cropHeight > 0;
    if (pageWidth == 0 || pageHeight == 0 || screenWidth <= 0 || screenHeight <= 0 ||
        (!cropped && pageWidth == screenWidth && pageHeight == screenHeight)) {
      return;
    }
    const uint32_t partX = cropped ? static_cast<uint32_t>(cropX) : 0;
    const uint32_t partY = cropped ? static_cast<uint32_t>(cropY) : 0;
    const uint32_t partWidth = cropped ? static_cast<uint32_t>(cropWidth) : pageWidth;
    const uint32_t partHeight = cropped ? static_cast<uint32_t>(cropHeight) : pageHeight;
    // Scale = num / den, the smaller of screenWidth / partWidth and screenHeight / partHeight.
    uint32_t num = static_cast<uint32_t>(screenWidth), den = partWidth;
    if (static_cast<uint32_t>(screenHeight) * partWidth < static_cast<uint32_t>(screenWidth) * partHeight) {
      num = static_cast<uint32_t>(screenHeight);
      den = partHeight;
    }
    const int shownWidth = static_cast<int>(partWidth * num / den);
    const int shownHeight = static_cast<int>(partHeight * num / den);
    const int left = (screenWidth - shownWidth) / 2;
    const int top = (screenHeight - shownHeight) / 2;
    xs_.resize(static_cast<size_t>(pageWidth) + 1);
    ys_.resize(static_cast<size_t>(pageHeight) + 1);
    for (uint32_t i = 0; i <= pageWidth; i++) {
      const uint32_t in = std::min(std::max(i, partX), partX + partWidth) - partX;
      xs_[i] = static_cast<uint16_t>(left + in * num / den);
    }
    for (uint32_t i = 0; i <= pageHeight; i++) {
      const uint32_t in = std::min(std::max(i, partY), partY + partHeight) - partY;
      ys_[i] = static_cast<uint16_t>(top + in * num / den);
    }
    scaled_ = true;
  }

  bool scaled() const { return scaled_; }

  // Calls fn(screenX, screenY) for every screen pixel that source pixel (x, y) covers.
  template <typename Fn>
  void forEach(const uint16_t x, const uint16_t y, Fn&& fn) const {
    if (!scaled_) {
      fn(static_cast<int>(x), static_cast<int>(y));
      return;
    }
    for (int sy = ys_[y]; sy < ys_[y + 1]; sy++) {
      for (int sx = xs_[x]; sx < xs_[x + 1]; sx++) fn(sx, sy);
    }
  }

 private:
  bool scaled_ = false;
  std::vector<uint16_t> xs_;
  std::vector<uint16_t> ys_;
};

enum class XtchRenderPass { Base, Lsb, Msb };

bool streamXtchRenderPass(const Xtc& xtc, const uint32_t pageIndex, const uint16_t pageWidth, const uint16_t pageHeight,
                          GfxRenderer& renderer, const XtchRenderPass pass, const XtcPageFit& fit) {
  const size_t planeSize = (static_cast<size_t>(pageWidth) * pageHeight + 7) / 8;
  const size_t colBytes = (pageHeight + 7) / 8;
  const xtc::XtcError error =
      xtc.loadPageStreaming(pageIndex, [&](const uint8_t* data, const size_t size, const size_t offset) {
        for (size_t i = 0; i < size; i++) {
          const size_t absoluteOffset = offset + i;
          const bool secondPlane = absoluteOffset >= planeSize;
          const size_t planeOffset = secondPlane ? absoluteOffset - planeSize : absoluteOffset;
          const size_t colIndex = planeOffset / colBytes;
          if (colIndex >= pageWidth) continue;

          const uint16_t x = static_cast<uint16_t>(pageWidth - 1 - colIndex);
          const uint16_t yBase = static_cast<uint16_t>((planeOffset % colBytes) * 8);
          for (uint8_t bit = 0; bit < 8 && yBase + bit < pageHeight; bit++) {
            const uint16_t y = static_cast<uint16_t>(yBase + bit);
            const bool bitSet = ((data[i] >> (7 - bit)) & 1) != 0;
            switch (pass) {
              case XtchRenderPass::Base:
                // Applying both planes onto a white buffer produces bit1 OR bit2.
                if (bitSet) fit.forEach(x, y, [&](const int sx, const int sy) { renderer.drawPixel(sx, sy, true); });
                break;
              case XtchRenderPass::Lsb:
                // Starting black, plane 1 clears candidates and plane 2 removes
                // false positives, leaving white only for XTH value 1.
                if (!bitSet) {
                  fit.forEach(x, y, [&](const int sx, const int sy) { renderer.drawPixel(sx, sy, secondPlane); });
                }
                break;
              case XtchRenderPass::Msb:
                // XTH values 1 and 2 are bit1 XOR bit2. Plane 1 seeds the
                // framebuffer; set plane-2 bits then toggle those pixels.
                if (!secondPlane && bitSet) {
                  fit.forEach(x, y, [&](const int sx, const int sy) { renderer.drawPixel(sx, sy, false); });
                } else if (secondPlane && bitSet) {
                  fit.forEach(x, y, [&](const int sx, const int sy) {
                    renderer.drawPixel(sx, sy, !renderer.isPixelBlack(sx, sy));
                  });
                }
                break;
            }
          }
        }
      });
  if (error == xtc::XtcError::OK) return true;
  LOG_ERR("XTR", "Failed to stream XTCH page %lu: %s", pageIndex, xtc::errorToString(error));
  return false;
}
// xteink-pokemon: a converted comic's 16 gray levels (PLAN 147), laid during the MSB pass on a panel with them
// (Metalio Plus). Each level's 2-bit tone is the one the page's bits drew there (comic::convert::levelCode), so the
// panel driver lays it only where the page still shows that tone (not under the status bar).
void streamXtchLevels(const Xtc& xtc, const uint32_t pageIndex, const uint16_t pageWidth, const uint16_t pageHeight,
                      GfxRenderer& renderer, const XtcPageFit& fit) {
  // Called for the MSB plane only. Not gray16Pass(): this reader draws its planes in BW mode (then copies them), or
  // into a whole-screen strip (the deferred path, DeferredGrayscale.h); the levels go to their own buffer by physical
  // position either way.
  if (!renderer.gray16Enabled() || renderer.isDisplayInverted()) return;
  xtc.loadPageLevelsStreaming(pageIndex, [&](const uint8_t* data, const size_t size, const size_t offset) {
    for (size_t i = 0; i < size; i++) {
      for (int half = 0; half < 2; half++) {
        const size_t pixel = (offset + i) * 2 + half;
        const uint16_t x = static_cast<uint16_t>(pixel % pageWidth);
        const uint16_t y = static_cast<uint16_t>(pixel / pageWidth);
        if (y >= pageHeight) return;
        const uint8_t level = half == 0 ? data[i] >> 4 : data[i] & 0x0F;
        const uint8_t code = static_cast<uint8_t>((level * 3 + 7) / 15);
        fit.forEach(x, y, [&](const int sx, const int sy) {
          int phyX, phyY;
          if (renderer.toPhysical(sx, sy, phyX, phyY)) renderer.putGray16(phyX, phyY, code, level);
        });
      }
    }
  });
}

#if defined(CROSSINK_COMIC)
// ImageBlock asks for a page's image by its "source path": here the page number in decimal.
void setComicImageSource(const Xtc* xtc) {
  if (!xtc) {
    ImageBlock::setExtractor(nullptr, nullptr, nullptr);
    return;
  }
  ImageBlock::setExtractor(
      const_cast<Xtc*>(xtc),
      [](void* context, const char* source, const char* destination) {
        return static_cast<const Xtc*>(context)->extractComicPage(static_cast<uint32_t>(strtoul(source, nullptr, 10)),
                                                                  destination);
      },
      nullptr,
      [](void* context, const char* source, size_t& size) {
        size = 0;
        uint8_t* data =
            static_cast<const Xtc*>(context)->readComicPage(static_cast<uint32_t>(strtoul(source, nullptr, 10)), &size);
        if (!data) size = 0;
        return HeapByteBuffer(data);
      });
}

// Where a contrast step's whole pages are kept, 100 pages a folder (a FAT folder of thousands of files is slow to
// search).
std::string comicPagesDir(const Xtc& xtc, const uint8_t contrast) {
  return xtc.getCachePath() + "/pages_c" + std::to_string(contrast);
}

std::string comicPageBucket(const Xtc& xtc, const uint8_t contrast, const uint32_t page) {
  return comicPagesDir(xtc, contrast) + "/" + std::to_string(page / 100);
}

// The cached image path of a page; the decoder picks itself by the extension, the pixel cache sits beside it as
// <name>_<kind>.pxc. A whole page: pages_c<k>/<page / 100>/p<n>.<ext> (its size is checked from the cache's header,
// so a page drawn at another size is decoded again). A zoomed page: z<n>_<w>x<h>_c<k>.<ext>; a panel zoomed on its
// own, the piece of that page kept: z<n>_<w>x<h>_<x>_<y>_<pw>x<ph>_c<k>.<ext>.
std::string comicImagePath(const Xtc& xtc, const uint32_t page, const comic::Rect& rect, const uint8_t contrast,
                           const bool whole, const comic::Rect* crop = nullptr) {
  const char* const entryName = xtc.comicPageEntry(page);
  std::string ext = ".jpg";
  if (entryName) {
    const std::string_view entry(entryName);
    const size_t dot = entry.find_last_of('.');
    if (dot != std::string_view::npos) {
      ext = std::string(entry.substr(dot));
      for (char& ch : ext) ch = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
    }
  }
  // Each contrast step decodes to its own cache.
  if (whole) return comicPageBucket(xtc, contrast, page) + "/p" + std::to_string(page) + ext;
  std::string cropPart;
  if (crop) {
    cropPart = "_" + std::to_string(crop->x) + "_" + std::to_string(crop->y) + "_" + std::to_string(crop->width) + "x" +
               std::to_string(crop->height);
  }
  return xtc.getCachePath() + "/z" + std::to_string(page) + "_" + std::to_string(rect.width) + "x" +
         std::to_string(rect.height) + cropPart + "_c" + std::to_string(contrast) + ext;
}

// The tone curves of the contrast steps: grays darkened by a power curve (thin lines show stronger on e-ink), the
// lightest grays (paper) kept white.
const uint8_t* comicToneCurve(const uint8_t contrast) {
  static uint8_t curves[2][256];
  static bool built = false;
  if (contrast == 0 || contrast > 2) return nullptr;
  if (!built) {
    constexpr float kGamma[2] = {1.6f, 2.4f};
    constexpr float kPaper = 235.0f;
    for (int step = 0; step < 2; ++step) {
      for (int gray = 0; gray < 256; ++gray) {
        const float x = std::min(1.0f, static_cast<float>(gray) / kPaper);
        curves[step][gray] = static_cast<uint8_t>(std::pow(x, kGamma[step]) * 255.0f + 0.5f);
      }
    }
    built = true;
  }
  return curves[contrast - 1];
}

// How a page is shown: the image at the size it is drawn (its cache) and where it goes on the screen. A zoomed view
// draws the page larger than the screen, placed so that one of the 2x2 tiles fills it.
struct ComicView {
  std::string imagePath;
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  // Panel view: the panel's place on the screen; the rest is painted white.
  bool focused = false;
  comic::Rect focus;
  // A panel zoomed on its own: the page decoded at fullWidth x fullHeight, only the width x height piece at
  // (cropX, cropY) of it cached and drawn at x, y.
  bool cropped = false;
  int fullWidth = 0;
  int fullHeight = 0;
  int cropX = 0;
  int cropY = 0;
};

bool comicView(const Xtc& xtc, const GfxRenderer& renderer, const uint32_t page, const int zoomTile,
               const uint8_t contrast, ComicView& view) {
  uint16_t width = 0, height = 0;
  if (!xtc.comicPageSize(page, width, height)) return false;
  const int screenWidth = renderer.getScreenWidth();
  const int screenHeight = renderer.getScreenHeight();
  comic::Rect rect;
  if (zoomTile < 0) {
    rect = comic::fitRect(width, height, screenWidth, screenHeight);
  } else {
    const comic::Rect tile = comic::zoomTile(width, height, zoomTile, xtc.comicRightToLeft());
    if (tile.width <= 0 || tile.height <= 0) return false;
    const float scale = std::min(static_cast<float>(screenWidth) / static_cast<float>(tile.width),
                                 static_cast<float>(screenHeight) / static_cast<float>(tile.height));
    const int shownWidth = static_cast<int>(static_cast<float>(tile.width) * scale + 0.5f);
    const int shownHeight = static_cast<int>(static_cast<float>(tile.height) * scale + 0.5f);
    rect.width = static_cast<int>(static_cast<float>(width) * scale + 0.5f);
    rect.height = static_cast<int>(static_cast<float>(height) * scale + 0.5f);
    rect.x = (screenWidth - shownWidth) / 2 - static_cast<int>(static_cast<float>(tile.x) * scale + 0.5f);
    rect.y = (screenHeight - shownHeight) / 2 - static_cast<int>(static_cast<float>(tile.y) * scale + 0.5f);
  }
  if (rect.width <= 0 || rect.height <= 0 || rect.width > INT16_MAX || rect.height > INT16_MAX) return false;
  view.x = rect.x;
  view.y = rect.y;
  view.width = rect.width;
  view.height = rect.height;
  view.imagePath = comicImagePath(xtc, page, rect, contrast, zoomTile < 0);
  if (zoomTile < 0) {
    const std::string bucket = comicPageBucket(xtc, contrast, page);
    if (!Storage.exists(bucket.c_str())) Storage.mkdir(bucket.c_str());
  }
  return true;
}

ImageBlock comicBlock(const ComicView& view, const uint32_t page) {
  ImageBlock block(view.imagePath, std::to_string(page), static_cast<int16_t>(view.width),
                   static_cast<int16_t>(view.height));
  if (view.cropped) block.setCrop(view.fullWidth, view.fullHeight, view.cropX, view.cropY);
  return block;
}

bool drawComicView(GfxRenderer& renderer, const ComicView& view, const uint32_t page) {
  if (!comicBlock(view, page).render(renderer, view.x, view.y, true, true)) return false;
  if (view.focused) {
    const int screenWidth = renderer.getScreenWidth(), screenHeight = renderer.getScreenHeight();
    const comic::Rect& f = view.focus;
    ImageBlock::paintWhite(renderer, 0, 0, screenWidth, f.y);
    ImageBlock::paintWhite(renderer, 0, f.y + f.height, screenWidth, screenHeight - f.y - f.height);
    ImageBlock::paintWhite(renderer, 0, f.y, f.x, f.height);
    ImageBlock::paintWhite(renderer, f.x + f.width, f.y, screenWidth - f.x - f.width, f.height);
  }
  return true;
}

// Draws a page fitted to the screen in the renderer's current mode. Returns false when the page cannot be read.
bool drawComicImage(const Xtc& xtc, GfxRenderer& renderer, const uint32_t page) {
  ComicView view;
  return comicView(xtc, renderer, page, -1, 0, view) && drawComicView(renderer, view, page);
}

// Decodes a view into its pixel cache (nothing drawn). True when its cache is there afterwards.
bool decodeComicView(GfxRenderer& renderer, const ComicView& view, const uint32_t page, const char* why) {
  const unsigned long started = millis();
  const bool cached = comicBlock(view, page).decodeToCache(renderer);
  LOG_INF("CBZ", "page %u %s: decoded in %lu ms (%s)", static_cast<unsigned>(page), why, millis() - started,
          cached ? "ok" : "failed");
  return cached;
}

// The largest zoom for a panel, times the page's fitted size (a small panel fills the screen up to this), and how far
// past the image's own pixels it may go (upscaled panels are softer; also keeps a decode block inside the cache band).
constexpr float COMIC_PANEL_MAX_ZOOM = 4.0f;
constexpr float COMIC_PANEL_MAX_SOURCE_ZOOM = 2.0f;
// Panels that already nearly fill the screen at the page's own size are shown from the page's cache (shifted to the
// middle), without a decode of their own.
constexpr float COMIC_PANEL_MIN_ZOOM = 1.05f;

// How a panel is shown: zoomed on its own to fit the screen (at most maxZoom times the page's fitted size): the page
// decoded at that zoom with only the panel kept, in a cache of its own. A panel that nearly fills the screen already
// is the page's own cache, placed so the panel sits in the middle.
bool comicPanelView(const Xtc& xtc, const GfxRenderer& renderer, const uint32_t page, const comic::Rect& panel,
                    const int fitWidth, const int fitHeight, const float maxZoom, const uint8_t contrast,
                    ComicView& view) {
  const int screenWidth = renderer.getScreenWidth();
  const int screenHeight = renderer.getScreenHeight();
  if (panel.width <= 0 || panel.height <= 0) return false;
  const float scale = comic::panelScale(panel, screenWidth, screenHeight, maxZoom);
  if (scale < COMIC_PANEL_MIN_ZOOM) {
    if (!comicView(xtc, renderer, page, -1, contrast, view)) return false;
    const int shownWidth = std::min(panel.width, screenWidth), shownHeight = std::min(panel.height, screenHeight);
    view.x = (screenWidth - shownWidth) / 2 - panel.x;
    view.y = (screenHeight - shownHeight) / 2 - panel.y;
    view.focused = true;
    view.focus = comic::Rect{(screenWidth - shownWidth) / 2, (screenHeight - shownHeight) / 2, shownWidth, shownHeight};
    return true;
  }
  const int fullWidth = static_cast<int>(static_cast<float>(fitWidth) * scale + 0.5f);
  const int fullHeight = static_cast<int>(static_cast<float>(fitHeight) * scale + 0.5f);
  const int x0 = std::max(0, static_cast<int>(static_cast<float>(panel.x) * scale));
  const int y0 = std::max(0, static_cast<int>(static_cast<float>(panel.y) * scale));
  const int x1 = std::min(fullWidth, static_cast<int>(static_cast<float>(panel.x + panel.width) * scale + 0.5f));
  const int y1 = std::min(fullHeight, static_cast<int>(static_cast<float>(panel.y + panel.height) * scale + 0.5f));
  const int width = std::min(x1 - x0, screenWidth), height = std::min(y1 - y0, screenHeight);
  if (width <= 0 || height <= 0 || fullWidth > INT16_MAX || fullHeight > INT16_MAX) return false;
  view.cropped = true;
  view.fullWidth = fullWidth;
  view.fullHeight = fullHeight;
  view.cropX = x0;
  view.cropY = y0;
  view.width = width;
  view.height = height;
  view.x = (screenWidth - width) / 2;
  view.y = (screenHeight - height) / 2;
  view.focused = true;
  view.focus = comic::Rect{view.x, view.y, width, height};
  const comic::Rect crop{x0, y0, width, height};
  view.imagePath = comicImagePath(xtc, page, comic::Rect{0, 0, fullWidth, fullHeight}, contrast, false, &crop);
  return true;
}

// A double page (wider than tall) on a portrait screen is drawn in landscape: the renderer turns for as long as the
// guard lives (the page, its grey passes and its cache all use the turned coordinates), then turns back.
class ComicOrientation {
 public:
  ComicOrientation(GfxRenderer& renderer, const Xtc& xtc, const uint32_t page, const bool basePortrait)
      : renderer(renderer), saved(renderer.getOrientation()) {
    uint16_t width = 0, height = 0;
    if (basePortrait && xtc.comicPageSize(page, width, height) && comic::isDoublePage(width, height)) {
      renderer.setOrientation(GfxRenderer::LandscapeClockwise);
      turned = true;
    }
  }
  // A double page drawn turned: shown whole, never in panels.
  bool turnedToLandscape() const { return turned; }
  ~ComicOrientation() { renderer.setOrientation(saved); }
  ComicOrientation(const ComicOrientation&) = delete;
  ComicOrientation& operator=(const ComicOrientation&) = delete;

 private:
  GfxRenderer& renderer;
  GfxRenderer::Orientation saved;
  bool turned = false;
};

// Removes a page's extracted image and every pixel cache made from it.
void removeComicImage(const std::string& imagePath) {
  const size_t dot = imagePath.rfind('.');
  const std::string base = dot == std::string::npos ? imagePath : imagePath.substr(0, dot);
  for (const char* suffix : {"_g16_v1.pxc", "_gray_v5.pxc", "_mono_v2.pxc", "_gray_v4.pxc", "_mono_v1.pxc"}) {
    const std::string path = base + suffix;
    if (Storage.exists(path.c_str())) Storage.remove(path.c_str());
  }
  if (Storage.exists(imagePath.c_str())) Storage.remove(imagePath.c_str());
}

// A page's panels, kept on the card beside its whole page (pages_c<k>/<page / 100>/k<n>.pnl): "CPN1", the page's
// fitted width and height, right-to-left (1 byte), the count (1 byte), then x, y, width, height per panel; numbers
// are 16-bit little-endian.
constexpr char COMIC_PANELS_MAGIC[4] = {'C', 'P', 'N', '1'};

std::string comicPanelsPath(const Xtc& xtc, const uint8_t contrast, const uint32_t page) {
  return comicPageBucket(xtc, contrast, page) + "/k" + std::to_string(page) + ".pnl";
}

bool readComicPanels(const std::string& path, const int width, const int height, const bool rightToLeft,
                     std::vector<comic::Rect>& rects) {
  rects.clear();
  if (!Storage.exists(path.c_str())) return false;
  FsFile file;
  if (!Storage.openFileForRead("CBZ", path, file)) return false;
  uint8_t head[10] = {};
  bool ok = file.read(head, sizeof(head)) == static_cast<int>(sizeof(head)) &&
            memcmp(head, COMIC_PANELS_MAGIC, sizeof(COMIC_PANELS_MAGIC)) == 0 && (head[4] | head[5] << 8) == width &&
            (head[6] | head[7] << 8) == height && (head[8] != 0) == rightToLeft && head[9] <= comic::MAX_PANELS;
  for (int i = 0; ok && i < head[9]; i++) {
    uint8_t r[8];
    ok = file.read(r, sizeof(r)) == static_cast<int>(sizeof(r));
    if (ok) rects.push_back(comic::Rect{r[0] | r[1] << 8, r[2] | r[3] << 8, r[4] | r[5] << 8, r[6] | r[7] << 8});
  }
  file.close();
  if (!ok) rects.clear();
  return ok;
}

void writeComicPanels(const std::string& path, const int width, const int height, const bool rightToLeft,
                      const std::vector<comic::Rect>& rects) {
  std::vector<uint8_t> data(COMIC_PANELS_MAGIC, COMIC_PANELS_MAGIC + sizeof(COMIC_PANELS_MAGIC));
  const auto put16 = [&data](const int value) {
    data.push_back(static_cast<uint8_t>(value & 0xFF));
    data.push_back(static_cast<uint8_t>((value >> 8) & 0xFF));
  };
  put16(width);
  put16(height);
  data.push_back(rightToLeft ? 1 : 0);
  data.push_back(static_cast<uint8_t>(rects.size()));
  for (const comic::Rect& r : rects) {
    put16(r.x);
    put16(r.y);
    put16(r.width);
    put16(r.height);
  }
  FsFile file;
  if (!Storage.openFileForWrite("CBZ", path, file)) return;
  file.write(data.data(), data.size());
  file.close();
}

// Decodes a page's whole view into its cache (again when it was there) keeping each pixel's gray before dithering,
// finds the panels on that gray (dithering breaks thin gutters and frames) and keeps them on the card. False when the
// page cannot be decoded; without memory for the gray the page is decoded alone and has no panels.
bool findComicPanels(GfxRenderer& renderer, const Xtc& xtc, const uint32_t page, const ComicView& whole,
                     const uint8_t contrast, std::vector<comic::Rect>& rects) {
  rects.clear();
  const size_t pixels = static_cast<size_t>(whole.width) * static_cast<size_t>(whole.height);
  auto* gray = static_cast<uint8_t*>(malloc(pixels));
  if (!gray) {
    LOG_ERR("CBZ", "page %u: no memory for panels (%u bytes)", static_cast<unsigned>(page),
            static_cast<unsigned>(pixels));
    return decodeComicView(renderer, whole, page, "panels");
  }
  memset(gray, 0xFF, pixels);
  const unsigned long started = millis();
  const bool decoded = comicBlock(whole, page).decodeToCache(renderer, true, gray);
  const unsigned long found = millis();
  if (decoded && !comicStopPolled()) {
    for (size_t i = 0; i < pixels; i++) {
      const uint8_t g = gray[i];
      gray[i] = g < 64 ? 0 : g < 128 ? 1 : g < 200 ? 2 : 3;
    }
    rects = comic::findPanels(gray, whole.width, whole.height, xtc.comicRightToLeft());
    writeComicPanels(comicPanelsPath(xtc, contrast, page), whole.width, whole.height, xtc.comicRightToLeft(), rects);
  }
  free(gray);
  LOG_INF("CBZ", "page %u panels: decoded in %lu ms, %u panels found in %lu ms", static_cast<unsigned>(page),
          found - started, static_cast<unsigned>(rects.size()), millis() - found);
  return decoded;
}

// Background decodes (the page ahead, preparing): the decoders poll the stop request while this guard lives.
class ComicBackgroundWork {
 public:
  explicit ComicBackgroundWork(std::atomic<bool>& busy) : busy_(busy) {
    comic_background::stopRequested = false;
    busy_ = true;
    ImageBlock::setStopCheck(&comicStopPolled);
  }
  ~ComicBackgroundWork() {
    ImageBlock::setStopCheck(nullptr);
    busy_ = false;
  }
  bool stopped() const { return comicStopPolled(); }

 private:
  std::atomic<bool>& busy_;
};

constexpr size_t COMIC_CACHED_ZOOMS = 4;  // a zoomed page, or the panel shown, the next one and the next page's first
// Background preparation (PLAN 144): a page is decoded once the reader has been left alone this long.
constexpr uint32_t COMIC_PREPARE_IDLE_MS = 5000;
#endif
}  // namespace

bool XtcReaderActivity::usesMenuButtonOrientation() const {
  return quickActionsPopup.isActive() ||
         (xtc && currentPage >= xtc->getPageCount() && endOfBookMenuActive.load(std::memory_order_relaxed));
}

void XtcReaderActivity::onEnter() {
  Activity::onEnter();
  showOpeningFeedback();

  if (!xtc) {
    return;
  }
  // A CBZ's own page decodes need the memory: no conversion while one is open (PLAN 147).
  if (xtc->isComic()) comic_convert::setComicReaderOpen(true);

  xtc->setupCacheDir();
#if defined(CROSSINK_COMIC)
  if (xtc->isComic()) {
    ImageBlock::clearSessionRenderFailures();
    setComicImageSource(xtc.get());
    loadComicSettings();
  }
#endif

  // Activate reader-specific front button mapping (if configured).
  mappedInput.setReaderMode(true);

  // Load saved progress
  loadProgress();

  stats = BookReadingStats::load(xtc->getCachePath());
  globalStats = GlobalReadingStats::load();
  bookStatsEnabled = BookStatsTracking::isBookEnabled(xtc->getCachePath());
  statsTrackingActive = SETTINGS.shouldTrackReadingStats() && bookStatsEnabled;
  paceDirty = false;
  pendingStatsCommit = false;
  sessionReadingSeconds = 0;
  statsCheckpointRevision = 0;
  dailyReadingSession.reset();
  readingSessionDates.reset();

  // Save current XTC as last opened book and add to recent books
  APP_STATE.openEpubPath = xtc->getPath();
  APP_STATE.saveToFile();
  if (!skipRecentBookUpdateOnEntry) {
    RECENT_BOOKS.addOrUpdateBook(xtc->getPath(), xtc->getTitle(), xtc->getAuthor(), xtc->getThumbBmpPath());
  }
  showOpeningFeedback();
  SleepCoverAssets::prepareXtc(*xtc);
  // The Library / Today / Carousel cover, made now if missing, while the heap has its largest blocks.
  cover_cache::logRam("reader", "open");
  if (!cover_worker::enabled()) cover_cache::make(xtc->getPath(), xtc->getThumbBmpPath(), renderer, "reader");

  reading_companions::beginSession(getCurrentBookPath(), getCurrentBookTitle());

  showOpeningFeedback();
  // Trigger first update
  requestUpdate();
}

void XtcReaderActivity::onExit() {
  mappedInput.setReaderTouchscreenOverride(false);
  Activity::onExit();
  comic_convert::setComicReaderOpen(false);

  mappedInput.setReaderMode(false);

  if (!flushQueuedProgress()) {
    LOG_ERR("XTR", "Failed to flush debounced reader progress on exit");
  }
  pluginEvents.exit(getCurrentBookPath(), getScreenshotInfo().progressPercent);

  APP_STATE.readerActivityLoadCount = 0;
  APP_STATE.saveToFile();

  finalizeReadingStatsOnExit();

  // Independent of any CrossInk reading-stats setting - Pokemon crediting is
  // its own feature. Flushes any not-yet-checkpointed credited minutes so a
  // normal exit loses nothing.
  reading_companions::flushOnExit(millis());

#if defined(CROSSINK_COMIC)
  if (xtc && xtc->isComic()) {
    setComicImageSource(nullptr);
    ImageBlock::setToneCurve(nullptr);
    ImageBlock::releaseSessionPixelCache();
  }
#endif
  xtc.reset();
}

void XtcReaderActivity::openReaderMenu() {
  bool hasChapters = false;
  XtcReaderComicOptions comicOptions;
  std::string title;
  {
    RenderLock lock(*this);
    if (!xtc) {
      return;
    }
    hasChapters = xtc->hasChapters() && xtc->getChapterCount() > 0;
    title = xtc->getTitle();
    comicOptions.isComic = xtc->isComic() && currentPage < xtc->getPageCount();
    comicOptions.xtcZoomable = !xtc->isComic() && currentPage < xtc->getPageCount();
    if (comicOptions.xtcZoomable) comicOptions.zoomed = xtcZoomTile >= 0;
#if defined(CROSSINK_COMIC)
    comicOptions.zoomed = comicZoomTile >= 0;
    comicOptions.contrast = comicContrast;
    comicOptions.rightToLeft = xtc->comicRightToLeft();
    comicOptions.panels = comicPanelMode;
    if (comicOptions.isComic) {
      if (comicPreparedContrast != comicContrast) loadComicPrepared();
      comicOptions.preparedPages = comicPreparedCount;
      comicOptions.pageCount = xtc->getPageCount();
      comicOptions.preparingAll = comicPrepareAll.load();
    }
#endif
  }

  pauseReadingStatsTimer("reader_menu");
  startActivityForResult(
      std::make_unique<XtcReaderMenuActivity>(renderer, mappedInput, std::move(title), hasChapters, stats.isCompleted,
                                              SETTINGS.shouldTrackReadingStats(), bookStatsEnabled, comicOptions),
      [this](const ActivityResult& result) {
        const auto* menu = std::get_if<MenuResult>(&result.data);
        if (result.isCancelled || menu == nullptr) {
          resumeReadingStatsTimer("reader_menu_return");
          requestUpdate();
          return;
        }
        onReaderMenuConfirm(menu->action);
      });
}

void XtcReaderActivity::loop() {
  if (mappedInput.hasPendingActivity() || RenderLock::peek()) statsSaveDelay.defer(millis());
  pluginEvents.pollWhenIdle(getCurrentBookPath());
  if (!xtc) {
    return;
  }
#if defined(CROSSINK_COMIC)
  if (xtc->isComic()) {
    const bool input = mappedInput.hasPendingActivity() || mappedInput.wasAnyPressed() || mappedInput.wasAnyReleased();
    if (input) comicLastActivityMs = millis();
    if (comicBackgroundBusy.load()) {
      // The render task is decoding in the background: the render lock below would hold this frame (and its input)
      // for seconds. Nothing to do without input; with it, the decode stops and this frame goes on.
      if (!input) return;
      comic_background::stop();
      const unsigned long waitStarted = millis();
      while (comicBackgroundBusy.load() && millis() - waitStarted < 2000) delay(2);
    }
    maybeTickComicPrepare();
  }
#endif
  // Checked every loop iteration (not just on page turns) so credited time
  // accrues, and gets checkpointed to disk, even across a long stretch of
  // reading without an actual page turn in between.
  reading_companions::checkpointIfDue(millis());
  syncStatsTrackingState();
  if (quickActionsPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  // Turns still waiting for the page being drawn; put back below when this one cannot run yet either.
  WaitingPageTurns turns = waitingPageTurns;
  waitingPageTurns = {};
  // This frame's own press, one turn at most: a short press that acts on the release shows up in the shortcut and in
  // wasReleased() below.
  bool nextPressed = false;
  bool prevPressed = false;

  const auto touch = ReaderUtils::detectTouchPageTurn(renderer, mappedInput, xtc->comicRightToLeft(), /*hasMenu=*/true);
  const int bottomHeight = UITheme::getReaderStatusBarHeight(ReaderStatusBarPosition::Bottom, renderer);
  const auto topConfig = xtcStatusBarConfigForDisplay(ReaderStatusBarPosition::Top, SETTINGS.legacyXtcTopUsesBottom,
                                                      SETTINGS.readerStatusBar(ReaderStatusBarPosition::Top),
                                                      SETTINGS.readerStatusBar(ReaderStatusBarPosition::Bottom));
  const int topHeight = UITheme::getReaderStatusBarHeight(
      xtcStatusBarConfigPosition(ReaderStatusBarPosition::Top, SETTINGS.legacyXtcTopUsesBottom), renderer, &topConfig);
  const auto statusBarMode = static_cast<CrossPointSettings::XTC_STATUS_BAR_MODE>(SETTINGS.xtcStatusBarMode);
  const bool tappedStatusBar = touch.tapped && (((statusBarMode == CrossPointSettings::XTC_STATUS_BAR_TOP ||
                                                  statusBarMode == CrossPointSettings::XTC_STATUS_BAR_BOTH) &&
                                                 ReaderUtils::isTopStatusBarTap(renderer, touch.y, topHeight)) ||
                                                ((statusBarMode == CrossPointSettings::XTC_STATUS_BAR_BOTTOM ||
                                                  statusBarMode == CrossPointSettings::XTC_STATUS_BAR_BOTH) &&
                                                 ReaderUtils::isBottomStatusBarTap(renderer, touch.y, bottomHeight)));
  if (SETTINGS.tapToHideStatusBar && tappedStatusBar) {
    statusBarVisible = !statusBarVisible;
    requestUpdate();
    return;
  }
  // xteink-pokemon: an XTC page held for a moment zooms into its first tile (2x2, as a CBZ page), or back out.
  if (!xtc->isComic() && touch.tapped && touch.heldMs >= 500 && currentPage < xtc->getPageCount()) {
    setXtcZoom(xtcZoomTile >= 0 ? -1 : 0);
    return;
  }
#if defined(CROSSINK_COMIC)
  // A comic page held for a moment zooms into its first tile, or back out.
  constexpr unsigned long kComicZoomHoldMs = 500;
  if (xtc->isComic() && touch.tapped && touch.heldMs >= kComicZoomHoldMs && currentPage < xtc->getPageCount()) {
    setComicZoom(comicZoomTile >= 0 ? -1 : 0);
    return;
  }
#endif

  // Paged back into the book: release the end screen app and its theme tokens.
  {
    RenderLock lock(*this);
    if (currentPage < xtc->getPageCount() && endOfBookOptions) {
      endOfBookOptions.reset();
      endOfBookMenuActive.store(false, std::memory_order_relaxed);
    }
  }

  // While the end screen suggestion menu is showing it owns Confirm/Back/navigation
  // input. Anything it doesn't handle (e.g. long-press Back to the file browser) falls
  // through to the regular handlers below; page turns are absorbed by the end-of-book
  // block.
  EndOfBookOptions::Action endOfBookAction = EndOfBookOptions::Action::None;
  std::string openPath;
  bool endOfBookNeedsUpdate = false;
  {
    RenderLock lock(*this);
    if (currentPage >= xtc->getPageCount() && endOfBookOptions && endOfBookOptions->menuActive()) {
      endOfBookAction = endOfBookOptions->handleMenuInput(mappedInput, &openPath);
      if (endOfBookAction == EndOfBookOptions::Action::LastPage) {
        const uint32_t pageCount = xtc->getPageCount();
        currentPage = pageCount > 0 ? pageCount - 1 : 0;
        endOfBookNeedsUpdate = true;
      } else if (endOfBookAction == EndOfBookOptions::Action::Redraw) {
        endOfBookNeedsUpdate = true;
      }
    }
  }
  switch (endOfBookAction) {
    case EndOfBookOptions::Action::OpenBook:
      activityManager.goToReader(openPath);
      return;
    case EndOfBookOptions::Action::GoHome:
      onGoHome();
      return;
    case EndOfBookOptions::Action::LastPage:
    case EndOfBookOptions::Action::Redraw:
      if (endOfBookNeedsUpdate) {
        requestUpdate();
      }
      return;
    case EndOfBookOptions::Action::None:
      break;
  }

  if (longPressMenuHandled) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
        !mappedInput.isPressed(MappedInputManager::Button::Confirm)) {
      longPressMenuHandled = false;
    }
    return;
  }

  const auto longPressMenuAction =
      static_cast<CrossPointSettings::LONG_PRESS_MENU_ACTION>(SETTINGS.longPressMenuAction);
  if (longPressMenuAction == CrossPointSettings::LONG_MENU_QUICK_LOCK &&
      mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs()) {
    longPressMenuHandled = true;
    mappedInput.suppressNextConfirmRelease();
    handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongMenu);
    return;
  }
  if (longPressMenuAction == CrossPointSettings::LONG_MENU_QUICK_LOCK &&
      mappedInput.wasReleased(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs()) {
    mappedInput.suppressNextConfirmRelease();
    handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongMenu);
    return;
  }

  if ((longPressMenuAction == CrossPointSettings::LONG_MENU_LIBRARY ||
       ReaderUtils::isNavigationLongPressAction(longPressMenuAction) ||
       longPressMenuAction == CrossPointSettings::LONG_MENU_SELECT_CHAPTER) &&
      mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs() &&
      (mappedInput.isPressed(MappedInputManager::Button::Confirm) ||
       mappedInput.wasReleased(MappedInputManager::Button::Confirm))) {
    longPressMenuHandled = mappedInput.isPressed(MappedInputManager::Button::Confirm);
    mappedInput.suppressNextConfirmRelease();
    if (longPressMenuAction == CrossPointSettings::LONG_MENU_SELECT_CHAPTER)
      openChapterSelection();
    else if (!ReaderUtils::dispatchNavigationLongPressAction(longPressMenuAction))
      activityManager.goToLibrary();
    return;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || touch.menu ||
      ReaderUtils::isTouchMenuGesture(mappedInput)) {
    openReaderMenu();
    return;
  }

  if (longPressBackHandled) {
    if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
        !mappedInput.isPressed(MappedInputManager::Button::Back)) {
      longPressBackHandled = false;
    }
    return;
  }

  if (!longPressBackHandled && mappedInput.isPressed(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() >= ReaderUtils::backHoldMs()) {
    longPressBackHandled = true;
    mappedInput.suppressNextBackRelease();
    executeLongPressBackAction();
    return;
  }

  if (xtcZoomTile >= 0 && !touch.prev && !touch.next && mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() < ReaderUtils::backHoldMs()) {
    setXtcZoom(-1);
    return;
  }
#if defined(CROSSINK_COMIC)
  if (comicZoomTile >= 0 && !touch.prev && !touch.next && mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() < ReaderUtils::backHoldMs()) {
    setComicZoom(-1);
    return;
  }
#endif

  // Short press BACK goes directly to home
  if (!touch.prev && !touch.next && mappedInput.wasReleased(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() < ReaderUtils::backHoldMs()) {
    onGoHome();
    return;
  }

  const auto side = readerButtonShortcuts.update(mappedInput, mappedInput.buttonSampleTime());
  if (ReaderButtonShortcuts::shouldConsume(side, mappedInput)) {
    if (side.triggered) {
      if (side.longPress) {
        if (side.front)
          mappedInput.suppressNextFrontRelease(side.up ? MappedInputManager::Button::Left
                                                       : MappedInputManager::Button::Right);
        else
          mappedInput.suppressNextSideRelease(side.up ? MappedInputManager::Button::Up
                                                      : MappedInputManager::Button::Down);
      }
      if (side.action != CrossPointSettings::PAGE_TURN && side.action != CrossPointSettings::PREVIOUS_PAGE)
        turns = {};  // a chapter list, a skip...: leftover turns must not run on top of it
      switch (side.action) {
        case CrossPointSettings::PAGE_TURN:
          nextPressed = true;
          break;
        case CrossPointSettings::PREVIOUS_PAGE:
          prevPressed = true;
          break;
        case CrossPointSettings::SIDE_PREVIOUS_CHAPTER:
        case CrossPointSettings::SIDE_NEXT_CHAPTER: {
          // Fixed-page books keep the established ten-page chapter-skip step.
          const bool next = side.action == CrossPointSettings::SIDE_NEXT_CHAPTER;
          if (!next && currentPage == 0) break;
          bool goHome = false;
          {
            RenderLock lock(*this);
            const uint32_t pageCount = xtc->getPageCount();
            if (currentPage >= pageCount) {
              if (next)
                goHome = true;
              else
                currentPage = pageCount > 0 ? pageCount - 1 : 0;
            } else {
              uint32_t forwardReadSeconds = 0;
              const bool recordForward = next && forwardPageReadElapsed(forwardReadSeconds, "side_long_press");
              recordCurrentPageReadingTime("side_long_press", /*deferStorage=*/true);
              currentPage =
                  next ? std::min<uint32_t>(currentPage + 10, pageCount) : (currentPage >= 10 ? currentPage - 10 : 0);
              if (recordForward) recordForwardPageTurn(forwardReadSeconds, false);
            }
          }
          if (goHome)
            onGoHome();
          else
            requestUpdate();
          break;
        }
        case CrossPointSettings::SIDE_INCREASE_FONT:
        case CrossPointSettings::SIDE_DECREASE_FONT:
        case CrossPointSettings::SIDE_ROTATE_COUNTERCLOCKWISE:
        case CrossPointSettings::SIDE_ROTATE_CLOCKWISE:
        case CrossPointSettings::SIDE_ROTATE_FLIP:
        case CrossPointSettings::IGNORE:
          // XTC pages are pre-rendered; font size and rotation do not apply.
          break;
        default: {
          const auto action = static_cast<CrossPointSettings::SHORT_PWRBTN>(side.action);
          if (action == CrossPointSettings::QUICK_LOCK)
            handleGlobalPowerButtonAction(action, ReaderButtonShortcuts::quickLockTrigger(side));
          else if (!handleShortcutAction(action))
            handleGlobalPowerButtonAction(action);
          break;
        }
      }
    }
    if (turns.empty() && !nextPressed && !prevPressed) return;
  }

  waitingPageTurns = turns;  // a power key's page turn below returns early and adds to them
  const auto tilt = detectReaderTiltPageTurn(halTiltSensor, SETTINGS.tiltPageTurn, SETTINGS.tiltNextPageOnly);
  const bool frontPrev = mappedInput.wasReleased(MappedInputManager::Button::Left);
  const bool powerReleased = mappedInput.wasReleased(MappedInputManager::Button::Power);
  if (longPowerPageTurnHandled && (powerReleased || !mappedInput.isPressed(MappedInputManager::Button::Power))) {
    longPowerPageTurnHandled = false;
    return;
  }
  if (powerReleased && mappedInput.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration() &&
      executeReaderShortcutAction(static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.shortPwrBtn))) {
    return;
  }
  if (!longPowerPageTurnHandled && mappedInput.isPressed(MappedInputManager::Button::Power) &&
      mappedInput.getHeldTime() >= SETTINGS.getPowerButtonLongPressDuration() &&
      executeReaderShortcutAction(static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.longPwrBtn))) {
    // Reader long-press actions execute while Power is still held. Consume its
    // later release so the app-wide shortcut dispatcher cannot run it again.
    mappedInput.suppressNextPowerRelease();
    longPowerPageTurnHandled = true;
    return;
  }

  const bool shortPowerTurn = SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN && powerReleased &&
                              mappedInput.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration();
  const bool longPowerTurn = SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN && powerReleased &&
                             mappedInput.getHeldTime() >= SETTINGS.getPowerButtonLongPressDuration();
  const bool timedLongPowerTurn = SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN &&
                                  !longPowerPageTurnHandled &&
                                  mappedInput.isPressed(MappedInputManager::Button::Power) &&
                                  mappedInput.getHeldTime() >= SETTINGS.getPowerButtonLongPressDuration();
  if (timedLongPowerTurn) {
    longPowerPageTurnHandled = true;
  }
  const bool powerPageTurn = shortPowerTurn || longPowerTurn || timedLongPowerTurn;
  const bool frontNext = mappedInput.wasReleased(MappedInputManager::Button::Right) || powerPageTurn;

  if (tilt.prev || frontPrev || touch.prev || prevPressed) turns.add(false);
  if (tilt.next || frontNext || touch.next || nextPressed) turns.add(true);
  if (turns.empty()) {
    waitingPageTurns = {};  // an opposite press may just have taken the last one back
    checkpointReadingStatsWhenIdle();
    return;
  }

  // Mirror EPUB's manual-turn guard: the render task updates the panel
  // concurrently, so accepting another turn before it owns RenderLock can mix
  // two pages. The short time gap covers that request-to-render startup window.
  constexpr unsigned long kMinManualTurnGapMs = 200;
  const unsigned long now = millis();
  if (RenderLock::peek() || (now - lastPageTurnTime) < kMinManualTurnGapMs) {
    // A press while the end screen is drawn would leave the book from there.
    waitingPageTurns = currentPage < xtc->getPageCount() ? turns : WaitingPageTurns{};
    return;
  }
  lastPageTurnTime = now;
  const bool nextTriggered = turns.forward();
  const bool prevTriggered = !nextTriggered;
  turns.takeOne();
  waitingPageTurns = turns;

  constexpr int skipAmount = 1;

  bool goHome = false;
  bool needsUpdate = false;
  {
    RenderLock lock(*this);
    const uint32_t pageCount = xtc->getPageCount();
    // At end of the book with no suggestion menu, forward button goes home and back
    // button returns to last page.
    // xteink-pokemon: an XTC page zoomed steps through its tiles as a CBZ page does.
    bool xtcTileStepped = false;
    if (xtcZoomTile >= 0 && currentPage < pageCount) {
      if (nextTriggered && xtcZoomTile < XTC_ZOOM_TILES - 1) {
        xtcZoomTile++;
        xtcTileStepped = true;
      } else if (prevTriggered && !nextTriggered) {
        xtcZoomTile = xtcZoomTile > 0 ? xtcZoomTile - 1 : -1;
        xtcTileStepped = true;
      } else {
        xtcZoomTile = -1;
      }
    }
#if defined(CROSSINK_COMIC)
    // Zoomed: page turns step through the tiles; past the last one the next page shows whole, before the first one
    // this page does.
    bool tileStepped = false;
    if (comicZoomTile >= 0 && currentPage < pageCount) {
      if (nextTriggered && comicZoomTile < comic::ZOOM_TILES - 1) {
        comicZoomTile++;
        tileStepped = true;
      } else if (prevTriggered && !nextTriggered) {
        comicZoomTile = comicZoomTile > 0 ? comicZoomTile - 1 : -1;
        tileStepped = true;
      } else {
        comicZoomTile = -1;
      }
    }
    // Panel view: page turns step through the page's panels; past the last one the next page opens on its first,
    // before the first one the page before opens on its last.
    if (!tileStepped && comicPanelMode && comicZoomTile < 0 && currentPage < pageCount &&
        comicPanelIndexPage == currentPage) {
      const ComicPanels* panels = comicPanelsFor(currentPage, false);
      const int count = panels ? static_cast<int>(panels->rects.size()) : 0;
      if (nextTriggered && comicPanelIndex + 1 < count) {
        comicPanelIndex++;
        tileStepped = true;
      } else if (prevTriggered && !nextTriggered && comicPanelIndex > 0 && count > 0) {
        comicPanelIndex--;
        tileStepped = true;
      } else if (nextTriggered) {
        comicPanelIndexPage = currentPage + 1;
        comicPanelIndex = 0;
      } else if (prevTriggered && currentPage > 0) {
        comicPanelIndexPage = currentPage - 1;
        comicPanelIndex = COMIC_PANEL_LAST;
      }
    }
    if (tileStepped) {
      needsUpdate = true;
    } else
#endif
    if (xtcTileStepped) {
      needsUpdate = true;
    } else if (currentPage >= pageCount) {
      if (endOfBookOptions && endOfBookOptions->menuActive()) {
        // Selection movement was handled above; absorb leftover page-turn triggers so
        // e.g. "previous" at the top of the list doesn't jump back into the book.
        return;
      }
      if (nextTriggered) {
        goHome = true;
      } else {
        currentPage = pageCount > 0 ? pageCount - 1 : 0;
        needsUpdate = true;
      }
    } else if (prevTriggered && currentPage > 0) {
      pluginEvents.noteTurn(false);
      recordCurrentPageReadingTime("page_back", /*deferStorage=*/true);
      if (currentPage >= static_cast<uint32_t>(skipAmount)) {
        currentPage -= skipAmount;
      } else {
        currentPage = 0;
      }
      needsUpdate = true;
    } else if (nextTriggered) {
      uint32_t forwardReadSeconds = 0;
      const bool shouldRecordForwardRead = forwardPageReadElapsed(forwardReadSeconds, "page_forward");
      recordCurrentPageReadingTime("page_forward", /*deferStorage=*/true);
      pluginEvents.noteTurn(true);
      currentPage += skipAmount;
      if (currentPage >= pageCount) {
        currentPage = pageCount;  // Allow showing "End of book"
        waitingPageTurns = {};    // a leftover quick press must not leave the book from there
      }
      if (shouldRecordForwardRead) {
        recordForwardPageTurn(forwardReadSeconds, true);
      }
      needsUpdate = true;
    } else {
      waitingPageTurns = {};  // already on the first page
    }
  }
  if (needsUpdate && reading_companions::anyActive()) {
    reading_companions::pageTurned(
        static_cast<uint8_t>(std::clamp(static_cast<int>(getCurrentBookProgressPercent() + 0.5f), 0, 100)), millis());
  }
  if (goHome) {
    onGoHome();
  } else if (needsUpdate) {
    requestUpdate();
  }
}

#if defined(CROSSINK_COMIC)
namespace {
constexpr char COMIC_SETTINGS_FILE[] = "/comic.bin";
constexpr uint8_t COMIC_SETTINGS_MAGIC = 'C';
}  // namespace

void XtcReaderActivity::loadComicSettings() {
  FsFile file;
  if (!Storage.openFileForRead("CBZ", xtc->getCachePath() + COMIC_SETTINGS_FILE, file)) return;
  uint8_t data[4] = {};
  const int read = file.read(data, sizeof(data));
  file.close();
  if (read < 3 || data[0] != COMIC_SETTINGS_MAGIC) return;
  comicContrast = data[1] < 3 ? data[1] : 0;
  xtc->setComicRightToLeft(data[2] != 0);
  comicPanelMode = read >= 4 && data[3] != 0;  // the fourth byte came with panel view
}

void XtcReaderActivity::saveComicSettings() const {
  FsFile file;
  if (!Storage.openFileForWrite("CBZ", xtc->getCachePath() + COMIC_SETTINGS_FILE, file)) return;
  const uint8_t data[4] = {COMIC_SETTINGS_MAGIC, comicContrast, static_cast<uint8_t>(xtc->comicRightToLeft() ? 1 : 0),
                           static_cast<uint8_t>(comicPanelMode ? 1 : 0)};
  file.write(data, sizeof(data));
  file.close();
}

void XtcReaderActivity::setComicZoom(const int tile) {
  {
    RenderLock lock(*this);
    comicZoomTile = tile;
    comicZoomPage = currentPage;
  }
  requestUpdate();
}
#endif

void XtcReaderActivity::setXtcZoom(const int tile) {
  {
    RenderLock lock(*this);
    xtcZoomTile = tile;
    xtcZoomPage = currentPage;
  }
  requestUpdate();
}

bool XtcReaderActivity::xtcRightToLeft() const {
  return xtc && xtc->getReadDirection() == 1;
}

bool XtcReaderActivity::handleTwoFingerSwipeAction(const CrossPointSettings::TWO_FINGER_SWIPE_ACTION action) {
  if (action == CrossPointSettings::TWO_FINGER_SWIPE_SELECT_CHAPTER) {
    openChapterSelection();
    return true;
  }
  // XTC pages are pre-rendered images: they cannot be reflowed for font-size
  // changes, and the reader does not expose stable chapter jumps. Consume the
  // configured command without letting it turn into a regular page swipe.
  return true;
}

void XtcReaderActivity::toggleHomeButtonInReader() {
  if (!mappedInput.hasHomeKey()) return;
  SETTINGS.homeButtonInReaderEnabled = SETTINGS.homeButtonInReaderEnabled ? 0 : 1;
  if (!SETTINGS.saveToFile()) {
    LOG_ERR("XTR", "Failed to save Home button reader setting");
  }
  mappedInput.clearDeferredHomeGesture();
  drawToast(renderer, SETTINGS.homeButtonInReaderEnabled ? tr(STR_HOME_BUTTON_ENABLED) : tr(STR_HOME_BUTTON_DISABLED));
  delay(1000);
  requestUpdate();
}

void XtcReaderActivity::pauseReadingStatsTimer(const char* source) {
  recordCurrentPageReadingTime(source);
  pageShownAtMs = 0UL;
}

void XtcReaderActivity::syncStatsTrackingState() {
  if (!xtc) return;
  const bool active = SETTINGS.shouldTrackReadingStats() && bookStatsEnabled;
  if (active == statsTrackingActive) return;
  if (statsTrackingActive) {
    pendingStatsCommit = true;
    commitReadingStats();
  }
  statsTrackingActive = active;
  sessionReadingSeconds = 0;
  statsCheckpointRevision = 0;
  dailyReadingSession.reset();
  readingSessionDates.reset();
  pageShownAtMs = millis();
  startDailyReadingInterval();
}

void XtcReaderActivity::resumeReadingStatsTimer(const char*) {
  if (xtc && currentPage < xtc->getPageCount()) {
    pageShownAtMs = millis();
    startDailyReadingInterval();
  } else {
    pageShownAtMs = 0UL;
  }
}

void XtcReaderActivity::onInputLockChanged(const bool locked) {
  if (locked) {
    pauseReadingStatsTimer("quick_lock");
  } else {
    resumeReadingStatsTimer("quick_lock");
  }
}

bool XtcReaderActivity::handleQuickLockUnlock(const QuickLockTrigger trigger) {
  if (trigger == QuickLockTrigger::LongMenu) {
    if (longPressMenuHandled) {
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
          !mappedInput.isPressed(MappedInputManager::Button::Confirm)) {
        longPressMenuHandled = false;
      }
      return true;
    }
    if (SETTINGS.longPressMenuAction == CrossPointSettings::LONG_MENU_QUICK_LOCK &&
        mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
        mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs()) {
      longPressMenuHandled = true;
      mappedInput.suppressNextConfirmRelease();
      handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongMenu);
      return true;
    }
    return false;
  }

  if (trigger == QuickLockTrigger::LongBack) {
    if (longPressBackHandled) {
      if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
          !mappedInput.isPressed(MappedInputManager::Button::Back)) {
        longPressBackHandled = false;
      }
      return true;
    }
    if (SETTINGS.longPressBackAction == CrossPointSettings::LONG_MENU_QUICK_LOCK &&
        mappedInput.isPressed(MappedInputManager::Button::Back) &&
        mappedInput.getHeldTime() >= ReaderUtils::backHoldMs()) {
      longPressBackHandled = true;
      mappedInput.suppressNextBackRelease();
      handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongBack);
      return true;
    }
    return false;
  }

  return false;
}

bool XtcReaderActivity::currentPageReadingSecondsForStats(uint32_t& seconds, const char* source) const {
  seconds = 0;
  if (!statsTrackingActive || pageShownAtMs == 0UL) {
    return false;
  }

  return readingStatsIntervalSeconds(millis(), pageShownAtMs, SETTINGS.getReadingIdleTimeThresholdSeconds(), seconds);
}

bool XtcReaderActivity::forwardPageReadElapsed(uint32_t& seconds, const char*) const {
  seconds = 0;
  if (pageShownAtMs == 0UL) {
    return false;
  }

  const unsigned long elapsedMs = millis() - pageShownAtMs;
  if (elapsedMs < MIN_READING_STATS_PAGE_MS) {
    return false;
  }

  const uint32_t elapsedSeconds = static_cast<uint32_t>(elapsedMs / 1000UL);
  if (elapsedSeconds > SETTINGS.getReadingIdleTimeThresholdSeconds()) {
    return false;
  }

  seconds = elapsedSeconds;
  return true;
}

void XtcReaderActivity::recordCurrentPageReadingTime(const char* source, const bool deferStorage) {
  // Shortcuts can reach this without a lock; rendering/page turns already hold it.
  std::optional<RenderLock> statsLock;
  if (!RenderLock::heldByCurrentTask()) statsLock.emplace(*this);
  // An unrendered turn must never overwrite the preceding accepted interval.
  flushDeferredReadingStats(!deferStorage);
  uint32_t seconds = 0;
  if (currentPageReadingSecondsForStats(seconds, source)) {
    sessionReadingSeconds = sessionReadingSeconds > UINT32_MAX - seconds ? UINT32_MAX : sessionReadingSeconds + seconds;
    ReadingStatsDateTime end;
    getCurrentLocalDailyReadingDateTime(end);
    readingSessionDates.accept(end, SETTINGS.clockUtcOffsetQ, seconds);
    deferredReadingStats = {end, seconds, SETTINGS.clockUtcOffsetQ};
    if (!deferStorage) flushDeferredReadingStats();
  }
  pageShownAtMs = 0UL;
}

void XtcReaderActivity::checkpointReadingStatsWhenIdle() {
  const uint32_t now = millis();
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock() || mappedInput.hasPendingActivity() || !waitingPageTurns.empty() ||
      deferredReadingStats.seconds != 0) {
    statsSaveDelay.defer(now);
    return;
  }
  if (!statsSaveDelay.ready(now) || (pageShownAtMs != 0 && uint32_t(now - pageShownAtMs) < 1000)) return;
  statsSaveDelay.defer(now);  // Failed writes retry at most once per quiet second.
  if (!readingSessionJournal.checkpointIfDue()) LOG_ERR("SessionStats", "Reading session checkpoint deferred");
  // A captured press during the journal write gets priority over the next file.
  if (mappedInput.hasPendingActivity()) {
    statsSaveDelay.defer(millis());
    return;
  }
  if (xtc && readingSessionJournal.revision() != statsCheckpointRevision &&
      saveReadingSessionCheckpoint(stats, globalStats, sessionReadingSeconds, &readingSessionDates,
                                   xtc->getCachePath())) {
    statsCheckpointRevision = readingSessionJournal.revision();
  }
  if (!DailyReadingStats::checkpointIfDue()) LOG_ERR("DailyStats", "Reading counters checkpoint deferred");
}

void XtcReaderActivity::flushDeferredReadingStats(const bool allowCheckpoint) {
  if (deferredReadingStats.seconds == 0) return;
  const auto interval = deferredReadingStats;
  deferredReadingStats = {};
  const unsigned long startedAt = millis();
  if (xtc && !readingSessionJournal.accept(xtc->getPath().c_str(), interval.end, interval.utcOffset, interval.seconds,
                                           allowCheckpoint)) {
    LOG_ERR("SessionStats", "Reading session checkpoint deferred");
  }
  if (allowCheckpoint && xtc && readingSessionJournal.revision() != statsCheckpointRevision &&
      saveReadingSessionCheckpoint(stats, globalStats, sessionReadingSeconds, &readingSessionDates,
                                   xtc->getCachePath())) {
    statsCheckpointRevision = readingSessionJournal.revision();
  }
  if (!dailyReadingSession.accept(interval.end, interval.utcOffset, interval.seconds, sessionReadingSeconds,
                                  allowCheckpoint)) {
    LOG_ERR("DailyStats", "Cannot record accepted reading interval");
  }
  const unsigned long duration = millis() - startedAt;
  if (duration >= 20) LOG_DBG("SessionStats", "Reading stats storage took %lu ms", duration);
}

void XtcReaderActivity::recordForwardPageTurn(const uint32_t seconds, const bool recordPace) {
  if (recordPace) {
    stats.recordForwardPageRead(seconds);
    paceDirty = true;
  }
  if (statsTrackingActive) {
    stats.totalPagesTurned++;
    globalStats.totalPagesTurned++;
  }
}

bool XtcReaderActivity::formatTimeLeftLabel(char* buf, const size_t len, const uint32_t pageToRender,
                                            const bool bookEstimate) const {
  if (!buf || len == 0 || !xtc) {
    return false;
  }
  const auto pageInfo = getStatusBarInfo(pageToRender);
  const uint32_t current = bookEstimate ? pageToRender + 1U : static_cast<uint32_t>(pageInfo.currentPage);
  const uint32_t total = bookEstimate ? xtc->getPageCount() : static_cast<uint32_t>(pageInfo.pageCount);
  if (current >= total) {
    return false;
  }

  if (stats.avgSecondsPerForwardPage == 0 || stats.paceSampleCount < MIN_TIME_LEFT_PACE_SAMPLE_COUNT) {
    snprintf(buf, len, "%s", tr(STR_TIME_LEFT_CALCULATING));
    return true;
  }

  const uint64_t estimatedSeconds =
      (static_cast<uint64_t>(total - current) * stats.averageForwardPageMillis() + 500U) / 1000U;
  formatCompactReadingDuration(static_cast<uint32_t>(std::min<uint64_t>(estimatedSeconds, UINT32_MAX)), buf, len);
  return true;
}

void XtcReaderActivity::commitReadingStats() {
  if (!xtc) {
    return;
  }
  if (statsTrackingActive) {
    recordCurrentPageReadingTime("session_commit");
    readingSessionJournal.flush();
    commitReadingSession(stats, globalStats, sessionReadingSeconds, &readingSessionDates);
  }
  sessionReadingSeconds = 0;
  readingSessionDates.reset();
  statsCheckpointRevision = 0;
  if ((statsTrackingActive || paceDirty || pendingStatsCommit) && stats.save(xtc->getCachePath())) {
    pendingSync.mark(xtc->getPath(), SyncPending::STATS_BIT);
    paceDirty = false;
    if (statsTrackingActive || pendingStatsCommit) {
      if (globalStats.save()) pendingStatsCommit = false;
    }
  }
}

void XtcReaderActivity::finalizeReadingStatsOnExit() {
  syncStatsTrackingState();
  commitReadingStats();
}

// The stats screen saves a preview that includes the pending session, so keep
// live counters in memory and import only edits.
void XtcReaderActivity::applyBookStatsEditsFromDisk() {
  if (!xtc) return;
  importBookStatsEdits(stats, BookReadingStats::load(xtc->getCachePath()));
  globalStats.completedBooks = GlobalReadingStats::load().completedBooks;
}

void XtcReaderActivity::resetCurrentBookStatsAfterDelete() {
  readingSessionJournal.flush();
  // Continue the reset snapshot's identity when reading resumes without reopening.
  stats = xtc ? BookReadingStats::load(xtc->getCachePath()) : BookReadingStats{};
  sessionReadingSeconds = 0;
  statsCheckpointRevision = 0;
  dailyReadingSession.reset();
  readingSessionDates.reset();
}

void XtcReaderActivity::setBookCompleted(const bool isCompleted) {
  if (!xtc || stats.isCompleted == isCompleted) {
    return;
  }

  stats.isCompleted = isCompleted;
  if (isCompleted && statsTrackingActive && !stats.finishedDateManual) {
    ReadingStatsDateTime now;
    if (getCurrentLocalReadingStatsDateTime(now)) {
      stats.finishedDate = now.date;
    }
  }

  const bool saved = stats.save(xtc->getCachePath());
  if (saved) pendingSync.mark(xtc->getPath(), SyncPending::STATS_BIT);
  if (saved && statsTrackingActive) {
    if (isCompleted) {
      globalStats.completedBooks++;
    } else if (globalStats.completedBooks > 0) {
      globalStats.completedBooks--;
    }
    globalStats.save();
  }
}

float XtcReaderActivity::getCurrentBookProgressPercent() const {
  if (!xtc || xtc->getPageCount() == 0) {
    return -1.0f;
  }
  const uint32_t pageCount = xtc->getPageCount();
  const uint32_t clampedPage = currentPage >= pageCount ? pageCount - 1 : currentPage;
  return static_cast<float>(xtc->calculateProgress(clampedPage));
}

bool XtcReaderActivity::getFrontlightPanelBookDetails(FrontlightPanelBookDetails& details) {
  RenderLock lock(*this);
  if (!xtc || xtc->getPageCount() == 0) return false;

  const uint32_t pageCount = xtc->getPageCount();
  const uint32_t page = std::min(currentPage, pageCount - 1);
  details.title = xtc->getTitle();
  details.author = xtc->getAuthor();
  details.chapter.clear();
  xtc::ChapterInfo chapter{};
  if (xtc->getChapterForPage(page, chapter)) details.chapter = chapter.name;
  details.progressPercent = xtc->calculateProgress(page);
  return true;
}

std::unique_ptr<Activity> XtcReaderActivity::createFrontlightReadingStatsActivity() {
  if (!xtc || !statsTrackingActive) return {};

  BookReadingStats displayStats = stats;
  displayStats.totalReadingSeconds = displayStats.totalReadingSeconds > UINT32_MAX - sessionReadingSeconds
                                         ? UINT32_MAX
                                         : displayStats.totalReadingSeconds + sessionReadingSeconds;
  uint32_t currentPageSeconds = 0;
  if (currentPageReadingSecondsForStats(currentPageSeconds, "frontlight_stats_preview")) {
    displayStats.totalReadingSeconds = displayStats.totalReadingSeconds > UINT32_MAX - currentPageSeconds
                                           ? UINT32_MAX
                                           : displayStats.totalReadingSeconds + currentPageSeconds;
  }

  const bool hasSyncedStats = GlobalReadingStats::hasSyncedStats();
  auto statsActivity =
      hasSyncedStats
          ? makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, xtc->getTitle(), xtc->getCachePath(),
                                                 displayStats, getCurrentBookProgressPercent(), false, 0, globalStats,
                                                 GlobalReadingStats::loadAggregated(globalStats))
          : makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, xtc->getTitle(), xtc->getCachePath(),
                                                 displayStats, getCurrentBookProgressPercent(), false, 0, globalStats);
  if (statsActivity) statsActivity->setSyncBookPath(xtc->getPath());
  return statsActivity;
}

void XtcReaderActivity::onFrontlightPanelClosed() {
  // Keep live counters: the drawer stats screen may have saved a preview that
  // already includes the pending session.
  if (xtc) importBookStatsEdits(stats, BookReadingStats::load(xtc->getCachePath()));
  refreshGlobalStatsAfterOverlay(globalStats, globalStatsResetRevisionAtPanelOpen);
  resumeReadingStatsTimer("frontlight_panel_return");
  requestUpdate();
}

void XtcReaderActivity::openChapterSelection() {
  waitingPageTurns = {};
  // Direct shortcuts have not passed through the already-paused reader menu.
  // Record their current interval before any success or failure path restarts it.
  pauseReadingStatsTimer("chapter_selection");
  uint32_t pageToSelect = 0;
  bool hasChapters = false;
  {
    RenderLock lock(*this);
    if (xtc) {
      hasChapters = xtc->hasChapters() && xtc->getChapterCount() > 0;
      pageToSelect = currentPage;
    }
  }
  if (!hasChapters) {
    {
      RenderLock lock(*this);
      drawToast(renderer, tr(STR_NO_CHAPTERS));
    }
    delay(1000);
    resumeReadingStatsTimer("chapter_selection_unavailable");
    requestUpdate();
    return;
  }

  auto chapterSelection =
      makeUniqueNoThrow<XtcReaderChapterSelectionActivity>(renderer, mappedInput, xtc, pageToSelect);
  if (!chapterSelection) {
    LOG_ERR("XTR", "OOM: chapter selection activity");
    resumeReadingStatsTimer("chapter_selection_oom");
    requestUpdate();
    return;
  }
  mappedInput.suppressNextConfirmRelease();
  mappedInput.suppressNextPowerRelease();
  mappedInput.suppressNextPowerConfirmRelease();
  startActivityForResult(std::move(chapterSelection), [this](const ActivityResult& result) {
    if (!result.isCancelled) {
      RenderLock lock(*this);
      currentPage = std::get<PageResult>(result.data).page;
    }
    resumeReadingStatsTimer("chapter_selection_return");
    requestUpdate();
  });
}

void XtcReaderActivity::openPercentSelection() {
  pauseReadingStatsTimer("percent_selection");
  float progress = 0.0f;
  {
    RenderLock lock(*this);
    if (xtc) progress = getCurrentBookProgressPercent();
  }
  auto selection = makeUniqueNoThrow<EpubReaderPercentSelectionActivity>(renderer, mappedInput, progress);
  if (!selection) {
    LOG_ERR("XTR", "OOM: percent selection activity");
    resumeReadingStatsTimer("percent_selection_oom");
    requestUpdate();
    return;
  }
  mappedInput.suppressNextConfirmRelease();
  mappedInput.suppressNextPowerRelease();
  mappedInput.suppressNextPowerConfirmRelease();
  startActivityForResult(std::move(selection), [this](const ActivityResult& result) {
    const auto* percent = std::get_if<PercentResult>(&result.data);
    if (!result.isCancelled && percent) {
      RenderLock lock(*this);
      if (xtc && xtc->getPageCount() > 0) {
        currentPage = xtcPageForPercent(percent->percent, xtc->getPageCount());
      }
    }
    resumeReadingStatsTimer("percent_selection_return");
    requestUpdate();
  });
}

void XtcReaderActivity::openReadingStats() {
  if (!statsTrackingActive) return;
  auto bookStats = createFrontlightReadingStatsActivity();
  if (!bookStats) {
    resumeReadingStatsTimer("book_stats_no_book");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(bookStats), [this](const ActivityResult&) {
    applyBookStatsEditsFromDisk();
    resumeReadingStatsTimer("book_stats_return");
    requestUpdate();
  });
}

void XtcReaderActivity::deleteBookStats() {
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, confirmationHeading(StrId::STR_DELETE_BOOK_STATS),
                                             xtc ? xtc->getTitle() : std::string{}),
      [this](const ActivityResult& result) {
        if (!result.isCancelled && xtc) {
          bool statsDeleted = false;
          {
            RenderLock lock(*this);
            statsDeleted = BookReadingStats::remove(xtc->getCachePath());
            if (statsDeleted) {
              resetCurrentBookStatsAfterDelete();
            }
          }
          if (statsDeleted) {
            drawToast(renderer, tr(STR_BOOK_STATS_DELETED));
            delay(1000);
          } else {
            LOG_ERR("XTR", "Failed to delete book stats");
          }
        }
        resumeReadingStatsTimer("delete_stats_return");
        requestUpdate();
      });
}

void XtcReaderActivity::deleteBookCache() {
  startActivityForResult(
      std::make_unique<ConfirmationActivity>(renderer, mappedInput, confirmationHeading(StrId::STR_DELETE_CACHE),
                                             xtc ? xtc->getTitle() : std::string{}, false, true),
      [this](const ActivityResult& result) {
        if (!result.isCancelled && xtc) {
          bool cacheDeleted = false;
          {
            RenderLock lock(*this);
            stats.save(xtc->getCachePath());
            cacheDeleted = clearBookCachePreservingUserState(xtc->getPath());
            xtc->setupCacheDir();
            stats.save(xtc->getCachePath());
#if defined(CROSSINK_COMIC)
            comicPreparedContrast = -1;
            comicPrepareFinished = false;
            comicPrepareAll = false;
            comicCachedImages.clear();
#endif
          }
          if (cacheDeleted) {
            drawToast(renderer, tr(STR_BOOK_CACHE_DELETED));
            delay(1000);
          } else {
            LOG_ERR("XTR", "Failed to delete book cache");
          }
        }
        resumeReadingStatsTimer("delete_cache_return");
        requestUpdate();
      });
}

void XtcReaderActivity::onReaderMenuConfirm(const int action) {
  switch (static_cast<XtcReaderMenuActivity::MenuAction>(action)) {
    case XtcReaderMenuActivity::MenuAction::SELECT_CHAPTER:
      openChapterSelection();
      break;
    case XtcReaderMenuActivity::MenuAction::GO_TO_PERCENT:
      openPercentSelection();
      break;
    case XtcReaderMenuActivity::MenuAction::COMIC_ZOOM:
      if (xtc && !xtc->isComic()) {
        resumeReadingStatsTimer("reader_menu_return");
        setXtcZoom(xtcZoomTile >= 0 ? -1 : 0);
        break;
      }
#if defined(CROSSINK_COMIC)
      resumeReadingStatsTimer("reader_menu_return");
      setComicZoom(comicZoomTile >= 0 ? -1 : 0);
#endif
      break;
    case XtcReaderMenuActivity::MenuAction::COMIC_CONTRAST:
    case XtcReaderMenuActivity::MenuAction::COMIC_RIGHT_TO_LEFT:
    case XtcReaderMenuActivity::MenuAction::COMIC_PANELS:
#if defined(CROSSINK_COMIC)
      resumeReadingStatsTimer("reader_menu_return");
      {
        RenderLock lock(*this);
        if (static_cast<XtcReaderMenuActivity::MenuAction>(action) ==
            XtcReaderMenuActivity::MenuAction::COMIC_CONTRAST) {
          comicContrast = static_cast<uint8_t>((comicContrast + 1) % 3);
          comicPrepareFinished = false;  // the new step has its own pages to prepare
        } else if (static_cast<XtcReaderMenuActivity::MenuAction>(action) ==
                   XtcReaderMenuActivity::MenuAction::COMIC_PANELS) {
          comicPanelMode = !comicPanelMode;
          comicPanelIndex = 0;
          comicPanelIndexPage = currentPage;
          comicZoomTile = -1;
        } else {
          xtc->setComicRightToLeft(!xtc->comicRightToLeft());
        }
        saveComicSettings();
      }
      requestUpdate();
#endif
      break;
    case XtcReaderMenuActivity::MenuAction::COMIC_PREPARE:
#if defined(CROSSINK_COMIC)
      resumeReadingStatsTimer("reader_menu_return");
      {
        RenderLock lock(*this);
        const bool start = !comicPrepareAll.load() && !comicPrepareFinished.load();
        comicPrepareAll = start;
        if (start && comicPrepareStopped) {
          comicPreparedContrast = -1;  // tried again from the start (a card with room now)
          comicPrepareFinished = false;
        }
      }
      requestUpdate();
#endif
      break;
    case XtcReaderMenuActivity::MenuAction::READING_STATS:
      openReadingStats();
      break;
    case XtcReaderMenuActivity::MenuAction::TOGGLE_BOOK_STATS_TRACKING:
      if (xtc && SETTINGS.shouldTrackReadingStats()) {
        const bool enabled = !bookStatsEnabled;
        if (!BookStatsTracking::setBookEnabled(xtc->getCachePath(), enabled)) {
          drawToast(renderer, (std::string(tr(STR_TRACK_READING_STATS)) + " " + tr(STR_FAILED_LOWER)).c_str());
          delay(1000);
        }
        bookStatsEnabled = BookStatsTracking::isBookEnabled(xtc->getCachePath());
        syncStatsTrackingState();
      }
      resumeReadingStatsTimer("toggle_book_stats_return");
      requestUpdate();
      break;
    case XtcReaderMenuActivity::MenuAction::TOGGLE_COMPLETED:
      setBookCompleted(!stats.isCompleted);
      resumeReadingStatsTimer("toggle_completed_return");
      requestUpdate();
      break;
    case XtcReaderMenuActivity::MenuAction::DELETE_STATS:
      if (statsTrackingActive) deleteBookStats();
      break;
    case XtcReaderMenuActivity::MenuAction::DELETE_CACHE:
      deleteBookCache();
      break;
    case XtcReaderMenuActivity::MenuAction::SEND_NEARBY_BOOK:
      saveProgress(currentPage);
      activityManager.goToNearbyBookSend(xtc ? xtc->getPath() : std::string{}, true);
      return;
    case XtcReaderMenuActivity::MenuAction::DISABLE_TOUCHSCREEN:
      break;
  }
}

bool XtcReaderActivity::handleFrontlightPanelResult(const FrontlightPanelResult& result) {
  if (result.action != FrontlightPanelAction::SendNearbyBook || !xtc) return false;
  saveProgress(currentPage);
  return activityManager.goToNearbyBookSend(xtc->getPath(), true);
}

bool XtcReaderActivity::supportsQuickAction(const CrossPointSettings::SHORT_PWRBTN action) {
  switch (action) {
    case CrossPointSettings::SHORT_PWRBTN::SELECT_CHAPTER:
    case CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE:
    case CrossPointSettings::SHORT_PWRBTN::SLEEP:
    case CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH:
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
    case CrossPointSettings::SHORT_PWRBTN::FILE_BROWSER:
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_PAGE_TURN_GESTURES:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN:
    case CrossPointSettings::SHORT_PWRBTN::BACK_HOME:
    case CrossPointSettings::SHORT_PWRBTN::HOME_READER:
      return true;
    default:
      return false;
  }
}

bool XtcReaderActivity::executeReaderShortcutAction(const CrossPointSettings::SHORT_PWRBTN action) {
  switch (action) {
    case CrossPointSettings::SHORT_PWRBTN::PAGE_TURN:
      waitingPageTurns.add(true);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE:
      waitingPageTurns.add(false);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SELECT_CHAPTER:
      openChapterSelection();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
      activityManager.goToFileTransfer(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
      if (!saveProgressBeforeRestart()) {
        resumeReadingStatsTimer("restart_save_failed");
        requestUpdate();
        return true;
      }
      activityManager.goToCalibreWireless(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
      if (!saveProgressBeforeRestart()) {
        resumeReadingStatsTimer("restart_save_failed");
        requestUpdate();
        return true;
      }
      activityManager.goToJoinNetworkFileTransfer(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
      if (!saveProgressBeforeRestart()) {
        resumeReadingStatsTimer("restart_save_failed");
        requestUpdate();
        return true;
      }
      activityManager.goToHotspotFileTransfer(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_BROWSER:
      activityManager.goToFileBrowser(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
      activityManager.goToLibrary();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_HOME_BUTTON_IN_READER:
      toggleHomeButtonInReader();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_PAGE_TURN_GESTURES:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN:
      return handleGlobalPowerButtonAction(action);
    default:
      return false;
  }
}

bool XtcReaderActivity::executeLongPressBackAction() {
  if (ReaderUtils::dispatchNavigationLongPressAction(SETTINGS.longPressBackAction)) return true;
  switch (static_cast<CrossPointSettings::LONG_PRESS_MENU_ACTION>(SETTINGS.longPressBackAction)) {
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_SLEEP:
      enterDeepSleep();
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_REFRESH_SCREEN:
      prepareManualRefresh();
      requestUpdate();
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_FILE_TRANSFER:
      activityManager.goToFileTransfer(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_CALIBRE_WIRELESS:
      if (!saveProgressBeforeRestart()) {
        resumeReadingStatsTimer("restart_save_failed");
        requestUpdate();
        return true;
      }
      activityManager.goToCalibreWireless(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_JOIN_NETWORK:
      if (!saveProgressBeforeRestart()) {
        resumeReadingStatsTimer("restart_save_failed");
        requestUpdate();
        return true;
      }
      activityManager.goToJoinNetworkFileTransfer(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_CREATE_HOTSPOT:
      if (!saveProgressBeforeRestart()) {
        resumeReadingStatsTimer("restart_save_failed");
        requestUpdate();
        return true;
      }
      activityManager.goToHotspotFileTransfer(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_FILE_BROWSER:
      activityManager.goToFileBrowser(xtc ? xtc->getPath() : "");
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_SELECT_CHAPTER:
      openChapterSelection();
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_LIBRARY:
      activityManager.goToLibrary();
      return true;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_CREATE_CLIPPING:
      return false;
    case CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_QUICK_LOCK:
      return handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongBack);
    default:
      return false;
  }
}

bool XtcReaderActivity::handleShortcutAction(const CrossPointSettings::SHORT_PWRBTN action) {
  if (action == CrossPointSettings::SHORT_PWRBTN::HOME_READER || action == CrossPointSettings::SHORT_PWRBTN::BACK_HOME)
    return dispatchShortcutAction(action);
  if (action == CrossPointSettings::SHORT_PWRBTN::QUICK_ACTIONS) {
    QuickActions::showConfiguredPopup(
        quickActionsPopup, [this] { requestUpdate(); },
        [this](const auto quickAction) {
          mappedInput.setReaderTouchscreenOverride(false);
          dispatchShortcutAction(quickAction);
        },
        [](const auto quickAction) { return supportsQuickAction(quickAction); });
    if (quickActionsPopup.isActive()) {
      mappedInput.setReaderTouchscreenOverride(true);
      quickActionsPopup.setCancelCallback([this] { mappedInput.setReaderTouchscreenOverride(false); });
    }
    return true;
  }
  return executeReaderShortcutAction(action);
}

void XtcReaderActivity::render(RenderLock&&) {
  // Also drain on error/end screens and early returns, while the render lock
  // still protects the session. Normal pages drain before starting their timer.
  struct FlushStatsOnReturn {
    XtcReaderActivity& reader;
    ~FlushStatsOnReturn() { reader.flushDeferredReadingStats(false); }
  } flushStats{*this};

#if defined(CROSSINK_COMIC)
  if (xtc && comicPrepareTick.exchange(false)) {
    prepareNextComicPage();
    // Nothing else asked for a redraw meanwhile and no menu closed over the page: it is still on screen.
    if (comicScreenShowsPage.load() && !activityManager.restoredActivityAwaitingRender()) return;
  }
#endif
  showOpeningFeedback();
  if (!xtc) {
    return;
  }
  if (quickActionsPopup.processRender(renderer, mappedInput)) {
    return;
  }

  const uint32_t pageToRender = currentPage;
  if (pageToRender >= xtc->getPageCount()) {
    // This is the sole creation and load site: its app and theme tokens are
    // absent during normal reading and allocation failure leaves an empty end screen.
    if (!endOfBookOptions) {
      endOfBookOptions = makeUniqueNoThrow<EndOfBookOptions>(renderer);
      if (!endOfBookOptions) {
        LOG_ERR("XTR", "OOM: EndOfBookOptions (%u bytes)", static_cast<unsigned>(sizeof(EndOfBookOptions)));
      }
    }
    renderer.clearScreen();
    if (endOfBookOptions) {
      endOfBookOptions->loadOnce(xtc->getPath());
      endOfBookMenuActive.store(endOfBookOptions->menuActive(), std::memory_order_relaxed);
      mappedInput.setMenuMode(endOfBookOptions->menuActive());
      endOfBookOptions->render(renderer, mappedInput);
    }
    openingFeedback.finish();
    renderer.displayBuffer();
    return;
  }

  renderPage(pageToRender);
  openingFeedback.finish();
  pageShownAtMs = millis();
  startDailyReadingInterval();
  if (!queueProgressSave(pageToRender)) {
    LOG_ERR("XTR", "Failed to save debounced reader progress");
  }
}

XtcReaderActivity::StatusBarInfo XtcReaderActivity::getStatusBarInfo(const uint32_t pageToRender,
                                                                     const bool includeTitle) const {
  const int bookPageCount = static_cast<int>(xtc->getPageCount());
  const int bookPage = static_cast<int>(pageToRender) + 1;
  std::string title;

  if (!xtc->hasChapters()) {
    return StatusBarInfo{bookPage, bookPageCount, std::move(title)};
  }

  xtc::ChapterInfo chapter{};
  if (!xtc->getChapterForPage(pageToRender, chapter) || chapter.endPage < chapter.startPage) {
    return StatusBarInfo{bookPage, bookPageCount, std::move(title)};
  }

  if (includeTitle) title = chapter.name[0] == '\0' ? tr(STR_UNNAMED) : chapter.name;

  return StatusBarInfo{static_cast<int>(pageToRender - chapter.startPage) + 1,
                       static_cast<int>(chapter.endPage - chapter.startPage) + 1, std::move(title)};
}

void XtcReaderActivity::renderStatusBarOverlay(const StatusBarOverlayPosition position, const uint32_t pageToRender,
                                               const bool drawContent, const int batteryPercentage) const {
  const bool drawBottom = (SETTINGS.xtcStatusBarMode == CrossPointSettings::XTC_STATUS_BAR_BOTTOM ||
                           SETTINGS.xtcStatusBarMode == CrossPointSettings::XTC_STATUS_BAR_BOTH) &&
                          position == StatusBarOverlayPosition::Bottom;
  const bool drawTop = (SETTINGS.xtcStatusBarMode == CrossPointSettings::XTC_STATUS_BAR_TOP ||
                        SETTINGS.xtcStatusBarMode == CrossPointSettings::XTC_STATUS_BAR_BOTH) &&
                       position == StatusBarOverlayPosition::Top;
  if (!drawBottom && !drawTop) {
    return;
  }

  const bool legacyTop = drawTop && SETTINGS.legacyXtcTopUsesBottom;
  const auto displayedBar = drawTop ? ReaderStatusBarPosition::Top : ReaderStatusBarPosition::Bottom;
  const auto configuredBar = xtcStatusBarConfigPosition(displayedBar, legacyTop);
  auto config =
      xtcStatusBarConfigForDisplay(displayedBar, legacyTop, SETTINGS.readerStatusBar(ReaderStatusBarPosition::Top),
                                   SETTINGS.readerStatusBar(ReaderStatusBarPosition::Bottom));
  const bool hidden = config.hidden;
  // Preserve the bitmap-strip clearing policy even for a persistently hidden bar.
  config.hidden = false;
  const int statusBarHeight = UITheme::getReaderStatusBarHeight(configuredBar, renderer, &config);
  if (statusBarHeight <= 0) {
    return;
  }

  int orientedMarginTop, orientedMarginRight, orientedMarginBottom, orientedMarginLeft;
  renderer.getOrientedViewableTRBL(&orientedMarginTop, &orientedMarginRight, &orientedMarginBottom,
                                   &orientedMarginLeft);

  int clearY;
  if (position == StatusBarOverlayPosition::Bottom) {
    clearY = renderer.getScreenHeight() - orientedMarginBottom - statusBarHeight - 4;
    if (clearY < 0) {
      clearY = 0;
    }
  } else {
    clearY = std::min(orientedMarginTop, UITheme::getTopStatusBarY(renderer));
  }
  const int clearHeight = position == StatusBarOverlayPosition::Bottom
                              ? renderer.getScreenHeight() - orientedMarginBottom - clearY
                              : statusBarHeight + UITheme::getInstance().getMetrics().topPadding +
                                    std::max(0, UITheme::getTopStatusBarInset(renderer)) + 4;
  if (clearHeight > 0) {
    renderer.fillRect(0, clearY, renderer.getScreenWidth(), clearHeight, false);
  }

  // XTC pages already contain a status strip in their bitmap. Clear that same
  // overlay area before returning so hiding it does not leave stale pixels.
  if (hidden || !statusBarVisible || !drawContent) {
    return;
  }

  const int pageCount = static_cast<int>(xtc->getPageCount());
  const int displayPage = static_cast<int>(pageToRender) + 1;
  const float progress = pageCount > 0 ? (static_cast<float>(displayPage) * 100.0f) / pageCount : 0.0f;
  const auto pageInfo = getStatusBarInfo(pageToRender, config.contains(ReaderStatusBarItem::TitleChapter));
  char bookTime[24] = {};
  char chapterTime[24] = {};
  const std::string bookTitle = config.contains(ReaderStatusBarItem::TitleBook) ? xtc->getTitle() : "";
  ReaderStatusBarContent content;
  content.batteryPercentage = batteryPercentage;
  content.bookProgress = progress;
  content.chapterPage = pageInfo.currentPage;
  content.chapterPageCount = pageInfo.pageCount;
  content.bookTitle = bookTitle.c_str();
  content.chapterTitle = pageInfo.title.c_str();
  content.timeLeftBook = config.contains(ReaderStatusBarItem::TimeLeftBook) &&
                                 formatTimeLeftLabel(bookTime, sizeof(bookTime), pageToRender, true)
                             ? bookTime
                             : nullptr;
  content.timeLeftChapter = config.contains(ReaderStatusBarItem::TimeLeftChapter) &&
                                    formatTimeLeftLabel(chapterTime, sizeof(chapterTime), pageToRender, false)
                                ? chapterTime
                                : nullptr;
  GUI.drawReaderStatusBar(renderer, displayedBar, content, legacyTop ? &config : nullptr);
}

void XtcReaderActivity::renderPage(const uint32_t pageToRender) {
  // Pre-rendered XTCH shades need the image waveform, not the text-only AA mode.
  const ReaderUtils::ReaderRefreshScope readerRefresh(renderer, GfxRenderer::RefreshContent::Image);
  const uint16_t pageWidth = xtc->getPageWidth();
  const uint16_t pageHeight = xtc->getPageHeight();
  const uint8_t bitDepth = xtc->getBitDepth();
  const auto renderOverlays = [this, pageToRender](const bool drawContent) {
    int batteryPercentage = -1;
    if (drawContent && statusBarVisible &&
        (SETTINGS.readerStatusBar(ReaderStatusBarPosition::Top).contains(ReaderStatusBarItem::Battery) ||
         SETTINGS.readerStatusBar(ReaderStatusBarPosition::Bottom).contains(ReaderStatusBarItem::Battery))) {
      batteryPercentage = powerManager.getBatteryPercentage();
    }
    renderStatusBarOverlay(StatusBarOverlayPosition::Top, pageToRender, drawContent, batteryPercentage);
    renderStatusBarOverlay(StatusBarOverlayPosition::Bottom, pageToRender, drawContent, batteryPercentage);
  };

#if defined(CROSSINK_COMIC)
  if (xtc->isComic()) {
    (void)pageWidth;
    (void)pageHeight;
    renderComicPage(pageToRender);
    return;
  }
#endif

  if (xtcZoomTile >= 0 && xtcZoomPage != pageToRender) xtcZoomTile = -1;  // moved by a jump, not a tile step
  XtcZoomTile tile;
  if (xtcZoomTile >= 0) tile = computeXtcZoomTile(pageWidth, pageHeight, xtcZoomTile, xtcRightToLeft());
  const XtcPageFit fit(pageWidth, pageHeight, renderer.getScreenWidth(), renderer.getScreenHeight(), tile.x, tile.y,
                       tile.width, tile.height);

  if (bitDepth == 2) {
    auto showStreamError = [&]() {
      renderer.clearScreen();
      const char* message =
          xtc->getLastError() == xtc::XtcError::MEMORY_ERROR ? tr(STR_MEMORY_ERROR) : tr(STR_PAGE_LOAD_ERROR);
      renderer.drawCenteredText(UI_12_FONT_ID, 300, message, true, EpdFontFamily::BOLD);
      renderer.displayBuffer();
    };
    // XTCH stores two 48 KB planes. Stream each rendering pass through a 1 KB
    // scratch chunk so fragmented C3 heaps never need one contiguous 96 KB block.
    renderer.clearScreen();
    if (!streamXtchRenderPass(*xtc, pageToRender, pageWidth, pageHeight, renderer, XtchRenderPass::Base, fit)) {
      showStreamError();
      return;
    }
    renderOverlays(true);
    openingFeedback.finish();

    if (ReaderUtils::displayDeferredGrayscale(renderer, pagesUntilFullRefresh, deferredGrayscalePlanes, [&]() {
          const auto pass =
              renderer.getRenderMode() == GfxRenderer::GRAYSCALE_LSB ? XtchRenderPass::Lsb : XtchRenderPass::Msb;
          if (!streamXtchRenderPass(*xtc, pageToRender, pageWidth, pageHeight, renderer, pass, fit)) return false;
          if (pass == XtchRenderPass::Msb) streamXtchLevels(*xtc, pageToRender, pageWidth, pageHeight, renderer, fit);
          renderOverlays(false);
          return true;
        })) {
      pluginEvents.rendered(xtc->getPageCount() ? static_cast<int>((pageToRender + 1ULL) * 10000 / xtc->getPageCount())
                                                : 0);
      return;
    }

    if (renderer.combinesGrayscaleBase()) {
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, ReaderUtils::PageRefresh::GrayscaleBase);
    } else if (pagesUntilFullRefresh <= 1) {
      renderer.displayBuffer(pagesUntilFullRefresh < 0 ? manualScreenRefreshMode() : HalDisplay::HALF_REFRESH);
      renderer.preconditionGrayscale();
      pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    } else {
      renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      pagesUntilFullRefresh--;
    }

    renderer.clearScreen(0x00);
    if (!streamXtchRenderPass(*xtc, pageToRender, pageWidth, pageHeight, renderer, XtchRenderPass::Lsb, fit)) {
      showStreamError();
      return;
    }
    renderOverlays(false);
    renderer.copyGrayscaleLsbBuffers();

    renderer.clearScreen(0x00);
    if (!streamXtchRenderPass(*xtc, pageToRender, pageWidth, pageHeight, renderer, XtchRenderPass::Msb, fit)) {
      showStreamError();
      return;
    }
    streamXtchLevels(*xtc, pageToRender, pageWidth, pageHeight, renderer, fit);
    renderOverlays(false);
    renderer.copyGrayscaleMsbBuffers();
    renderer.displayGrayBuffer();

    renderer.clearScreen();
    if (!streamXtchRenderPass(*xtc, pageToRender, pageWidth, pageHeight, renderer, XtchRenderPass::Base, fit)) {
      showStreamError();
      return;
    }
    renderOverlays(true);
    renderer.cleanupGrayscaleWithFrameBuffer();
    pluginEvents.rendered(xtc->getPageCount() ? static_cast<int>((pageToRender + 1ULL) * 10000 / xtc->getPageCount())
                                              : 0);
    return;
  }

  // Calculate buffer size for one page
  // XTG (1-bit): Row-major, ((width+7)/8) * height bytes.
  const size_t pageBufferSize = ((pageWidth + 7) / 8) * pageHeight;

  // Allocate page buffer
  uint8_t* pageBuffer = static_cast<uint8_t*>(malloc(pageBufferSize));
  if (!pageBuffer) {
    LOG_ERR("XTR", "Failed to allocate page buffer (%lu bytes)", pageBufferSize);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_MEMORY_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  // Load page data
  size_t bytesRead = xtc->loadPage(pageToRender, pageBuffer, pageBufferSize);
  if (bytesRead == 0) {
    LOG_ERR("XTR", "Failed to load page %lu: bufferSize=%lu bitDepth=%u error=%s", pageToRender, pageBufferSize,
            bitDepth, xtc::errorToString(xtc->getLastError()));
    free(pageBuffer);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_PAGE_LOAD_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }

  showOpeningFeedback();
  // Clear screen first
  renderer.clearScreen();

  // Copy page bitmap using GfxRenderer's drawPixel
  // XTC/XTCH pages are pre-rendered with status bar included, so render full page
  const uint16_t maxSrcY = pageHeight;

  // 1-bit mode: 8 pixels per byte, MSB first
  const size_t srcRowBytes = (pageWidth + 7) / 8;  // 60 bytes for 480 width

  for (uint16_t srcY = 0; srcY < maxSrcY; srcY++) {
    const size_t srcRowStart = srcY * srcRowBytes;

    for (uint16_t srcX = 0; srcX < pageWidth; srcX++) {
      // Read source pixel (MSB first, bit 7 = leftmost pixel)
      const size_t srcByte = srcRowStart + srcX / 8;
      const size_t srcBit = 7 - (srcX % 8);
      const bool isBlack = !((pageBuffer[srcByte] >> srcBit) & 1);  // XTC: 0 = black, 1 = white

      if (isBlack) {
        fit.forEach(srcX, srcY, [&](const int sx, const int sy) { renderer.drawPixel(sx, sy, true); });
      }
    }
  }
  // White pixels are already cleared by clearScreen()

  free(pageBuffer);

  renderOverlays(true);

  // Display with appropriate refresh
  ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);
  pluginEvents.rendered(xtc->getPageCount() ? static_cast<int>((pageToRender + 1ULL) * 10000 / xtc->getPageCount())
                                            : 0);
}

bool XtcReaderActivity::saveProgress(const uint32_t page) {
  if (!xtc) {
    return false;
  }
  if (progressSaveDebouncer.preservesFallback(page)) return true;

  uint8_t data[4];
  data[0] = page & 0xFF;
  data[1] = (page >> 8) & 0xFF;
  data[2] = (page >> 16) & 0xFF;
  data[3] = (page >> 24) & 0xFF;
  if (!OwnedFileSwap::save("XTR", xtc->progressPath(), data, sizeof(data))) return false;
  if (xtc->isConvertedComic()) {
    // The CBZ page too: reading the CBZ itself again (the converted book removed) goes on from here.
    const uint32_t comicPage = xtc->comicPageForConvertedScreen(page);
    const uint8_t comicData[4] = {static_cast<uint8_t>(comicPage), static_cast<uint8_t>(comicPage >> 8),
                                  static_cast<uint8_t>(comicPage >> 16), static_cast<uint8_t>(comicPage >> 24)};
    OwnedFileSwap::save("XTR", xtc->getCachePath() + "/progress.bin", comicData, sizeof(comicData));
  }
  progressSaveDebouncer.markPersisted(page);
  // XTC has no KOReader position; reading only changes its stats, and only with tracking on.
  if (statsTrackingActive) pendingSync.mark(xtc->getPath(), SyncPending::STATS_BIT);
  return true;
}

bool XtcReaderActivity::queueProgressSave(const uint32_t pageToRender) {
  if (!progressSaveDebouncer.observe(pageToRender)) {
    return true;
  }
  return saveProgress(pageToRender);
}

bool XtcReaderActivity::flushQueuedProgress() {
  return !progressSaveDebouncer.hasPending() || saveProgress(progressSaveDebouncer.lastObservedPosition());
}

void XtcReaderActivity::loadProgress() {
  // A comic converted since it was last read starts on the first screen of the CBZ page it was left on.
  const bool fromComicPage = xtc->isConvertedComic() && !Storage.exists(xtc->progressPath().c_str());
  const std::string path = fromComicPage ? xtc->getCachePath() + "/progress.bin" : xtc->progressPath();
  uint8_t data[4];
  size_t bytes = 0;
  const auto read = OwnedFileSwap::read("XTR", path, data, sizeof(data), sizeof(data), bytes);
  if (read == OwnedFileSwap::ReadResult::Unreadable) {
    LOG_ERR("XTR", "Saved page unreadable: kept until the reader moves");
    progressSaveDebouncer.protectFallback(currentPage);
  }
  if (read != OwnedFileSwap::ReadResult::Loaded) return;

  currentPage = data[0] | (data[1] << 8) | (data[2] << 16) | (data[3] << 24);
  if (fromComicPage) currentPage = xtc->convertedScreenForComicPage(currentPage);

  // Validate page number
  if (currentPage >= xtc->getPageCount()) {
    currentPage = 0;
  }
}

#if defined(CROSSINK_COMIC)
void XtcReaderActivity::renderComicPage(const uint32_t pageToRender) {
  const auto renderOverlays = [this, pageToRender](const bool drawContent) {
    int batteryPercentage = -1;
    if (drawContent && statusBarVisible &&
        (SETTINGS.readerStatusBar(ReaderStatusBarPosition::Top).contains(ReaderStatusBarItem::Battery) ||
         SETTINGS.readerStatusBar(ReaderStatusBarPosition::Bottom).contains(ReaderStatusBarItem::Battery))) {
      batteryPercentage = powerManager.getBatteryPercentage();
    }
    renderStatusBarOverlay(StatusBarOverlayPosition::Top, pageToRender, drawContent, batteryPercentage);
    renderStatusBarOverlay(StatusBarOverlayPosition::Bottom, pageToRender, drawContent, batteryPercentage);
  };

  if (!comicCacheSwept) {
    // Zoomed pages left by an earlier session, and whole pages of the old layout (pg<n>_<w>x<h>, before PLAN 144).
    comicCacheSwept = true;
    std::vector<std::string> stale;
    FsFile dir = Storage.open(xtc->getCachePath().c_str());
    if (dir && dir.isDirectory()) {
      char name[96];
      for (FsFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
        file.getName(name, sizeof(name));
        file.close();
        if (strncmp(name, "pg", 2) == 0 || name[0] == 'z') stale.push_back(xtc->getCachePath() + "/" + name);
      }
    }
    if (dir) dir.close();
    for (const auto& path : stale) Storage.remove(path.c_str());
    if (!stale.empty()) LOG_DBG("CBZ", "Removed %u old page caches", static_cast<unsigned>(stale.size()));
  }

  setComicImageSource(xtc.get());  // the sleep screen's page drawing may have cleared it
  if (comicZoomTile >= 0 && comicZoomPage != pageToRender) comicZoomTile = -1;  // moved by a jump, not a tile step
  const int zoomTile = comicZoomTile;
  const unsigned long started = millis();
  ImageBlock::setToneCurve(comicToneCurve(comicContrast));
  const bool basePortrait = renderer.getScreenWidth() < renderer.getScreenHeight();
  std::optional<ComicOrientation> turned;
  turned.emplace(renderer, *xtc, pageToRender, basePortrait);
  ComicView view;
  bool viewOk = comicView(*xtc, renderer, pageToRender, zoomTile, comicContrast, view);
  // A zoomed page is larger than the screen: decode the whole of it into its cache first (once for its four tiles),
  // then every pass draws the tile from the cache.
  if (viewOk && zoomTile >= 0 && !decodeComicView(renderer, view, pageToRender, "zoom")) {
    comicZoomTile = -1;
    viewOk = comicView(*xtc, renderer, pageToRender, -1, comicContrast, view);
  }
  bool panelZoomed = false;
  int shownPanel = -1;  // the panel shown in panel view
  if (viewOk && zoomTile < 0 && comicPanelMode && !turned->turnedToLandscape()) {
    if (comicPanelIndexPage != pageToRender) {
      comicPanelIndexPage = pageToRender;
      comicPanelIndex = 0;  // reached by a jump, not a page turn
    }
    const ComicPanels* panels = comicPanelsFor(pageToRender, true);
    if (panels && !panels->rects.empty()) {
      const int count = static_cast<int>(panels->rects.size());
      if (comicPanelIndex == COMIC_PANEL_LAST || comicPanelIndex >= count) comicPanelIndex = count - 1;
      if (comicPanelIndex < 0) comicPanelIndex = 0;
      shownPanel = comicPanelIndex;
      ComicView panelView;
      if (comicPanelView(*xtc, renderer, pageToRender, panels->rects[comicPanelIndex], panels->fitWidth,
                         panels->fitHeight, panels->maxZoom, comicContrast, panelView)) {
        panelZoomed = panelView.imagePath != view.imagePath;
        if (!panelZoomed || decodeComicView(renderer, panelView, pageToRender, "panel")) {
          view = panelView;
        } else {
          panelZoomed = false;
        }
      }
    }
  }
  renderer.clearScreen();
  if (!viewOk || !drawComicView(renderer, view, pageToRender)) {
    renderer.clearScreen();
    renderer.drawCenteredText(UI_12_FONT_ID, 300, tr(STR_PAGE_LOAD_ERROR), true, EpdFontFamily::BOLD);
    renderer.displayBuffer();
    return;
  }
  const unsigned long decoded = millis();
  renderOverlays(true);
  openingFeedback.finish();

  if (renderer.combinesGrayscaleBase()) {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, ReaderUtils::PageRefresh::GrayscaleBase);
  } else if (pagesUntilFullRefresh <= 1) {
    renderer.displayBuffer(pagesUntilFullRefresh < 0 ? manualScreenRefreshMode() : HalDisplay::HALF_REFRESH);
    renderer.preconditionGrayscale();
    pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
  } else {
    renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
    pagesUntilFullRefresh--;
  }
  ReaderUtils::renderAntiAliased(renderer, [&]() {
    drawComicView(renderer, view, pageToRender);
    renderOverlays(false);
  });
  LOG_INF("CBZ", "page %u tile %d: draw %lu ms, total %lu ms", static_cast<unsigned>(pageToRender), zoomTile,
          decoded - started, millis() - started);
  if (zoomTile >= 0 || panelZoomed) {
    keepComicCache(view.imagePath);
  } else {
    markComicPrepared(pageToRender, true);
  }
  comicScreenShowsPage = true;
  comicLastActivityMs = millis();
  pluginEvents.rendered(xtc->getPageCount() ? static_cast<int>((pageToRender + 1ULL) * 10000 / xtc->getPageCount())
                                            : 0);
  turned.reset();

  // What the reader is heading to, decoded while this is read: in panel view the next panel of this page first (each
  // panel is a decode of its own), then the next page (the whole page: zoomed reading leaves the zoom at it).
  const bool backwards =
      lastComicPage != UINT32_MAX && (pageToRender < lastComicPage || (pageToRender == lastComicPage && shownPanel >= 0 &&
                                                                       lastComicPanel >= 0 && shownPanel < lastComicPanel));
  lastComicPage = pageToRender;
  lastComicPanel = shownPanel;
  // From here on any input stops the decodes (what was not decoded then decodes when it is shown).
  const ComicBackgroundWork work(comicBackgroundBusy);
  if (shownPanel >= 0) {
    const ComicPanels* panels = comicPanelsFor(pageToRender, false);
    const int next = backwards ? shownPanel - 1 : shownPanel + 1;
    if (panels && next >= 0 && next < static_cast<int>(panels->rects.size())) {
      ComicView nextView;
      if (comicPanelView(*xtc, renderer, pageToRender, panels->rects[next], panels->fitWidth, panels->fitHeight,
                         panels->maxZoom, comicContrast, nextView) &&
          nextView.cropped && decodeComicView(renderer, nextView, pageToRender, "panel next")) {
        keepComicCache(nextView.imagePath);
        if (panelZoomed) keepComicCache(view.imagePath);  // the panel shown stays the newest
      }
      if (work.stopped()) return;
    }
  }
  const uint32_t ahead = backwards ? pageToRender - 1 : pageToRender + 1;
  if ((backwards && pageToRender == 0) || ahead >= xtc->getPageCount()) return;
  const ComicOrientation aheadTurned(renderer, *xtc, ahead, basePortrait);
  // Panel view finds the panels first: that decode fills the page's cache too.
  if (comicPanelMode && !aheadTurned.turnedToLandscape()) comicPanelsFor(ahead, true);
  if (work.stopped()) return;
  ComicView aheadView;
  if (comicView(*xtc, renderer, ahead, -1, comicContrast, aheadView)) {
    const bool ok = decodeComicView(renderer, aheadView, ahead, "ahead");
    if (work.stopped()) return;
    markComicPrepared(ahead, ok);
  }
  // Panel view: the next page's panels, and the zoom of the panel it opens on (its first, or its last going back).
  if (comicPanelMode && !aheadTurned.turnedToLandscape()) {
    const ComicPanels* panels = comicPanelsFor(ahead, true);
    if (panels && !panels->rects.empty()) {
      const comic::Rect& first = backwards ? panels->rects.back() : panels->rects.front();
      ComicView panelView;
      if (comicPanelView(*xtc, renderer, ahead, first, panels->fitWidth, panels->fitHeight, panels->maxZoom,
                         comicContrast, panelView) &&
          panelView.cropped && decodeComicView(renderer, panelView, ahead, "panel ahead")) {
        keepComicCache(panelView.imagePath);
        if (panelZoomed) keepComicCache(view.imagePath);  // the panel shown stays the newest
      }
    }
  }
  comicLastActivityMs = millis();
}

// The panels of a page, from the two kept (the page shown and the one ahead), else found now when `find` (the whole
// page decoded into its cache first). Null when they cannot be found.
const XtcReaderActivity::ComicPanels* XtcReaderActivity::comicPanelsFor(const uint32_t page, const bool find) {
  for (const ComicPanels& kept : comicPanels) {
    if (kept.page == page && kept.contrast == comicContrast && kept.rightToLeft == xtc->comicRightToLeft()) {
      return &kept;
    }
  }
  if (!find) return nullptr;
  // Replace the entry that is neither this page nor the one next to the page shown.
  ComicPanels& slot = (comicPanels[0].page == currentPage) ? comicPanels[1] : comicPanels[0];
  slot = ComicPanels{};
  const unsigned long started = millis();
  ComicView whole;
  if (!comicView(*xtc, renderer, page, -1, comicContrast, whole)) return nullptr;
  if (!readComicPanels(comicPanelsPath(*xtc, comicContrast, page), whole.width, whole.height,
                       xtc->comicRightToLeft(), slot.rects)) {
    if (!findComicPanels(renderer, *xtc, page, whole, comicContrast, slot.rects) || comicStopPolled()) {
      slot.rects.clear();
      return nullptr;
    }
    markComicPrepared(page, true);
  }
  const int width = whole.width, height = whole.height;
  slot.page = page;
  slot.contrast = comicContrast;
  slot.rightToLeft = xtc->comicRightToLeft();
  slot.fitWidth = width;
  slot.fitHeight = height;
  // Each panel is zoomed on its own to fill the screen, up to this (and never far past the image's own pixels).
  uint16_t sourceWidth = 0, sourceHeight = 0;
  float maxZoom = COMIC_PANEL_MAX_ZOOM;
  if (xtc->comicPageSize(page, sourceWidth, sourceHeight) && width > 0) {
    maxZoom = std::min(maxZoom, std::max(1.0f, COMIC_PANEL_MAX_SOURCE_ZOOM * static_cast<float>(sourceWidth) /
                                                   static_cast<float>(width)));
  }
  slot.maxZoom = maxZoom;
  LOG_INF("CBZ", "page %u: %u panels, zoom up to %.2f (%lu ms)", static_cast<unsigned>(page),
          static_cast<unsigned>(slot.rects.size()), static_cast<double>(slot.maxZoom), millis() - started);
  return &slot;
}

void XtcReaderActivity::keepComicCache(const std::string& imagePath) {
  comicCachedImages.erase(std::remove(comicCachedImages.begin(), comicCachedImages.end(), imagePath),
                          comicCachedImages.end());
  comicCachedImages.push_back(imagePath);
  while (comicCachedImages.size() > COMIC_CACHED_ZOOMS) {
    removeComicImage(comicCachedImages.front());
    comicCachedImages.erase(comicCachedImages.begin());
  }
}

// Which pages already have a whole-page cache at the current contrast: the names in pages_c<k>/<bucket>/.
void XtcReaderActivity::loadComicPrepared() {
  const uint32_t pageCount = xtc->getPageCount();
  comicPrepared.assign(pageCount, 0);
  comicPreparedCount = 0;
  comicPrepareRemaining = pageCount;
  comicPreparedContrast = comicContrast;
  comicPrepareFailures = 0;
  comicPrepareStopped = false;
  const unsigned long started = millis();
  for (uint32_t bucket = 0; pageCount && bucket <= (pageCount - 1) / 100; bucket++) {
    const std::string path = comicPageBucket(*xtc, comicContrast, bucket * 100);
    FsFile dir = Storage.open(path.c_str());
    if (!dir) continue;
    if (dir.isDirectory()) {
      char name[64];
      for (FsFile file = dir.openNextFile(); file; file = dir.openNextFile()) {
        file.getName(name, sizeof(name));
        file.close();
        const size_t length = strlen(name);
        if (name[0] != 'p' || length < 5 || strcmp(name + length - 4, ".pxc") != 0) continue;
        char* end = nullptr;
        const unsigned long page = strtoul(name + 1, &end, 10);
        if (end == name + 1 || *end != '_' || page >= pageCount || comicPrepared[page]) continue;
        comicPrepared[page] = 1;
        comicPreparedCount++;
        comicPrepareRemaining--;
      }
    }
    dir.close();
  }
  comicPrepareFinished = comicPrepareRemaining == 0;
  LOG_INF("CBZ", "%u of %u pages prepared (contrast %u, read in %lu ms)", static_cast<unsigned>(comicPreparedCount),
          static_cast<unsigned>(pageCount), static_cast<unsigned>(comicContrast), millis() - started);
}

void XtcReaderActivity::markComicPrepared(const uint32_t page, const bool ok) {
  if (comicPreparedContrast != comicContrast || page >= comicPrepared.size()) return;
  if (comicPrepared[page] == 0) comicPrepareRemaining--;
  if (ok) {
    if (comicPrepared[page] != 1) comicPreparedCount++;
    comicPrepared[page] = 1;
    comicPrepareFailures = 0;
  } else if (comicPrepared[page] == 0) {
    comicPrepared[page] = 2;
  }
  if (comicPrepareRemaining == 0) {
    comicPrepareFinished = true;
    comicPrepareAll = false;
  }
}

// One page decoded into its cache, on the render task (the decoders need its stack): the first page not prepared
// after the one shown, then from the start.
void XtcReaderActivity::prepareNextComicPage() {
  if (comicPreparedContrast != comicContrast) loadComicPrepared();
  if (comicPrepareStopped || comicPrepareFinished) return;
  const uint32_t pageCount = static_cast<uint32_t>(comicPrepared.size());
  uint32_t page = UINT32_MAX;
  for (uint32_t step = 1; step <= pageCount; step++) {
    const uint32_t candidate = (currentPage + step) % pageCount;
    if (comicPrepared[candidate] == 0) {
      page = candidate;
      break;
    }
  }
  if (page == UINT32_MAX) {
    comicPrepareFinished = true;
    comicPrepareAll = false;
    return;
  }
  setComicImageSource(xtc.get());
  ImageBlock::setToneCurve(comicToneCurve(comicContrast));
  const ComicBackgroundWork work(comicBackgroundBusy);
  const ComicOrientation turned(renderer, *xtc, page, renderer.getScreenWidth() < renderer.getScreenHeight());
  ComicView view;
  bool ok = comicView(*xtc, renderer, page, -1, comicContrast, view);
  if (ok && turned.turnedToLandscape()) {
    ok = decodeComicView(renderer, view, page, "prepare");
  } else if (ok) {
    // The panels too, so panel view never decodes a prepared page again.
    std::vector<comic::Rect> rects;
    ok = findComicPanels(renderer, *xtc, page, view, comicContrast, rects);
  }
  if (work.stopped()) return;  // the reader was touched: the page is tried again later
  markComicPrepared(page, ok);
  if (!ok && ++comicPrepareFailures >= 3) {
    // Three in a row: most likely the card is full; try again next time the comic opens.
    LOG_ERR("CBZ", "Background preparation stopped after %u failures", static_cast<unsigned>(comicPrepareFailures));
    comicPrepareStopped = true;
    comicPrepareFinished = true;
    comicPrepareAll = false;
  }
  if (comicPreparedCount % 10 == 0 || comicPrepareFinished) {
    LOG_INF("CBZ", "prepared %u of %u pages", static_cast<unsigned>(comicPreparedCount),
            static_cast<unsigned>(pageCount));
  }
}

// From loop(): asks the render task for one more page once the reader has been left alone (at once while
// "Prepare the whole comic" runs). The tick is skipped while the page is zoomed or the end screen shows.
void XtcReaderActivity::maybeTickComicPrepare() {
  if (!xtc->isComic() || comicZoomTile >= 0 || currentPage >= xtc->getPageCount() || quickActionsPopup.isActive() ||
      comicPrepareTick.load() || !comicScreenShowsPage.load() || comicPrepareFinished.load()) {
    return;
  }
  if (!comicPrepareAll && millis() - comicLastActivityMs.load() < COMIC_PREPARE_IDLE_MS) return;
  comicPrepareTick = true;
  Activity::requestUpdate();  // not this class's override: the page on screen stays as it is
}

void XtcReaderActivity::requestUpdate(const bool immediate) {
  comicScreenShowsPage = false;
  comicLastActivityMs = millis();
  Activity::requestUpdate(immediate);
}

bool XtcReaderActivity::skipLoopDelay() {
  return xtc && xtc->isComic() && (comicBackgroundBusy.load() || comicPrepareTick.load());
}

// Left on a charger (or told to prepare the whole comic), the reader stays awake until every page is prepared.
bool XtcReaderActivity::preventAutoSleep() {
  if (!xtc || !xtc->isComic() || comicPrepareFinished.load()) return false;
#ifdef SIMULATOR
  return comicPrepareAll.load() || gpio.isUsbConnected();
#else
  return comicPrepareAll.load() || gpio.isUsbConnectedCached();  // the sample the main loop took (no I2C here)
#endif
}
#endif

bool XtcReaderActivity::drawCurrentPageToBuffer(const std::string& filePath, GfxRenderer& renderer) {
  Xtc xtc(filePath, "/.crosspoint");
  if (!xtc.load()) {
    LOG_DBG("SLP", "XTC: failed to load %s", filePath.c_str());
    return false;
  }

  // Load saved page number
  uint32_t savedPage = 0;
  FsFile f;
  if (OwnedFileSwap::recover(xtc.progressPath()) && Storage.openFileForRead("SLP", xtc.progressPath(), f)) {
    uint8_t data[4];
    if (f.read(data, 4) == 4) {
      savedPage = (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) | ((uint32_t)data[3] << 24);
    }
    f.close();
  }
  if (savedPage >= xtc.getPageCount()) savedPage = 0;

#if defined(CROSSINK_COMIC)
  if (xtc.isComic()) {
    xtc.setupCacheDir();
    setComicImageSource(&xtc);
    renderer.clearScreen();
    const bool drawn = drawComicImage(xtc, renderer, savedPage);
    setComicImageSource(nullptr);
    return drawn;
  }
#endif

  const uint16_t pageWidth = xtc.getPageWidth();
  const uint16_t pageHeight = xtc.getPageHeight();
  const uint8_t bitDepth = xtc.getBitDepth();

  // Only use the 1-bit BW path; grayscale is not needed as a background under the overlay
  const size_t pageBufferSize = (bitDepth == 2) ? ((static_cast<size_t>(pageWidth) * pageHeight + 7) / 8) * 2
                                                : ((pageWidth + 7) / 8) * pageHeight;

  uint8_t* pageBuffer = static_cast<uint8_t*>(malloc(pageBufferSize));
  if (!pageBuffer) {
    LOG_ERR("SLP", "XTC: failed to allocate page buffer");
    return false;
  }

  if (xtc.loadPage(savedPage, pageBuffer, pageBufferSize) == 0) {
    LOG_ERR("SLP", "XTC: failed to load page %lu", savedPage);
    free(pageBuffer);
    return false;
  }

  renderer.clearScreen();
  const XtcPageFit fit(pageWidth, pageHeight, renderer.getScreenWidth(), renderer.getScreenHeight());

  if (bitDepth == 2) {
    // 2-bit XTH: draw all non-white pixels as black (BW pass only)
    const size_t planeSize = (static_cast<size_t>(pageWidth) * pageHeight + 7) / 8;
    const uint8_t* plane1 = pageBuffer;
    const uint8_t* plane2 = pageBuffer + planeSize;
    const size_t colBytes = (pageHeight + 7) / 8;
    for (uint16_t y = 0; y < pageHeight; y++) {
      for (uint16_t x = 0; x < pageWidth; x++) {
        const size_t colIndex = pageWidth - 1 - x;
        const size_t byteInCol = y / 8;
        const size_t bitInByte = 7 - (y % 8);
        const size_t byteOffset = colIndex * colBytes + byteInCol;
        const uint8_t bit1 = (plane1[byteOffset] >> bitInByte) & 1;
        const uint8_t bit2 = (plane2[byteOffset] >> bitInByte) & 1;
        if ((bit1 << 1) | bit2) {
          fit.forEach(x, y, [&](const int sx, const int sy) { renderer.drawPixel(sx, sy, true); });
        }
      }
    }
  } else {
    // 1-bit XTG: draw black pixels
    const size_t srcRowBytes = (pageWidth + 7) / 8;
    for (uint16_t srcY = 0; srcY < pageHeight; srcY++) {
      for (uint16_t srcX = 0; srcX < pageWidth; srcX++) {
        const bool isBlack = !((pageBuffer[srcY * srcRowBytes + srcX / 8] >> (7 - srcX % 8)) & 1);
        if (isBlack) fit.forEach(srcX, srcY, [&](const int sx, const int sy) { renderer.drawPixel(sx, sy, true); });
      }
    }
  }

  free(pageBuffer);
  return true;
}

ScreenshotInfo XtcReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Xtc;
  if (xtc) {
    const std::string t = xtc->getTitle();
    snprintf(info.title, sizeof(info.title), "%s", t.c_str());
    const uint32_t pageCount = xtc->getPageCount();
    info.totalPages = pageCount;
    // Clamp to last valid page to avoid sentinel value (currentPage == pageCount)
    uint32_t clampedPage = (pageCount > 0 && currentPage >= pageCount) ? pageCount - 1 : currentPage;
    info.progressPercent = pageCount > 0 ? xtc->calculateProgress(clampedPage) : 0;
    info.currentPage = static_cast<int>(clampedPage) + 1;
  } else {
    info.currentPage = currentPage + 1;
  }
  return info;
}

void XtcReaderActivity::startDailyReadingInterval() {
  // Shortcuts can reach this without a lock; rendering/page turns already hold it.
  std::optional<RenderLock> statsLock;
  if (!RenderLock::heldByCurrentTask()) statsLock.emplace(*this);
  ReadingStatsDateTime local;
  if (pageShownAtMs != 0) getCurrentLocalDailyReadingDateTime(local);
  // Capture the new page clock before storage, but drain with the old start
  // time before replacing it. Storage time is spent reading the visible page.
  flushDeferredReadingStats(false);
  dailyReadingSession.start(local, SETTINGS.clockUtcOffsetQ);
  readingSessionDates.start(local, SETTINGS.clockUtcOffsetQ);
  readingSessionJournal.start(local, SETTINGS.clockUtcOffsetQ);
}

bool XtcReaderActivity::checkpointReadingStatsBeforeRestart() {
  recordCurrentPageReadingTime("restart_checkpoint");
  bool saved = readingSessionJournal.checkpoint();
  if (xtc && (statsTrackingActive || pendingStatsCommit) &&
      !saveReadingSessionCheckpoint(stats, globalStats, sessionReadingSeconds, &readingSessionDates,
                                    xtc->getCachePath())) {
    saved = false;
  }
  if (!saved) LOG_ERR("READER", "Cannot save reading stats before restart; retaining the live session");
  return saved;
}

bool XtcReaderActivity::saveProgressBeforeRestart() {
  // Silent network-mode restarts skip onExit(); coordinate with the render task.
  RenderLock lock(*this);
  bool saved = checkpointReadingStatsBeforeRestart();
  if (!(flushQueuedProgress())) {
    LOG_ERR("READER", "Failed to save progress before restart");
    saved = false;
  }
  return saved;
}
