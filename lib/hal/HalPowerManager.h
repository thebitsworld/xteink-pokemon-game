#pragma once

#include <Arduino.h>
#include <BatteryMonitor.h>
#include <InputManager.h>
#include <Logging.h>
#include <Wire.h>
#include <freertos/semphr.h>

#include <cassert>

#include "HalGPIO.h"

#if FREEINK_DEVICE_PICCO
#include <BatteryEstimate.h>
#endif

// Opt-in battery telemetry for diagnosing a miscalibrated fuel gauge. Off in
// every shipping environment; the `debug` PlatformIO env sets it to 1. Defined
// here because this is the lowest layer that consumes it.
#ifndef CROSSINK_BATTERY_DIAG_LOG
#define CROSSINK_BATTERY_DIAG_LOG 0
#endif

class HalPowerManager;
extern HalPowerManager powerManager;  // Singleton

class HalPowerManager {
#if FREEINK_DEVICE_METALIO_PLUS
 public:
  // xteink-pokemon: this boot is the restart of a light-sleep standby woken by Power (its RTC record says so).
  static bool plusStandbyWake();
  // xteink-pokemon: Desk's battery loop on the Plus. Parks the unit as the standby does and light-sleeps for ms (or
  // until Power), then restarts the firmware: the next minute's tick runs in a fresh boot, as the X4 Pro's deep-sleep
  // ticks do. The SD card and the panel must already be down. Does not return.
  [[noreturn]] static void plusDeskTick(uint32_t ms);
  // This boot is the restart of a Desk tick whose timer ran out (not Power).
  static bool plusDeskTickWake();
  // xteink-pokemon: what the standby before this boot did, for Desk's battery log: light-sleep slices (or deep-sleep
  // wakes), seconds asleep, slices ended by the timer, stray wakes (EXT1 without Power), deep (0 light, 2 deep).
  struct StandbyStats {
    uint32_t slices = 0, sleptS = 0, timerWakes = 0, strayWakes = 0, deep = 0;
    uint32_t strayInputs = 0;  // the expander's inputs at the last stray wake (port 1 << 8 | port 0)
    int32_t lastErr = 0;       // 0x0FF0: it reached the power-off pulses
    uint32_t result = 0;       // how it ended: 1 Power, 2 power-off deadline, 3 park failed, 4 Desk tick, 5 reminder,
                               // 6 a charger was found (setChargeWake)
  };
  static bool plusLastStandbyStats(StandbyStats& out);
  // How long Power was held when it woke the last standby or Desk tick (ms, measured before the restart; 0 unknown).
  static uint32_t plusWakeHeldMs();
  // How long the light-sleep standby lasts before the unit powers off (Settings > System > Standby before power off);
  // 0 = never, PLUS_POWER_OFF_NOW = no standby: sleep powers the unit off at once (unless a reminder is due within a
  // day, which keeps the standby up to it). Read when the next standby starts.
  static constexpr uint32_t PLUS_POWER_OFF_NOW = 0xFFFFFFFFu;
  static void setPlusStandbyPowerOffSeconds(uint32_t seconds);
  // xteink-pokemon: a reminder or alarm (Desk, PLAN 40) due this long after the next standby starts (0: none). The
  // standby then restarts the firmware at that time, as Power does, and does not power off before it.
  static void setPlusStandbyAlarmMs(uint64_t ms);
  // This boot is the restart of a standby for a reminder (plusStandbyWake() is true for it too).
  static bool plusAlarmWake();
  // This boot is the restart of a standby that found a charger (setChargeWake).
  static bool plusChargeWake();
  // xteink-pokemon: Settings > System > Device > Standby type. false (default): the light-sleep standby, Power wakes the
  // reader in about a second. true: a real deep sleep (lower drain; each wake is a fresh boot that reopens the book).
  // Read when the next standby starts. Desk's ticks deep-sleep either way (each tick is a fresh boot anyway).
  static void setPlusDeepStandby(bool deep);
  // xteink-pokemon: Settings > System > Device > CPU power saving (default off). On: after a second without input the
  // CPU drops to LOW_POWER_FREQ with the MSPI (flash/PSRAM) speed mode switched as esp_pm does, the step whose absence
  // froze the unit before. Read at each setPowerSaving call.
  static void setPlusCpuSaving(bool on);

 private:
#endif
  int normalFreq = 0;  // MHz
  bool isLowPower = false;
  bool batteryCalibrationPending = false;

