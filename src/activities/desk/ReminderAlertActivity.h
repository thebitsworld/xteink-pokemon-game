#pragma once

#if CROSSINK_DESK && CROSSINK_REMINDERS

#include <vector>

#include "ReminderService.h"
#include "activities/Activity.h"
#include "components/TouchActionButtons.h"  // Rect

// A reminder or an alarm that came due (PLAN 40), over whatever is on screen: the time, the label, Snooze 10 min and
// Dismiss. While it rings: on the Metalio Plus a generated tone through the speaker (when nothing else holds it) and
// the vibration motor, the frontlight blinking where there is one. An alarm rings for up to a minute, a reminder a few
// seconds; one missed while the reader was off is shown without ringing.
class ReminderAlertActivity final : public Activity {
 public:
  ReminderAlertActivity(GfxRenderer& renderer, MappedInputManager& input, std::vector<reminders::Due> due);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override;
  bool allowGlobalHomeGesture() const override { return false; }

  static constexpr const char* NAME = "ReminderAlert";

 private:
  std::vector<reminders::Due> due;
  bool alarm = false;      // any of them is an alarm
  bool ringing = false;
  bool soundStarted = false;
  bool speaker = false;    // the Plus's speaker is ours
  bool lightWasOn = false;
  bool lightBlinking = false;
  uint32_t enteredMs = 0;
  uint32_t ringUntilMs = 0;
  uint32_t lastBlinkMs = 0;
  uint32_t lastBuzzMs = 0;
  size_t toneAt = 0;       // position in the ring's cycle
  Rect snoozeRect, dismissRect;

  void startRinging();
  void stopRinging();
  void feedSpeaker();
  void close(bool snoozeThem);
};

#endif  // CROSSINK_DESK && CROSSINK_REMINDERS
