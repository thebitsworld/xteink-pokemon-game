#pragma once

// Read aloud with the screen off (xteink-pokemon, Metalio Plus; ReadAloudPower.h): the decisions, without Arduino or
// the reader, for test/readaloud/ReadAloudScreenOffTest.cpp.
//
// The reader stays the current screen, because only its render() loads or builds the next chapter for the voice. While
// the screen is "off" render() does all of that and draws nothing after one lock screen.

#include <atomic>
#include <cstdint>

namespace readaloud {

// Speech that stopped a moment ago still counts: between two chapters nothing is queued while the next one is laid
// out. Longer than this and the voice is not coming back by itself (a chapter that cannot be built).
class SpeechGap {
 public:
  static constexpr uint32_t MAX_MS = 60 * 1000;

  // Main loop, every pass of an open session.
  void note(const uint32_t nowMs, const bool speaking) {
    if (!speaking) return;
    spoke_ = true;
    lastMs_ = nowMs;
  }
  bool speaking(const uint32_t nowMs) const { return spoke_ && nowMs - lastMs_ < MAX_MS; }

 private:
  bool spoke_ = false;
  uint32_t lastMs_ = 0;
};

// A screen that came over the lock screen by itself (a reminder) lights the reader up. When nobody touches the reader
// for a while the screen goes off again, or the light would burn as long as the voice speaks. Main loop.
class LitByAlert {
 public:
  // As long as a reminder keeps the reader awake by itself.
  static constexpr uint32_t UNANSWERED_MS = 3 * 60 * 1000;

  void begin(const uint32_t nowMs) {
    active_ = true;
    sinceMs_ = nowMs;
  }
  void end() { active_ = false; }
  void input(const uint32_t nowMs) { sinceMs_ = nowMs; }
  bool unanswered(const uint32_t nowMs) const { return active_ && nowMs - sinceMs_ >= UNANSWERED_MS; }

 private:
  bool active_ = false;
  uint32_t sinceMs_ = 0;
};

struct PowerPress {
  bool screenOff = false;      // the mode is on
  bool meansSleep = false;     // Sleep, Sleep only, or a short press with no action set
  bool sessionOpen = false;    // the reader's own read aloud session (loading, speaking or paused)
  bool paused = false;
  bool speaking = false;       // SpeechGap::speaking()
};

enum class PowerAction : uint8_t {
  Pass,     // not ours: Power does what it always does
  TurnOff,  // enter the mode instead of sleeping
  TurnOn,   // leave the mode, whatever the press is set to and whether or not the voice still runs
};

constexpr PowerAction onPowerPress(const PowerPress& press) {
  if (press.screenOff) return PowerAction::TurnOn;
  if (!press.meansSleep || !press.sessionOpen || press.paused || !press.speaking) return PowerAction::Pass;
  return PowerAction::TurnOff;
}

// The mode and the light it took. turnOff(), takeLight() and turnOn() are the main loop's; off() is safe from any task;
// beginRender() is the render task's, under the render lock.
class ScreenOffState {
 public:
  bool off() const { return off_.load(); }

  void turnOff() {
    if (off_.load()) return;
    lightTaken_ = false;
    lightWasOn_ = false;
    off_ = true;
  }
  // Once the reader is on top: a light panel that is still closing saves the light it finds as the user's choice.
  // True when the caller must put the light out. Once per turnOff().
  bool takeLight(const bool lightOn) {
    if (!off_.load() || lightTaken_) return false;
    lightTaken_ = true;
    lightWasOn_ = lightOn;
    return lightOn;
  }
  // True when the caller must light it again: only if takeLight() put it out, and only once.
  bool turnOn() {
    off_ = false;
    return lightWasOn_.exchange(false);
  }

  // Another screen drew over the lock screen. Main loop, while that screen is on top.
  void panelCovered() { panelCovered_ = true; }

  enum class Paint : uint8_t {
    Page,        // as always
    CleanPage,   // the first page after the lock screen: a clean refresh
    LockScreen,  // draw it now, then go on without drawing
    Nothing,
  };
  // What this render shows. The panel keeps the lock screen until a render finds the mode over, however often the mode
  // changed in between.
  Paint beginRender() {
    const bool covered = panelCovered_.exchange(false);
    if (off_.load()) {
      if (lockShown_ && !covered) return Paint::Nothing;
      lockShown_ = true;
      return Paint::LockScreen;
    }
    if (!lockShown_) return Paint::Page;
    lockShown_ = false;
    return Paint::CleanPage;
  }

 private:
  std::atomic<bool> off_{false};
  std::atomic<bool> lightWasOn_{false};
  std::atomic<bool> panelCovered_{false};
  bool lightTaken_ = false;
  bool lockShown_ = false;
};

}  // namespace readaloud
