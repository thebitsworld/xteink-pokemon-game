#include "EpubImageZoomActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstdlib>

#include "MappedInputManager.h"
#include "activities/util/ImageViewerGrayscale.h"
#include "components/UITheme.h"
#include "fontIds.h"

using image_zoom::Point;
using image_zoom::Size;

namespace {

constexpr int CLEAN_REFRESH_EVERY = 6;  // moves on the fast waveform before one that clears what they leave behind
constexpr int CHIP_PAD_X = 12;
constexpr int CHIP_PAD_Y = 8;
constexpr int CHIP_MARGIN = 12;

// The Metalio Plus's 16-level caches take a byte a pixel (15 MB at 4x) and this screen draws four levels.
struct FourLevelCache {
  const bool before = ImageBlock::levelCache();
  FourLevelCache() { ImageBlock::setLevelCache(false); }
  ~FourLevelCache() { ImageBlock::setLevelCache(before); }
};

std::string levelLabel(const int level) { return std::to_string(level) + "x"; }

}  // namespace

EpubImageZoomActivity::EpubImageZoomActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const ImageBlock& picture, const bool grayscale, const bool screenIsPage,
                                             const int anchorX, const int anchorY)
    : Activity("EpubImageZoom", renderer, mappedInput),
      imagePath(picture.getImagePath()),
      sourcePath(picture.getSourcePath()),
      picture{picture.getWidth(), picture.getHeight()},
      wantGrayscale(grayscale),
      screenIsPage(screenIsPage),
      anchorX(anchorX),
      anchorY(anchorY) {}

void EpubImageZoomActivity::onEnter() {
  Activity::onEnter();
  view = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  fitted = image_zoom::fit(picture, viewSize());
  size = image_zoom::scaled(fitted, level);
  offset = image_zoom::clampOffset({size.width * anchorX / 1000 - view.width / 2,
                                    size.height * anchorY / 1000 - view.height / 2},
                                   size, viewSize());
  {
    RenderLock lock(*this);
    removeCaches();  // of another picture, when the power went while it was open
  }
  requestUpdate();
}

void EpubImageZoomActivity::onExit() {
  Activity::onExit();
  removeCaches();
}

bool EpubImageZoomActivity::grayscaleNow() const {
  return wantGrayscale && !renderer.isDisplayInverted() &&
         (renderer.supportsAbsoluteGrayscale() || renderer.supportsTextGrayscale());
}

// The extension is only there to be cut off again: the cache's own suffix takes its place.
std::string EpubImageZoomActivity::cacheName(const std::string& name) const {
  const size_t slash = imagePath.rfind('/');
  return (slash == std::string::npos ? std::string() : imagePath.substr(0, slash + 1)) + name + ".img";
}

ImageBlock EpubImageZoomActivity::levelBlock(const int atLevel) const {
  const Size at = image_zoom::scaled(fitted, atLevel);
  ImageBlock block(imagePath, sourcePath, static_cast<int16_t>(at.width), static_cast<int16_t>(at.height));
  block.setCacheName(cacheName("zoom" + std::to_string(atLevel)));
  return block;
}

// Named by level: a failed decode is remembered by name, and must not stop the smaller levels.
ImageBlock EpubImageZoomActivity::viewBlock(const int atLevel) const {
  const int width = std::min(size.width, view.width);
  const int height = std::min(size.height, view.height);
  ImageBlock block(imagePath, sourcePath, static_cast<int16_t>(width), static_cast<int16_t>(height));
  block.setCacheName(cacheName("zoomview" + std::to_string(atLevel)));
  block.setCrop(size.width, size.height, std::max(0, offset.x), std::max(0, offset.y));
  return block;
}

void EpubImageZoomActivity::removeCaches() const {
  const FourLevelCache fourLevels;
  for (int at = image_zoom::WHOLE; at <= image_zoom::MAX; ++at) {
    levelBlock(at).removeCache();
    viewBlock(at).removeCache();
  }
}

void EpubImageZoomActivity::showLoading() {
  if (popupShown) return;
  popupShown = true;
  if (!screenIsPage) renderer.clearScreen();
  GUI.drawPopup(renderer, tr(STR_LOADING));
  cleanRefresh = true;  // the popup's box would stay behind a fast refresh
}

