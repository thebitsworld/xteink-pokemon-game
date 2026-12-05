// xteink-pokemon: a slower LCD pixel clock after a scan fault, back to the normal one after a cooldown (Metalio Plus).
//
// A frame whose line queues run dry ("line buffer underrun") or that the LCD ends short leaves stripes, and EpdiyLcd
// pushes it once more at the same clock. With this policy (EpdiyLcd built with FREEINK_EPDIY_PCLK_BACKOFF=1) the push
// again and the frames after it run at a slower clock, which gives the two line feeders twice the time per row; after
// a cooldown the clock goes back up. Each fault soon after a raise doubles the next cooldown (up to a cap); enough good
// frames at the normal clock forget one step. The idea comes from chopper1026/mogo-e4p (display.c, 20 -> 12 MHz); its
// licence is non-commercial, so this is written from the description only.
//
// The slower clock must keep the gate clock in step with the line: CKV is an RMT free run in 0.1 us ticks, so a line of
// N pixel clocks must last a whole number of ticks (N * 10 % MHz == 0, lcd_driver.c LINE_TIMING_MISMATCH), and the LCD
// divides its 160 MHz source by a whole number. For the Plus's 340-clock line 12 MHz fails the first test (28.33 us a
// line, the gate clock would slide every row); 10 MHz passes both. slowerPclkMhz() picks the clock.
//
// Pure logic, no ESP-IDF: host test test/plus_pclk_backoff.
#pragma once

#include <stdint.h>

namespace freeink {

// True when a line of `lineCycles` pixel clocks at `mhz` lasts a whole number of 0.1 us CKV ticks and `mhz` divides the
// LCD's 160 MHz source exactly.
constexpr bool pclkKeepsLineTiming(int lineCycles, int mhz) {
  return mhz > 0 && lineCycles > 0 && (lineCycles * 10) % mhz == 0 && 160 % mhz == 0;
}

// The fastest clock at or below three quarters of `normalMhz` (and at least `minMhz`) that keeps the line timing; 0 when
// there is none (the policy then stays off).
constexpr int slowerPclkMhz(int lineCycles, int normalMhz, int minMhz = 5) {
  for (int f = normalMhz * 3 / 4; f >= minMhz && f > 0; --f) {
    if (pclkKeepsLineTiming(lineCycles, f)) return f;
  }
  return 0;
}

class PclkBackoff {
 public:
  static constexpr uint32_t kBaseCooldownMs = 60u * 1000u;       // first slow spell: one minute
  static constexpr uint32_t kMaxCooldownMs = 30u * 60u * 1000u;  // never longer than half an hour
  static constexpr uint8_t kMaxLevel = 5;                        // 1, 2, 4, 8, 16, 30 min
  static constexpr uint16_t kGoodFramesToForgive = 50;           // good frames at the normal clock per step forgotten

  // `slowMhz` 0 turns the policy off: every call then answers `normalMhz`.
  void reset(uint8_t normalMhz, uint8_t slowMhz) {
    normal_ = normalMhz;
    slow_ = slowMhz < normalMhz ? slowMhz : 0;
    current_ = normalMhz;
    level_ = 0;
    goodAtNormal_ = 0;
    slowSinceMs_ = 0;
    cooldownMs_ = 0;
  }

  bool enabled() const { return slow_ != 0; }
  uint8_t current() const { return current_; }
  uint8_t level() const { return level_; }
  uint32_t cooldownMs() const { return cooldownMs_; }

  // A scan fault at `nowMs`: the clock the push again (and what follows) should use.
  uint8_t onScanFault(uint32_t nowMs) {
    if (!enabled()) return current_;
    if (current_ != slow_) {
      current_ = slow_;
      uint32_t cd = kBaseCooldownMs;
      for (uint8_t i = 0; i < level_ && cd < kMaxCooldownMs; ++i) cd *= 2;
      cooldownMs_ = cd < kMaxCooldownMs ? cd : kMaxCooldownMs;
      if (level_ < kMaxLevel) ++level_;
    }
    // A fault at the slow clock too restarts its cooldown: the clock is not the whole story, stay slow.
    slowSinceMs_ = nowMs;
    goodAtNormal_ = 0;
    return current_;
  }

  // Before a push at `nowMs`: the clock it should run at (back to normal once the cooldown is over).
  uint8_t beforePush(uint32_t nowMs) {
    if (enabled() && current_ == slow_ && static_cast<uint32_t>(nowMs - slowSinceMs_) >= cooldownMs_) {
      current_ = normal_;
      goodAtNormal_ = 0;
    }
    return current_;
  }

  // A push that scanned every line.
  void onGoodPush() {
    if (!enabled() || current_ != normal_ || level_ == 0) return;
    if (++goodAtNormal_ >= kGoodFramesToForgive) {
      --level_;
      goodAtNormal_ = 0;
    }
  }

 private:
  uint8_t normal_ = 0;
  uint8_t slow_ = 0;
  uint8_t current_ = 0;
  uint8_t level_ = 0;
  uint16_t goodAtNormal_ = 0;
  uint32_t slowSinceMs_ = 0;
  uint32_t cooldownMs_ = 0;
};

}  // namespace freeink
