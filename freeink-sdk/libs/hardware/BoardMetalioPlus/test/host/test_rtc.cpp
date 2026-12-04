// Host test of the Metalio Plus PCF8563 (0x51) through the real Rtc driver, on the recording bus of stubs/Sim.h:
// the board profile, the BCD read, the VL and STOP flags, the shared bus lock, and which registers are written.
#include <Wire.h>
using TwoWire = WireSim;
#include "../../../Rtc/src/Rtc.cpp"

#include <cstdio>
#include <thread>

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
constexpr uint8_t RTC = 0x51;

// The lock is recursive, so only another thread can tell whether someone holds it.
bool lockHeld() {
  bool taken = false;
  std::thread probe([&] {
    taken = freeink::metalio_plus::i2cLock().try_lock();
    if (taken) freeink::metalio_plus::i2cLock().unlock();
  });
  probe.join();
  return !taken;
}

int rtcCalls = 0, rtcBegins = 0, unlockedCalls = 0, waits = 0, lockedWaits = 0;
void watchBus(const uint8_t addr, const char* call) {
  if (addr != RTC) return;
  ++rtcCalls;
  if (!std::strcmp(call, "begin")) ++rtcBegins;
  if (!lockHeld()) {
    ++unlockedCalls;
    std::printf("  0x51 %s without the bus lock\n", call);
  }
}
void watchWait() {
  ++waits;
  if (lockHeld()) ++lockedWaits;
}

void reset() {
  sim::reset();
  sim::present[RTC] = true;
  rtcCalls = rtcBegins = unlockedCalls = waits = lockedWaits = 0;
  // Power-on Control_status_1 (TESTC set), then 2026-09-21 00:30:00 UTC, Monday, century bit clear.
  sim::regs[RTC][0x00] = 0x08;
  const uint8_t time[] = {0x00, 0x30, 0x00, 0x21, 0x01, 0x09, 0x26};
  for (size_t i = 0; i < sizeof(time); ++i) sim::regs[RTC][0x02 + i] = time[i];
}

int writesTo(uint8_t addr) {
  int n = 0;
  for (const Event& e : sim::log) n += e.kind == Kind::Write && e.addr == addr;
  return n;
}
void printWrites(uint8_t addr) {
  for (const Event& e : sim::log)
    if (e.kind == Kind::Write && e.addr == addr) std::printf("  0x%02X reg 0x%02X, %zu bytes\n", addr, e.data[0], e.data.size() - 1);
}

// E: the board profile names the PCF8563 on the shared bus.
void profile() {
  const auto& s = BoardConfig::METALIO_PLUS.sensors;
  std::printf("E: sda=%d scl=%d hz=%u addr=0x%02X bus=%u type=%d\n", s.i2cSda, s.i2cScl, static_cast<unsigned>(s.i2cHz),
              s.rtcAddr, s.i2cBus, static_cast<int>(s.rtcType));
  CHECK(s.i2cSda == 0 && s.i2cScl == 1 && s.i2cHz == 100000);
  CHECK(s.rtcAddr == RTC && s.i2cBus == 0 && s.rtcType == BoardConfig::RtcType::Pcf8563);
  // xteink-pokemon: the SC7A20H accelerometer shares the bus at 0x19 (tilt page turn, auto-rotate).
  CHECK(s.tempHumidityAddr == 0 && s.imuAddr == 0x19 && s.imuType == BoardConfig::ImuType::Sc7a20h);
}

// F: the driver comes up and decodes the BCD time. I: reading writes nothing; set() writes the time once.
void readsAndWrites() {
  reset();
  Rtc rtc;
  CHECK(rtc.begin());
  Rtc::DateTime dt;
  CHECK(rtc.now(dt));
  std::printf("F: %04u-%02u-%02u %02u:%02u:%02u wd=%u\n", dt.year, dt.month, dt.day, dt.hour, dt.minute, dt.second,
              dt.weekday);
  CHECK(dt.year == 2026 && dt.month == 9 && dt.day == 21 && dt.hour == 0 && dt.minute == 30 && dt.second == 0);
  CHECK(dt.weekday == 1);
  printWrites(RTC);
  CHECK(writesTo(RTC) == 0);

  CHECK(rtc.set({2026, 10, 31, 5, 6, 7, 6}));
  printWrites(RTC);
  CHECK(writesTo(RTC) == 1);
  for (const Event& e : sim::log)
    if (e.kind == Kind::Write && e.addr == RTC) {
      const std::vector<uint8_t> want{0x02, 0x07, 0x06, 0x05, 0x31, 0x06, 0x10, 0x26};
      CHECK(e.data == want);
    }
}

