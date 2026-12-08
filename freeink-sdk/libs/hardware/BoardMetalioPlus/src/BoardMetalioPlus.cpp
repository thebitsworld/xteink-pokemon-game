#include "BoardMetalioPlus.h"

#include <driver/gpio.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <atomic>
#include <cstdio>

// Panel power follows the vendor board file (epd_board_metalio_eink4_plus.c,
// epd_board_poweron_once / epd_board_poweroff); the battery guard follows its
// charger task (boards/common/power/cx25601n.cc).

namespace freeink {
namespace metalio_plus {
namespace {
constexpr const char* TAG = "metalio_plus";

// 8-bit bus D0..D7 = GPIO8..15 (the S31's LCD_DATA0..7 IOMUX pads).
constexpr int8_t PIN_XCL = 16;
constexpr int8_t PIN_XLE = 17;
constexpr int8_t PIN_XOE = 18;
constexpr int8_t PIN_MODE = 19;  // V1.4 boards; V1.2 used GPIO36, which is not driven here
constexpr int8_t PIN_XSTL = 4;   // V1.3 / V1.4 boards
constexpr int8_t PIN_SPV = 35;
constexpr int8_t PIN_BORDER = 37;
constexpr int8_t PIN_CKV = 40;

constexpr uint8_t TPS_REG_ENABLE = 0x01;
constexpr uint8_t TPS_REG_INT1 = 0x07;
constexpr uint8_t TPS_REG_INT2 = 0x08;
constexpr uint8_t TPS_REG_UPSEQ0 = 0x09;
constexpr uint8_t TPS_REG_UPSEQ1 = 0x0A;
constexpr uint8_t TPS_REG_PG = 0x0F;
constexpr uint8_t TPS_REG_REVID = 0x10;
constexpr uint8_t BQ27220_ADDR = 0x55;
constexpr uint8_t BQ27220_VOLTAGE = 0x08;
constexpr uint8_t BQ27220_CURRENT = 0x0C;

uint16_t g_vcomMv = 0;
uint16_t g_vcomStoredKey = 0;  // the calibration key as read, even when chooseVcom ignores it (log only)
bool g_vcomStored = false;   // setVcomMv() was called: the calibration key read from NVS
bool g_vcomCommand = false;  // setVcomMvCommand() was called: a measuring build's serial command
// xteink-pokemon: the BLE chip's panel record (setBleChipVcomMv), 0 = none. Written by the boot task that reads the
// chip, read by the render task at each panel power-up: one atomic word.
std::atomic<uint16_t> g_bleChipVcomMv{0};
VcomRegisters g_factoryVcom = {};
bool g_factoryVcomRead = false;
bool g_factoryVcomTried = false;
uint8_t g_revid = 0;
#if FREEINK_PLUS_CHARGER_WRITE
TaskHandle_t g_guardTask = nullptr;
#endif
// When WAKEUP last went low; the TPS65185 needs >= 120 ms in SLEEP before it
// may be woken again (datasheet 8.4).
unsigned long g_tpsSleptAtMs = 0;
bool g_tpsSlept = false;
constexpr unsigned long TPS_SLEEP_MIN_MS = 120;

bool tpsWrite(uint8_t reg, uint8_t value) { return writeRegister8(TPS_ADDR, reg, value); }
bool tpsRead(uint8_t reg, uint8_t& value) { return readRegister8(TPS_ADDR, reg, value); }

// xteink-pokemon: the TPS65185 thermistor (datasheet: TMST1 0x0D bit 7 READ_THERM starts a conversion, bit 5 CONV_END
// says it is done, TMST_VALUE 0x00 holds signed degrees C). Only while the chip is awake (STANDBY or ACTIVE).
std::atomic<int8_t> g_panelTempC{0};
std::atomic<bool> g_panelTempRead{false};
bool readThermistor(int8_t& out) {
  if (!tpsWrite(0x0D, 0x80)) return false;
  for (int i = 0; i < 10; ++i) {
    esp_rom_delay_us(500);
    uint8_t tmst1 = 0;
    if (!tpsRead(0x0D, tmst1)) return false;
    if (tmst1 & 0x20) {
      uint8_t v = 0;
      if (!tpsRead(0x00, v)) return false;
      out = static_cast<int8_t>(v);
      return true;
    }
  }
  return false;
}

// WAKEUP high (PWRUP low) puts the TPS65185 in STANDBY, where its registers
// answer on I2C; WAKEUP low returns it to SLEEP. PWRUP and VCOM_CTRL go low in
// the same write, as the vendor does: a NACKed rails-down write may have left
// them high in the latch.
bool tpsWake() {
  if (g_tpsSlept) {
    const unsigned long asleep = millis() - g_tpsSleptAtMs;
    if (asleep < TPS_SLEEP_MIN_MS) delay(TPS_SLEEP_MIN_MS - asleep);
  }
  const uint16_t wakeLines = pinMask(PIN_TPS_WAKEUP) | pinMask(PIN_TPS_PWRUP) | pinMask(PIN_TPS_VCOM_CTRL);
  if (!setOutputs(wakeLines, pinMask(PIN_TPS_WAKEUP))) return false;
  g_tpsSlept = false;
  return true;
}

void tpsSleep() {
  if (setOutput(PIN_TPS_WAKEUP, false)) {
    g_tpsSlept = true;
    g_tpsSleptAtMs = millis();
  }
}

// The VCOM the TPS65185 holds before this firmware first writes it, read once, on the first power-up whose
// REVID read answered (a TPS still waking reads REVID 0x00, and its VCOM registers then are not to be trusted).
void readFactoryVcomOnce() {
  if (g_factoryVcomTried || g_revid == 0) return;
  g_factoryVcomTried = true;
  g_factoryVcomRead = tpsRead(TPS_REG_VCOM1, g_factoryVcom.vcom1) && tpsRead(TPS_REG_VCOM2, g_factoryVcom.vcom2);
  ESP_LOGI(TAG, "factory VCOM read=%d VCOM1=0x%02X VCOM2=0x%02X (%u mV)", g_factoryVcomRead, g_factoryVcom.vcom1,
           g_factoryVcom.vcom2, vcomMvFrom(g_factoryVcom.vcom1, g_factoryVcom.vcom2));
}

VcomChoice currentVcom() {
  if (g_vcomCommand) return {g_vcomMv, VcomSource::Command};
  const uint16_t bleMv = g_bleChipVcomMv.load(std::memory_order_relaxed);
  return chooseVcom(bleMv != 0, bleMv, g_vcomStored, g_vcomMv, g_factoryVcomRead,
                    vcomMvFrom(g_factoryVcom.vcom1, g_factoryVcom.vcom2));
}

#if defined(TENOR_PRESS_PROBE)
// The [EPDP] marks (BoardMetalioPlus.h PowerOnMarks): the call being timed, when it and its last attempt started.
PowerOnMarks g_marks;
unsigned long g_callUs = 0, g_attemptUs = 0;
bool g_marksUnprinted = false;
#define PLUS_MARK(field) (g_marks.field = static_cast<uint32_t>(micros() - g_attemptUs))
#define PLUS_COUNT(field) (++g_marks.field)

void marksCallStart() {
  PowerOnMarks m;
  m.n = g_marks.n + 1;
  m.fromSleep = !(outputLatch() & pinMask(PIN_TPS_WAKEUP));
  m.gapMs = g_tpsSlept ? static_cast<uint32_t>(millis() - g_tpsSleptAtMs) : 0;
  g_marks = m;
  g_callUs = micros();
}

// Every step of the attempt from zero; the call's own fields stay.
void marksAttemptStart() {
  PowerOnMarks m;
  m.n = g_marks.n;
  m.fromSleep = g_marks.fromSleep;
  m.gapMs = g_marks.gapMs;
  m.tries = static_cast<uint8_t>(g_marks.tries + 1);
  m.int1 = g_marks.int1;
  m.int2 = g_marks.int2;
  g_marks = m;
  g_attemptUs = micros();
}

void marksInterrupts(int16_t int1, int16_t int2) {
  g_marks.int1 = int1;
  g_marks.int2 = int2;
}

void marksCallEnd(bool ok) {
  g_marks.ok = ok;
  g_marks.totalUs = static_cast<uint32_t>(micros() - g_callUs);
  g_marksUnprinted = true;
}

void marksPrint() {
  if (!g_marksUnprinted) return;
  g_marksUnprinted = false;
  const PowerOnMarks& m = g_marks;
  esp_rom_printf(
      "[EPDP] on #%u from=%s gap_ms=%u tries=%u ok=%d wake_us=%u revid_us=%u revid_polls=%u pwrup_us=%u "
      "pwr_good_us=%u pwr_good_polls=%u pg_us=%u pg_polls=%u xoe_us=%u total_us=%u int1=%d int2=%d vcom_mv=%u "
      "vcom_src=%s\r\n",
      static_cast<unsigned>(m.n), m.fromSleep ? "sleep" : "standby", static_cast<unsigned>(m.gapMs), m.tries, m.ok,
      static_cast<unsigned>(m.wakeUs), static_cast<unsigned>(m.revidUs), m.revidPolls, static_cast<unsigned>(m.pwrupUs),
      static_cast<unsigned>(m.pwrGoodUs), m.pwrGoodPolls, static_cast<unsigned>(m.pgUs), m.pgPolls,
      static_cast<unsigned>(m.xoeUs), static_cast<unsigned>(m.totalUs), m.int1, m.int2,
      static_cast<unsigned>(currentVcom().mv), vcomSourceName(currentVcom().source));
}
#else
#define PLUS_MARK(field) ((void)0)
#define PLUS_COUNT(field) ((void)0)
void marksCallStart() {}
void marksAttemptStart() {}
void marksInterrupts(int16_t, int16_t) {}
void marksCallEnd(bool) {}
void marksPrint() {}
#endif

// Blocks until `us` have passed since `from` (micros()): whole ticks asleep, the last 2 ms or less busy, since a
// vTaskDelay(n) may return after only n - 1 ms.
void waitSinceUs(unsigned long from, unsigned long us) {
  for (unsigned long gone; (gone = micros() - from) < us;) {
    if (us - gone > 2000)
      vTaskDelay(1);
    else
      esp_rom_delay_us(us - gone);
  }
}

// PWR_GOOD high sooner than this after PWRUP is not the rails: the default UPSEQ1 0x55 runs four 6 ms strobe delays
// first (datasheet p. 42-43), and the oscillator is within 10 % (p. 12), so 21.6 ms at the earliest.
constexpr unsigned long PWR_GOOD_FLOOR_US = 20000;

// Deadlines count real time, not loop turns or ticks: the vendor's loops
// assume a 100 Hz tick, these libraries run 1000 Hz.
bool waitPowerGood(unsigned long ms) {
  const unsigned long start = micros();
  waitSinceUs(start, PWR_GOOD_FLOOR_US);
  do {
    uint16_t in;
    PLUS_COUNT(pwrGoodPolls);
    if (readInputs(in) && (in & pinMask(PIN_TPS_PWR_GOOD))) return true;
    vTaskDelay(1);
  } while (micros() - start < ms * 1000);
  return false;
}

bool powerOnOnce() {
  marksAttemptStart();
  gpio_set_level(static_cast<gpio_num_t>(PIN_BORDER), 0);
  gpio_set_level(static_cast<gpio_num_t>(PIN_XOE), 0);
  gpio_set_level(static_cast<gpio_num_t>(PIN_MODE), 0);

  if (!tpsWake()) return false;
  const unsigned long wokeUs = micros();
  PLUS_MARK(wakeUs);
  // Out of SLEEP the TPS NACKs for a while, then answers REVID 0x00 before its real value; the vendor waits for the
  // real one before touching VCOM. 2 ms (Kobo 3.0.35 pz_lk_tps65185.c; the datasheet's minimum is 1.8 ms, p. 13
  // note 1), then a read every 1 ms; 200 ms as the vendor.
  waitSinceUs(wokeUs, 2000);
  g_revid = 0;
  bool answered = false;
  for (const unsigned long start = millis();;) {
    PLUS_COUNT(revidPolls);
    answered |= tpsRead(TPS_REG_REVID, g_revid);
    if (g_revid != 0 || millis() - start >= 200) break;
    vTaskDelay(1);
  }
  PLUS_MARK(revidUs);
  if (!answered) {
    ESP_LOGE(TAG, "TPS65185 not answering");
    return false;
  }
  readFactoryVcomOnce();
  if (!tpsWrite(TPS_REG_UPSEQ0, 0xE4) || !tpsWrite(TPS_REG_UPSEQ1, 0x55)) return false;

  // Rising PWRUP starts the boost converters; VCOM_CTRL rises in the same port write.
  const uint16_t upLines = pinMask(PIN_TPS_PWRUP) | pinMask(PIN_TPS_VCOM_CTRL);
  if (!setOutputs(upLines, upLines)) return false;
  PLUS_MARK(pwrupUs);
  // Polled from the PWRUP write, no fixed wait first, as Kobo; the deadline stays the vendor's.
  if (!waitPowerGood(200)) {
    ESP_LOGE(TAG, "TPS PWR_GOOD timeout (REVID 0x%02X)", g_revid);
    return false;
  }
  PLUS_MARK(pwrGoodUs);

  // 5 ms after PWR_GOOD: enable every rail, then load VCOM into the run-time registers; 5 ms more before the scan,
  // as Kobo (pz_lk_tps65185.c). VCOM2 keeps bit 0 only, so PROG (EEPROM burn) is never set.
  waitSinceUs(micros(), 5000);
  const VcomRegisters v = vcomRegistersFor(currentVcom().mv);
  if (!tpsWrite(TPS_REG_ENABLE, 0x3F) || !tpsWrite(TPS_REG_VCOM2, v.vcom2 & TPS_VCOM2_WRITABLE) ||
      !tpsWrite(TPS_REG_VCOM1, v.vcom1)) {
    return false;
  }
  const unsigned long vcomUs = micros();
  // 2 s: the vendor's 200 one-tick waits at its 100 Hz tick.
  const unsigned long pgStart = millis();
  for (;;) {
    uint8_t pg = 0;
    PLUS_COUNT(pgPolls);
    if (tpsRead(TPS_REG_PG, pg) && (pg & 0xFA) == 0xFA) break;
    if (millis() - pgStart >= 2000) {
      ESP_LOGE(TAG, "TPS PG register timeout");
      return false;
    }
    vTaskDelay(1);
  }
  PLUS_MARK(pgUs);
  waitSinceUs(vcomUs, 5000);
  gpio_set_level(static_cast<gpio_num_t>(PIN_XOE), 1);
  PLUS_MARK(xoeUs);
  return true;
}

#if FREEINK_PLUS_CHARGER_WRITE || FREEINK_PLUS_CHARGER_ICHG
// Sets the bits in `mask` of a charger register to `bits`, writing only on a change.
bool chargerUpdate(uint8_t reg, uint8_t mask, uint8_t bits) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  uint8_t cur = 0;
  if (!readRegister8(CHARGER_ADDR, reg, cur)) return false;
  const uint8_t next = static_cast<uint8_t>((cur & ~mask) | (bits & mask));
  return next == cur || writeRegister8(CHARGER_ADDR, reg, next);
}
#endif

#if FREEINK_PLUS_CHARGER_WRITE

// The vendor's VREG hold and recharge kick (cx25601n.cc:162-208), one pass.
// VREG is read back every pass, so a charger that dropped its registers (its
// I2C watchdog, a reset) is set again.
uint32_t chargerHoldPass(int32_t vbat, int32_t currentMa, uint8_t status1, bool statusKnown) {
  uint8_t vreg[2];
  if (readRegisters(CHARGER_ADDR, CHARGER_REG_VREG_LO, vreg, 2) && vregMvFrom(vreg[0], vreg[1]) != CHARGER_VREG_MV) {
    const VregRegisters r = vregRegistersFor(CHARGER_VREG_MV, vreg[0], vreg[1]);
    ESP_LOGI(TAG, "charger VREG %u -> %u mV", vregMvFrom(vreg[0], vreg[1]), CHARGER_VREG_MV);
    writeRegister8(CHARGER_ADDR, CHARGER_REG_VREG_LO, r.reg04);
    writeRegister8(CHARGER_ADDR, CHARGER_REG_VREG_HI, r.reg05);
  }
  const ChargerStep s = chargerStep(vbat, CHARGER_VREG_MV, statusKnown, chargeStateFromStatus1(status1), currentMa);
  chargerUpdate(CHARGER_REG_CTRL0, CHARGER_EN_TERM, s.enTerm ? CHARGER_EN_TERM : 0);
  if (s.kick) {
    ESP_LOGI(TAG, "recharge kick: vbat=%ld mV < VREG=%u mV", static_cast<long>(vbat), CHARGER_VREG_MV);
    chargerUpdate(CHARGER_REG_CTRL1, CHARGER_EN_CHG | CHARGER_HIZ, 0);
    vTaskDelay(pdMS_TO_TICKS(200));
    chargerUpdate(CHARGER_REG_CTRL1, CHARGER_EN_CHG | CHARGER_HIZ, CHARGER_EN_CHG);
    vTaskDelay(pdMS_TO_TICKS(500));
  }
  return s.nextMs;
}

void batteryGuardTask(void*) {
  BatfetGuard guard;
  uint32_t waitMs = 10000;
  for (;;) {
    vTaskDelay(pdMS_TO_TICKS(waitMs));
    waitMs = 10000;
    uint8_t v[2];
    if (!readRegisters(BQ27220_ADDR, BQ27220_VOLTAGE, v, 2)) continue;
    const int32_t vbat = v[0] | (v[1] << 8);
    uint8_t c[2];
    const int32_t currentMa =
        readRegisters(BQ27220_ADDR, BQ27220_CURRENT, c, 2) ? static_cast<int16_t>(c[0] | (c[1] << 8)) : GAUGE_CURRENT_UNKNOWN;
    uint8_t status1 = 0;
    const bool vbusKnown = readRegister8(CHARGER_ADDR, CHARGER_REG_STATUS1, status1);
    if (shouldCutBatfet(guard, vbat, vbusKnown, vbusStatFromStatus1(status1), currentMa)) {
      ESP_LOGW(TAG, "battery %ld mV with no input: opening BATFET", static_cast<long>(vbat));
      if (!writeRegister8(CHARGER_ADDR, CHARGER_REG_CTRL3, CHARGER_BATFET_SHUTDOWN)) guard.cut = false;
    }
    waitMs = chargerHoldPass(vbat, currentMa == GAUGE_CURRENT_UNKNOWN ? 0 : currentMa, status1, vbusKnown);
  }
}
#endif

// --- BQ27220 configuration (MetalioPlusLogic.h, GAUGE_PARAMS) -------------------------
constexpr uint8_t BQ_CONTROL = 0x00;
constexpr uint8_t BQ_OPERATION_STATUS = 0x3A;  // SEC bits 2:1 (3 sealed, 1 full access), CFGUPDATE bit 10
constexpr uint8_t BQ_MAC_CONTROL = 0x3E;
constexpr uint8_t BQ_MAC_DATA = 0x40;
constexpr uint8_t BQ_MAC_DATA_SUM = 0x60;
constexpr uint8_t BQ_DESIGN_CAPACITY = 0x3C;  // standard command, answers while sealed

#if FREEINK_PLUS_GAUGE_WRITE
bool gaugeWrite(uint8_t reg, const uint8_t* bytes, uint8_t n) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  delayMicroseconds(66);  // BQ27220 bus-free time between transactions
  Wire.beginTransmission(BQ27220_ADDR);
  Wire.write(reg);
  Wire.write(bytes, n);
  return Wire.endTransmission() == 0;
}

bool gaugeControl(uint16_t sub) {
  const uint8_t b[2] = {static_cast<uint8_t>(sub & 0xFF), static_cast<uint8_t>(sub >> 8)};
  return gaugeWrite(BQ_CONTROL, b, 2);
}

#endif

bool gaugeWord(uint8_t reg, uint16_t& out) {
  uint8_t b[2];
  if (!readRegisters(BQ27220_ADDR, reg, b, 2)) return false;
  out = static_cast<uint16_t>(b[0] | (b[1] << 8));
  return true;
}

#if FREEINK_PLUS_GAUGE_WRITE
bool waitCfgUpdate(bool on) {
  const unsigned long start = millis();
  do {
    uint16_t s;
    if (gaugeWord(BQ_OPERATION_STATUS, s) && ((s & 0x0400) != 0) == on) return true;
    delay(100);
  } while (millis() - start < 5000);
  return false;
}

// Select a data memory address and read its 2-byte value (big-endian).
bool dmRead(uint16_t address, uint16_t& value) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  const uint8_t a[2] = {static_cast<uint8_t>(address & 0xFF), static_cast<uint8_t>(address >> 8)};
  if (!gaugeWrite(BQ_MAC_CONTROL, a, 2)) return false;
  delay(15);
  uint8_t d[2];
  if (!readRegisters(BQ27220_ADDR, BQ_MAC_DATA, d, 2)) return false;
  value = static_cast<uint16_t>(dmValue(d, 2));
  return true;
}

