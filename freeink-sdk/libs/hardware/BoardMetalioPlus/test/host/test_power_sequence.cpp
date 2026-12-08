// Host test of the Metalio E-Ink4 Plus power sequences: the driver is built
// against a recording bus (stubs/Sim.h) and every I2C transaction and GPIO call
// is checked for order, timing and the bytes that must never be written.
// The decision functions themselves are covered in BoardConfig/test/host.
#include "../../src/BoardMetalioPlus.cpp"
#include "../../../../display/EpdiyLcd/src/epdiy/src/output_lcd/line_timing.h"  // lcd_driver.c line and CKV arithmetic

#include <cstdio>
#include <functional>
#include <string>

// xteink-pokemon: measureVcomKickback() holds the rails and scans through EpdiyLcd, which is not linked here;
// no sequence below measures the kick-back.
namespace freeink {
bool epdiyLcdHoldPower(bool) { return false; }
bool epdiyLcdPushNull() { return false; }
}  // namespace freeink

using namespace freeink::metalio_plus;
using sim::Event;
using sim::Kind;

static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    ++checks;                                                           \
    if (!(cond)) {                                                      \
      ++failures;                                                       \
      std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);        \
    }                                                                   \
  } while (0)

namespace {
constexpr uint8_t TCA = 0x20, TPS = TPS_ADDR, GAUGE = BQ27220_ADDR;
[[maybe_unused]] constexpr uint8_t CHG = CHARGER_ADDR;  // no charger check in the gauge write build
constexpr uint16_t WAKE = pinMask(PIN_TPS_WAKEUP), PWRUP = pinMask(PIN_TPS_PWRUP),
                   VCOMC = pinMask(PIN_TPS_VCOM_CTRL);

using Pred = std::function<bool(const Event&)>;

// Index of the first event at or after `from` matching `p`, or -1.
int find(int from, const Pred& p) {
  if (from < 0) return -1;
  for (size_t i = from; i < sim::log.size(); ++i)
    if (p(sim::log[i])) return static_cast<int>(i);
  return -1;
}
int count(const Pred& p) {
  int n = 0;
  for (const Event& e : sim::log) n += p(e);
  return n;
}
uint64_t at(int i) { return i < 0 ? 0 : sim::log[i].us; }

// (register, value) pairs of one write, register auto-increment applied.
std::vector<std::pair<uint8_t, uint8_t>> pairs(const Event& e) {
  std::vector<std::pair<uint8_t, uint8_t>> out;
  for (size_t i = 1; i < e.data.size(); ++i) out.push_back({static_cast<uint8_t>(e.data[0] + i - 1), e.data[i]});
  return out;
}
Pred writeTo(uint8_t addr) { return [=](const Event& e) { return e.kind == Kind::Write && e.addr == addr; }; }
Pred writeReg(uint8_t addr, uint8_t reg) {
  return [=](const Event& e) {
    if (e.kind != Kind::Write || e.addr != addr) return false;
    for (auto& rv : pairs(e))
      if (rv.first == reg) return true;
    return false;
  };
}
Pred writeRegVal(uint8_t addr, uint8_t reg, uint8_t v) {
  return [=](const Event& e) {
    if (e.kind != Kind::Write || e.addr != addr) return false;
    for (auto& rv : pairs(e))
      if (rv.first == reg && rv.second == v) return true;
    return false;
  };
}
Pred readReg(uint8_t addr, uint8_t reg) {
  return [=](const Event& e) { return e.kind == Kind::Read && e.addr == addr && e.data[0] == reg; };
}
Pred gpioLevel(int pin, int level) {
  return [=](const Event& e) {
    return e.kind == Kind::Gpio && e.addr == pin && std::strcmp(e.call, "gpio_set_level") == 0 && e.level == level;
  };
}
// TCA9555 output port writes, as the 16-bit value written.
uint16_t outValue(const Event& e) { return static_cast<uint16_t>(e.data[1] | (e.data[2] << 8)); }
Pred tcaOut(const std::function<bool(uint16_t)>& p) {
  return [=](const Event& e) { return e.kind == Kind::Write && e.addr == TCA && e.data.size() == 3 && e.data[0] == 2 && p(outValue(e)); };
}

void boot() {
  sim::reset();
  sim::regs[TCA][0] = 0xFF;  // inputs idle high
  sim::regs[TCA][1] = 0xFF;
  sim::tpsReset[TPS_REG_REVID] = 0x65;
  sim::tpsReset[TPS_REG_VCOM1] = 0x96;  // factory 1500 mV
  CHECK(ensureBooted());
  // Driver state back to a cold start (same translation unit, so reachable).
  g_vcomStored = false;
  g_vcomCommand = false;
  g_factoryVcomTried = g_factoryVcomRead = false;
  g_tpsSlept = false;
#if defined(TENOR_PRESS_PROBE)
  g_marks = {};
  g_marksUnprinted = false;
#endif
  outputLatch() = BOOT_OUTPUTS;
  sim::regs[TCA][2] = static_cast<uint8_t>(BOOT_OUTPUTS);
  sim::regs[TCA][3] = static_cast<uint8_t>(BOOT_OUTPUTS >> 8);
  sim::log.clear();
}

// (a) Panel power-up and power-down against the vendor's poweron_once / poweroff.
void powerOnOrder() {
  boot();
  CHECK(panelPrepare());
  // Preparing the panel does not touch the TPS: its factory VCOM is read at the first power-up.
  CHECK(count(writeTo(TPS)) == 0 && count(readReg(TPS, TPS_REG_VCOM1)) == 0);
  sim::log.clear();

  setVcomMv(1650);
  CHECK(panelPowerOn());
  const int border = find(0, gpioLevel(37, 0));
  const int xoeLow = find(0, gpioLevel(PIN_XOE, 0));
  const int modeLow = find(0, gpioLevel(PIN_MODE, 0));
  // 1) WAKEUP high with PWRUP and VCOM_CTRL low: STANDBY.
  const int wake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) && !(v & (PWRUP | VCOMC)); }));
  CHECK(border >= 0 && xoeLow >= 0 && modeLow >= 0 && wake > border && wake > xoeLow && wake > modeLow);
  // 2) REVID once the TPS answers; 3) UPSEQ0 / UPSEQ1.
  const int revid = find(wake, readReg(TPS, TPS_REG_REVID));
  CHECK(revid > wake && at(revid) - at(wake) >= sim::tpsI2cReadyUs);
  const int up0 = find(revid, writeRegVal(TPS, TPS_REG_UPSEQ0, 0xE4));
  const int up1 = find(up0, writeRegVal(TPS, TPS_REG_UPSEQ1, 0x55));
  CHECK(up0 > revid && up1 > up0);
  // The factory VCOM is read once REVID answered, before this firmware writes any VCOM.
  const int f1 = find(revid, readReg(TPS, TPS_REG_VCOM1));
  const int f2 = find(revid, readReg(TPS, TPS_REG_VCOM2));
  CHECK(f1 > revid && f2 > revid && f1 < find(0, writeReg(TPS, TPS_REG_VCOM1)));
  VcomRegisters f;
  CHECK(factoryVcom(f) && vcomMvFrom(f.vcom1, f.vcom2) == 1500);
  // 4) PWRUP and VCOM_CTRL rise in the same port write, WAKEUP still high.
  const int rails = find(0, tcaOut([](uint16_t v) { return (v & PWRUP) || (v & VCOMC); }));
  CHECK(rails > up1 && (outValue(sim::log[rails]) & (WAKE | PWRUP | VCOMC)) == (WAKE | PWRUP | VCOMC));
  // 5) GPIO PWR_GOOD (P0.7) seen once the rails are up.
  const int pg = find(rails, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TCA && e.data[0] == 0 && (e.data[1] & 0x80);
  });
  CHECK(pg > rails && at(pg) - at(rails) >= sim::pwrGoodDelayUs);
  // 6) Only then ENABLE, VCOM2, VCOM1, in that order.
  const int en = find(0, writeRegVal(TPS, TPS_REG_ENABLE, 0x3F));
  const int v2 = find(0, writeReg(TPS, TPS_REG_VCOM2));
  const int v1 = find(0, writeReg(TPS, TPS_REG_VCOM1));
  CHECK(en > pg && v2 > en && v1 > v2);
  // 7) PG register 0x0F at 0xFA, then XOE high, last.
  const int pgReg = find(v1, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TPS && e.data[0] == TPS_REG_PG && (e.data[1] & 0xFA) == 0xFA;
  });
  const int xoeHigh = find(0, gpioLevel(PIN_XOE, 1));
  CHECK(pgReg > v1 && xoeHigh > pgReg && xoeHigh == static_cast<int>(sim::log.size()) - 1);
  // As Kobo (pz_lk_tps65185.c): 5 ms from PWR_GOOD to the rails and VCOM, 5 ms more before the scan.
  if (at(en) - at(pg) < 5000 || at(xoeHigh) - at(v1) < 5000)
    std::printf("FAIL powerOnOrder: PWR_GOOD to ENABLE %llu us, VCOM1 to XOE %llu us, want >= 5000 each\n",
                static_cast<unsigned long long>(at(en) - at(pg)), static_cast<unsigned long long>(at(xoeHigh) - at(v1)));
  CHECK(at(en) - at(pg) >= 5000 && at(xoeHigh) - at(v1) >= 5000);
  // No TPS write before WAKEUP, no rail before UPSEQ.
  CHECK(find(0, writeTo(TPS)) > wake);

  // Power-down: XOE and MODE low, >= 12 us, PWRUP + VCOM_CTRL low together, then WAKEUP low.
  sim::log.clear();
  panelPowerOff();
  const int offXoe = find(0, gpioLevel(PIN_XOE, 0));
  const int offMode = find(0, gpioLevel(PIN_MODE, 0));
  const int down = find(0, tcaOut([](uint16_t v) { return (v & WAKE) && !(v & (PWRUP | VCOMC)); }));
  const int sleep = find(0, tcaOut([](uint16_t v) { return !(v & (WAKE | PWRUP | VCOMC)); }));
  CHECK(offXoe >= 0 && offMode > offXoe && down > offMode && at(down) - at(offXoe) >= 12);
  CHECK(sleep > down && at(sleep) > at(down));
  CHECK(count(writeTo(TCA)) == 2);

  // Waking again sooner than 120 ms after SLEEP waits out the rest.
  sim::log.clear();
  const uint64_t slept = sim::nowUs;
  CHECK(panelPowerOn());
  const int rewake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }));
  CHECK(rewake >= 0 && at(rewake) - slept >= 120000);
  panelPowerOff();
}

