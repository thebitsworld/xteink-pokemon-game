// Host test of the 100 kHz Plus bus (19/11): from power on to a failed read that rebuilds the bus, no Wire.begin and no Wire.setClock of the Plus board
// runs at another frequency than 100 kHz. Reason: the core sets tLOW 1.25 us at 400 kHz against the 1.3 us minimum of the PCF8563 (datasheet table 30),
// and the 400 kHz transactions to 0x51 of the Vy unit failed and left its registers changed.
#include <Wire.h>
using TwoWire = WireSim;
#include "../../../Rtc/src/Rtc.cpp"

#include <cstdio>

using freeink::Rtc;
namespace mp = freeink::metalio_plus;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);        \
    }                                                                   \
  } while (0)

static bool allAt100k() {
  for (uint32_t h : sim::beginHz)
    if (h != 100000) return false;
  for (uint32_t h : sim::setClockHz)
    if (h != 100000) return false;
  return true;
}

int main() {
  CHECK(mp::I2C_HZ == 100000);
  CHECK(BoardConfig::ACTIVE.sensors.i2cHz == 100000);  // Rtc::ensureWire reads the profile
  CHECK(BoardConfig::ACTIVE.batteryGauge.i2cHz == 100000);  // BatteryMonitor and HalGPIO read the profile
  sim::reset();
  for (uint8_t a : {0x20, 0x51, 0x55}) sim::present[a] = true;
  const uint8_t t[9] = {0x08, 0x00, 0x36, 0x30, 0x09, 0x19, 0x34, 0x31, 0x26};
  for (int i = 0; i < 9; ++i) sim::regs[0x51][i] = t[i];
  sim::regs[0x55][0x08] = 0x74, sim::regs[0x55][0x09] = 0x0e;
  CHECK(mp::ensureBooted());
  Rtc rtc;
  CHECK(rtc.begin());
  Rtc::DateTime dt;
  CHECK(rtc.now(dt) && dt.year == 2026);
  CHECK(rtc.set(dt));
  CHECK(!sim::beginHz.empty());
  sim::shortReadAddr = 0x55;
  uint8_t b[2];
  CHECK(!mp::readRegisters(0x55, 0x08, b, 2));  // a failed read rebuilds the bus through i2cRebuildBus
  sim::shortReadAddr = 0xFF;
  CHECK(sim::busBegins >= 2);
  CHECK(allAt100k());
  std::printf("test_hz100: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