bool EpubImageZoomActivity::prepareLevel(const bool grayscale) {
  if (!byView[level]) {
    ImageBlock whole = levelBlock(level);
    if (whole.hasValidCache(grayscale)) return true;
    showLoading();
    const uint32_t started = millis();
    if (whole.decodeToCache(renderer, grayscale)) {
      LOG_INF("ZOOM", "%dx: %dx%d in %u ms", level, size.width, size.height, static_cast<unsigned>(millis() - started));
      return true;
    }
    whole.removeCache();
    if (level == image_zoom::WHOLE) return false;
    byView[level] = true;
  }
  ImageBlock part = viewBlock(level);
  if (viewLevel == level && viewOffset.x == offset.x && viewOffset.y == offset.y && part.hasValidCache(grayscale)) {
    return true;
  }
  part.removeCache();
  viewLevel = 0;
  showLoading();
  const uint32_t started = millis();
  if (!part.decodeToCache(renderer, grayscale)) {
    part.removeCache();
    return false;
  }
  LOG_INF("ZOOM", "%dx: one view of %dx%d in %u ms", level, size.width, size.height,
          static_cast<unsigned>(millis() - started));
  viewLevel = level;
  viewOffset = offset;
  return true;
}

void EpubImageZoomActivity::setLevel(const int next, const Point anchor) {
  const Size nextSize = image_zoom::scaled(fitted, next);
  offset = image_zoom::zoomOffset(offset, size, nextSize, viewSize(), anchor);
  size = nextSize;
  level = next;
  cleanRefresh = true;
}

// Swipes slower than a gesture's time limit. True once, when a finger that travelled lets go.
bool EpubImageZoomActivity::trackDrag() {
  constexpr int MIN_TRAVEL = 40;
  Point at;
  if (mappedInput.isScreenTouchHeld(at.x, at.y)) {
    if (dragState == Drag::None) {
      dragState = Drag::Held;
      dragStart = at;
    }
    dragLast = at;
    return false;
  }
  const bool ended = dragState == Drag::Held;
  dragState = Drag::None;
  return ended && std::max(std::abs(dragLast.x - dragStart.x), std::abs(dragLast.y - dragStart.y)) >= MIN_TRAVEL;
}

void EpubImageZoomActivity::loop() {
  using Button = MappedInputManager::Button;
  Activity::loop();

  int tapX = 0;
  int tapY = 0;
  const bool back = mappedInput.wasReleased(Button::Back);
  const bool tapped = !back && mappedInput.wasScreenTapped(tapX, tapY);
  const bool confirm = mappedInput.wasReleased(Button::Confirm);
  MappedInputManager::SwipeDir direction = MappedInputManager::SwipeDir::None;
  int startX = 0, startY = 0, endX = 0, endY = 0;
  bool dragged = mappedInput.wasSwipeWithPoints(direction, startX, startY, endX, endY);
  const bool slowDrag = trackDrag();
  if (!dragged && slowDrag) {
    dragged = true;
    startX = dragStart.x, startY = dragStart.y, endX = dragLast.x, endY = dragLast.y;
  }
  if (back || tapped) dragged = false;
  // As in menus: the keys that lie one above the other, as the reader is held, move the picture up and down.
  const auto moves = [&](const Button direction) { return mappedInput.wasReleased(mappedInput.menuButton(direction)); };
  const int dx = moves(Button::Left) ? -1 : moves(Button::Right) ? 1 : 0;
  const int dy = moves(Button::Up) ? -1 : moves(Button::Down) ? 1 : 0;
  if (!back && !tapped && !confirm && !dragged && dx == 0 && dy == 0) return;

  RenderLock lock(*this);  // the render task reads the level and the offset
  if (back || failed || (tapped && inChip(tapX, tapY))) {
    lock.unlock();
    finish();
    return;
  }

  if (confirm || tapped) {
    const int next = image_zoom::nextLevel(level, highest);
    if (next == level) return;
    setLevel(next, tapped ? Point{tapX - view.x, tapY - view.y} : Point{view.width / 2, view.height / 2});
  } else {
    const Point before = offset;
    offset = dragged ? image_zoom::clampOffset({offset.x + startX - endX, offset.y + startY - endY}, size, viewSize())
                     : image_zoom::panOffset(offset, size, viewSize(), dx, dy);
    if (offset.x == before.x && offset.y == before.y) return;
  }
  lock.unlock();
  requestUpdate();
}

std::string EpubImageZoomActivity::chipLabel() const {
  using Placement = MappedInputManager::Label::Placement;
  const auto back = mappedInput.withBackArrow(tr(STR_BACK));
  std::string label = back.text;
  if (back.arrow) label = back.placement == Placement::Prefix ? back.arrow + label : label + back.arrow;
  return label + "  " + levelLabel(level);
}