  mutable int _batteryCachedPercent = 0;  // Last read battery percentage * 10 (0-1000); callers divide by 10 (ADC/X4
                                          // path only — I2C/X3 path stores 0-100 directly)
  mutable unsigned long _batteryLastPollMs = 0;  // Timestamp of last battery read in milliseconds
  mutable bool _batteryPollStarted = false;      // Zero percent and millis() == 0 are valid samples.

#if FREEINK_DEVICE_PICCO
  mutable BatteryEstimate _batteryEstimate;
  mutable uint64_t _batterySampleRtcMs = 0;
  bool _batteryResumed = false;
  uint16_t getPiccoBatteryPercentage() const;
#endif

  uint32_t lockCount = 0;                 // Overlapping jobs keep full speed until the last lock ends.
  SemaphoreHandle_t modeMutex = nullptr;  // Protect access to lockCount and CPU mode

 public:
#if defined(BOARD_HAS_PSRAM)
  static constexpr int LOW_POWER_FREQ = 80;  // MHz
#else
  static constexpr int LOW_POWER_FREQ = 10;  // MHz
#endif
  static constexpr unsigned long IDLE_POWER_SAVING_MS = 1000;  // ms
  static constexpr unsigned long BATTERY_POLL_MS = 30000;      // ms

  void begin();

  // Main-loop only, with rendering excluded while the gauge is reconfigured.
  // Returns true while another short calibration step is needed.
  bool updateBatteryCalibration();

  // Control CPU frequency for power saving
  void setPowerSaving(bool enabled);

  // xteink-pokemon: whether a charger plugged in during the next sleep starts the reader (PLAN 260); off unless asked
  // for. X4 Pro / X4 Classic: the charger's STAT line is a second wake pin (EXT0), left out while it already charges.
  // Metalio Plus: the standby reads the charger when it wakes anyway. The X3 and X4 lose power asleep: a cable boots them.
  static void setChargeWake(bool on);

  // Setup wake up GPIO and enter deep sleep
  // Should be called inside main loop() to handle the lockCount
  void startDeepSleep(HalGPIO& gpio) const;
  using ChargerStatus = BatteryMonitor::Status;
#if FREEINK_DEVICE_PICCO
  // Called once at startup. USB light-sleep wakes use an intentional restart.
  void restoreBatteryAfterSleep(bool usbSleepWake);
  // Remain in light sleep on USB power; true means Power requested wake.
  // afterPoll observes the same charger read after any overlay repaint.
  bool holdWhileUsbPowered(HalGPIO& gpio, void (*onStatus)(void*, bool charging, uint16_t percent) = nullptr,
                           void* context = nullptr, void (*afterPoll)(void*, const ChargerStatus&) = nullptr) const;
#endif

  // Get battery percentage (range 0-100)
  uint16_t getBatteryPercentage() const;

#if CROSSINK_BATTERY_DIAG_LOG
  // Raw battery telemetry for the diagnostic log, kept behind the flag so
  // shipping builds carry neither the struct nor the extra I2C traffic.
  struct BatteryDiagnostics {
    uint16_t soc = 0;         // 0-100, as reported by the backend
    uint16_t millivolts = 0;  // cell voltage; gauge boards report it directly
    bool charging = false;
    // Each field can fail independently, so a valid zero stays distinguishable
    // from an unread one.
    bool socKnown = false;
    bool millivoltsKnown = false;
    bool chargingKnown = false;
    uint16_t displayedPercent = 0;
    bool displayedKnown = false;
    bool externalPower = false;
    bool externalPowerKnown = false;
    bool chargeComplete = false;
    bool chargeCompleteKnown = false;
    int16_t chargerStatus = -1;
    int16_t estimateState = -1;
    uint32_t settlingMs = 0;
    uint32_t sampleAgeMs = 0;
    bool resumed = false;
  };

  // Samples the battery backend directly, bypassing getBatteryPercentage()'s
  // poll cache and smoothing, or reuse the charger sample from this USB poll. Returns false when
  // the active board reports no battery telemetry at all.
  bool getBatteryDiagnostics(BatteryDiagnostics& out, const ChargerStatus* observed = nullptr) const;
#endif

  // RAII helper class to manage power saving locks
  // Usage: create an instance of Lock in a scope to disable power saving, for example when running a task that needs
  // full performance. Power saving is allowed again after the last Lock instance is destroyed.
  class Lock {
    friend class HalPowerManager;

   public:
    explicit Lock();
    ~Lock();

    // Non-copyable and non-movable
    Lock(const Lock&) = delete;
    Lock& operator=(const Lock&) = delete;
    Lock(Lock&&) = delete;
    Lock& operator=(Lock&&) = delete;
  };
};
