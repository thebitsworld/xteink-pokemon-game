#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The decisions of ChargingLayout, without hardware (host test: test/charging_layout).
namespace charging_layout {

enum class End : uint8_t {
  NotRun,  // off, no cable, no card
  Done,    // nothing left to lay out
  Unplugged,
  TimedOut,    // Trigger::PluggedInAsleep only
  Woken,       // Power: the reader must start again instead of going to sleep
  Stuck,       // it did not stop in time and still holds the card and the render lock: only a restart helps
  StuckWoken,  // the same, and Power was pressed
};

// --- The boot of a sleeping reader whose charger was plugged in (PLAN 260) ---

// A charger signal that never goes away must not keep the reader awake.
constexpr uint32_t PLUGGED_IN_LIMIT_MS = 2u * 60u * 60u * 1000u;

struct BootFacts {
  bool enabled = false;       // layOutWhileCharging, mirrored in NVS
  bool powerWake = false;     // Power started this boot
  bool deskRun = false;       // a boot inside Desk's battery loop
  bool crashed = false;       // the boot before this one laid books out and did not come to its end (RunMark)
  bool chargerWake = false;   // the sleep ended because of the charger (HalPowerManager::setChargeWake)
  bool cablePowerOn = false;  // the cable gave a reader that was off its power
};
enum class BootStep : uint8_t {
  Normal,
  LayOut,
  Sleep,
  SleepAfterCrash,  // saves the crash report, then sleeps: the sleep screen stays
};
constexpr BootStep bootStep(const BootFacts& f) {
  if (f.powerWake) return BootStep::Normal;
  if (f.crashed) return BootStep::SleepAfterCrash;
  if (f.deskRun) return BootStep::Normal;
  if (f.chargerWake) return f.enabled ? BootStep::LayOut : BootStep::Sleep;
  return f.cablePowerOn && f.enabled ? BootStep::LayOut : BootStep::Normal;
}

// In RTC memory while such a boot lays books out: the next boot finds it only after a crash or a watchdog. No
// initializer: a power-on leaves garbage there.
struct RunMark {
  uint32_t marker;
  void arm() { marker = MAGIC; }
  void clear() { marker = 0; }
  bool consume(const bool crashReset) {
    const bool found = crashReset && marker == MAGIC;
    marker = 0;
    return found;
  }

 private:
  static constexpr uint32_t MAGIC = 0xC1EAB260;
};

// Kept on the card, as the X3 and X4 lose RTC memory between two cables; forgotten when the reader is next used and
// put to sleep. One that never ended (a crash, the battery gone) allows no other.
struct Tries {
  static constexpr uint8_t MAX = 5;
  uint8_t count = 0;
  uint8_t running = 0;
  constexpr bool another() const { return running == 0 && count < MAX; }
};

// Whether the next sleep waits for a charger again: not once the books are done or time ran out, or a full battery's
// top-ups would start the reader over and over.
constexpr bool watchAgain(const End end) { return end == End::NotRun || end == End::Unplugged; }

// Whether the Plus's standby wakes for a reminder due in `reminderMs` (0: none): within a day it waits for it, later ones
// only without a power-off (0). It must not end for a charger then.
constexpr bool standbyRingsFor(const uint64_t reminderMs, const uint32_t powerOffSeconds) {
  return reminderMs != 0 && (reminderMs <= 24ull * 3600 * 1000 || powerOffSeconds == 0);
}

// The cable is gone once several reads in a row say so: the X3 and the X4 Pro on a wall charger know it only by the
// current into the battery, which a busy moment can hide.
class CableWatch {
 public:
  static constexpr uint8_t MISSES = 5;
  // One read; true once the cable counts as gone.
  bool gone(const bool connected) {
    misses_ = connected ? 0 : static_cast<uint8_t>(misses_ < MISSES ? misses_ + 1 : MISSES);
    return misses_ >= MISSES;
  }

 private:
  uint8_t misses_ = 0;
};

// The press of Power that wakes the reader, as it would from deep sleep: any press where a short one wakes, else a
// held one. The press that sent it to sleep, still down at the start, does not count unless `armed`.
class PowerWatch {
 public:
  PowerWatch(const bool shortWakes, const uint32_t holdMs, const bool armed = false)
      : shortWakes_(shortWakes), holdMs_(holdMs), armed_(armed) {}
  bool wake(const bool pressed, const uint32_t nowMs) {
    if (!pressed) {
      armed_ = true;
      down_ = false;
      return false;
    }
    if (!armed_) return false;
    if (!down_) {
      down_ = true;
      downAtMs_ = nowMs;
    }
    return shortWakes_ || nowMs - downAtMs_ >= holdMs_;
  }

 private:
  bool shortWakes_;
  uint32_t holdMs_;
  bool armed_;
  bool down_ = false;
  uint32_t downAtMs_ = 0;
};

// The book being read, then the recent ones, newest first, each once. `wanted` says whether a book is to be laid out.
template <typename Recent, typename Wanted>
std::vector<std::string> booksInOrder(const std::string& open, const Recent& recent, Wanted&& wanted) {
  std::vector<std::string> books;
  books.reserve(recent.size() + 1);
  const auto add = [&](const std::string& path) {
    if (path.empty()) return;
    for (const auto& book : books) {
      if (book == path) return;
    }
    if (wanted(path)) books.push_back(path);
  };
  add(open);
  for (const auto& book : recent) add(book.path);
  return books;
}

}  // namespace charging_layout
