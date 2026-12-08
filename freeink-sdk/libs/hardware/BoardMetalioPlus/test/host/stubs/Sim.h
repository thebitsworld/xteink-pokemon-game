#pragma once
// Host simulation for BoardMetalioPlus: fake clock in microseconds, one shared
// event log of every I2C transaction and GPIO call, and four bus devices
// (TCA9555 0x20, TPS65185 0x68, BQ27220 0x55, CX25601N 0x6B).
#include <algorithm>
#include <array>
#include <climits>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <vector>

namespace sim {
enum class Kind { Write, Read, Probe, Gpio };
struct Event {
  uint64_t us;
  Kind kind;
  uint8_t addr;               // I2C address, or GPIO number for Kind::Gpio
  std::vector<uint8_t> data;  // write: reg then values; read: reg then values read
  const char* call = "";      // GPIO function name
  int level = -1;
};
struct StopLoop {};

inline uint64_t nowUs = 1000000;
inline std::vector<Event> log;
inline std::array<std::array<uint8_t, 256>, 128> regs{};
inline bool present[128] = {};
inline bool tpsPowerGood = true;  // the TPS rails reach regulation once powered up
// TPS65185 (SLVSAQ8G) timed from the TCA9555 output writes (P0.2 WAKEUP, P0.1 PWRUP); PWR_GOOD is input P0.7,
// open drain with the board's pull-up, so it reads high while the chip does not drive it (SLEEP, waking).
inline uint64_t tpsI2cReadyUs = 1800;      // WAKEUP rising out of SLEEP to the first I2C ACK
inline uint64_t pwrGoodDelayUs = 30000;    // power-up start to PWR_GOOD high
inline uint64_t pwrGoodFallUs = 3000;      // rails down to PWR_GOOD low (STROBE1)
inline uint64_t tpsDownUs = 81000;         // rails down to the end of STROBE1-4 (DWNSEQ1 0xE0, p. 45)
inline uint64_t tpsDischargeUs = 100000;   // then the discharge, after which WAKEUP low means SLEEP (p. 13, 21)
inline bool pwrGoodStuckHigh = false;      // the pin reads high whatever the chip does
// What the TPS registers read out of SLEEP (p. 19, 27): REVID, the EEPROM VCOM, the rest at reset.
inline std::array<uint8_t, 256> tpsReset{};
inline uint8_t int1AtFailedUp = 0;         // INT1 bits raised at each PWRUP rise whose rails never come good
struct TpsState {
  bool wake = false, up = false;  // pin levels
  uint64_t sleepAt = 0;           // WAKEUP fell
  uint64_t readyAt = 0;           // first ACK after the last wake from SLEEP
  uint64_t upStart = 0;           // power-up start: PWRUP rise, or the end of a power-down still running then
  uint64_t downAt = 0;            // rails commanded down (PWRUP low, or WAKEUP low with PWRUP high)
  bool goodAtDown = false;        // PWR_GOOD was high when they were
};
inline TpsState tps;
// Long waits (>= 1 s) left before vTaskDelay throws StopLoop; -1 = never.
inline int longWaitsLeft = -1;
inline void (*onLongWait)(int pass) = nullptr;
inline int longWaitCount = 0;
// Invariants checked on every event, across every test.
inline int vcomProgWrites = 0, gpio36Touches = 0;
// The next `failWrites` register writes to `failAddr` are NACKed and not applied.
inline uint8_t failAddr = 0;
inline int failWrites = 0;
// Writes to register `dropReg` of `dropAddr` are ACKed but not applied (a chip that ignores the value).
inline uint8_t dropAddr = 0xFF;
inline int dropReg = -1;
// The gauge takes the unseal keys but drops SEAL (0x0030), so it stays unsealed.
inline bool gaugeIgnoresSeal = false;
// The TPS65185 answers REVID 0x00 for this many reads before its real value (not ready yet).
inline int revidZeroReads = 0;
// The gauge reads OperationStatus 0xFF00 for 100 ms after SEAL (0x0030), as if still busy.
inline bool gaugeBusyAfterSeal = false;
inline uint64_t gaugeSealedAtUs = 0;
// Called at every beginTransmission ("begin"), endTransmission ("end") and requestFrom ("read"), and at every
// wait, so a test can look at the bus lock at that moment.
inline void (*onBus)(uint8_t addr, const char* call) = nullptr;
inline void (*onWait)() = nullptr;
// Wire.end() and Wire.begin() calls (the driver rebuild after a failed read), and the timeout the bus holds.
inline int busEnds = 0, busBegins = 0;
inline bool endFails = false;  // the driver refuses to delete the bus: Wire.end() answers false
inline int busTimeOut = 50;
// A chip that takes the address write but answers the read short (the failure the core really gives: the write is buffered).
inline uint8_t shortReadAddr = 0xFF;
inline std::vector<uint32_t> beginHz;     // frequency of every Wire.begin
inline std::vector<uint32_t> setClockHz;  // frequency of every Wire.setClock

inline void reset() {
  busEnds = busBegins = 0;
  endFails = false;
  busTimeOut = 50;
  shortReadAddr = 0xFF;
  beginHz.clear();
  setClockHz.clear();
  log.clear();
  regs = {};
  for (bool& p : present) p = false;
  present[0x20] = present[0x68] = present[0x55] = present[0x6B] = true;
  tpsPowerGood = true;
  tpsI2cReadyUs = 1800;
  pwrGoodDelayUs = 30000;
  pwrGoodFallUs = 3000;
  tpsDownUs = 81000;
  tpsDischargeUs = 100000;
  pwrGoodStuckHigh = false;
  tpsReset = {};
  int1AtFailedUp = 0;
  tps = {};
  longWaitsLeft = -1;
  onLongWait = nullptr;
  longWaitCount = 0;
  failWrites = 0;
  dropAddr = 0xFF;
  dropReg = -1;
  gaugeIgnoresSeal = false;
  revidZeroReads = 0;
  gaugeBusyAfterSeal = false;
  gaugeSealedAtUs = 0;
  onBus = nullptr;
  onWait = nullptr;
}

inline void advanceUs(uint64_t us) {
  if (onWait) onWait();
  nowUs += us;
}

inline void gpio(const char* call, int pin, int level = -1) {
  if (pin == 36) ++gpio36Touches;
  log.push_back({nowUs, Kind::Gpio, static_cast<uint8_t>(pin), {}, call, level});
}

inline bool tpsAsleep() { return !tps.wake && nowUs >= std::max(tps.sleepAt, tps.downAt + tpsDownUs + tpsDischargeUs); }
// The chip answers I2C, and drives PWR_GOOD.
inline bool tpsAwake() { return tps.wake ? nowUs >= tps.readyAt : !tpsAsleep(); }
inline bool tpsRailsGood() {
  return tps.wake && tps.up && tpsPowerGood && nowUs >= tps.upStart + pwrGoodDelayUs;
}
inline bool tpsPowerGoodPin() {
  return pwrGoodStuckHigh || !tpsAwake() || tpsRailsGood() || (tps.goodAtDown && nowUs < tps.downAt + pwrGoodFallUs);
}
// A write to the TCA9555 output port 0.
inline void tpsPins(uint8_t port0) {
  const bool wake = port0 & 0x04, up = port0 & 0x02;
  const bool wasOn = tps.wake && tps.up, isOn = wake && up;
  if (wake && !tps.wake && tpsAsleep()) {
    tps.readyAt = nowUs + tpsI2cReadyUs;
    regs[0x68] = tpsReset;  // out of SLEEP every register is back at its default
  }
  if (wake != tps.wake) regs[0x68][0x07] = regs[0x68][0x08] = 0;  // a WAKEUP edge clears INT1 / INT2 (p. 24)
  if (!wake && tps.wake) tps.sleepAt = nowUs;
  if (wasOn && !isOn) {
    tps.goodAtDown = tpsRailsGood();
    tps.downAt = nowUs;
  }
  // PWRUP rising while STROBE1-4 still run: the chip finishes the power-down first (p. 19).
  if (isOn && !wasOn) {
    tps.upStart = std::max(nowUs, tps.downAt ? tps.downAt + tpsDownUs : 0);
    if (!tpsPowerGood) regs[0x68][0x07] |= int1AtFailedUp;
  }
  tps.wake = wake;
  tps.up = up;
}

// Value a device returns for one register, given what was written.
inline uint8_t readReg(uint8_t addr, uint8_t reg) {
  if (addr == 0x20 && reg == 0) {  // input port 0: P0.7 PWR_GOOD
    return static_cast<uint8_t>((regs[0x20][0] & 0x7F) | (tpsPowerGoodPin() ? 0x80 : 0));
  }
  if (addr == 0x55 && (reg == 0x3A || reg == 0x3B) && gaugeBusyAfterSeal && gaugeSealedAtUs &&
      nowUs - gaugeSealedAtUs < 100000)
    return reg == 0x3A ? 0x00 : 0xFF;
  if (addr == 0x68 && reg == 0x10 && revidZeroReads > 0) {
    --revidZeroReads;
    return 0x00;
  }
  if (addr == 0x68 && reg == 0x0F) return tpsRailsGood() ? 0xFA : 0x00;  // rail status, whatever ENABLE says (p. 48)
  if (addr == 0x68 && (reg == 0x07 || reg == 0x08)) {  // INT1, INT2: reading clears them (p. 24)
    const uint8_t v = regs[0x68][reg];
    regs[0x68][reg] = 0;
    return v;
  }
  return regs[addr][reg];
}

inline void applyWrite(uint8_t addr, const std::vector<uint8_t>& tx) {
  if (addr == 0x68)
    for (size_t i = 1; i < tx.size(); ++i)
      if (static_cast<uint8_t>(tx[0] + i - 1) == 0x04 && (tx[i] & 0x40)) ++vcomProgWrites;
  if (addr == 0x20 && tx[0] == 2 && tx.size() > 1) tpsPins(tx[1]);
  for (size_t i = 1; i < tx.size(); ++i) regs[addr][static_cast<uint8_t>(tx[0] + i - 1)] = tx[i];
  if (addr == 0x55 && tx.size() == 3 && tx[0] == 0x00) {  // Control(): OperationStatus SEC follows the keys
    const uint16_t sub = static_cast<uint16_t>(tx[1] | (tx[2] << 8));
    uint8_t& status = regs[0x55][0x3A];
    if (sub == 0x3672) status = static_cast<uint8_t>((status & ~0x06) | 0x04);  // SEC = 2, unsealed
    if (sub == 0x0030 && !gaugeIgnoresSeal) status = static_cast<uint8_t>(status | 0x06);  // SEC = 3, sealed
    if (sub == 0x0030) gaugeSealedAtUs = nowUs;
  }
}
}  // namespace sim