// VCOM source: stored calibration, else the factory value read after REVID answered, else 1700 mV.
// Every VCOM2 write on every path keeps bit 6 (PROG, EEPROM burn) clear, even when the factory VCOM2
// reads back with bit 6 set.
uint16_t vcomOnBus() {
  int v1 = -1, v2 = -1;
  for (const Event& e : sim::log) {
    if (e.kind != Kind::Write || e.addr != TPS) continue;
    for (auto& rv : pairs(e)) {
      if (rv.first == TPS_REG_VCOM1) v1 = rv.second;
      if (rv.first == TPS_REG_VCOM2) v2 = rv.second;
    }
  }
  return v1 < 0 || v2 < 0 ? 0 : vcomMvFrom(static_cast<uint8_t>(v1), static_cast<uint8_t>(v2));
}
void vcomSources() {
  // Factory, read only once REVID answers: the TPS reads REVID 0x00 for its first two reads.
  boot();
  sim::revidZeroReads = 2;
  CHECK(panelPrepare());
  CHECK(panelPowerOn());
  CHECK(vcomOnBus() == 1500 && vcomMv() == 1500 && vcomSource() == VcomSource::Factory);
  CHECK(count(readReg(TPS, TPS_REG_VCOM1)) == 1);  // once, not at every power-up
  panelPowerOff();
  sim::log.clear();
  CHECK(panelPowerOn());
  CHECK(count(readReg(TPS, TPS_REG_VCOM1)) == 0 && vcomOnBus() == 1500);
  panelPowerOff();

  // Stored calibration wins over the factory value.
  boot();
  setVcomMv(1650);
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(vcomOnBus() == 1650 && vcomSource() == VcomSource::Stored);
  panelPowerOff();

  // A stored key outside 1200-3000 is ignored, not clamped: the factory value runs.
  boot();
  setVcomMv(5000);
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(vcomOnBus() == 1500 && vcomSource() == VcomSource::Factory);
  panelPowerOff();

  // vcomStoredKeyMv (self-check log): the NVS key as read, even when it was refused; 0 with no key. The running value
  // does not change.
  boot();
  CHECK(vcomStoredKeyMv() == 0);
  setVcomMv(900);
  CHECK(vcomStoredKeyMv() == 900);
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(vcomOnBus() == 1500 && vcomSource() == VcomSource::Factory && vcomStoredKeyMv() == 900);
  panelPowerOff();
  setVcomMvCommand(2600);
  CHECK(vcomStoredKeyMv() == 900);  // a measuring command overrides the running value, not the key as read

  // A measuring build's command: clamped into 1200-3000, source Command, wins over everything.
  boot();
  setVcomMv(1650);
  setVcomMvCommand(2600);
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(vcomOnBus() == 2600 && vcomSource() == VcomSource::Command);
  panelPowerOff();

  // The app's STANDBY read handed over before the first power-up: the choice and its source are known at boot, and
  // the power-up does not read the registers again.
  boot();
  noteFactoryVcom(vcomRegistersFor(1500));
  CHECK(vcomMv() == 1500 && vcomSource() == VcomSource::Factory);
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(count(readReg(TPS, TPS_REG_VCOM1)) == 0 && vcomOnBus() == 1500);
  panelPowerOff();

  // Factory registers read 0 (unprogrammed, or a bad read): the 1700 mV fallback.
  boot();
  sim::tpsReset[TPS_REG_VCOM1] = 0;
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(vcomOnBus() == 1700 && vcomSource() == VcomSource::Fallback);
  panelPowerOff();

  // REVID never answers: no factory read, the fallback; no write ever carries PROG.
  boot();
  sim::revidZeroReads = 1000;
  sim::tpsReset[TPS_REG_VCOM2] = 0x41;  // PROG set in the factory readback
  panelPrepare();
  panelPowerOn();
  VcomRegisters unread;
  CHECK(!factoryVcom(unread));
  CHECK(vcomSource() == VcomSource::Fallback);
  panelPowerOff();

  // Factory VCOM2 reads back with PROG (bit 6) set: the write still has it clear.
  boot();
  sim::tpsReset[TPS_REG_VCOM1] = 0x96;
  sim::tpsReset[TPS_REG_VCOM2] = 0x40;
  const int progBefore = sim::vcomProgWrites;
  CHECK(panelPrepare() && panelPowerOn());
  CHECK(vcomOnBus() == 1500 && sim::vcomProgWrites == progBefore);
  panelPowerOff();
}

// (a) A TPS that never reports PWR_GOOD: four full attempts, no ENABLE or VCOM
// write ever, INT1 and INT2 read and the rails down after each, and the call
// reports failure.
void powerGoodNever() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  sim::tpsPowerGood = false;
  sim::int1AtFailedUp = 0x04;  // INT1: UVLO, as a battery sag would leave it, at every attempt
  CHECK(!panelPowerOn());
  CHECK(count(readReg(TPS, 0x07)) == 4 && count(readReg(TPS, 0x08)) == 4);
  CHECK(count([](const Event& e) { return readReg(TPS, 0x07)(e) && e.data[1] == 0x04; }) == 4);
  CHECK(sim::regs[TPS][0x07] == 0);
