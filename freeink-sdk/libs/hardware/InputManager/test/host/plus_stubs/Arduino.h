#pragma once
#include_next <Arduino.h>
// What InputManager.cpp needs beyond the board library's stub.
constexpr int ADC_11db = 3;
inline void analogSetAttenuation(int) {}
inline int analogRead(int) { return 4095; }
