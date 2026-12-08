#pragma once

#if CROSSINK_AUDIOBOOK

#include <cstdint>
#include <string>

#include "activities/Activity.h"
#include "audio/AudiobookEngine.h"
#include "components/TouchActionButtons.h"  // Rect

// The audiobook player (xteink-pokemon, Metalio Plus): a view of the open book (AudiobookSession) - its cover, title
// and author, the chapter, where in it, play/pause, 30 s back and forward, previous/next chapter, speed, sleep timer,
// volume and where the sound goes (that row opens Settings' Sound output screen over the player). Touch the controls,
// or Left/Right to move between them and Confirm; the side keys (Up/Down) change the volume. Leaving the screen
// leaves the book playing. The time on screen is redrawn at most every few seconds.
class AudiobookPlayerActivity final : public Activity {
 public:
  AudiobookPlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum Control : int { PrevChapter, Back30, PlayPause, Forward30, NextChapter, Speed, Sleep, Output, CONTROL_COUNT };

  int focus = PlayPause;
  unsigned long lastDrawMs = 0;
  uint32_t drawnSecond = UINT32_MAX;
  uint32_t drawnRevision = UINT32_MAX;
  uint32_t drawnHeadsetGeneration = UINT32_MAX;  // the output row shows the headphones' retry rounds
  uint32_t drawnUsbGeneration = UINT32_MAX;      // and the USB-C earbuds' state
  std::string coverPath;
  bool coverTried = false;
  std::string chapterName;  // the shown chapter's title, read in loop() (never from the render task)
  uint16_t chapterNameFor = UINT16_MAX;
  int chapterMarkFor = -1;  // the ID3 CHAP chapter inside the file the name is for

  Rect header;
  Rect controls[CONTROL_COUNT];
  Rect volumeDown;
  Rect volumeUp;

  void activate(int control);
  void refreshChapterName();
};

// The "Now playing" lock screen (AudiobookPower.h): drawn once, the light off, nothing but Power acts until it closes.
class AudiobookLockActivity final : public Activity {
 public:
  AudiobookLockActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool blocksGlobalInput() const override { return true; }
  bool allowGlobalHomeGesture() const override { return false; }
  bool allowGlobalHomeSwipeGesture() const override { return false; }

  // Power on the lock screen: it closes on its next loop.
  static void requestClose();

 private:
  bool lightWasOn = false;
  std::string chapterName;
  std::string coverPath;
};

#endif  // CROSSINK_AUDIOBOOK