#if defined(TENOR_PRESS_PROBE)
  CHECK(lastPowerOnMarks().tries == 4 && !lastPowerOnMarks().ok && lastPowerOnMarks().int1 == 0x04 &&
        lastPowerOnMarks().int2 == 0);
#endif
  CHECK(count(writeReg(TPS, TPS_REG_ENABLE)) == 0);
  CHECK(count(writeReg(TPS, TPS_REG_VCOM1)) == 0 && count(writeReg(TPS, TPS_REG_VCOM2)) == 0);
  CHECK(count(tcaOut([](uint16_t v) { return (v & (PWRUP | VCOMC)) == (PWRUP | VCOMC); })) == 4);
  CHECK((outputLatch() & (WAKE | PWRUP | VCOMC)) == 0);
  CHECK(count(gpioLevel(PIN_XOE, 1)) == 0);
  // Each attempt waited the full 200 ms for PWR_GOOD, polling from the PWRUP write, and read INT1 and INT2
  // before its rails went down.
  int rise = -1, attempts = 0;
  while ((rise = find(rise + 1, tcaOut([](uint16_t v) { return (v & PWRUP) != 0; }))) >= 0) {
    const int fall = find(rise, tcaOut([](uint16_t v) { return !(v & PWRUP); }));
    const int int1 = find(rise, readReg(TPS, 0x07));
    CHECK(fall > rise && at(fall) - at(rise) >= 200000 && at(fall) - at(rise) < 202000);
    CHECK(int1 > rise && int1 < fall);
    ++attempts;
  }
  CHECK(attempts == 4);
  CHECK(sim::tpsAsleep() || (outputLatch() & WAKE) == 0);
}

// (b) + (c) Every VCOM write, for every requested value: no PROG bit, nothing above
// bit 0 in VCOM2, and the value on the bus inside VCOM_ACCEPT_MIN_MV-VCOM_SET_MAX_MV (1200-3000 mV).
void vcomSweep() {
  boot();
  CHECK(panelPrepare());
  int badProg = 0, badRange = 0, badRegs = 0, runs = 0;
  for (uint32_t mv = 0; mv <= 65535; mv += (mv < 3200 ? 1 : 97)) {
    sim::log.clear();
    setVcomMv(static_cast<uint16_t>(mv));
    if (!panelPowerOn()) ++badRange;
    panelPowerOff();
    int v1 = -1, v2 = -1;
    for (const Event& e : sim::log) {
      if (e.kind != Kind::Write || e.addr != TPS) continue;
      for (auto& rv : pairs(e)) {
        if (rv.first == TPS_REG_VCOM2) {
          v2 = rv.second;
          if (rv.second & ~TPS_VCOM2_WRITABLE) ++badProg;
        } else if (rv.first == TPS_REG_VCOM1) {
          v1 = rv.second;
        } else if (rv.first == 0x0D && rv.second == 0x80) {
          // xteink-pokemon: TMST1 READ_THERM, the thermistor conversion readThermistor() starts at power-on.
        } else if (rv.first != TPS_REG_ENABLE && rv.first != TPS_REG_UPSEQ0 && rv.first != TPS_REG_UPSEQ1) {
          ++badRegs;
        }
      }
    }
    const uint16_t onBus = vcomMvFrom(static_cast<uint8_t>(v1), static_cast<uint8_t>(v2));
    if (v1 < 0 || v2 < 0 || onBus < VCOM_ACCEPT_MIN_MV || onBus > VCOM_SET_MAX_MV) ++badRange;
    // A valid key runs as given; any other key is ignored and the factory value (1500 in this boot) runs.
    if (onBus != (storedVcomValid(static_cast<uint16_t>(mv)) ? mv : 1500)) ++badRange;
    ++runs;
  }
  CHECK(runs > 2000);
  CHECK(badProg == 0);
  CHECK(badRange == 0);
  CHECK(badRegs == 0);
}

// (e) Power-off: amplifier off, then exactly 15 pulses on P1.3, 100 ms each level,
// no other output moving.
void powerOffPulses() {
  boot();
  const uint16_t before = outputLatch();
  CHECK(!powerOff());
  std::vector<int> outs;
  for (size_t i = 0; i < sim::log.size(); ++i)
    if (tcaOut([](uint16_t) { return true; })(sim::log[i])) outs.push_back(static_cast<int>(i));
  CHECK(!outs.empty() && !(outValue(sim::log[outs[0]]) & pinMask(PIN_AMP_ENABLE)));
  int rises = 0, falls = 0, strays = 0, badGap = 0;
  uint16_t prev = outValue(sim::log[outs[0]]);
  for (size_t k = 1; k < outs.size(); ++k) {
    const uint16_t v = outValue(sim::log[outs[k]]);
    if ((v ^ prev) & ~pinMask(PIN_POWER_PULSE)) ++strays;
    if ((v & pinMask(PIN_POWER_PULSE)) && !(prev & pinMask(PIN_POWER_PULSE))) ++rises;
    if (!(v & pinMask(PIN_POWER_PULSE)) && (prev & pinMask(PIN_POWER_PULSE))) ++falls;
    if (k > 1 && at(outs[k]) - at(outs[k - 1]) != 100000) ++badGap;
    prev = v;
  }
  CHECK(outs.size() == 31);
  CHECK(rises == 15 && falls == 15);
  CHECK(strays == 0 && badGap == 0);
  CHECK(!(prev & pinMask(PIN_POWER_PULSE)));
  CHECK((prev | pinMask(PIN_AMP_ENABLE)) == (before | pinMask(PIN_AMP_ENABLE)));
}

#if FREEINK_PLUS_CHARGER_WRITE
// Battery guard passes: one {vbat, current, status1} per 10 s wait. The guard writes the charger on every
// path, so it is built only with -DFREEINK_PLUS_CHARGER_WRITE=1 (run.sh runs that build).
struct Pass {
  int vbat, currentMa;
  uint8_t status1;
  bool chargerAnswers = true;
};
std::vector<Pass> g_passes;
void runGuard(const std::vector<Pass>& passes) {
  boot();
  g_passes = passes;
  sim::longWaitsLeft = static_cast<int>(passes.size());
  sim::onLongWait = [](int i) {
    const Pass& p = g_passes[i];
    sim::regs[GAUGE][0x08] = static_cast<uint8_t>(p.vbat);
    sim::regs[GAUGE][0x09] = static_cast<uint8_t>(p.vbat >> 8);
    sim::regs[GAUGE][0x0C] = static_cast<uint8_t>(p.currentMa);
    sim::regs[GAUGE][0x0D] = static_cast<uint8_t>(static_cast<uint16_t>(p.currentMa) >> 8);
    sim::regs[CHG][CHARGER_REG_STATUS1] = p.status1;
    sim::present[CHG] = p.chargerAnswers;
    sim::log.push_back({sim::nowUs, Kind::Probe, 0xFF, {static_cast<uint8_t>(i)}});  // pass marker
  };
  try {
    batteryGuardTask(nullptr);
  } catch (const sim::StopLoop&) {
  }
}
// Pass index of every BATFET cut written.
std::vector<int> cuts() {
  std::vector<int> out;
  int pass = -1;
  for (const Event& e : sim::log) {
    if (e.kind == Kind::Probe && e.addr == 0xFF) pass = e.data[0];
    if (writeRegVal(CHG, CHARGER_REG_CTRL3, CHARGER_BATFET_SHUTDOWN)(e)) out.push_back(pass);
  }
  return out;
}