// Short-form write (address + data, then checksum + length), read back to verify.
bool dmWrite(uint16_t address, uint16_t value) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  const DmWrite w = encodeDmWrite(address, value, 2);
  if (!gaugeWrite(BQ_MAC_CONTROL, w.bytes, w.length)) return false;
  delayMicroseconds(250);
  const uint8_t sum[2] = {w.checksum, w.total};
  if (!gaugeWrite(BQ_MAC_DATA_SUM, sum, 2)) return false;
  delay(10);
  uint16_t back = 0;
  return dmRead(address, back) && back == value;
}
#endif
}  // namespace

void setVcomMv(uint16_t mv) {
  g_vcomMv = g_vcomStoredKey = mv;  // chooseVcom checks it: a key outside 1200-3000 is ignored, not clamped
  g_vcomStored = true;
  g_vcomCommand = false;
}
void setVcomMvCommand(uint16_t mv) {
  g_vcomMv = clampVcomMv(mv);
  g_vcomCommand = true;
}
bool setBleChipVcomMv(uint16_t mv) {
  if (mv != 0 && !bleChipVcomValid(mv)) return false;
  g_bleChipVcomMv.store(mv, std::memory_order_relaxed);
  return true;
}
uint16_t bleChipVcomMv() { return g_bleChipVcomMv.load(std::memory_order_relaxed); }
bool panelTemperatureC(int8_t& out) {
  if (!g_panelTempRead.load(std::memory_order_relaxed)) return false;
  out = g_panelTempC.load(std::memory_order_relaxed);
  return true;
}
float panelTemperatureHook() {
  int8_t t;
  return panelTemperatureC(t) ? static_cast<float>(t) : -100.0f;  // outside 0-50: EpdiyLcd takes 20 C
}
void noteFactoryVcom(const VcomRegisters& v) {
  if (g_factoryVcomTried) return;
  g_factoryVcomTried = g_factoryVcomRead = true;
  g_factoryVcom = v;
}
uint16_t vcomMv() { return currentVcom().mv; }
uint16_t vcomStoredKeyMv() { return g_vcomStored ? g_vcomStoredKey : 0; }
VcomSource vcomSource() { return currentVcom().source; }