// G: VL (seconds bit 7) means the oscillator stopped at some point: no time.
void voltageLow() {
  reset();
  sim::regs[RTC][0x02] = 0x80;
  Rtc rtc;
  CHECK(rtc.begin());
  Rtc::DateTime dt;
  CHECK(!rtc.now(dt));
}

// S: STOP (Control_status_1 bit 5) freezes the calendar while VL stays clear: no time either. now() never writes it;
// set() clears STOP after the time (N216), keeping TESTC, so the clock runs again and now() answers.
void stopped() {
  reset();
  sim::regs[RTC][0x00] = 0x28;
  Rtc rtc;
  CHECK(rtc.begin());
  Rtc::DateTime dt;
  CHECK(!rtc.now(dt));
  CHECK(writesTo(RTC) == 0);
  CHECK(rtc.set({2026, 11, 21, 13, 30, 0, 6}));
  CHECK(sim::regs[RTC][0x00] == 0x08);
  CHECK(writesTo(RTC) == 2);
  CHECK(rtc.now(dt) && dt.year == 2026 && dt.month == 11 && dt.day == 21 && dt.hour == 13 && dt.minute == 30);
}

// N311: set() answers true only when the clock runs on the time just written. When the STOP clear after the time write fails, the time
// registers hold the new time but STOP stays set and now() refuses it, so false is right; callers retry (the reader's clock code tries 3 times) and the second
// set() finishes the job: it rewrites the time and clears STOP.
int stopClearCalls = 0;
void failStopClearOnce(const uint8_t addr, const char* call) {
  if (addr == RTC && !std::strcmp(call, "begin") && ++stopClearCalls == 3) sim::failAddr = RTC, sim::failWrites = 1;  // 1 time write, 2 read, 3 STOP clear
}
void stopClearFails() {
  reset();
  sim::regs[RTC][0x00] = 0x28;
  Rtc rtc;
  CHECK(rtc.begin());
  stopClearCalls = 0;
  sim::onBus = failStopClearOnce;
  const Rtc::DateTime dt{2026, 11, 21, 13, 30, 0, 6};
  CHECK(!rtc.set(dt));
  CHECK((sim::regs[RTC][0x00] & 0x20) != 0);  // STOP still set: the clock is frozen
  Rtc::DateTime out;
  CHECK(!rtc.now(out));
  CHECK(rtc.set(dt));  // the retry
  CHECK(sim::regs[RTC][0x00] == 0x08);
  CHECK(rtc.now(out) && out.year == 2026 && out.month == 11 && out.day == 21 && out.hour == 13 && out.minute == 30);
}

// H: every bus call to 0x51 runs under the shared lock (the expander, touch and gauge use the same bus).
void underTheLock() {
  reset();
  sim::onBus = watchBus;
  Rtc rtc;
  CHECK(rtc.begin());
  Rtc::DateTime dt;
  CHECK(rtc.now(dt));
  CHECK(rtc.set(dt));
  std::printf("H: %d calls to 0x51, %d without the lock\n", rtcCalls, unlockedCalls);
  CHECK(rtcCalls > 0);
  CHECK(unlockedCalls == 0);
}