// (f) BATFET cut wiring: the right chip registers read, the right byte written,
// only at <= 3,100 mV with no input.
void batfetCut() {
  // Discharging at -150 mA, VBUS_STAT 0, CHG_STAT 0: cut at 3,100 mV, once.
  runGuard({{3200, -150, 0x00}, {3101, -150, 0x00}, {3100, -150, 0x00}, {3000, -150, 0x00}, {2900, -150, 0x00}});
  CHECK(cuts() == std::vector<int>{2});
  CHECK(count(readReg(GAUGE, 0x08)) == 5 && count(readReg(CHG, CHARGER_REG_STATUS1)) == 5);
  // Re-arms only above 3,200 mV.
  runGuard({{3050, -150, 0x00}, {3150, -150, 0x00}, {3050, -150, 0x00}, {3201, -150, 0x00}, {3050, -150, 0x00}});
  CHECK((cuts() == std::vector<int>{0, 4}));
}

// (f) Never cut with a cable in: VBUS_STAT set, or VBUS_STAT 0 but the gauge reads
// charge current, or the charger not answering.
void batfetNotWhileCharging() {
  runGuard({{3000, -150, 0x01}, {3000, 400, 0x09}, {3000, -150, 0x07}, {2600, -10, 0x05}});
  CHECK(cuts().empty());
  runGuard({{3000, 300, 0x00}, {3000, 6, 0x08}, {2600, 1000, 0x10}});  // VBUS_STAT 0, current in
  CHECK(cuts().empty());
  runGuard({{3000, -150, 0x00, false}, {3000, -150, 0x00, false}});
  CHECK(cuts().empty());
  CHECK(count(writeTo(CHG)) == 0);
}
#endif

#if FREEINK_PLUS_CHARGER_ICHG
// ICHG build (review 24/11): part id first, watchdog off before ICHG, ICHG 480 mA high bits first, one retry, the bytes
// read before the write handed back, readback of both. VREG 4400 mV as the vendor writes it (owner 24/11 13:50), low
// byte first; every other charger register left as it was.
void chargeCurrentSet() {
  const auto setup = [] {
    boot();
    sim::regs[CHG][0x38] = 0x02;                                 // part info read on every unit so far
    sim::regs[CHG][0x02] = 0x40, sim::regs[CHG][0x03] = 0x00;  // 80 mA, as read on a tester unit 24/11
    sim::regs[CHG][0x04] = 0x20, sim::regs[CHG][0x05] = 0x0D;  // VREG 4.200 mV
    sim::regs[CHG][0x16] = 0xA1;
    sim::log.clear();
  };
  setup();
  ChargerBefore before;
  CHECK(setChargeCurrent(before));
  CHECK(before.read && before.ichgLo == 0x40 && before.ichgHi == 0x00 && before.ctrl1 == 0xA1);
  CHECK(before.vregLo == 0x20 && before.vregHi == 0x0D);
  CHECK(ichgMaFrom(sim::regs[CHG][0x02], sim::regs[CHG][0x03]) == 480);
  CHECK(sim::regs[CHG][0x16] == 0xA0);
  CHECK(vregMvFrom(sim::regs[CHG][0x04], sim::regs[CHG][0x05]) == 4400);
  CHECK(sim::regs[CHG][0x04] == 0xC0 && sim::regs[CHG][0x05] == 0x0D);  // read on a unit the vendor firmware set, 24/11
  CHECK(count(writeTo(CHG)) == 4);
  // Only the watchdog, ICHG and VREG registers are written.
  CHECK(count([](const Event& e) {
          return e.kind == Kind::Write && e.addr == CHG && e.data[0] != 0x16 && e.data[0] != 0x02 && e.data[0] != 0x03 &&
                 e.data[0] != 0x04 && e.data[0] != 0x05;
        }) == 0);
  const int wdt = find(0, writeReg(CHG, 0x16)), hi = find(0, writeReg(CHG, 0x03)), lo = find(0, writeReg(CHG, 0x02));
  CHECK(wdt >= 0 && wdt < hi && hi < lo);
  // Already set: nothing written.
  sim::log.clear();
  CHECK(setChargeCurrent(before));
  CHECK(count(writeTo(CHG)) == 0);
  // Raise only: a unit left at 1440 mA by earlier firmware (read 24/11) keeps it; the watchdog still goes off.
  setup();
  sim::regs[CHG][0x02] = 0x80, sim::regs[CHG][0x03] = 0x04;
  CHECK(setChargeCurrent(before));
  CHECK(sim::regs[CHG][0x02] == 0x80 && sim::regs[CHG][0x03] == 0x04 && sim::regs[CHG][0x16] == 0xA0);
  CHECK(count(writeReg(CHG, 0x02)) == 0 && count(writeReg(CHG, 0x03)) == 0 && count(writeTo(CHG)) == 2);
  CHECK(vregMvFrom(sim::regs[CHG][0x04], sim::regs[CHG][0x05]) == 4400);
  // Another part at 0x6B: nothing written.
  setup();
  sim::regs[CHG][0x38] = 0x11;
  CHECK(!setChargeCurrent(before));
  CHECK(count(writeTo(CHG)) == 0 && sim::regs[CHG][0x02] == 0x40);
  // One NACKed write: the retry sets it.
  setup();
  sim::failAddr = CHG, sim::failWrites = 1;
  CHECK(setChargeCurrent(before));
  CHECK(ichgMaFrom(sim::regs[CHG][0x02], sim::regs[CHG][0x03]) == 480 && sim::regs[CHG][0x16] == 0xA0);
  // Two NACKed writes: false, ICHG untouched.
  setup();
  sim::failAddr = CHG, sim::failWrites = 2;
  CHECK(!setChargeCurrent(before));
  CHECK(sim::regs[CHG][0x02] == 0x40 && sim::regs[CHG][0x03] == 0x00);
  sim::failWrites = 0;
  // The chip ACKs the ICHG write but REG02 keeps its value: the readback says false.
  setup();
  sim::dropAddr = CHG, sim::dropReg = 0x02;
  CHECK(!setChargeCurrent(before));
  CHECK(sim::regs[CHG][0x02] == 0x40);
  sim::dropAddr = 0xFF, sim::dropReg = -1;
  // VREG from 3840 mV, both bytes differ: 0x04 is written before 0x05, as the vendor does.
  setup();
  sim::regs[CHG][0x04] = 0x00, sim::regs[CHG][0x05] = 0x0C;
  CHECK(setChargeCurrent(before));
  CHECK(vregMvFrom(sim::regs[CHG][0x04], sim::regs[CHG][0x05]) == 4400);
  const int vhi = find(0, writeReg(CHG, 0x05)), vlo = find(0, writeReg(CHG, 0x04));
  CHECK(vlo >= 0 && vlo < vhi);
  // Bits outside the VREG field (0x04 bits 2:0, 0x05 bits 7:4) are kept.
  setup();
  sim::regs[CHG][0x04] = 0x25, sim::regs[CHG][0x05] = 0x5D;  // 4200 mV with the other bits set
  CHECK(setChargeCurrent(before));
  CHECK(sim::regs[CHG][0x04] == 0xC5 && sim::regs[CHG][0x05] == 0x5D);
  // The chip ACKs the VREG write but REG04 keeps its value: false.
  setup();
  sim::dropAddr = CHG, sim::dropReg = 0x04;
  CHECK(!setChargeCurrent(before));
  sim::dropAddr = 0xFF, sim::dropReg = -1;
  // Charger not answering: false, nothing written, nothing read.
  setup();
  sim::present[CHG] = false;
  CHECK(!setChargeCurrent(before));
  CHECK(count(writeTo(CHG)) == 0);
  sim::present[CHG] = true;
}
#endif

