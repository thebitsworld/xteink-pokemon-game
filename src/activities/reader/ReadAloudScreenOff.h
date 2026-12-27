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

// The mode and the light it took. turnOff() and turnOn() are the main loop's; off() is safe from any task;
// beginRender() is the render task's, under the render lock.
class ScreenOffState {
 public:
  bool off() const { return off_.load(); }

  // True when the caller must put the light out.
  bool turnOff(const bool lightOn) {
    if (off_.load()) return false;
    lightWasOn_ = lightOn;
    off_ = true;
    return lightOn;
  }
  // True when the caller must light it again: only if turnOff() put it out, and only once.
  bool turnOn() {
    off_ = false;
    return lightWasOn_.exchange(false);
  }

  enum class Paint : uint8_t {
    Page,        // as always
    CleanPage,   // the first page after the lock screen: a clean refresh
    LockScreen,  // draw it now, then go on without drawing
    Nothing,
  };
  // What this render shows. The panel keeps the lock screen until a render finds the mode over, however often the mode
  // changed in between.
  Paint beginRender() {
    if (off_.load()) {
      if (lockShown_) return Paint::Nothing;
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
  bool lockShown_ = false;
};

}  // namespace readaloud
