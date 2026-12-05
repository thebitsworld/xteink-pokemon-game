#pragma once

#if CROSSINK_AUDIOBOOK

#include <AudiobookProgress.h>

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "activities/audiobook/AudiobookReadingCredit.h"
#include "audio/AudiobookEngine.h"
#include "components/TouchActionButtons.h"  // Rect

// The audiobook player (xteink-pokemon, Metalio Plus): the book's title, the chapter, where in it, play/pause, 30 s
// back and forward, previous/next chapter, speed, sleep timer, volume and where the sound goes. Touch the controls,
// or Left/Right to move between them and Confirm; the side keys (Up/Down) change the volume. The place is saved on
// pause, on a chapter change, every 30 s while playing and when the screen closes; leaving the screen stops the sound.
// Played time counts as reading time (AudiobookReadingCredit). Power while playing shows the "Now playing" lock screen
// (AudiobookPower.h); the position on screen is redrawn at most every few seconds.
class AudiobookPlayerActivity final : public Activity {
 public:
  AudiobookPlayerActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, std::string folder,
                          std::string folderPath);
  ~AudiobookPlayerActivity() override;

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override { return keepsAwake(); }
  bool needsFullPowerWhilePreventingSleep() override { return true; }
  bool blocksGlobalInput() const override { return locked; }
  bool allowGlobalHomeGesture() const override { return !locked; }
  bool allowGlobalHomeSwipeGesture() const override { return !locked; }

  // --- AudiobookPower.h ---
  bool keepsAwake() const;
  bool isLocked() const { return locked; }
  bool claimPower(CrossPointSettings::SHORT_PWRBTN action);

 private:
  enum Control : int { PrevChapter, Back30, PlayPause, Forward30, NextChapter, Speed, Sleep, CONTROL_COUNT };

  std::string folder;
  std::string folderPath;
  std::vector<std::string> chapterNames;
  audiobook::AudiobookEngine engine;
  AudiobookReadingCredit credit;
  uint8_t speedIndex = audiobook::NORMAL_SPEED_INDEX;
  audiobook::SleepTimer sleepTimer = audiobook::SleepTimer::Off;
  unsigned long sleepDeadlineMs = 0;
  bool timerStopped = false;

  int focus = PlayPause;
  bool locked = false;
  bool lockLightWasOn = false;
  bool powerPending = false;
  unsigned long lastSaveMs = 0;
  unsigned long lastDrawMs = 0;
  uint32_t drawnSecond = UINT32_MAX;
  audiobook::EngineState drawnState = audiobook::EngineState::Idle;
  uint16_t drawnChapter = UINT16_MAX;
  bool wasPlaying = false;
  uint16_t savedChapter = 0;

  Rect header;
  Rect controls[CONTROL_COUNT];
  Rect volumeDown;
  Rect volumeUp;

  void saveProgress();
  uint8_t bookPercent() const;
  void togglePlay();
  void skip(int seconds);
  void changeChapter(int delta);
  void cycleSpeed();
  void cycleSleepTimer();
  void stepVolume(int steps);
  void activate(int control);
  void setLocked(bool lock);
  void renderPlayer();
  void renderLockScreen();
  std::string chapterName(uint16_t index) const;
};

#endif  // CROSSINK_AUDIOBOOK