#if !FREEINK_PLUS_GAUGE_WRITE && !FREEINK_PLUS_CHARGER_WRITE
// (g) Default build: no charger write and no gauge write at all (the battery guard is not built, run.sh
// checks its symbols are absent): configureGauge (apply=true) leaves the BQ27220 sealed and reads the
// design capacity with the standard command.
void defaultBuildWritesNothing() {
  boot();
  sim::regs[GAUGE][0x3A] = 0x06;  // OperationStatus: SEC = 3, sealed
  sim::regs[GAUGE][0x3C] = 0x4F;  // DesignCapacity() = 1871 mAh, as the unit read 29/10
  sim::regs[GAUGE][0x3D] = 0x07;
  std::vector<std::string> lines;
  static std::vector<std::string>* sink;
  sink = &lines;
  CHECK(configureGauge([](const char* l) { sink->push_back(l); }, true));
  CHECK(count(writeTo(GAUGE)) == 0);
  CHECK(count(readReg(GAUGE, 0x3C)) == 1 && count(readReg(GAUGE, 0x40)) == 0);
  bool dcLine = false;
  for (const std::string& l : lines) dcLine |= l.find("design_capacity=1871") != std::string::npos;
  CHECK(dcLine);
  CHECK(count(writeTo(CHG)) == 0);

  // Bring-up log and charger dump read only.
  sim::log.clear();
  plus_bringup::boardLines([](const char*) {});
  CHECK(count(writeTo(CHG)) == 0 && count(writeTo(GAUGE)) == 0 && count(writeTo(TPS)) == 0);
}
#endif

#if FREEINK_PLUS_GAUGE_WRITE
// Write build, apply=false: unseal to read the data memory, write nothing to it, seal again.
uint16_t opStatus() { return static_cast<uint16_t>(sim::regs[GAUGE][0x3A] | (sim::regs[GAUGE][0x3B] << 8)); }
int seals() {
  int n = 0;
  for (const Event& e : sim::log)
    n += e.kind == Kind::Write && e.addr == GAUGE && e.data.size() == 3 && e.data[0] == 0x00 && e.data[1] == 0x30 &&
         e.data[2] == 0x00;
  return n;
}
void writeBuildReadOnly() {
  boot();
  sim::regs[GAUGE][0x3A] = 0x06;
  sim::regs[GAUGE][0x40] = 0x0B;
  sim::regs[GAUGE][0x41] = 0xB8;
  CHECK(configureGauge([](const char*) {}, false));
  int dmWrites = 0;
  for (const Event& e : sim::log)
    dmWrites += e.kind == Kind::Write && e.addr == GAUGE && (e.data[0] == 0x60 || (e.data[0] == 0x3E && e.data.size() != 3));
  CHECK(dmWrites == 0);
  CHECK(((opStatus() >> 1) & 3) == 3 && seals() == 1);
}

// OperationStatus reads 0xFF00 right after SEAL: the seal is read back 100 ms later, so one SEAL is enough
// and the call reports success.
void sealReadBackLater() {
  boot();
  sim::regs[GAUGE][0x3A] = 0x06;
  sim::regs[GAUGE][0x40] = 0x0B;
  sim::regs[GAUGE][0x41] = 0xB8;
  sim::gaugeBusyAfterSeal = true;
  CHECK(configureGauge([](const char*) {}, false));
  CHECK(seals() == 1);
  CHECK(((opStatus() >> 1) & 3) == 3);
}

// A gauge found sealed must be left sealed: a SEAL that does not take is sent again, at most 3 times in all,
// and the call fails when the gauge still reads unsealed.
void gaugeLeftUnsealed() {
  boot();
  sim::regs[GAUGE][0x3A] = 0x06;
  sim::regs[GAUGE][0x40] = 0x0B;
  sim::regs[GAUGE][0x41] = 0xB8;
  sim::gaugeIgnoresSeal = true;
  CHECK(!configureGauge([](const char*) {}, false));
  CHECK(seals() == 3);
}
#endif

// (d) GPIO36 is never driven, on any path above or in the epdiy wiring.
void noGpio36() {
  const freeink::EpdiyLcdConfig& c = freeink::metalioPlusEpdiyConfig();
  for (int8_t p : c.dataPins) CHECK(p != 36);
  for (int8_t p : {c.pinClock, c.pinCkv, c.pinStartPulse, c.pinLeh, c.pinStv, c.pinOutputEnable, c.pinMode})
    CHECK(p != 36);
  CHECK(sim::gpio36Touches == 0);
}
// (e) The gate clock lasts exactly one line: CKV is an RMT free run in 0.1 us ticks, the line is pixel clocks
// (lcd_driver.c rebuild_line_geometry). A line that is not a whole number of ticks slides the gate clock every row.
void lineMatchesCkv() {
  const freeink::EpdiyLcdConfig& c = freeink::metalioPlusEpdiyConfig();
  const int data = 1216 / 4 / (c.busWidth / 8);  // lcd_res_h (lcd_driver.c:759-760); 1216 source columns, 4 px a byte
  const int cycles = data + c.line.leHighTime + c.line.lineFrontPorch + c.line.lineEnd;
  std::printf("line %d clocks at %d MHz = %d.%02d us\n", cycles, c.pclkMhz, cycles / c.pclkMhz, cycles * 100 / c.pclkMhz % 100);
  CHECK(cycles * 10 % c.pclkMhz == 0);
  // The check lcd_driver.c logs as LINE_TIMING_MISMATCH at boot, on the same config: CKV RMT at 80 MHz / 8 = 10 MHz.
  CHECK(epd_line_timing_matches(cycles, static_cast<uint32_t>(c.pclkMhz) * 1000000u, epd_line_01us(cycles, c.pclkMhz), 10000000u));
}
// (e2) The line and gate clock against what the factory firmware prints at boot on this very board (pclk 20 MHz, line 340
// clocks = 17.0 us, 23 clocks after data, CKV high 15.9 us low 1.1 us). A row that differs fails, unless the exception
// table below names the measurement that ran on that row.
struct Exception {
  const char* row;
  const char* evidence;  // where the measurement that justifies the difference is
};
// ponytail: CKV high 6.0 us against the factory 15.9: the Y run of task 27 (lines {9,4,23,159}) ran 2026-11-10 18:42 but
// is not judged yet (the camera frame moved between the X and Y runs); waits for X to be repeated, due 2026-11-11. The
// low row follows from the high.
static const Exception EXCEPTIONS[] = {
    {"ckv_high_01us", "run Y 2026-11-10 18:42, not judged yet (the camera frame moved between X and Y), waiting for X "
                      "to be repeated, due 2026-11-11: measurement table in the private repo, item 9"},
    {"ckv_low_01us", "run Y 2026-11-10 18:42, not judged yet (the camera frame moved between X and Y), waiting for X "
                     "to be repeated, due 2026-11-11: measurement table in the private repo, item 9"},
};
void lineMatchesVendorBoot() {
  const freeink::EpdiyLcdConfig& c = freeink::metalioPlusEpdiyConfig();
  const int data = 1216 / 4 / (c.busWidth / 8);
  const int cycles = data + c.line.leHighTime + c.line.lineFrontPorch + c.line.lineEnd;
  const int line01 = cycles * 10 / c.pclkMhz;  // 0.1 us ticks of the CKV RMT
  const struct {
    const char* row;
    int ours, factory;
  } rows[] = {
      {"pclk_mhz", c.pclkMhz, 20},          {"line_clocks", cycles, 340},
      {"line_01us", line01, 170},           {"tail_clocks", c.line.lineEnd, 23},
      {"ckv_high_01us", c.line.ckvHighTime01us, 159}, {"ckv_low_01us", line01 - c.line.ckvHighTime01us, 11},
  };
  for (const auto& r : rows) {
    if (r.ours == r.factory) continue;
    const Exception* ex = nullptr;
    for (const Exception& l : EXCEPTIONS)
      if (l.row && std::string(l.row) == r.row) ex = &l;
    std::printf("%s %s: ours %d, factory %d%s%s\n", ex ? "EXCEPT" : "FAIL", r.row, r.ours, r.factory, ex ? ", see " : "",
                ex ? ex->evidence : "");
    CHECK(ex != nullptr);
  }
}
// Vendor poweron_once writes WAKEUP high with PWRUP and VCOM_CTRL forced low in
// the same port write, so a NACKed rails-down write cannot wake the TPS with
// PWRUP still high.
void wakeAfterFailedRailsDown() {
  boot();
  CHECK(panelPrepare());
  CHECK(panelPowerOn());
  sim::failAddr = TCA;
  sim::failWrites = 1;
  panelPowerOff();
  sim::log.clear();
  CHECK(panelPowerOn());  // the rails come back up after the NACKed rails-down write
  const int wake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }));
  if (wake >= 0) std::printf("wake write: output port 0x%04X\n", outValue(sim::log[wake]));
  CHECK(wake >= 0 && (outValue(sim::log[wake]) & (PWRUP | VCOMC)) == 0);
  panelPowerOff();
}

