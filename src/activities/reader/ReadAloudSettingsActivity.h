#pragma once

#if CROSSINK_TTS

#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>

#include <atomic>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "util/ButtonNavigator.h"

// Read aloud settings (xteink-pokemon, after EchoPoint's ReadAloudSettingsActivity): voice, voice size, speed and
// the highlight of the spoken sentence, each row opening a picker. Saved when the screen closes. Opened from the
// reader drawer only; the reader restarts a running session with the new voice or speed when it closes.
class ReadAloudSettingsActivity final : public Activity {
 public:
  ReadAloudSettingsActivity(GfxRenderer& renderer, MappedInputManager& input);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  using UiApp = freeink::ui::FreeInkApp<16, 4>;
  enum Row : int { RowVoice, RowSize, RowSpeed, RowHighlight, ROW_COUNT };

  ButtonNavigator buttonNavigator;
  freeink::ui::GfxRendererTarget uiTarget;
  UiApp app;
  std::atomic<bool> uiReady{false};
  int selectedIndex = 0;
  int visibleRows = 1;
  int topIndex = 0;
  std::string values[ROW_COUNT];

  static void listScreen(UiApp::ScreenType& screen, void* user);
  static void onRowEvent(const freeink::ui::ActionEvent& event, void* user);
  void buildListScreen(UiApp::ScreenType& screen);
  void refreshValues();
  void activate(int row);
};

#endif  // CROSSINK_TTS
