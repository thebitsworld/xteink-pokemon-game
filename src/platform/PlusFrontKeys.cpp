#include "PlusFrontKeys.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <Arduino.h>
#include <HalGPIO.h>
#include <Logging.h>

#include "CrossPointSettings.h"
#include "GlobalActions.h"
#include "MappedInputManager.h"
#include "PlusHaptics.h"
#include "activities/Activity.h"
#include "activities/reader/ComicBackground.h"
#include "activities/ActivityManager.h"

extern MappedInputManager mappedInputManager;

namespace plus_front_keys {
namespace {
struct KeyState {
  bool down = false;
  bool holdFired = false;
  unsigned long downAt = 0;
};
KeyState s_keys[2];  // 0 = left, 1 = right (InputManager::COVER_KEY_LEFT / _RIGHT bits)

// A page-turner edge injected this frame is released on the next (as a remote key would be).
bool s_releasePending = false;
MappedInputManager::Button s_pendingButton = MappedInputManager::Button::Back;

void press(const MappedInputManager::Button button) {
  mappedInputManager.remoteInjectPress(button);
  s_pendingButton = button;
  s_releasePending = true;
}

void run(const uint8_t raw, const char* what) {
  const auto action = static_cast<CrossPointSettings::SHORT_PWRBTN>(raw);
  if (action == CrossPointSettings::IGNORE) return;
  LOG_DBG("KEYS", "front key %s -> action %u", what, static_cast<unsigned>(raw));
  using Button = MappedInputManager::Button;
  switch (action) {
    // The reader turns pages on the front Left/Right buttons (ReaderUtils::detectPageTurn), not on PageForward /
    // PageBack; lists move on either.
    case CrossPointSettings::PAGE_TURN:
      press(activityManager.isReaderActivity() ? Button::Right : Button::PageForward);
      return;
    case CrossPointSettings::PREVIOUS_PAGE:
      // Outside a book there is no previous page: the key goes back, as the vendor's left key does.
      press(activityManager.isReaderActivity() ? Button::Left : Button::Back);
      return;
    default:
      dispatchShortcutAction(action);
      return;
  }
}
}  // namespace

void tick() {
  if (s_releasePending) {
    mappedInputManager.remoteInjectRelease(s_pendingButton);
    s_releasePending = false;
  }
  const uint8_t mask = gpio.plusCoverKeys();
  const unsigned long now = millis();
  // A key held this long runs its hold action (once) and no tap on release.
  const unsigned long holdMs = SETTINGS.getReaderButtonLongPressDuration();
  for (int k = 0; k < 2; ++k) {
    KeyState& key = s_keys[k];
    const bool down = mask & (1u << k);
    const uint8_t tapAction = k == 0 ? SETTINGS.plusFrontLeftTap : SETTINGS.plusFrontRightTap;
    const uint8_t holdAction = k == 0 ? SETTINGS.plusFrontLeftHold : SETTINGS.plusFrontRightHold;
    if (down && !key.down) {
      key.down = true;
      key.holdFired = false;
      key.downAt = now;
      plus_haptics::pulse();
      comic_background::stop();
    } else if (down && !key.holdFired && now - key.downAt >= holdMs) {
      key.holdFired = true;
      if (!s_releasePending) run(holdAction, k == 0 ? "left hold" : "right hold");
    } else if (!down && key.down) {
      key.down = false;
      if (!key.holdFired && !s_releasePending) run(tapAction, k == 0 ? "left tap" : "right tap");
    }
  }
}

}  // namespace plus_front_keys

#else  // not the Plus

namespace plus_front_keys {
void tick() {}
}  // namespace plus_front_keys

#endif