// B: a read without an error is not a correct read. The Vy unit at 390 kHz (19/11): 08 40 53 21 50 7f 50 51 26 came back with no error and decoded to day 45 of
// month 11, year 2026. Bytes that are no BCD or no calendar time are refused (one log line a second), a valid time still passes, the time of the same
// unit read at 100 kHz decodes right.
void bcdFrames() {
  using freeink::metalio_plus::I2C_HZ;
  (void)I2C_HZ;
  const uint8_t bad390k[9] = {0x08, 0x40, 0x53, 0x21, 0x50, 0x7f, 0x50, 0x51, 0x26};
  const uint8_t good100k[9] = {0x08, 0x00, 0x36, 0x30, 0x09, 0x19, 0x34, 0x31, 0x26};
  auto set = [](const uint8_t* f) { for (int i = 0; i < 9; ++i) sim::regs[RTC][i] = f[i]; };
  Rtc::DateTime dt;
  reset();
  Rtc rtc;
  set(good100k);
  CHECK(rtc.begin());
  CHECK(rtc.now(dt) && dt.year == 2026 && dt.month == 11 && dt.day == 19 && dt.hour == 9 && dt.minute == 30 && dt.second == 36 && dt.weekday == 4);
  serialOut.clear();
  set(bad390k);
  CHECK(!rtc.now(dt));
  CHECK(serialOut.find("APP rtc bad_bcd raw=5321507f505126 held=0") != std::string::npos);
  serialOut.clear();
  CHECK(!rtc.now(dt));  // inside the same second: held back, counted
  CHECK(serialOut.empty());
  delay(1000);
  CHECK(!rtc.now(dt));
  CHECK(serialOut.find("held=1") != std::string::npos);
  // each field out of its range or not BCD is refused, one at a time, from a good frame
  struct Bad { int idx; uint8_t v; const char* why; };
  const Bad bads[] = {{2, 0x60, "seconds 60"}, {2, 0x5A, "seconds nibble A"}, {3, 0x60, "minutes 60"}, {3, 0x1F, "minutes nibble F"}, {4, 0x24, "hours 24"},
                      {4, 0x2A, "hours nibble A"}, {5, 0x00, "day 0"}, {5, 0x32, "day 32"}, {5, 0x1B, "day nibble B"}, {6, 0x07, "weekday 7"},
                      {7, 0x00, "month 0"}, {7, 0x13, "month 13"}, {7, 0x1A, "month nibble A"}, {8, 0x2A, "year nibble A"}, {8, 0xA0, "year nibble A high"}};
  for (const Bad& b : bads) {
    set(good100k);
    sim::regs[RTC][b.idx] = b.v;
    delay(1000);
    if (rtc.now(dt)) std::printf("  accepted: %s\n", b.why);
    CHECK(!rtc.now(dt));
  }
  // limits that are valid stay valid
  const uint8_t edge[9] = {0x08, 0x00, 0x59, 0x59, 0x23, 0x31, 0x06, 0x12, 0x99};
  set(edge);
  CHECK(rtc.now(dt) && dt.second == 59 && dt.minute == 59 && dt.hour == 23 && dt.day == 31 && dt.weekday == 6 && dt.month == 12 && dt.year == 2099);
  const uint8_t low[9] = {0x08, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01, 0x00};
  set(low);
  CHECK(rtc.now(dt) && dt.second == 0 && dt.day == 1 && dt.weekday == 0 && dt.month == 1 && dt.year == 2000);
}

// J: a chip that does not answer costs three tries, and the waits between them leave the bus to everyone else.
void absent() {
  reset();
  sim::present[RTC] = false;
  sim::onBus = watchBus;
  sim::onWait = watchWait;
  const uint64_t start = sim::nowUs;
  Rtc rtc;
  CHECK(!rtc.begin());
  std::printf("J: %d tries, %d waits, %d under the lock, %llu us\n", rtcBegins, waits, lockedWaits,
              static_cast<unsigned long long>(sim::nowUs - start));
  CHECK(rtcBegins == 3);
  CHECK(waits == 3);
  CHECK(lockedWaits == 0);
  CHECK(sim::nowUs - start <= 35000);
}
}  // namespace

// B: the chip does not answer (after a restart on one unit): the 3 presence attempts each find a rebuilt bus, so no read
// goes out on the state the failed one left; the bus timeout survives the rebuilds.
int readsSeen = 0, endsAtRead[4] = {};
void watchReads(const uint8_t addr, const char* call) {
  if (addr == RTC && !std::strcmp(call, "begin") && readsSeen < 4) endsAtRead[readsSeen++] = sim::busEnds;
}
void absentRebuilds() {
  reset();
  sim::present[RTC] = false;
  readsSeen = 0;
  sim::onBus = watchReads;
  Rtc rtc;
  Wire.setTimeOut(10);
  CHECK(!rtc.begin());
  std::printf("B: reads=%d busEnds=%d ends before each read %d %d %d\n", readsSeen, sim::busEnds, endsAtRead[0], endsAtRead[1], endsAtRead[2]);
  CHECK(readsSeen == 3);
  CHECK(endsAtRead[0] == 0 && endsAtRead[1] == 1 && endsAtRead[2] == 2);
  CHECK(sim::busEnds == 3);  // and one after the last, for whoever uses the bus next
  CHECK(Wire.getTimeOut() == 10);
}

int main() {
  profile();
  absentRebuilds();
  readsAndWrites();
  voltageLow();
  stopped();
  stopClearFails();
  underTheLock();
  bcdFrames();
  absent();
  std::printf("test_rtc: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