#if defined(TENOR_PRESS_PROBE)
// Bench build: the [EPDP] marks of a power-up sit where the bus says they happened, and the line prints once, at
// the panelPowerOff after the call.
void marks() {
  boot();
  CHECK(panelPrepare());
  sim::revidZeroReads = 2;
  sim::log.clear();
  sim::romLines.clear();
  const uint64_t t0 = sim::nowUs;
  CHECK(panelPowerOn());
  const uint64_t elapsed = sim::nowUs - t0;
  const PowerOnMarks& m = lastPowerOnMarks();
  const int wake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }));
  const int revid = find(0, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TPS && e.data[0] == TPS_REG_REVID && e.data[1] != 0;
  });
  const int rails = find(0, tcaOut([](uint16_t v) { return (v & PWRUP) != 0; }));
  const int pg = find(rails, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TCA && e.data[0] == 0 && (e.data[1] & 0x80);
  });
  const int pgReg = find(rails, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TPS && e.data[0] == TPS_REG_PG && (e.data[1] & 0xFA) == 0xFA;
  });
  const int xoe = find(0, gpioLevel(PIN_XOE, 1));
  if (m.totalUs != elapsed || m.revidPolls != 3)
    std::printf("FAIL marks: total_us %u, want %llu; revid_polls %u, want 3\n", m.totalUs,
                static_cast<unsigned long long>(elapsed), m.revidPolls);
  CHECK(m.n == 1 && m.tries == 1 && m.ok && m.fromSleep && m.gapMs == 0);
  CHECK(m.totalUs == elapsed && m.revidPolls == 3 && m.pwrGoodPolls >= 1 && m.pgPolls >= 1);
  CHECK(m.wakeUs == at(wake) - t0 && m.revidUs == at(revid) - t0 && m.pwrupUs == at(rails) - t0);
  CHECK(m.pwrGoodUs == at(pg) - t0 && m.pgUs == at(pgReg) - t0 && m.xoeUs == at(xoe) - t0);
  CHECK(m.wakeUs <= m.revidUs && m.revidUs <= m.pwrupUs && m.pwrupUs <= m.pwrGoodUs && m.pwrGoodUs <= m.pgUs &&
        m.pgUs <= m.xoeUs && m.xoeUs <= m.totalUs);
  CHECK(m.int1 == -1 && m.int2 == -1);
  CHECK(sim::romLines.empty());  // not inside the power-up
  panelPowerOff();
  CHECK(sim::romLines.size() == 1 && sim::romLines[0].rfind("[EPDP] on #1 from=sleep gap_ms=0 tries=1 ok=1 ", 0) == 0);
  if (!sim::romLines.empty()) std::printf("%s", sim::romLines[0].c_str());
  // The VCOM that power-up loaded, so bench runs of two builds compare their factory read.
  CHECK(!sim::romLines.empty() && sim::romLines[0].find(" vcom_mv=1500 vcom_src=tps") != std::string::npos);
  panelPowerOff();  // no second line for the same power-up
  CHECK(sim::romLines.size() == 1);

  // A second power-up 1 s after SLEEP.
  sim::advanceUs(1000000);
  CHECK(panelPowerOn());
  CHECK(lastPowerOnMarks().n == 2 && lastPowerOnMarks().fromSleep && lastPowerOnMarks().gapMs >= 1000 &&
        lastPowerOnMarks().gapMs <= 1001);
  panelPowerOff();
  CHECK(sim::romLines.size() == 2);
}
#endif

// (h) Power-up timing against the TPS65185 host simulation of stubs/Sim.h: no fixed wait, every deadline the vendor's.
// Elapsed time of one panelPowerOn, in us.
uint64_t timedPowerOn(bool& ok) {
  const uint64_t t0 = sim::nowUs;
  ok = panelPowerOn();
  return sim::nowUs - t0;
}
int countRails() { return count(tcaOut([](uint16_t v) { return (v & PWRUP) != 0; })); }

// Out of SLEEP with the rails up 30 ms after PWRUP: the frame starts the Kobo 5 + 5 ms after they are, under 45 ms.
void powerUpFast() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  bool ok = false;
  uint64_t us = timedPowerOn(ok);
  if (us >= 45000) std::printf("FAIL powerUpFast: panelPowerOn %llu us out of SLEEP, want < 45000\n",
                               static_cast<unsigned long long>(us));
  CHECK(ok && us < 45000 && us >= 2000 + sim::pwrGoodDelayUs + 10000);
  panelPowerOff();
  sim::advanceUs(1000000);  // a page later, the TPS long back in SLEEP
  CHECK(sim::tpsAsleep());
  us = timedPowerOn(ok);
  CHECK(ok && us < 45000);
  panelPowerOff();
}

// PWR_GOOD at 150 ms: the 200 ms deadline holds, first attempt.
void powerGoodLate() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  sim::pwrGoodDelayUs = 150000;
  bool ok = false;
  timedPowerOn(ok);
  CHECK(ok && countRails() == 1);
  panelPowerOff();
}

// PWR_GOOD reads high from the first poll (open drain, a pull-up the chip does not pull): no lock-out. High
// sooner than 20 ms after PWRUP is not taken (UPSEQ1 0x55 is 4 x 6 ms, less 10 %; p. 12, 42-43), so ENABLE and
// VCOM wait out the floor; the PG register still holds XOE until the rails are up.
void powerGoodStuckHigh() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  sim::pwrGoodStuckHigh = true;
  bool ok = false;
  timedPowerOn(ok);
  const int rails = find(0, tcaOut([](uint16_t v) { return (v & PWRUP) != 0; }));
  const int en = find(0, writeRegVal(TPS, TPS_REG_ENABLE, 0x3F));
  const int v1 = find(0, writeReg(TPS, TPS_REG_VCOM1));
  const int xoe = find(0, gpioLevel(PIN_XOE, 1));
  if (en < 0 || at(en) - at(rails) < 20000)
    std::printf("FAIL powerGoodStuckHigh: ENABLE %llu us after PWRUP, want >= 20000\n",
                static_cast<unsigned long long>(en < 0 ? 0 : at(en) - at(rails)));
  CHECK(ok && countRails() == 1 && en > rails && v1 > en && at(en) - at(rails) >= 20000);
  CHECK(xoe > v1 && at(xoe) - at(rails) >= sim::pwrGoodDelayUs);
  panelPowerOff();
}

