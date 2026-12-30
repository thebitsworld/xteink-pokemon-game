#include "PowerWakeLog.h"

#if CROSSINK_POWER_WAKE_LOG

#include <Arduino.h>
#include <HalClock.h>
#include <HalStorage.h>
#include <esp_attr.h>

#include <cstdio>

namespace power_wake_log {

namespace {

constexpr const char* kPath = "/.crosspoint/power-log.txt";
constexpr size_t kMaxBytes = 64 * 1024;  // then the file starts over
constexpr uint32_t kMagic = 0x50574C31;  // "PWL1"
constexpr uint32_t kSlots = 24;

enum Kind : uint8_t { Boot = 'B', SleepAgain = 'S', DeskExit = 'D', ChargeBoot = 'C' };
// Flags: Boot 1 desk armed, 2 short press wakes, 4 Power down at boot; DeskExit 1 power off, 2 USB.
struct Entry {
  uint8_t kind;
  uint8_t reset;
  uint8_t cause;
  uint8_t flags;
  uint32_t ms;  // Boot: millis() at the note; SleepAgain: millis() when it gave up; DeskExit: held ms
};

// Kept through deep sleep and software resets, not through a power cut (the magic guards garbage then).
RTC_NOINIT_ATTR uint32_t magic;
RTC_NOINIT_ATTR uint32_t count;
RTC_NOINIT_ATTR uint32_t dropped;
RTC_NOINIT_ATTR Entry entries[kSlots];

void push(const Entry& e) {
  if (magic != kMagic || count > kSlots) {
    magic = kMagic;
    count = 0;
    dropped = 0;
  }
  if (count < kSlots) {
    entries[count++] = e;
  } else {
    ++dropped;
  }
}

}  // namespace

void noteBoot(const int resetReason, const int wakeCause, const bool deskArmed, const bool shortPressWakes,
              const bool powerPressed) {
  push({Boot, static_cast<uint8_t>(resetReason), static_cast<uint8_t>(wakeCause),
        static_cast<uint8_t>((deskArmed ? 1 : 0) | (shortPressWakes ? 2 : 0) | (powerPressed ? 4 : 0)),
        static_cast<uint32_t>(millis())});
}

void noteSleepAgain(const uint32_t uptimeMs) { push({SleepAgain, 0, 0, 0, uptimeMs}); }

void noteDeskExit(const uint32_t heldMs, const bool powerOff, const bool usb) {
  push({DeskExit, 0, 0, static_cast<uint8_t>((powerOff ? 1 : 0) | (usb ? 2 : 0)), heldMs});
}

void noteChargeBoot(const uint8_t end, const uint32_t uptimeMs) { push({ChargeBoot, 0, 0, end, uptimeMs}); }

void flush() {
  if (magic != kMagic || count == 0 || count > kSlots) return;
  {
    HalFile probe = Storage.open(kPath, O_RDONLY);
    const bool tooBig = probe && probe.size() >= kMaxBytes;
    if (probe) probe.close();
    if (tooBig) Storage.remove(kPath);
  }
  HalFile file = Storage.open(kPath, O_WRONLY | O_CREAT | O_APPEND);
  if (!file) return;
  char when[24] = "--";
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (halClock.getDateTime(y, mo, d, h, mi)) {
    snprintf(when, sizeof(when), "%04u-%02u-%02u %02u:%02uZ", y, mo, d, h, mi);
  }
  char line[112];
  for (uint32_t i = 0; i < count; ++i) {
    const Entry& e = entries[i];
    int n = 0;
    switch (e.kind) {
      case Boot:
        n = snprintf(line, sizeof(line), "%s boot reset=%u wake=%u desk=%u shortwake=%u power_down=%u ms=%lu\n", when,
                     e.reset, e.cause, e.flags & 1 ? 1 : 0, e.flags & 2 ? 1 : 0, e.flags & 4 ? 1 : 0,
                     static_cast<unsigned long>(e.ms));
        break;
      case SleepAgain:
        n = snprintf(line, sizeof(line), "%s wake press too short, asleep again at ms=%lu\n", when,
                     static_cast<unsigned long>(e.ms));
        break;
      case DeskExit:
        n = snprintf(line, sizeof(line), "%s desk exit held=%lums -> %s%s\n", when, static_cast<unsigned long>(e.ms),
                     e.flags & 1 ? "power off" : "Desk", e.flags & 2 ? " (usb)" : "");
        break;
      case ChargeBoot:
        n = snprintf(line, sizeof(line), "%s charger plugged in asleep, books laid out: end=%u at ms=%lu\n", when,
                     e.flags, static_cast<unsigned long>(e.ms));
        break;
      default:
        break;
    }
    if (n > 0) file.write(reinterpret_cast<const uint8_t*>(line), static_cast<size_t>(n < static_cast<int>(sizeof(line)) ? n : sizeof(line) - 1));
  }
  if (dropped) {
    const int n = snprintf(line, sizeof(line), "%s (%lu entries dropped)\n", when, static_cast<unsigned long>(dropped));
    if (n > 0) file.write(reinterpret_cast<const uint8_t*>(line), static_cast<size_t>(n));
  }
  file.close();
  count = 0;
  dropped = 0;
}

}  // namespace power_wake_log

#endif  // CROSSINK_POWER_WAKE_LOG
