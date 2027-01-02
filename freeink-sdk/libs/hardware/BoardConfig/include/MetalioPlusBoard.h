#pragma once

// Metalio E-Ink4 Plus (ESP32-S31): the TCA9555 expander at 0x20 and the one I2C
// bus (SDA GPIO0 / SCL GPIO1) every on-board chip shares. Expander indices
// 0..7 are P0.0..P0.7 and 8..15 are P1.0..P1.7, as in the vendor config.h; they
// are not ESP GPIO numbers. Panel power, VCOM, power-off and the battery guard
// live in the BoardMetalioPlus library.
#include <Arduino.h>
#include <Wire.h>

#include <mutex>

#include "MetalioPlusLogic.h"

namespace freeink {
namespace metalio_plus {
constexpr int I2C_SDA = 0;
constexpr int I2C_SCL = 1;
// Clock of the whole Plus bus (ft6336u 0x38, expander 0x20, PCF8563 0x51, BQ27220 0x55, TPS65185): 100 kHz, as the vendor
// firmware (bus/metalio_i2c1.c:151). Why: the core sets tLOW to 1.25 us at 400 kHz (XTAL 40 MHz), while the PCF8563
// datasheet (table 30) asks for at least 1.3 us; the limit is about 384.6 kHz. The Vy unit at 390 kHz returned wrong data
// with no error, and at 400 kHz transactions failed and the RTC registers changed (2026-11-19). To try 400 kHz, change
// this constant and nothing else.
constexpr uint32_t I2C_HZ = 100000;
constexpr int EXPANDER_INT_GPIO = 2;  // TCA INT, wired-AND with the accelerometer INT1
// The vendor probes these in order and takes the first that answers.
constexpr uint8_t EXPANDER_ADDRS[] = {0x20, 0x24, 0x21, 0x22, 0x23, 0x25, 0x26, 0x27};

// Address the expander answered at; 0x20 until ensureBooted() probes.
inline uint8_t& expanderAddr() {
  static uint8_t addr = EXPANDER_ADDRS[0];
  return addr;
}

// Port 0
constexpr uint8_t PIN_TPS_VCOM_CTRL = 0;
constexpr uint8_t PIN_TPS_PWRUP = 1;
constexpr uint8_t PIN_TPS_WAKEUP = 2;
constexpr uint8_t PIN_MOTOR = 3;
constexpr uint8_t PIN_AMP_ENABLE = 4;
constexpr uint8_t PIN_CAM_SCREEN_POWER = 5;
constexpr uint8_t PIN_TPS_PWR_GOOD = 7;  // input
// Port 1
constexpr uint8_t PIN_VOLUME_UP = 8;     // input, active low
constexpr uint8_t PIN_VOLUME_DOWN = 9;   // input, active low
constexpr uint8_t PIN_TOUCH_RESET = 10;  // shared with the 4G module; must stay high
constexpr uint8_t PIN_POWER_PULSE = 11;  // power-off pulse train, idles low
constexpr uint8_t PIN_RADIO_POWER = 12;  // 4G + Bluetooth + amplifier rail
constexpr uint8_t PIN_RTC_INT = 14;      // input
constexpr uint8_t PIN_POWER_KEY = 15;    // input, active low

constexpr uint16_t pinMask(uint8_t pin) { return static_cast<uint16_t>(1u << pin); }
constexpr uint16_t OUTPUT_MASK = pinMask(PIN_TPS_VCOM_CTRL) | pinMask(PIN_TPS_PWRUP) | pinMask(PIN_TPS_WAKEUP) | pinMask(PIN_MOTOR) |
                                 pinMask(PIN_AMP_ENABLE) | pinMask(PIN_CAM_SCREEN_POWER) | pinMask(PIN_TOUCH_RESET) |
                                 pinMask(PIN_POWER_PULSE) | pinMask(PIN_RADIO_POWER);
// Vendor boot levels: camera/screen rail, touch reset and the radio rail high;
// TPS control, motor, amplifier and the power-off pulse low.
constexpr uint16_t BOOT_OUTPUTS = pinMask(PIN_CAM_SCREEN_POWER) | pinMask(PIN_TOUCH_RESET) | pinMask(PIN_RADIO_POWER);

// Every transaction on the shared bus holds this; a multi-step sequence (TPS power-up) locks each step, not the whole sequence.
// Recursive so a sequence can call the helpers below.
inline std::recursive_mutex& i2cLock() {
  static std::recursive_mutex lock;
  return lock;
}

inline bool& i2cBusDirty() {  // the previous command failed and the bus has not been rebuilt since (a TPS read, a failed write)
  static bool dirty = false;
  return dirty;
}

inline bool writeRegister8(uint8_t addr, uint8_t reg, uint8_t value) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  const bool ok = Wire.endTransmission() == 0;
  if (!ok) i2cBusDirty() = true;
  return ok;
}

// A failed read names its chip and register (the core's "requestFrom ... Error 264" line names neither), at most one
// line a second so a chip that keeps failing after wake does not flood the log; skipped counts the lines held back.
inline void readFailed(uint8_t addr, uint8_t reg) {
  static bool logged = false;
  static unsigned long lastMs = 0;
  static unsigned skipped = 0;
  const unsigned long now = millis();
  if (logged && now - lastMs < 1000) {
    ++skipped;
    return;
  }
  Serial.printf("APP i2c read_error addr=0x%02x reg=0x%02x held=%u\n", addr, reg, skipped);
  logged = true, lastMs = now, skipped = 0;
}

// Rebuilds the bus after a failed read. On IDF 6.1, i2c_master keeps its read state after a read that NACKs or times out
// (contains_read, read_buf_pos, read_len_static); the next transaction its receive interrupt runs for, above all the
// 0-byte probe of i2c_master_probe (a 2-entry command array on its own stack), writes past the array: Store access fault
// (the Vy unit 2026-11-19, 2 of 9 soft restarts, then 7 of 12). Wire.end() deletes the driver's bus, which clears that
// state; Wire.begin() builds it again on the same pins and clock, and Wire's timeout is kept.
// Call under i2cLock. That lock holds each transaction, not the whole panel power sequence (BoardMetalioPlus.cpp:189-257,
// 433-455): a rebuild caused by another chip can still come between 2 steps of the TPS sequence. code: the error code, 0
// for a short read, -1 for a rebuild because the previous command failed.
// True only when both end() and begin() succeed. When the driver refuses the delete (i2c_del_master_bus), Wire.end() has
// still freed its 2 buffers and Wire.begin() reports "already started" without allocating them again: the bus stays dead
// until the next boot. So end() is tried a second time, begin() is not called when the delete failed, and the log line
// says what happened (freed=0, rebuilt=0); failures have a rate limit of their own, and the first line always prints.
// Bus rebuilds since power-up (failed ones included), for the self-check log and the log line.
inline uint32_t& i2cRebuildCount() {
  static uint32_t total = 0;
  return total;
}

inline bool i2cRebuildBus(uint8_t addr, int code) {
  // At most 1 line a second, paced apart for successes and failures (a dead bus adds 1 line per failed command): the first
  // line of each kind always prints, the lines held back are counted in held=.
  static unsigned long lastMs[2] = {0, 0};
  static unsigned skipped[2] = {0, 0};
  static bool logged[2] = {false, false};
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  ++i2cRebuildCount();
  const uint16_t timeOut = Wire.getTimeOut();
  bool freed = Wire.end();
  if (!freed) freed = Wire.end();
  const bool rebuilt = freed && Wire.begin(I2C_SDA, I2C_SCL, I2C_HZ);
  if (freed) Wire.setTimeOut(timeOut);
  if (rebuilt) i2cBusDirty() = false;
  const int k = rebuilt ? 0 : 1;
  const unsigned long now = millis();
  if (logged[k] && now - lastMs[k] < 1000) {
    ++skipped[k];
  } else {
    Serial.printf("APP i2c error addr=0x%02x code=%d freed=%d rebuilt=%d held=%u total=%u\n", addr, code, freed ? 1 : 0,
                  rebuilt ? 1 : 0, skipped[k], static_cast<unsigned>(i2cRebuildCount()));
    logged[k] = true, lastMs[k] = now, skipped[k] = 0;
  }
  return rebuilt;
}

// Before a 0-byte probe (where the driver crashes): when the previous command failed and the bus has not been rebuilt
// since, rebuild it first.
inline void i2cRebuildBusIfDirty(uint8_t addr) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  if (i2cBusDirty()) i2cRebuildBus(addr, -1);
}