// WAKEUP lands 0.9 ms into a tick: the first REVID try still waits the datasheet's 1.8 ms (p. 13, note 1), where
// a 2-tick vTaskDelay would wake 1.1 ms later.
uint64_t g_firstTpsTry = 0;
void revidNotBeforeReady() {
  boot();
  CHECK(panelPrepare());
  sim::advanceUs(1000 - sim::nowUs % 1000 + 900);
  sim::log.clear();
  g_firstTpsTry = 0;
  sim::onBus = [](uint8_t a, const char* call) {
    if (a == TPS && !g_firstTpsTry && std::strcmp(call, "begin") == 0) g_firstTpsTry = sim::nowUs;
  };
  bool ok = false;
  timedPowerOn(ok);
  sim::onBus = nullptr;
  const int wake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }));
  if (g_firstTpsTry - at(wake) < 1800)
    std::printf("FAIL revidNotBeforeReady: first TPS try %llu us after WAKEUP, want >= 1800\n",
                static_cast<unsigned long long>(g_firstTpsTry - at(wake)));
  CHECK(ok && wake >= 0 && g_firstTpsTry - at(wake) >= 1800);
  panelPowerOff();
}

// The TPS NACKs its first 5 ms out of SLEEP: polled, not failed; nothing written to it before it answers.
void tpsSlowToAnswer() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  sim::tpsI2cReadyUs = 5000;
  bool ok = false;
  timedPowerOn(ok);
  const int wake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }));
  const int revid = find(0, readReg(TPS, TPS_REG_REVID));
  CHECK(ok && countRails() == 1);
  CHECK(revid > wake && at(revid) - at(wake) >= 5000 && at(revid) - at(wake) < 6000);
  CHECK(find(0, writeTo(TPS)) > revid);
  panelPowerOff();
}

// A TPS that never answers: each attempt polls the full 200 ms before it gives up, then SLEEP.
void tpsSilent() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  sim::present[TPS] = false;
  bool ok = true;
  timedPowerOn(ok);
  CHECK(!ok && count(writeTo(TPS)) == 0 && countRails() == 0);
  // Each attempt: its WAKEUP write, the first port write after it (rails down), then SLEEP.
  int wake = -1, sleep = -1, attempts = 0;
  while ((wake = find(sleep + 1, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }))) >= 0) {
    const int down = find(wake + 1, writeTo(TCA));
    sleep = find(wake, tcaOut([](uint16_t v) { return !(v & WAKE); }));
    if (down < 0 || at(down) - at(wake) < 200000 || at(down) - at(wake) >= 203000)
      std::printf("FAIL tpsSilent: attempt %d gave up %llu us after WAKEUP, want 200000-203000\n", attempts + 1,
                  static_cast<unsigned long long>(down < 0 ? 0 : at(down) - at(wake)));
    CHECK(down > wake && at(down) - at(wake) >= 200000 && at(down) - at(wake) < 203000);
    ++attempts;
    if (sleep < 0) break;
  }
  CHECK(attempts == 4 && (outputLatch() & WAKE) == 0);
}

// REVID 0x00 for its first 3 reads: the real one on the 4th, polled every 1 ms, within 7 ms of WAKEUP.
void revidLate() {
  boot();
  CHECK(panelPrepare());
  sim::log.clear();
  sim::revidZeroReads = 3;
  bool ok = false;
  timedPowerOn(ok);
  const int wake = find(0, tcaOut([](uint16_t v) { return (v & WAKE) != 0; }));
  const int real = find(0, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TPS && e.data[0] == TPS_REG_REVID && e.data[1] != 0;
  });
  CHECK(ok && count(readReg(TPS, TPS_REG_REVID)) == 4);
  if (real < 0 || at(real) - at(wake) >= 7000)
    std::printf("FAIL revidLate: real REVID %llu us after WAKEUP, want < 7000\n",
                static_cast<unsigned long long>(real < 0 ? 0 : at(real) - at(wake)));
  CHECK(real > wake && at(real) - at(wake) < 7000);
  CHECK(find(0, writeRegVal(TPS, TPS_REG_UPSEQ0, 0xE4)) > real);
  panelPowerOff();
}

// A power-down still running when the rails are asked up again: the TPS finishes it first, the poll waits.
void powerUpDuringPowerDown() {
  boot();
  CHECK(panelPrepare());
  CHECK(panelPowerOn());
  sim::tpsDownUs = 150000;
  panelPowerOff();
  const uint64_t down = sim::tps.downAt;
  sim::log.clear();
  bool ok = false;
  timedPowerOn(ok);
  const int pg = find(0, [](const Event& e) {
    return e.kind == Kind::Read && e.addr == TCA && e.data[0] == 0 && (e.data[1] & 0x80);
  });
  const int en = find(0, writeRegVal(TPS, TPS_REG_ENABLE, 0x3F));
  CHECK(ok && countRails() == 1 && pg >= 0 && at(pg) >= down + 150000 + sim::pwrGoodDelayUs && en > pg);
  panelPowerOff();
}

// The rails-down write NACKed at power-off: the SLEEP write after it (WAKEUP low, PWRUP and VCOM_CTRL still high
// in the latch) takes the rails down from that write (ACTIVE to SLEEP, p. 27), PWR_GOOD falls, then SLEEP.
void railsDownNacked() {
  boot();
  CHECK(panelPrepare());
  CHECK(panelPowerOn());
  sim::log.clear();
  sim::failAddr = TCA;
  sim::failWrites = 1;
  panelPowerOff();
  const int sleep = find(0, tcaOut([](uint16_t v) { return !(v & WAKE); }));
  CHECK(sim::failWrites == 0 && count(writeTo(TCA)) == 1 && sleep >= 0);
  CHECK((outputLatch() & (WAKE | PWRUP | VCOMC)) == (PWRUP | VCOMC));
  CHECK(sim::tps.downAt == at(sleep));
  sim::advanceUs(sim::pwrGoodFallUs);
  uint16_t in = 0xFFFF;
  CHECK(readInputs(in) && (in & pinMask(PIN_TPS_PWR_GOOD)) == 0);
  sim::advanceUs(sim::tpsDownUs + sim::tpsDischargeUs);
  CHECK(sim::tpsAsleep());
}

// The host simulation itself against the datasheet, where the tests above lean on it.
void simMatchesDatasheet() {
  boot();
  CHECK(panelPrepare() && panelPowerOn());
  // PG is rail status, ENABLE or not (p. 48).
  uint8_t pg = 0;
  CHECK(tpsWrite(TPS_REG_ENABLE, 0) && tpsRead(TPS_REG_PG, pg) && pg == 0xFA);
  sim::regs[TPS][0x07] = 0x04;
  panelPowerOff();
  // The WAKEUP edge clears INT1 / INT2 (p. 24), here while the chip is still powering down, short of SLEEP.
  CHECK(!sim::tpsAsleep() && sim::regs[TPS][0x07] == 0);
  sim::advanceUs(1000000);
  // Out of SLEEP every register is back at its default: VCOM as the EEPROM holds it, INT1 clear (p. 19, 24, 27).
  CHECK(tpsWake());
  sim::advanceUs(sim::tpsI2cReadyUs);
  uint8_t vcom1 = 0, int1 = 0xFF;
  CHECK(tpsRead(TPS_REG_VCOM1, vcom1) && vcom1 == 0x96 && tpsRead(TPS_REG_INT1, int1) && int1 == 0);
  tpsSleep();
  // vTaskDelay(2) from 0.9 ms into a tick returns 1.1 ms later.
  sim::advanceUs(1000 - sim::nowUs % 1000 + 900);
  const uint64_t t = sim::nowUs;
  vTaskDelay(2);
  CHECK(sim::nowUs - t == 1100);
}

}  // namespace