bool factoryVcom(VcomRegisters& out) {
  if (!g_factoryVcomRead) return false;
  out = g_factoryVcom;
  return true;
}

bool measureVcomKickback(KickbackRun& r) {
  r = KickbackRun{};
  if (!epdiyLcdHoldPower(true)) {
    r.error = "rails not up";
    return false;
  }
  const VcomRegisters run = vcomRegistersFor(currentVcom().mv);
  uint8_t int1 = 0;
  tpsRead(TPS_REG_INT1, int1);  // reading INT1 clears it
  bool ok = tpsWrite(TPS_REG_VCOM2, kickbackVcom2(TPS_AVG_8X, false, run.vcom2));
  // A few null scans with the pin floating before the acquisition starts.
  for (int i = 0; ok && i < 4; ++i) ok = epdiyLcdPushNull();
  ok = ok && tpsWrite(TPS_REG_VCOM2, kickbackVcom2(TPS_AVG_8X, true, run.vcom2));
  if (!ok) r.error = "tps write or scan failed";
  for (; ok && r.frames < 200; ++r.frames) {
    if (!epdiyLcdPushNull()) {
      r.error = "scan failed";
      break;
    }
    if (tpsRead(TPS_REG_INT1, int1) && (int1 & TPS_INT1_ACQC)) {
      r.int1 = int1;
      r.ok = tpsRead(TPS_REG_VCOM1, r.vcom1) && tpsRead(TPS_REG_VCOM2, r.vcom2);
      if (!r.ok) r.error = "result read failed";
      break;
    }
  }
  if (!r.ok && r.error == nullptr) r.error = "no ACQC";
  if (r.ok) r.mv = vcomMvFrom(r.vcom1, r.vcom2);
  // Back to the VCOM in use: VCOM1 first, then VCOM2 (clears HiZ and ACQ; bit 0 only, never PROG).
  tpsWrite(TPS_REG_VCOM1, run.vcom1);
  tpsWrite(TPS_REG_VCOM2, run.vcom2 & TPS_VCOM2_WRITABLE);
  r.tempRead = readThermistor(r.tempC);
  epdiyLcdHoldPower(false);
  ESP_LOGI(TAG, "kick-back ok=%d mv=%u VCOM1=0x%02X VCOM2=0x%02X INT1=0x%02X frames=%u temp=%d %s", r.ok,
           static_cast<unsigned>(r.mv), r.vcom1, r.vcom2, r.int1, static_cast<unsigned>(r.frames), r.tempC,
           r.error ? r.error : "");
  return r.ok;
}

