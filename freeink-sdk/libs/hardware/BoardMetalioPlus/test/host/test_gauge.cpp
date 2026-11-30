// Host test of the gauge reads in BatteryMonitor on the Metalio Plus bus (recording bus of stubs/Sim.h): a short read rebuilds the bus before the
// next command (the i2c_master driver keeps its read state after a failed read, see MetalioPlusBoard.h i2cRebuildBus); a read that works does not.
#include <Wire.h>
using TwoWire = WireSim;
inline int analogReadMilliVolts(int) { return 0; }  // the ADC path is not under test
#include "../../../BatteryMonitor/src/BatteryMonitor.cpp"

#include <cstdio>

static int failures = 0, checks = 0;
#define CHECK(cond)                                              \
  do {                                                           \
    ++checks;                                                    \
    if (!(cond)) {                                               \
      ++failures;                                                \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond); \
    }                                                            \
  } while (0)

int main() {
  sim::reset();
  const uint8_t gauge = 0x55;  // BQ27220
  uint16_t v16 = 0;
  uint8_t v8 = 0, buf[2] = {};
  CHECK(readReg16(gauge, 0x08, v16) && readReg8(gauge, 0x08, v8) && readRegs(gauge, 0x08, buf, 2));
  const int b0 = sim::busBegins;  // ensureWire() began the bus once
  CHECK(sim::busEnds == 0);       // reads that work rebuild nothing
  sim::shortReadAddr = gauge;                       // the read comes back short, like a chip that NACKs the repeated start
  CHECK(!readReg16(gauge, 0x08, v16));
  CHECK(sim::busEnds == 1 && sim::busBegins == b0 + 1);
  CHECK(!readReg8(gauge, 0x08, v8));
  CHECK(sim::busEnds == 2 && sim::busBegins == b0 + 2);
  CHECK(!readRegs(gauge, 0x08, buf, 2));
  CHECK(sim::busEnds == 3 && sim::busBegins == b0 + 3);
  std::printf("test_gauge: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
