#pragma once

// xteink-pokemon: FrontlightManager::setBrightness's percent -> total PWM duty as a pure function (host test
// test/frontlight_curve), with a gentler bottom. Above kSoftKneePercent nothing changed: the perceptual gamma-1.6554
// curve, the boost floor remap and the duty cap (FrontlightConfig::maxDutyPercent). Below it the light follows a
// steeper curve from the dimmest usable duty up to the knee's value, every 1% step at least one duty step above the
// one before, and never brighter than the old curve at that percent. So low levels are dimmer and each step still
// changes the light where the PWM has the resolution for it (X4 Pro: 1% = 1 LSB, 10% = 10 LSB instead of 23). A light
// already at one LSB per step at the bottom (the Metalio Plus's 20% cap leaves 204 LSB) is unchanged: only more PWM
// resolution could make it finer there.

#include <cstdint>

namespace freeink {
namespace frontlight {

// round(65535 * (pct/100)^1.6554), see FrontlightManager.cpp's history: the exponent makes 1% exactly 1 LSB on a
// 10-bit duty range, every 1% step a distinct duty.
inline constexpr uint16_t kGammaTable[101] = {
    0,     32,    101,   197,   318,   460,   622,   803,   1001,  1217,  1449,  1697,  1960,  2237,  2529,
    2835,  3155,  3488,  3834,  4193,  4565,  4949,  5345,  5753,  6173,  6604,  7047,  7502,  7967,  8444,
    8931,  9429,  9938,  10457, 10987, 11527, 12077, 12638, 13208, 13789, 14379, 14979, 15588, 16208, 16836,
    17474, 18122, 18779, 19445, 20120, 20804, 21497, 22200, 22911, 23631, 24360, 25097, 25843, 26598, 27362,
    28134, 28914, 29703, 30500, 31306, 32120, 32942, 33772, 34611, 35457, 36312, 37175, 38045, 38924, 39811,
    40705, 41608, 42518, 43436, 44361, 45295, 46236, 47185, 48141, 49105, 50076, 51055, 52042, 53036, 54037,
    55046, 56062, 57086, 58117, 59155, 60200, 61253, 62313, 63380, 64454, 65535};

// Below this percent the gentler curve applies.
inline constexpr uint32_t kSoftKneePercent = 25;

inline uint32_t perceptualDuty(uint32_t pct, const uint32_t full) {
  if (pct == 0) return 0;
  if (pct > 100) pct = 100;
  const uint32_t duty = (full * kGammaTable[pct] + 32767u) / 65535u;
  return duty ? duty : 1u;
}

// The curve before the gentler bottom: perceptual duty, remapped onto [holdFloor, full] (boost-EN boards), then
// capped at maxDutyPercent of full (a lit LED keeps 1 LSB).
inline uint32_t curveDuty(const uint32_t pct, const uint32_t full, const uint32_t holdFloor,
                          const uint8_t maxDutyPercent) {
  uint32_t duty = perceptualDuty(pct, full);
  if (duty > 0 && holdFloor > 0 && full > 0) {
    duty = holdFloor + static_cast<uint32_t>((static_cast<uint64_t>(duty) * (full - holdFloor)) / full);
  }
  if (duty > 0 && maxDutyPercent < 100) {
    const uint32_t capped = duty * maxDutyPercent / 100u;
    duty = capped ? capped : 1u;
  }
  return duty;
}

// The total duty for `pct` (0-100) on a `full`-scale PWM.
inline uint32_t totalDuty(const uint32_t pct, const uint32_t full, const uint32_t holdFloor,
                          const uint8_t maxDutyPercent) {
  const uint32_t old = curveDuty(pct, full, holdFloor, maxDutyPercent);
  if (pct == 0 || pct >= kSoftKneePercent) return old;
  const uint32_t lo = curveDuty(1, full, holdFloor, maxDutyPercent);
  const uint32_t hi = curveDuty(kSoftKneePercent, full, holdFloor, maxDutyPercent);
  if (hi <= lo) return old;
  // lo + (hi - lo) * t^2.5, t = (pct - 1) / (knee - 1), as t^2 * sqrt(t).
  const float t = static_cast<float>(pct - 1) / static_cast<float>(kSoftKneePercent - 1);
  float shaped = t * t;
  // sqrt by a few Newton steps (no libm needed): t in [0, 1).
  float root = t > 0.0f ? (t + 1.0f) / 2.0f : 0.0f;
  for (int i = 0; i < 6 && root > 0.0f; ++i) root = 0.5f * (root + t / root);
  shaped *= root;
  const uint32_t soft = lo + static_cast<uint32_t>(static_cast<float>(hi - lo) * shaped + 0.5f);
  const uint32_t stepped = lo + (pct - 1);  // each 1% at least one duty step above the one before
  const uint32_t gentle = soft > stepped ? soft : stepped;
  return gentle < old ? gentle : old;
}

}  // namespace frontlight
}  // namespace freeink
