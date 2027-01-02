#pragma once
#include "Sim.h"
#define IRAM_ATTR
constexpr int HIGH = 1, LOW = 0, INPUT = 1, OUTPUT = 3, INPUT_PULLUP = 5, INPUT_PULLDOWN = 6, FALLING = 2,
              OUTPUT_OPEN_DRAIN = 0x13;
inline void pinMode(int p, int m) { sim::gpio("pinMode", p, m); }
inline void digitalWrite(int p, int v) { sim::gpio("digitalWrite", p, v); }
inline int digitalRead(int p) { sim::gpio("digitalRead", p); return 1; }
inline void delay(unsigned long ms) { sim::advanceUs(ms * 1000ull); }
inline void delayMicroseconds(unsigned int us) { sim::advanceUs(us); }
inline unsigned long millis() { return static_cast<unsigned long>(sim::nowUs / 1000); }
inline unsigned long micros() { return static_cast<unsigned long>(sim::nowUs); }
#include <cstdarg>
#include <cstdio>
#include <string>
// Every Serial.printf line, for checks on what the board code logs.
inline std::string serialOut;
struct SerialStub {
  explicit operator bool() const { return false; }
  int printf(const char* f, ...) {
    char b[256];
    va_list a;
    va_start(a, f);
    const int n = vsnprintf(b, sizeof b, f, a);
    va_end(a);
    serialOut += b;
    return n;
  }
};
inline SerialStub Serial;
