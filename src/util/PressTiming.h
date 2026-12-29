#pragma once

#include <cstdint>

// xteink-pokemon: how long a key is held for its long-press action, and how soon the second Home key tap must follow
// (PLAN 240). The settings hold tens of ms, 0 = the default, which each key has of its own. Pure: host tested.
namespace press_timing {

constexpr uint16_t POWER_LONG_PRESS_MS = 400;
constexpr uint16_t READER_KEY_LONG_PRESS_MS = 600;    // side and front keys, Select (the reader menu key)
constexpr uint16_t READER_BACK_LONG_PRESS_MS = 1000;  // Back
constexpr uint16_t HOME_DOUBLE_TAP_MS = 300;

// The choices after Default, as stored. SettingsList.cpp names them.
constexpr uint8_t LONG_PRESS_CHOICES[] = {30, 40, 50, 60, 80, 100, 120};
constexpr uint8_t DOUBLE_TAP_CHOICES[] = {20, 40, 50};

// A value that is no choice (a damaged or newer settings file) counts as Default.
template <int N>
constexpr uint16_t milliseconds(const uint8_t stored, const uint8_t (&choices)[N], const uint16_t defaultMs) {
  for (const uint8_t choice : choices) {
    if (choice == stored) return static_cast<uint16_t>(stored * 10);
  }
  return defaultMs;
}

constexpr uint16_t longPress(const uint8_t stored, const uint16_t defaultMs) {
  return milliseconds(stored, LONG_PRESS_CHOICES, defaultMs);
}

constexpr uint16_t doubleTap(const uint8_t stored) {
  return milliseconds(stored, DOUBLE_TAP_CHOICES, HOME_DOUBLE_TAP_MS);
}

}  // namespace press_timing
