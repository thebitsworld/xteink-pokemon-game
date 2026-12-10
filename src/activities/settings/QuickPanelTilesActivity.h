#pragma once

#include <vector>

#include "activities/Activity.h"
#include "activities/util/QuickPanelTiles.h"
#include "components/OptionPopup.h"

// xteink-pokemon: Settings > Controls > Quick panel tiles (touch readers): show or hide each switch tile of the
// swipe-down panel. Saved on Save, dropped on Back.
class QuickPanelTilesActivity final : public Activity {
  OptionPopup popup;
  uint8_t draftHidden = 0;
  std::vector<QuickTileKind> kinds;  // the ones this reader has, in panel order
  void showList(int selected);

 public:
  QuickPanelTilesActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("QuickPanelTiles", renderer, mappedInput) {}
  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;
};