inline bool readRegisters(uint8_t addr, uint8_t reg, uint8_t* out, uint8_t len) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return readFailed(addr, reg), false;
  if (Wire.requestFrom(addr, len, static_cast<uint8_t>(true)) != len) {
    while (Wire.available()) Wire.read();
    // A TPS65185 that refuses reads while still asleep is part of its wake handshake, which the panel power sequence
    // handles itself: no rebuild in the middle of the sequence. Mark the bus dirty so the next probe rebuilds it first
    // (i2cRebuildBusIfDirty).
    if (addr != TPS_ADDR) i2cRebuildBus(addr, 0);
    else i2cBusDirty() = true;
    return readFailed(addr, reg), false;
  }
  for (uint8_t i = 0; i < len; ++i) out[i] = static_cast<uint8_t>(Wire.read());
  return true;
}

inline bool readRegister8(uint8_t addr, uint8_t reg, uint8_t& value) { return readRegisters(addr, reg, &value, 1); }

// TCA9555 16-bit register pairs: 0 input, 2 output, 4 polarity, 6 config (1 = input).
inline bool expanderWrite16(uint8_t reg, uint16_t value) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  Wire.beginTransmission(expanderAddr());
  Wire.write(reg);
  Wire.write(static_cast<uint8_t>(value));
  Wire.write(static_cast<uint8_t>(value >> 8));
  const bool ok = Wire.endTransmission() == 0;
  if (!ok) i2cBusDirty() = true;
  return ok;
}