uint8_t tpsRevision() { return g_revid; }

#if defined(TENOR_PRESS_PROBE)
const PowerOnMarks& lastPowerOnMarks() { return g_marks; }
#endif

bool panelPrepare() {
  if (!ensureBooted()) {
    ESP_LOGE(TAG, "TCA9555 not answering; panel power unavailable");
    return false;
  }
  // A deep-sleep gpio_hold survives the reset and would pin the bus low.
  for (int8_t pin : {int8_t(8), int8_t(9), int8_t(10), int8_t(11), int8_t(12), int8_t(13), int8_t(14), int8_t(15),
                     PIN_XCL, PIN_XLE, PIN_XOE, PIN_XSTL, PIN_SPV, PIN_CKV, PIN_MODE, PIN_BORDER}) {
    gpio_hold_dis(static_cast<gpio_num_t>(pin));
  }
  for (int8_t pin : {PIN_XOE, PIN_MODE, PIN_BORDER}) {
    // Level before direction: XOE must never glitch high on the way to output.
    gpio_reset_pin(static_cast<gpio_num_t>(pin));
    gpio_set_level(static_cast<gpio_num_t>(pin), 0);
    gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_OUTPUT);
  }
  return true;
}

bool panelPowerOn() {
  // The first attempt plus three full power cycles, as the vendor does. Where the
  // vendor then restarts the chip, this returns false and the frame is skipped.
  marksCallStart();
  for (int attempt = 0; attempt <= 3; ++attempt) {
    if (powerOnOnce()) {
      marksCallEnd(true);
      return true;
    }
    // INT1 / INT2 say why (undervoltage, overvoltage, thermal); reading them also clears the fault bits that keep
    // the rails off (datasheet 8.3.8), rather than leaving that to the SLEEP below.
    uint8_t int1 = 0, int2 = 0;
    const bool intRead = tpsRead(TPS_REG_INT1, int1) && tpsRead(TPS_REG_INT2, int2);
    ESP_LOGW(TAG, "TPS65185 attempt %d failed: INT1=0x%02X INT2=0x%02X%s", attempt + 1, int1, int2,
             intRead ? "" : " (not read)");
    marksInterrupts(intRead ? int1 : -1, intRead ? int2 : -1);
    panelPowerOff();
    if (attempt < 3) vTaskDelay(pdMS_TO_TICKS(100));
  }
  ESP_LOGE(TAG, "TPS65185 power-up failed after 3 retries");
  marksCallEnd(false);
  return false;
}

