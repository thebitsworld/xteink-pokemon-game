#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/InkTheme.h"
#include "vanquyen/VanQuyenService.h"

// The Vạn Quyển tab's page (design approved 2026-12-18): the cultivator meditating in the cave (the game's
// dong-phu art from the SD card, dithered, the window over its lower part), the realm with its stage bar, what waits
// in the game, and a button that opens it. It fits one screen: the art takes the height left over. Left / Right go to
// the next tab on button readers (the game would take them as its own keys); a tap or Confirm opens the game.
class InkVanQuyenActivity final : public Activity {
 public:
  InkVanQuyenActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("VanQuyenTab", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  vanquyen::HomeCard card_{};
  bool loaded_ = false;
  int newsCount_ = 0;
  std::vector<std::string> waiting_;
  bool longHandled_ = false;
  InkSidePager sidePager_;

  char artPath_[48] = {};
  int artW_ = 0;  // the art file's size; 0 when the SD card has none
  int artH_ = 0;

  void load();
  void openGame();
  void leave(InkTab tab);
  // Draws the art's lower `height` rows (where the cultivator sits) at (x, top), cut to w and centred.
  void drawArt(int x, int top, int w, int height) const;
};

#endif