// Touch readers have no key hints: a small box in the corner says how large the picture is and leads back.
Rect EpubImageZoomActivity::chip() const {
  if (!mappedInput.hasTouchHardware()) return Rect{};
  const std::string label = chipLabel();
  const int width = renderer.getTextWidth(UI_10_FONT_ID, label.c_str()) + 2 * CHIP_PAD_X;
  const int height = renderer.getLineHeight(UI_10_FONT_ID) + 2 * CHIP_PAD_Y;
  return Rect{view.x + CHIP_MARGIN, view.y + view.height - CHIP_MARGIN - height, width, height};
}

bool EpubImageZoomActivity::inChip(const int x, const int y) const {
  const Rect box = chip();
  return x >= box.x && x < box.x + box.width && y >= box.y && y < box.y + box.height;
}

void EpubImageZoomActivity::fillOutsideView(const bool black) const {
  const int width = renderer.getScreenWidth();
  const int bottom = view.y + view.height;
  const int right = view.x + view.width;
  if (view.y > 0) renderer.fillRect(0, 0, width, view.y, black);
  if (bottom < renderer.getScreenHeight()) {
    renderer.fillRect(0, bottom, width, renderer.getScreenHeight() - bottom, black);
  }
  if (view.x > 0) renderer.fillRect(0, view.y, view.x, view.height, black);
  if (right < width) renderer.fillRect(right, view.y, width - right, view.height, black);
}

void EpubImageZoomActivity::drawChrome() {
  fillOutsideView(false);  // the enlarged picture was drawn under the hints too
  if (mappedInput.hasTouchHardware()) {
    const Rect box = chip();
    const std::string label = chipLabel();
    renderer.fillRect(box.x, box.y, box.width, box.height, false);
    renderer.drawRect(box.x, box.y, box.width, box.height, true);
    renderer.drawText(UI_10_FONT_ID, box.x + CHIP_PAD_X, box.y + CHIP_PAD_Y, label.c_str(), true);
    return;
  }
  using Button = MappedInputManager::Button;
  const std::string next = levelLabel(image_zoom::nextLevel(level, highest));
  const bool upDown = mappedInput.menuButton(Button::Up) == Button::Left;  // what the front pair does
  const bool moves = upDown ? size.height > view.height : size.width > view.width;
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), next.c_str(),
                                            !moves   ? ""
                                            : upDown ? tr(STR_DIR_UP)
                                                     : tr(STR_DIR_LEFT),
                                            !moves   ? ""
                                            : upDown ? tr(STR_DIR_DOWN)
                                                     : tr(STR_DIR_RIGHT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void EpubImageZoomActivity::render(RenderLock&&) {
  const FourLevelCache fourLevels;
  const bool grayscale = grayscaleNow();
  popupShown = false;
  // A level that cannot be made falls back to the one below it, and is not offered again.
  while (!failed && !prepareLevel(grayscale)) {
    if (level == image_zoom::WHOLE) {
      failed = true;
      break;
    }
    LOG_ERR("ZOOM", "%dx is too large here", level);
    highest = std::max(image_zoom::WHOLE, level - 1);
    setLevel(level - 1, {view.width / 2, view.height / 2});
  }

  const bool clean = cleanRefresh || ++fastRefreshes >= CLEAN_REFRESH_EVERY;
  bool drawn = false;
  bool cached = grayscale;  // which of the two caches is ready
  if (!failed) {
    ImageBlock block = byView[level] ? viewBlock(level) : levelBlock(level);
    const int x = view.x - (byView[level] ? std::min(0, offset.x) : offset.x);
    const int y = view.y - (byView[level] ? std::min(0, offset.y) : offset.y);
    drawn = renderImageViewerGrayscale(
        renderer,
        [&](const bool gray, const bool completeFrame) {
          if (gray != cached) {  // the gray waveform refused to start: the picture again in black and white
            popupShown = true;
            if (!prepareLevel(gray)) return false;
            cached = gray;
          }
          if (!block.render(renderer, x, y, true, gray)) return false;
          if (completeFrame) {
            drawChrome();
            return true;
          }
          // An overlay plane holds only the picture's grays: none of them where the hints or the box are.
          fillOutsideView(true);
          const Rect box = chip();
          if (box.width > 0) renderer.fillRect(box.x, box.y, box.width, box.height, true);
          return true;
        },
        grayscale, clean ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  }
  if (!drawn) {
    failed = true;
    renderer.setRenderMode(GfxRenderer::BW);
    renderer.clearScreen();
    renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() / 2, tr(STR_IMAGE_ZOOM_FAILED));
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
  }
  screenIsPage = true;
  if (clean) fastRefreshes = 0;
  cleanRefresh = false;
}