void panelPowerOff() {
  gpio_set_level(static_cast<gpio_num_t>(PIN_XOE), 0);
  gpio_set_level(static_cast<gpio_num_t>(PIN_MODE), 0);
  esp_rom_delay_us(12);  // XOE low must precede VPOS/VNEG off by >= 12 us (E0470A14-AF 6.1)
  setOutputs(pinMask(PIN_TPS_VCOM_CTRL) | pinMask(PIN_TPS_PWRUP), 0);
  vTaskDelay(1);
  // xteink-pokemon: the panel temperature for the next frame (and the logs), read while the TPS65185 is still awake in
  // STANDBY, after the frame so no refresh waits for it.
  int8_t t;
  if (readThermistor(t)) {
    g_panelTempC.store(t, std::memory_order_relaxed);
    g_panelTempRead.store(true, std::memory_order_relaxed);
  }
  tpsSleep();
  marksPrint();  // after the rails are down, outside the frame's own timing
}

// xteink-pokemon: see BoardMetalioPlus.h (inkdesk-metalio epd_board_metalio_eink4_plus_bus_hold_low and
// _bus_latch_for_sleep).
namespace {
constexpr int8_t kBusPins[] = {8, 9, 10, 11, 12, 13, 14, 15, PIN_XCL, PIN_XLE, PIN_XOE,
                               PIN_XSTL, PIN_SPV, PIN_CKV, PIN_MODE, PIN_BORDER};
}  // namespace

void panelBusHoldLow() {
  for (int8_t pin : kBusPins) {
    const auto g = static_cast<gpio_num_t>(pin);
    gpio_hold_dis(g);
    gpio_reset_pin(g);
    gpio_set_level(g, 0);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_set_pull_mode(g, GPIO_FLOATING);
    gpio_set_level(g, 0);
  }
}

void panelBusLatch(bool latch) {
  for (int8_t pin : kBusPins) {
    const auto g = static_cast<gpio_num_t>(pin);
    if (latch) gpio_hold_en(g);
    else gpio_hold_dis(g);
  }
}

bool powerOff() {
  if (!ensureBooted()) return false;
  setOutput(PIN_AMP_ENABLE, false);
  for (int i = 0; i < 15; ++i) {
    setOutput(PIN_POWER_PULSE, true);
    delay(100);
    setOutput(PIN_POWER_PULSE, false);
    delay(100);
  }
  return false;  // still running: USB is holding the unit up
}

