#pragma once

#include "activities/Activity.h"
#include "activities/ScreenTransitionRefresh.h"

class UsbDriveActivity final : public Activity {
 public:
  UsbDriveActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
      : Activity("UsbDrive", renderer, mappedInput) {}

  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
  bool preventAutoSleep() override {
    return state == State::Connected || state == State::Accessed || forcedDisconnectRequested ||
           (!startFailed && state == State::IoError);
  }
  bool requiresExclusiveStorageLoop() const override { return true; }

 private:
  enum class State { Unsupported, WaitingForHost, Connected, Accessed, Ejected, Disconnected, IoError };

  static constexpr unsigned long HOST_WAIT_TIMEOUT_MS = 5UL * 60UL * 1000UL;
  static constexpr unsigned long START_FAILURE_TIMEOUT_MS = 30UL * 1000UL;
  static constexpr unsigned long FORCED_DISCONNECT_TIMEOUT_MS = 1000UL;

  void restartToHome();
  void renderMessage(const char* message, const char* detail = nullptr) const;

  State state = State::Unsupported;
  bool preparing = true;
  bool startFailed = false;
  bool restartRequested = false;
  bool forcedDisconnectRequested = false;
  unsigned long hostWaitStartedAt = 0;
  unsigned long startFailureStartedAt = 0;
  unsigned long forcedDisconnectRequestedAt = 0;
  // xteink-pokemon (Metalio Plus): what the USB controller sees while waiting for a host, drawn under the message
  // (VBUS, ID pin, bus reset / configured / suspended by TinyUSB, speed) - for hosts that never mount (phones).
  char usbDiag[72] = "";
  unsigned long usbDiagAt = 0;
  void sampleUsbDiag();
  // xteink-pokemon (Metalio Plus, X4 Pro): VBUS is forced in the OTG controller, so a cable pulled without Eject never
  // ends the session; the battery current (Plus) or the charger's STAT pin with the bus suspended (X4 Pro) does.
  // 0 = the cable is in.
  unsigned long cableGoneSince = 0;
  bool cableGone();
  ScreenTransitionRefresh screenTransitionRefresh;
};
