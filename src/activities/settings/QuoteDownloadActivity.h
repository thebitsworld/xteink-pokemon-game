#pragma once

#include "activities/Activity.h"
#include "activities/ScreenTransitionRefresh.h"

// xteink-pokemon (PLAN 183): Settings > Display > Carousel style > Download quotes. Joins Wi-Fi if needed, fetches the
// quote set of the reader's language (one text file) into /.crosspoint/quotes/, reports how many quotes it holds, then
// waits for Back. Today reads the file without the network.
class QuoteDownloadActivity final : public Activity {
 public:
  QuoteDownloadActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("QuoteDownload", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  bool skipLoopDelay() override { return true; }
  bool preventAutoSleep() override { return state == DOWNLOADING; }
  void render(RenderLock&&) override;

 private:
  enum State { DOWNLOADING, DONE, FAILED };
  State state = DOWNLOADING;
  ScreenTransitionRefresh screenTransitionRefresh;
  bool tearDownWifi = false;
  bool cancelled = false;
  unsigned quotesFound = 0;

  void download();
};
