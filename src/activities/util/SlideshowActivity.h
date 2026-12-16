#pragma once

#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/OptionPopup.h"

class SlideshowActivity final : public Activity {
 public:
  // `fromApplications`: leaving returns to Applications rather than Home.
  SlideshowActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool fromApplications = false);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return screen == Screen::Playing; }
  // Auto-advances are timer-driven, not user input - there's nothing that
  // needs full CPU speed between them, so let the main loop downclock as
  // usual once idle. Real button/touch input still restores full speed via
  // the normal userInputReceived path.
  bool needsFullPowerWhilePreventingSleep() override { return false; }

 private:
  enum class Screen { Menu, Playing, Empty };

  bool fromApplications = false;
  // Back to Applications when it opened the slideshow, else Home.
  void leave();

  // Screen::Menu
  void refreshMenuPopup();
  void onMenuOptionSelected(int index);
  void openChooseFolder();
  void openIntervalPicker();
  void toggleScaleMode();
  void toggleRandomOrder();

  // Screen::Playing / Screen::Empty
  void startPlayback();
  void loadImageList();
  void renderCurrentImage();
  void advanceImage(int delta);
  void drawEmptyMessage();

  Screen screen = Screen::Menu;
  // The menu row the cursor returns to; -1: the folder row while none is set, else Start (PLAN 182).
  int menuCursor = -1;
  OptionPopup optionPopup;

  std::vector<std::string> images;  // filenames only, sorted, within slideshowFolderPath
  int currentIndex = -1;
  unsigned long lastAdvanceMs = 0;
  // Real button/touch/swipe navigation only - NOT reset by timer-driven
  // auto-advances, so a slideshow left running unattended still auto-exits.
  unsigned long lastInteractionMs = 0;
};