#if FREEINK_PLUS_CHARGER_ICHG
bool setChargeCurrent(ChargerBefore& before) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  uint8_t part = 0;
  if (!readRegister8(CHARGER_ADDR, CHARGER_REG_PART_INFO, part) || part != CHARGER_PART_INFO) return false;
  uint8_t r[4] = {}, ctrl1 = 0;  // REG02-REG05: ICHG low, high, VREG low, high
  before.read = readRegisters(CHARGER_ADDR, CHARGER_REG_ICHG_LO, r, 4) && readRegister8(CHARGER_ADDR, CHARGER_REG_CTRL1, ctrl1);
  before.ichgLo = r[0], before.ichgHi = r[1], before.vregLo = r[2], before.vregHi = r[3], before.ctrl1 = ctrl1;
  const IchgRegisters want = ichgRegistersFor(CHARGER_ICHG_MA, 0, 0);
  const VregRegisters vreg = vregRegistersFor(CHARGER_VREG_MV, 0, 0);
  // ICHG unread: left alone, it may be above 480.
  const bool raise = before.read && ichgNeedsRaise(ichgMaFrom(r[0], r[1]));
  // Watchdog off before anything else, as the vendor init does. ICHG high bits first: on the way to 480 mA the
  // current in between stays at or below 560 mA. VREG 4400 mV as the vendor writes it (cx25601n.cc:322), low
  // byte first as the vendor does (cx25601n.cc:97-99): the value in between passes 4400 mV only from a VREG of 4480 or more.
  const auto write = [&] {
    return chargerUpdate(CHARGER_REG_CTRL1, CHARGER_WDT_MASK, 0) &&
           (!raise || (chargerUpdate(CHARGER_REG_ICHG_HI, 0x0F, want.reg03) && chargerUpdate(CHARGER_REG_ICHG_LO, 0xC0, want.reg02))) &&
           chargerUpdate(CHARGER_REG_VREG_LO, 0xF8, vreg.reg04) && chargerUpdate(CHARGER_REG_VREG_HI, 0x0F, vreg.reg05);
  };
  if (!write() && !write()) return false;  // one retry, still at boot
  if (!readRegisters(CHARGER_ADDR, CHARGER_REG_ICHG_LO, r, 4) || !readRegister8(CHARGER_ADDR, CHARGER_REG_CTRL1, ctrl1)) return false;
  const uint16_t ma = ichgMaFrom(r[0], r[1]);
  return (raise ? ma == CHARGER_ICHG_MA : !ichgNeedsRaise(ma)) && vregMvFrom(r[2], r[3]) == CHARGER_VREG_MV &&
         !(ctrl1 & CHARGER_WDT_MASK);
}
#endif

#if FREEINK_PLUS_CHARGER_WRITE
bool startBatteryGuard() {
  if (g_guardTask != nullptr) return true;
  if (!ensureBooted()) return false;
  return xTaskCreate(batteryGuardTask, "plus_batt", 3072, nullptr, 1, &g_guardTask) == pdPASS;
}
#endif

#if FREEINK_PLUS_CHARGER_OTG
// xteink-pokemon: USB-C audio's boost. The ONLY charger write path of this build: whitelisted register and mask
// (chargerOtgWriteAllowed), read-modify-write of the masked bits, read back.
static bool chargerOtgWrite(const ChargerWrite& w) {
  if (!chargerOtgWriteAllowed(w.reg, w.mask)) {
    ESP_LOGE(TAG, "charger write refused: reg 0x%02x mask 0x%02x", w.reg, w.mask);
    return false;
  }
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  uint8_t cur = 0;
  if (!readRegister8(CHARGER_ADDR, w.reg, cur)) return false;
  const uint8_t next = chargerMerge(cur, w.mask, w.bits);
  if (next != cur && !writeRegister8(CHARGER_ADDR, w.reg, next)) return false;
  uint8_t back = 0;
  return readRegister8(CHARGER_ADDR, w.reg, back) && (back & w.mask) == (next & w.mask);
}

static int32_t gaugeCurrentMa() {
  uint8_t c[2] = {};
  return readRegisters(BQ27220_ADDR, BQ27220_CURRENT, c, 2) ? static_cast<int16_t>(c[0] | (c[1] << 8))
                                                             : GAUGE_CURRENT_UNKNOWN;
}

bool chargerOtgOff(const ChargerOtgSaved& saved) {
  ChargerWrite steps[CHARGER_OTG_STEPS];
  chargerOtgOffSteps(saved, steps);
  for (int attempt = 0; attempt < 3; ++attempt) {
    bool ok = true;
    for (const auto& w : steps) ok = chargerOtgWrite(w) && ok;  // every step tried, EN_OTG first
    if (ok) {
      ESP_LOGI(TAG, "charger: OTG boost off, charging on");
      return true;
    }
    vTaskDelay(pdMS_TO_TICKS(10));
  }
  ESP_LOGE(TAG, "charger: OTG off incomplete");
  return false;
}

OtgResult chargerOtgOn(bool hostLink, ChargerOtgSaved& saved, OtgDiag& diag) {
  saved = ChargerOtgSaved{};
  diag = OtgDiag{};
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  uint8_t part = 0;
  if (!readRegister8(CHARGER_ADDR, CHARGER_REG_PART_INFO, part) ||
      !readRegister8(CHARGER_ADDR, CHARGER_REG_STATUS1, diag.status1) ||
      !readRegister8(CHARGER_ADDR, CHARGER_REG_CTRL1, diag.ctrl1) ||
      !readRegister8(CHARGER_ADDR, CHARGER_REG_CTRL3, diag.ctrl3)) {
    return OtgResult::NoCharger;
  }
  diag.currentMa = gaugeCurrentMa();
  switch (chargerOtgRefusal(part, diag.status1, diag.ctrl3, diag.currentMa, hostLink)) {
    case OtgRefusal::WrongPart: return OtgResult::WrongPart;
    case OtgRefusal::ExternalPower: return OtgResult::ExternalPower;
    case OtgRefusal::Charging: return OtgResult::Charging;
    case OtgRefusal::AlreadyOn: return OtgResult::AlreadyOn;
    case OtgRefusal::None: break;
  }
  for (size_t i = 0; i < CHARGER_OTG_FIELD_COUNT; ++i) {
    if (!readRegister8(CHARGER_ADDR, CHARGER_OTG_FIELDS[i].reg, saved.regs[i])) return OtgResult::NoCharger;
  }
  saved.valid = true;  // all of the rollback is known before the first write
  ChargerWrite steps[CHARGER_OTG_STEPS];
  chargerOtgOnSteps(steps);
  for (const auto& w : steps) {
    if (!chargerOtgWrite(w)) {
      chargerOtgOff(saved);
      return OtgResult::WriteFailed;
    }
  }
  vTaskDelay(pdMS_TO_TICKS(30));
  uint8_t status1 = 0, ctrl3 = 0;
  const bool read = readRegister8(CHARGER_ADDR, CHARGER_REG_STATUS1, status1) &&
                    readRegister8(CHARGER_ADDR, CHARGER_REG_CTRL3, ctrl3);
  diag.status1 = status1;
  if (!read || !chargerOtgRunning(status1, ctrl3)) {
    ESP_LOGW(TAG, "charger: no boost after EN_OTG (STATUS1 0x%02x CTRL3 0x%02x)", status1, ctrl3);
    chargerOtgOff(saved);
    return OtgResult::NoBoost;
  }
  ESP_LOGI(TAG, "charger: OTG boost on, %u mV / %u mA (STATUS1 0x%02x)", CHARGER_OTG_MV, CHARGER_OTG_MA, status1);
  return OtgResult::On;
}