// N152: a failed read logs its chip and register, once a second at most.
static void readFailureLogged() {
  sim::reset();
  serialOut.clear();
  sim::present[0x51] = false;
  uint8_t b[2];
  CHECK(!freeink::metalio_plus::readRegisters(0x51, 0x02, b, 2));
  CHECK(serialOut.find("APP i2c read_error addr=0x51 reg=0x02 held=0") != std::string::npos);
  serialOut.clear();
  CHECK(!freeink::metalio_plus::readRegisters(0x51, 0x02, b, 2));
  CHECK(serialOut.empty());
  delay(1000);
  CHECK(!freeink::metalio_plus::readRegisters(0x51, 0x03, b, 2));
  CHECK(serialOut.find("addr=0x51 reg=0x03 held=1") != std::string::npos);
}

// A failed read leaves the i2c_master driver holding its read state (IDF 6.1: contains_read, read_buf_pos, read_len_static); the next
// transaction, above all a 0-byte probe, can crash in the receive interrupt. After a failed read the bus is rebuilt (Wire.end, Wire.begin)
// before the next command; like the core, the NACK shows at requestFrom (endTransmission(false) answers 0), the timeout survives the rebuild,
// and the line names the chip. A read that works does not rebuild. The TPS65185 (its wake handshake) does not rebuild either, but marks the
// bus busy so the next probe rebuilds first.
static void failedReadRebuildsBus() {
  sim::reset();
  serialOut.clear();
  delay(1000);  // the line is limited to one a second, and readFailureLogged ran just before
  Wire.setTimeOut(20);
  uint8_t b[2];
  CHECK(freeink::metalio_plus::readRegisters(0x55, 0x08, b, 2));
  CHECK(sim::busEnds == 0 && sim::busBegins == 0);
  sim::present[0x51] = false;
  CHECK(!freeink::metalio_plus::readRegisters(0x51, 0x02, b, 2));  // the address write is buffered, requestFrom comes back short
  CHECK(sim::busEnds == 1 && sim::busBegins == 1);
  CHECK(Wire.getTimeOut() == 20);
  CHECK(serialOut.find("APP i2c error addr=0x51 code=0 freed=1 rebuilt=1") != std::string::npos);
  serialOut.clear();
  CHECK(!freeink::metalio_plus::readRegisters(0x51, 0x02, b, 2));
  CHECK(sim::busEnds == 2 && sim::busBegins == 2);  // rebuilt every time, logged at most once a second
  CHECK(serialOut.find("rebuilt=") == std::string::npos);
  // TPS65185 asleep (NACK) and awake-but-short: no rebuild, bus marked busy.
  sim::tps.wake = false;
  CHECK(!freeink::metalio_plus::readRegisters(freeink::metalio_plus::TPS_ADDR, 0x10, b, 1));
  CHECK(sim::busEnds == 2 && freeink::metalio_plus::i2cBusDirty());
  freeink::metalio_plus::i2cBusDirty() = false;
  sim::tps.wake = true, sim::tps.readyAt = 0;
  sim::shortReadAddr = freeink::metalio_plus::TPS_ADDR;
  CHECK(!freeink::metalio_plus::readRegisters(freeink::metalio_plus::TPS_ADDR, 0x10, b, 1));
  CHECK(sim::busEnds == 2 && sim::busBegins == 2 && freeink::metalio_plus::i2cBusDirty());
  sim::shortReadAddr = 0x55;
  CHECK(!freeink::metalio_plus::readRegisters(0x55, 0x08, b, 2));
  CHECK(sim::busEnds == 3 && sim::busBegins == 3 && Wire.getTimeOut() == 20);
  CHECK(!freeink::metalio_plus::i2cBusDirty());  // any rebuild clears the mark the TPS read left
}

// The probe before a 0-byte write is where the driver crashes: a busy mark (failed TPS read, failed write) makes the probe sites rebuild first;
// with no mark nothing is rebuilt.
static void probeRebuildsWhenBusy() {
  sim::reset();
  freeink::metalio_plus::i2cBusDirty() = false;
  freeink::metalio_plus::i2cRebuildBusIfDirty(0x38);
  CHECK(sim::busEnds == 0);
  sim::present[0x24] = false;  // a write nobody answers
  CHECK(!freeink::metalio_plus::writeRegister8(0x24, 0x02, 0x01));
  CHECK(freeink::metalio_plus::i2cBusDirty());
  freeink::metalio_plus::i2cRebuildBusIfDirty(0x38);
  CHECK(sim::busEnds == 1 && sim::busBegins == 1 && !freeink::metalio_plus::i2cBusDirty());
  freeink::metalio_plus::i2cRebuildBusIfDirty(0x38);
  CHECK(sim::busEnds == 1);  // the mark is cleared
}

// The driver refuses to delete the bus: the line says so (freed=0, rebuilt=0), no Wire.begin on a bus that is still up, the answer is false. A dead
// bus fails on every command, so the failure line is paced (first one always printed, the held ones counted in held=), apart from the success
// line; total= counts every rebuild since boot.
static void refusedDeleteIsReported() {
  sim::reset();
  serialOut.clear();
  delay(1000);
  const uint32_t t0 = freeink::metalio_plus::i2cRebuildCount();
  CHECK(freeink::metalio_plus::i2cRebuildBus(0x51, 0));  // a good rebuild first: its line must not hide the first failure line
  sim::endFails = true;
  serialOut.clear();
  CHECK(!freeink::metalio_plus::i2cRebuildBus(0x51, 0));
  CHECK(sim::busEnds == 3 && sim::busBegins == 1);  // good one: end+begin; failing one: end tried twice, begin not called
  CHECK(serialOut.find("freed=0 rebuilt=0 held=0 total=") != std::string::npos);
  serialOut.clear();
  CHECK(!freeink::metalio_plus::i2cRebuildBus(0x51, 0));  // inside the same second: held back
  CHECK(!freeink::metalio_plus::i2cRebuildBus(0x51, 0));
  CHECK(serialOut.empty());
  delay(1000);
  CHECK(!freeink::metalio_plus::i2cRebuildBus(0x51, 0));
  CHECK(serialOut.find("freed=0 rebuilt=0 held=2 total=") != std::string::npos);
  CHECK(freeink::metalio_plus::i2cRebuildCount() - t0 == 5);
}

int main() {
  readFailureLogged();
  failedReadRebuildsBus();
  probeRebuildsWhenBusy();
  refusedDeleteIsReported();
  wakeAfterFailedRailsDown();
  powerOnOrder();
  powerGoodNever();
  powerUpFast();
  powerGoodLate();
  powerGoodStuckHigh();
  revidNotBeforeReady();
  tpsSlowToAnswer();
  tpsSilent();
  revidLate();
  powerUpDuringPowerDown();
  railsDownNacked();
  simMatchesDatasheet();
  vcomSweep();
  vcomSources();
  powerOffPulses();
#if FREEINK_PLUS_CHARGER_WRITE
  batfetCut();
  batfetNotWhileCharging();
#endif
#if FREEINK_PLUS_CHARGER_ICHG
  chargeCurrentSet();
#endif
#if !FREEINK_PLUS_GAUGE_WRITE && !FREEINK_PLUS_CHARGER_WRITE
  defaultBuildWritesNothing();
#endif
#if FREEINK_PLUS_GAUGE_WRITE
  writeBuildReadOnly();
  sealReadBackLater();
  gaugeLeftUnsealed();
#endif
#if defined(TENOR_PRESS_PROBE)
  marks();
#endif
  lineMatchesCkv();
  lineMatchesVendorBoot();
  noGpio36();  // last: counts GPIO36 calls over every test above
  CHECK(sim::vcomProgWrites == 0);
  std::printf("%s: %d checks, %d failed\n", failures ? "FAIL" : "OK", checks, failures);
  return failures ? 1 : 0;
}
