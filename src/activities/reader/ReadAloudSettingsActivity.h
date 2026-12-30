#pragma once

#if CROSSINK_TTS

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
  enum Row : int { RowVoice, RowSize, RowSpeed, RowHighlight, ROW_COUNT };

  ButtonNavigator buttonNavigator;
  int selectedIndex = 0;
  std::string values[ROW_COUNT];

  void refreshValues();
  void activate(int row);
};

#endif  // CROSSINK_TTS
