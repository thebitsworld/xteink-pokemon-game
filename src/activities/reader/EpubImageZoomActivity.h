#pragma once

#include <Epub/blocks/ImageBlock.h>

#include <string>

#include "ImageZoomGeometry.h"
#include "activities/Activity.h"
#include "components/themes/BaseTheme.h"

// xteink-pokemon: one picture of an EPUB page over the whole screen, enlarged 2, 3 or 4 times (PLAN 238).
//
// Each level is decoded once into a pixel cache on the card (zoom<level>.* beside the page's image caches, removed when
// the screen closes) and the visible part is read from it, so moving about needs no decode and no picture in RAM. A
// level that does not fit in memory that way is decoded view by view instead: a band of the screen's width only.
class EpubImageZoomActivity final : public Activity {
 public:
  // anchorX, anchorY: the spot of the picture to look at first, in thousandths of its size.
  // screenIsPage: the frame buffer still holds the page (a popup can be drawn over it).
  EpubImageZoomActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const ImageBlock& picture, bool grayscale,
                        bool screenIsPage, int anchorX = 500, int anchorY = 500);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool isReaderActivity() const override { return true; }
  bool allowPowerAsConfirmInReaderMode() const override { return true; }

 private:
  std::string imagePath;
  std::string sourcePath;
  image_zoom::Size picture;
  const bool wantGrayscale;
  bool screenIsPage;
  int anchorX;
  int anchorY;

  Rect view;  // the screen without the key hints
  image_zoom::Size fitted;
  image_zoom::Size size;
  image_zoom::Point offset;
  int level = image_zoom::FIRST;
  int highest = image_zoom::MAX;
  bool byView[image_zoom::MAX + 1] = {};  // levels too large to decode whole: decoded one view at a time
  int viewLevel = 0;                      // what the one-view cache holds
  image_zoom::Point viewOffset;
  bool popupShown = false;
  bool failed = false;
  int fastRefreshes = 0;
  enum class Drag : uint8_t { Opening, None, Held };
  Drag dragState = Drag::Opening;  // the finger that opened the screen may still be down
  image_zoom::Point dragStart;
  image_zoom::Point dragLast;
  bool cleanRefresh = true;

  image_zoom::Size viewSize() const { return {view.width, view.height}; }
  bool trackDrag();
  bool grayscaleNow() const;
  std::string cacheName(const std::string& name) const;
  ImageBlock levelBlock(int atLevel) const;
  ImageBlock viewBlock(int atLevel) const;
  void removeCaches() const;
  bool prepareLevel(bool grayscale);
  void showLoading();
  void setLevel(int next, image_zoom::Point anchor);
  void drawChrome();
  Rect chip() const;  // empty on button readers
  bool inChip(int x, int y) const;
  std::string chipLabel() const;
  void fillOutsideView(bool black) const;
};