struct WireSim {
  uint8_t address = 0, pointer = 0;
  std::vector<uint8_t> tx, rx;
  size_t offset = 0;
  bool begin(int, int, uint32_t hz) { ++sim::busBegins; sim::beginHz.push_back(hz); return true; }
  bool setClock(uint32_t hz) { sim::setClockHz.push_back(hz); return true; }
  bool end() { ++sim::busEnds; if (sim::endFails) return false; sim::busTimeOut = 50; return true; }  // a rebuilt bus starts at the core's default timeout
  void setTimeOut(int v) { sim::busTimeOut = v; }
  uint16_t getTimeOut() { return static_cast<uint16_t>(sim::busTimeOut); }
  void beginTransmission(uint8_t a) {
    address = a;
    tx.clear();
    if (sim::onBus) sim::onBus(a, "begin");
  }
  void write(uint8_t v) { tx.push_back(v); }
  void write(const uint8_t* v, size_t n) { tx.insert(tx.end(), v, v + n); }
  int endTransmission(bool stop = true) {
    if (sim::onBus) sim::onBus(address, "end");
    // Like the core (Wire.cpp:464-466): endTransmission(false) only marks the read pending and always answers 0; the NACK shows at requestFrom.
    if (!stop) {
      if (!tx.empty()) pointer = tx[0];
      return 0;
    }
    if (address >= 128 || !sim::present[address] || (address == 0x68 && !sim::tpsAwake())) return 2;
    if (tx.empty()) {
      sim::log.push_back({sim::nowUs, sim::Kind::Probe, address, {}});
      return 0;
    }
    pointer = tx[0];
    if (stop && tx.size() > 1 && address == sim::failAddr && sim::failWrites > 0) {
      --sim::failWrites;
      return 4;
    }
    if (stop) {
      if (!(address == sim::dropAddr && tx[0] == sim::dropReg)) sim::applyWrite(address, tx);
      sim::log.push_back({sim::nowUs, sim::Kind::Write, address, tx});
    }
    return 0;
  }
  int requestFrom(uint8_t a, uint8_t n, uint8_t) {
    rx.clear();
    offset = 0;
    if (sim::onBus) sim::onBus(a, "read");
    if (a >= 128 || !sim::present[a] || a == sim::shortReadAddr || (a == 0x68 && !sim::tpsAwake())) return 0;
    std::vector<uint8_t> ev{pointer};
    for (unsigned i = 0; i < n; ++i) rx.push_back(sim::readReg(a, static_cast<uint8_t>(pointer + i)));
    ev.insert(ev.end(), rx.begin(), rx.end());
    sim::log.push_back({sim::nowUs, sim::Kind::Read, a, ev});
    return static_cast<int>(rx.size());
  }
  int requestFrom(uint8_t a, uint8_t n) { return requestFrom(a, n, uint8_t{1}); }
  int available() { return static_cast<int>(rx.size() - offset); }
  uint8_t read() { return rx.at(offset++); }
};
inline WireSim Wire;