bool chargerOtgOffAtBoot() {
  uint8_t ctrl3 = 0;
  if (!readRegister8(CHARGER_ADDR, CHARGER_REG_CTRL3, ctrl3) || !(ctrl3 & CHARGER_EN_OTG)) return false;
  ChargerWrite steps[CHARGER_OTG_BOOT_STEPS];
  chargerOtgBootOffSteps(steps);
  bool ok = true;
  for (const auto& w : steps) ok = chargerOtgWrite(w) && ok;
  ESP_LOGW(TAG, "charger: OTG boost left on by a reset: %s", ok ? "off, charging on" : "switch-off FAILED");
  return true;
}

bool chargerOtgStillAlone(OtgDiag& diag) {
  const bool read = readRegister8(CHARGER_ADDR, CHARGER_REG_STATUS1, diag.status1);
  diag.currentMa = gaugeCurrentMa();
  return !chargerOtgShouldStop(read, diag.status1, diag.currentMa);
}
#endif

bool readChargerRegisters(ChargerRegisters& out) {
  return readRegisters(CHARGER_ADDR, 0x02, out.ichgIindpm, sizeof(out.ichgIindpm)) &&
         readRegisters(CHARGER_ADDR, 0x14, out.ctrl, sizeof(out.ctrl)) &&
         readRegister8(CHARGER_ADDR, CHARGER_REG_STATUS1, out.status1);
}

bool configureGauge(plus_bringup::Emit emit, bool apply) {
#if !FREEINK_PLUS_GAUGE_WRITE
  apply = false;
#endif
  char line[160];
  uint16_t status = 0;
  if (!gaugeWord(BQ_OPERATION_STATUS, status)) {
    emit("bq27220 cfg: gauge not answering");
    return false;
  }
  const uint8_t security = (status >> 1) & 3;
  std::snprintf(line, sizeof(line), "bq27220 cfg: opstat=0x%04X sec=%u apply=%d build_write=%d", status, security,
                apply, FREEINK_PLUS_GAUGE_WRITE);
  emit(line);

#if !FREEINK_PLUS_GAUGE_WRITE
  // Default build: the gauge is left exactly as found (no key, no SEAL). The design capacity the vendor
  // configured answers the standard command while the gauge is sealed.
  uint16_t designMah = 0;
  const bool designRead = gaugeWord(BQ_DESIGN_CAPACITY, designMah);
  std::snprintf(line, sizeof(line), "bq27220 cfg: left sealed, data memory not read; design_capacity=%s%u mAh",
                designRead ? "" : "FAIL ", designMah);
  emit(line);
  return designRead;
#else
  // Data memory reads need the gauge unsealed; writes need full access. TI's
  // default keys, 1.5 s apart: the X3's BQ27220 ignores keys sent back to back.
  const uint16_t keys[] = {0x0414, 0x3672, 0xFFFF, 0xFFFF};
  const uint8_t firstKey = security == 3 ? 0 : security == 2 ? 2 : 4;
  const uint8_t lastKey = apply ? 4 : 2;
  for (uint8_t k = firstKey; k < lastKey; ++k) {
    gaugeControl(keys[k]);
    delay(1500);
  }

  constexpr size_t n = static_cast<size_t>(GaugeParam::Count);
  uint16_t values[n] = {};
  bool read[n] = {};
  for (size_t i = 0; i < n; ++i) read[i] = dmRead(GAUGE_PARAMS[i].address, values[i]);
  const size_t dcIndex = static_cast<size_t>(GaugeParam::DesignCapacity);
  const uint16_t dcRead = read[dcIndex] ? values[dcIndex] : 0;
  GaugeAction actions[n];
  bool anyWrite = false;
  for (size_t i = 0; i < n; ++i) {
    actions[i] = read[i] ? gaugeAction(static_cast<GaugeParam>(i), values[i], dcRead) : GaugeAction::Skip;
    anyWrite |= actions[i] == GaugeAction::Write;
    static const char* const names[] = {"keep", "write", "skip"};
    std::snprintf(line, sizeof(line), "bq27220 dm %s addr=0x%04X read=%s%u target=%u plan=%s", GAUGE_PARAMS[i].name,
                  GAUGE_PARAMS[i].address, read[i] ? "" : "FAIL ", values[i], GAUGE_PARAMS[i].target,
                  names[static_cast<uint8_t>(actions[i])]);
    emit(line);
  }

  bool ok = true;
  if (apply && anyWrite) {
    ok = gaugeControl(0x0090) && waitCfgUpdate(true);  // ENTER_CFG_UPDATE
    for (size_t i = 0; ok && i < n; ++i) {
      if (actions[i] != GaugeAction::Write) continue;
      const bool wrote = dmWrite(GAUGE_PARAMS[i].address, GAUGE_PARAMS[i].target);
      std::snprintf(line, sizeof(line), "bq27220 dm %s write=%u %s", GAUGE_PARAMS[i].name, GAUGE_PARAMS[i].target,
                    wrote ? "ok" : "FAIL");
      emit(line);
      ok = wrote;
      delay(500);  // the X3's gauge can miss a block select right after a block write
    }
    // Always leave CONFIG UPDATE: with reinit when the writes held, without when one failed.
    gaugeControl(ok ? 0x0091 : 0x0092);
    if (!waitCfgUpdate(false)) ok = false;
  }
  // Seal again, as the gauge was found. OperationStatus reads 0xFF00 right after SEAL, so it is read back
  // 100 ms later; a SEAL that did not take is sent again, 3 times in all, and the call fails if still open.
  uint16_t after = 0;
  bool afterRead = false;
  bool sealed = false;
  for (uint8_t tries = 0; security == 3 && tries < 3 && !sealed; ++tries) {
    gaugeControl(0x0030);
    delay(100);
    afterRead = gaugeWord(BQ_OPERATION_STATUS, after);
    sealed = afterRead && ((after >> 1) & 3) == 3;
  }
  if (security != 3) afterRead = gaugeWord(BQ_OPERATION_STATUS, after);
  if (security == 3 && !sealed) ok = false;
  std::snprintf(line, sizeof(line), "bq27220 cfg: done ok=%d opstat=%s0x%04X", ok, afterRead ? "" : "FAIL ", after);
  emit(line);
  return ok;
#endif
}

}  // namespace metalio_plus