inline bool expanderRead16(uint8_t reg, uint16_t& value) {
  uint8_t b[2];
  if (!readRegisters(expanderAddr(), reg, b, 2)) return false;
  value = static_cast<uint16_t>(b[0] | (b[1] << 8));
  return true;
}

// Output latch kept here so a write never depends on reading the latch back.
inline uint16_t& outputLatch() {
  static uint16_t latch = BOOT_OUTPUTS;
  return latch;
}

// Sets every pin in `mask` to its bit in `levels` with one port write, so pins
// the vendor switches together (PWRUP with VCOM_CTRL) change at the same edge.
inline bool setOutputs(uint16_t mask, uint16_t levels) {
  if (mask == 0 || (mask & ~OUTPUT_MASK) != 0) return false;
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  const uint16_t next = static_cast<uint16_t>((outputLatch() & ~mask) | (levels & mask));
  if (!expanderWrite16(2, next)) return false;
  outputLatch() = next;
  return true;
}

inline bool setOutput(uint8_t pin, bool high) {
  if (pin > 15) return false;
  return setOutputs(pinMask(pin), high ? pinMask(pin) : 0);
}

inline bool readInputs(uint16_t& value) { return expanderRead16(0, value); }

// Expander inputs, sampled at most every 20 ms. A failed read reports every
// key released instead of keeping a stale press.
struct ButtonSample {
  uint16_t pins = 0xFFFF;
  uint32_t sequence = 0;
  bool healthy = false;
};
inline ButtonSample& buttonSampleState() { static ButtonSample sample; return sample; }
inline ButtonSample buttonSample() {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  return buttonSampleState();
}
inline uint16_t readButtons() {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  static unsigned long sampledAt = 0;
  static uint16_t value = 0xFFFF;
  static bool sampled = false;
  const unsigned long now = millis();
  if (sampled && now - sampledAt < 20) return value;
  sampled = true;
  sampledAt = now;
  const bool healthy = readInputs(value);
  if (!healthy) value = 0xFFFF;
  auto& receipt = buttonSampleState();
  receipt.pins = value, receipt.healthy = healthy;
  ++receipt.sequence;
  return value;
}

// Brings the shared bus and the expander up with the vendor's boot levels. Safe
// to call repeatedly; returns false (and drives nothing) when the expander does
// not answer. GPIO36 is deliberately left alone: its role differs by board revision.
inline bool ensureBooted() {
  static bool ready = false;
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  if (ready) return true;
  // A restart can stop a touch read half way (InputManager samples from a task of its own), and a chip that keeps its
  // power then holds SDA low: clock the rest of its byte out.
  pinMode(I2C_SDA, INPUT_PULLUP);
  if (digitalRead(I2C_SDA) == LOW) {
    pinMode(I2C_SCL, OUTPUT_OPEN_DRAIN);
    for (int i = 0; i < 9 && digitalRead(I2C_SDA) == LOW; ++i) {
      digitalWrite(I2C_SCL, LOW);
      delayMicroseconds(5);
      digitalWrite(I2C_SCL, HIGH);
      delayMicroseconds(5);
    }
  }
  if (!Wire.begin(I2C_SDA, I2C_SCL, I2C_HZ)) return false;
  Wire.setTimeOut(20);
  bool found = false;
  for (uint8_t addr : EXPANDER_ADDRS) {
    Wire.beginTransmission(addr);
    if (Wire.endTransmission() == 0) {
      expanderAddr() = addr;
      found = true;
      break;
    }
  }
  if (!found) return false;
  // Latch safe levels BEFORE switching pins to outputs: no power-off pulse, no
  // TPS power-up, no amplifier pop.
  outputLatch() = BOOT_OUTPUTS;
  if (!expanderWrite16(2, BOOT_OUTPUTS) || !expanderWrite16(4, 0x0000) ||
      !expanderWrite16(6, static_cast<uint16_t>(~OUTPUT_MASK))) {
    return false;
  }
  delay(80);  // vendor: let the radio/touch rails settle before the TPS is touched
  pinMode(EXPANDER_INT_GPIO, INPUT_PULLUP);
  uint16_t inputs;
  readInputs(inputs);  // clears a stale expander INT
  ready = true;
  return true;
}

// Switches the unit off with the vendor's pulse train on P1.3 (15 x 100 ms
// high/low). Call after display.deepSleep() and storage shutdown. Returns
// false when power stays up (USB holds it), so the caller can fall back to
// deep sleep. Defined in the BoardMetalioPlus library.
bool powerOff();
}  // namespace metalio_plus
}  // namespace freeink

// Bring-up log lines from the board (factory VCOM, TPS65185 revision, charger
// and BQ27220 registers), one call to `emit` per line, no prefix. Defined in the
// BoardMetalioPlus library.
namespace plus_bringup {
using Emit = void (*)(const char* line);
void boardLines(Emit emit);
}  // namespace plus_bringup
