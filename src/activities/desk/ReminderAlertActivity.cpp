#include "ReminderAlertActivity.h"

#if CROSSINK_DESK && CROSSINK_REMINDERS

#include <CrossInkHalFrontlight.h>
#include <GfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <cstdio>

#include "DeskFonts.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "platform/PlusAudio.h"
#if CROSSINK_VOICE_RECORDER
#include "activities/recorder/RecorderPower.h"
#endif
#include "platform/PlusHaptics.h"

namespace {
constexpr uint32_t kAlarmRingMs = 60000;
constexpr uint32_t kReminderRingMs = 6000;
constexpr uint32_t kBlinkMs = 500;
constexpr uint32_t kBuzzEveryMs = 1600;
constexpr uint32_t kAwakeMs = 3 * 60 * 1000;  // the alert keeps the reader awake this long after it opened

bool inside(const Rect& r, const int x, const int y) {
  return x >= r.x && x < r.x + r.width && y >= r.y && y < r.y + r.height;
}
}  // namespace

ReminderAlertActivity::ReminderAlertActivity(GfxRenderer& renderer, MappedInputManager& input,
                                             std::vector<reminders::Due> due)
    : Activity(NAME, renderer, input), due(std::move(due)) {}

void ReminderAlertActivity::onEnter() {
  Activity::onEnter();
  enteredMs = millis();
  bool anyOnTime = false;
  for (const auto& d : due) {
    alarm = alarm || d.reminder.alarm;
    anyOnTime = anyOnTime || !d.late;
  }
  ringing = anyOnTime;
  ringUntilMs = enteredMs + (alarm ? kAlarmRingMs : kReminderRingMs);
  requestUpdate();
}

void ReminderAlertActivity::onExit() {
  stopRinging();
  Activity::onExit();
}

bool ReminderAlertActivity::preventAutoSleep() { return ringing || millis() - enteredMs < kAwakeMs; }

// The speaker opens after the first frame is drawn (plusaudio::open() blocks up to ~3 s): the alert shows at once.
void ReminderAlertActivity::startRinging() {
  soundStarted = true;
  lightWasOn = Frontlight.present() && Frontlight.isOn();
  lightBlinking = Frontlight.present();
  // Not while something else holds the speaker (read aloud, the assistant, an audiobook): vibration and light only.
#if CROSSINK_VOICE_RECORDER
  const bool recorderHasIt = voicerec::keepsAwake();  // also while it is still opening it
#else
  constexpr bool recorderHasIt = false;
#endif
  if (!recorderHasIt && plusaudio::available() && !plusaudio::isOpen() && plusaudio::open()) speaker = true;
  toneAt = 0;
}

void ReminderAlertActivity::stopRinging() {
  if (!soundStarted) {
    ringing = false;
    return;
  }
  if (speaker) {
    plusaudio::playFlush();
    plusaudio::playFinish(200);
    plusaudio::close();
    speaker = false;
  }
  if (lightBlinking) {
    Frontlight.setOn(lightWasOn);
    lightBlinking = false;
  }
  ringing = false;
}

void ReminderAlertActivity::feedSpeaker() {
  if (!speaker) return;
  constexpr size_t kChunk = 512;
  int16_t buf[kChunk];
  const size_t cycle = desk::ringCycleSamples(alarm, plusaudio::kRate);
  // About half a second queued ahead.
  for (int guard = 0; guard < 32 && plusaudio::playPending() < static_cast<size_t>(plusaudio::kRate / 2); ++guard) {
    for (size_t i = 0; i < kChunk; ++i) {
      buf[i] = desk::ringSample(alarm, toneAt, plusaudio::kRate);
      toneAt = (toneAt + 1) % cycle;
    }
    if (plusaudio::write(buf, kChunk, 0) == 0) break;
  }
}

void ReminderAlertActivity::close(const bool snoozeThem) {
  stopRinging();
  if (snoozeThem) {
    for (const auto& d : due) reminders::snooze(d.reminder);
  }
  finish();
}

void ReminderAlertActivity::loop() {
  // Snooze: Select or its button on screen; Dismiss: Back or its button. A press while it rings only for the first
  // 400 ms after opening is ignored (a key held from what was on screen before).
  const bool settled = millis() - enteredMs > 400;
  int tx = 0, ty = 0;
  const bool tapped = mappedInput.wasScreenTapped(tx, ty);
  if (settled && (mappedInput.wasReleased(MappedInputManager::Button::Confirm) || (tapped && inside(snoozeRect, tx, ty)))) {
    close(true);
    return;
  }
  if (settled && (mappedInput.wasReleased(MappedInputManager::Button::Back) || (tapped && inside(dismissRect, tx, ty)))) {
    close(false);
    return;
  }
  // Any other key or tap silences it (the alert stays).
  if (ringing && settled &&
      (tapped || mappedInput.wasPressed(MappedInputManager::Button::Up) ||
       mappedInput.wasPressed(MappedInputManager::Button::Down) ||
       mappedInput.wasPressed(MappedInputManager::Button::Left) ||
       mappedInput.wasPressed(MappedInputManager::Button::Right))) {
    stopRinging();
    return;
  }

  if (!ringing) return;
  if (!soundStarted) {
    requestUpdateAndWait();  // the alert on screen first
    startRinging();
  }
  const uint32_t now = millis();
  if (now >= ringUntilMs) {
    stopRinging();
    return;
  }
  feedSpeaker();
  if (now - lastBuzzMs >= kBuzzEveryMs) {
    lastBuzzMs = now;
    plus_haptics::alarmPulse();
  }
  if (lightBlinking && now - lastBlinkMs >= kBlinkMs) {
    lastBlinkMs = now;
    Frontlight.setOn(!Frontlight.isOn());
  }
}

void ReminderAlertActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, !mappedInput.hasTouch(), false);
  const int side = metrics.contentSidePadding;
  const int width = safe.width - 2 * side;
  const int lh10 = renderer.getLineHeight(UI_10_FONT_ID);
  const int lh12 = renderer.getLineHeight(UI_12_FONT_ID);

  int y = safe.y + metrics.verticalSpacing * 3;
  // What it is: "Alarm" / "Reminder" (or "Missed"), then the time large.
  const reminders::Due& first = due.front();
  const bool allLate = std::all_of(due.begin(), due.end(), [](const reminders::Due& d) { return d.late; });
  renderer.drawCenteredText(UI_12_FONT_ID, y, alarm ? tr(STR_ALARM) : tr(STR_REMINDER), true, EpdFontFamily::BOLD);
  y += lh12 + metrics.verticalSpacing;
  const std::string clock = desk::clockText(first.reminder);
  renderer.drawCenteredText(DESK_CLOCK_FONT_ID, y, clock.c_str());
  y += renderer.getLineHeight(DESK_CLOCK_FONT_ID) + metrics.verticalSpacing;
  if (allLate) {
    for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, tr(STR_REMINDER_MISSED), width, 2)) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
      y += lh10;
    }
    y += metrics.verticalSpacing;
  }

#if CROSSINK_VOICE_RECORDER
  // The alert covers the recorder's screen: a running recording must still show (it rings without the speaker then).
  if (voicerec::recording()) {
    for (const auto& line : renderer.wrappedText(UI_10_FONT_ID, tr(STR_REC_UNDER_ALERT), width, 2)) {
      renderer.drawCenteredText(UI_10_FONT_ID, y, line.c_str());
      y += lh10;
    }
    y += metrics.verticalSpacing;
  }
#endif

  // The labels (up to three reminders due at once), the time before each when they differ.
  const int buttonH = std::max(lh12 * 2, 70);
  const int buttonsTop = safe.y + safe.height - metrics.buttonHintsHeight - 2 * buttonH - 3 * metrics.verticalSpacing;
  int shown = 0;
  for (const auto& d : due) {
    if (shown == 3 || y + lh12 > buttonsTop) break;
    std::string text = d.reminder.label.empty() ? std::string(d.reminder.alarm ? tr(STR_ALARM) : tr(STR_REMINDER))
                                                : d.reminder.label;
    if (due.size() > 1) text = desk::clockText(d.reminder) + "  " + text;
    for (const auto& line : renderer.wrappedText(UI_12_FONT_ID, text.c_str(), width, 3)) {
      if (y + lh12 > buttonsTop) break;
      renderer.drawCenteredText(UI_12_FONT_ID, y, line.c_str(), true, EpdFontFamily::BOLD);
      y += lh12;
    }
    y += metrics.verticalSpacing;
    ++shown;
  }

  // Two big buttons: Snooze 10 min (filled) and Dismiss.
  snoozeRect = Rect{safe.x + side, buttonsTop, width, buttonH};
  dismissRect = Rect{safe.x + side, buttonsTop + buttonH + metrics.verticalSpacing, width, buttonH};
  renderer.fillRect(snoozeRect.x, snoozeRect.y, snoozeRect.width, snoozeRect.height, true);
  renderer.drawCenteredText(UI_12_FONT_ID, snoozeRect.y + (buttonH - lh12) / 2, tr(STR_REMINDER_SNOOZE), false,
                            EpdFontFamily::BOLD);
  renderer.drawRect(dismissRect.x, dismissRect.y, dismissRect.width, dismissRect.height, true);
  renderer.drawCenteredText(UI_12_FONT_ID, dismissRect.y + (buttonH - lh12) / 2, tr(STR_REMINDER_DISMISS), true,
                            EpdFontFamily::BOLD);

  const auto hints = mappedInput.mapLabels(tr(STR_REMINDER_DISMISS), tr(STR_REMINDER_SNOOZE), "", "");
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_DESK && CROSSINK_REMINDERS