const EpdiyLcdConfig& metalioPlusEpdiyConfig() {
  // Line timing: XLE high 9, front porch 4 (vendor epd_lcd_reinit), CKV high 6.0 us, 20 MHz pixel clock, and 23 clocks
  // after data (vendor 10, E0470A14-AF 6.3.1). The gate clock CKV is a free-running RMT signal in 0.1 us ticks
  // (lcd_driver.c ckv_rmt_build_signal) and must last exactly one line: 304 + 9 + 4 + 23 = 340 clocks = 17.00 us =
  // 170 ticks. With 10 after data a line was 327 clocks = 16.35 us against a CKV of 164 ticks = 16.4 us; the gate
  // clock slid 0.05 us a row, about 2.1 rows a 688-row frame, and every page carried 2 bands of ghosting across it at
  // gate rows about 275 and 597. A frame is now 11.7 ms (was 11.25 ms).
  static const EpdiyLcdConfig cfg = {
      {8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1},
      metalio_plus::PIN_XCL,
      metalio_plus::PIN_CKV,
      metalio_plus::PIN_XSTL,
      metalio_plus::PIN_XLE,
      metalio_plus::PIN_SPV,
      8,
      20,
      {9, 4, 23, 60},
      400,  // xteink-pokemon: was 250 with internal-RAM queues; PSRAM queues feed slower. prefill lines: the feeders lag the scan by up to ~186 lines a frame (bench 29/10); the queues hold 2 x 127
      // xteink-pokemon: getTemperature = the TPS65185 thermistor from the last power-off (one 0-50 C table: logged,
      // does not change the drive yet).
      {&metalio_plus::panelPrepare, &metalio_plus::panelPowerOn, &metalio_plus::panelPowerOff,
       &metalio_plus::panelTemperatureHook},
      metalio_plus::PIN_XOE,
      metalio_plus::PIN_MODE,
      true,  // rails down after every frame, as the vendor
      3,     // failed frames in a row before the panel stays off until the next boot
  };
  return cfg;
}

}  // namespace freeink

void plus_bringup::boardLines(Emit emit) {
  namespace plus = freeink::metalio_plus;
  char line[160];
  plus::VcomRegisters v;
  if (plus::factoryVcom(v)) {
    std::snprintf(line, sizeof(line), "vcom reg3=0x%02X reg4=0x%02X mv=%u (factory, before first write)", v.vcom1,
                  v.vcom2, plus::vcomMvFrom(v.vcom1, v.vcom2));
  } else {
    std::snprintf(line, sizeof(line), "vcom factory not read (no power-up with REVID yet, or the read failed)");
  }
  emit(line);
  std::snprintf(line, sizeof(line), "vcom set mv=%u source=%s tps revid=0x%02X", plus::vcomMv(),
                plus::vcomSourceName(plus::vcomSource()), plus::tpsRevision());
  emit(line);

  plus::ChargerRegisters c;
  if (plus::readChargerRegisters(c)) {
    std::snprintf(line, sizeof(line),
                  "charger 0x02-07=%02X %02X %02X %02X %02X %02X 0x14-18=%02X %02X %02X %02X %02X 0x1E=%02X "
                  "chg_stat=%u vbus_stat=%u",
                  c.ichgIindpm[0], c.ichgIindpm[1], c.ichgIindpm[2], c.ichgIindpm[3], c.ichgIindpm[4],
                  c.ichgIindpm[5], c.ctrl[0], c.ctrl[1], c.ctrl[2], c.ctrl[3], c.ctrl[4], c.status1,
                  static_cast<unsigned>(plus::chargeStateFromStatus1(c.status1)), plus::vbusStatFromStatus1(c.status1));
  } else {
    std::snprintf(line, sizeof(line), "charger 0x6B not answering");
  }
  emit(line);

  // BQ27220 standard commands, read only: Voltage, Current, RemainingCapacity,
  // FullChargeCapacity, StateOfCharge, DesignCapacity, OperationStatus.
  struct Cmd {
    uint8_t reg;
    const char* name;
  };
  static const Cmd cmds[] = {{0x08, "mv"},   {0x0C, "ma"},  {0x10, "rm_mah"}, {0x12, "fcc_mah"},
                             {0x2C, "soc"},  {0x3C, "dc_mah"}, {0x3A, "opstat"}};
  int n = std::snprintf(line, sizeof(line), "bq27220");
  for (const Cmd& k : cmds) {
    uint8_t b[2];
    if (plus::readRegisters(0x55, k.reg, b, 2)) {
      const uint16_t u = static_cast<uint16_t>(b[0] | (b[1] << 8));
      if (k.reg == 0x0C)
        n += std::snprintf(line + n, sizeof(line) - n, " %s=%d", k.name, static_cast<int16_t>(u));
      else if (k.reg == 0x3A)
        n += std::snprintf(line + n, sizeof(line) - n, " %s=0x%04X", k.name, u);
      else
        n += std::snprintf(line + n, sizeof(line) - n, " %s=%u", k.name, u);
    } else {
      n += std::snprintf(line + n, sizeof(line) - n, " %s=?", k.name);
    }
    if (n >= static_cast<int>(sizeof(line))) break;
  }
  emit(line);
}
