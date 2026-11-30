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
// Tần số của cả bus Plus (ft6336u 0x38, bộ mở rộng 0x20, PCF8563 0x51, BQ27220 0x55, TPS65185): 100 kHz như firmware hãng (bus/metalio_i2c1.c:151).
// Lý do: lõi đặt tLOW 1,25 us ở 400 kHz (XTAL 40 MHz), datasheet PCF8563 bảng 30 đòi tối thiểu 1,3 us; ranh giới khoảng 384,6 kHz. Máy Vy ở 390 kHz
// trả dữ liệu sai không báo lỗi, ở 400 kHz giao dịch hỏng và thanh ghi RTC đổi (19/11). Dựng thử 400 kHz thì sửa đúng hằng này.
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

inline bool& i2cBanDo() {  // lệnh liền trước hỏng mà chưa dựng lại bus (đọc TPS, lượt ghi hỏng)
  static bool ban = false;
  return ban;
}

inline bool writeRegister8(uint8_t addr, uint8_t reg, uint8_t value) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  Wire.beginTransmission(addr);
  Wire.write(reg);
  Wire.write(value);
  const bool ok = Wire.endTransmission() == 0;
  if (!ok) i2cBanDo() = true;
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
  Serial.printf("APP i2c doc_loi addr=0x%02x reg=0x%02x bo=%u\n", addr, reg, skipped);
  logged = true, lastMs = now, skipped = 0;
}

// Dựng lại bus sau một lần đọc hỏng. Trên IDF 6.1, i2c_master sau lượt đọc NACK hay hết giờ giữ lại trạng thái đọc (contains_read,
// read_buf_pos, read_len_static); giao dịch kế tiếp mà ngắt nhận chạy cho nó, nhất là lượt dò 0 byte i2c_master_probe (mảng lệnh 2 phần tử
// trên ngăn xếp của chính nó), ghi vào chỗ vượt mảng: Store access fault (máy Vy 19/11, 2 trên 9 lần khởi động mềm, sau đó 7/12). Wire.end()
// hủy bus của driver nên xóa trạng thái đó; Wire.begin() dựng lại cùng chân và tần số, hạn chờ của Wire giữ nguyên.
// Gọi dưới i2cLock. Khóa này giữ từng giao dịch, không giữ cả chuỗi nguồn màn (BoardMetalioPlus.cpp:189-257, 433-455): một lượt dựng lại do
// chip khác vẫn có thể chen giữa 2 bước của chuỗi TPS. ma: mã lỗi, 0 khi đọc thiếu byte, -1 khi dựng lại vì lệnh liền trước hỏng.
// Trả true chỉ khi end() và begin() đều thành. Driver chối hủy (i2c_del_master_bus) thì Wire.end() vẫn đã trả 2 bộ đệm và Wire.begin() báo
// "already started" mà không cấp lại: bus chết tới lần khởi động kế; hàm thử end() lần 2, không gọi begin() khi hủy không thành, và dòng nhật ký
// nói thật (huy=0, dung_lai=0); lần hỏng có nhịp giới hạn riêng, dòng đầu luôn in.
// Tổng số lần dựng lại bus từ lúc lên (kể cả lần hỏng), cho TUKIEM và dòng nhật ký.
inline uint32_t& i2cSoLanDungLai() {
  static uint32_t tong = 0;
  return tong;
}

inline bool i2cDungLai(uint8_t addr, int ma) {
  // Giới hạn nhịp 1 dòng mỗi giây, riêng cho lần thành và lần hỏng (bus chết hẳn thì mỗi lệnh hỏng thêm 1 dòng): dòng đầu mỗi loại luôn in,
  // các dòng bị giữ lại được đếm vào bo=.
  static unsigned long lastMs[2] = {0, 0};
  static unsigned skipped[2] = {0, 0};
  static bool logged[2] = {false, false};
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  ++i2cSoLanDungLai();
  const uint16_t timeOut = Wire.getTimeOut();
  bool huy = Wire.end();
  if (!huy) huy = Wire.end();
  const bool dung = huy && Wire.begin(I2C_SDA, I2C_SCL, I2C_HZ);
  if (huy) Wire.setTimeOut(timeOut);
  if (dung) i2cBanDo() = false;
  const int k = dung ? 0 : 1;
  const unsigned long now = millis();
  if (logged[k] && now - lastMs[k] < 1000) {
    ++skipped[k];
  } else {
    Serial.printf("APP i2c loi dc=0x%02x ma=%d huy=%d dung_lai=%d bo=%u tong=%u\n", addr, ma, huy ? 1 : 0, dung ? 1 : 0, skipped[k],
                  static_cast<unsigned>(i2cSoLanDungLai()));
    logged[k] = true, lastMs[k] = now, skipped[k] = 0;
  }
  return dung;
}

// Trước lượt dò 0 byte (chỗ driver sập): lệnh liền trước hỏng mà chưa dựng lại bus thì dựng lại trước.
inline void i2cDungLaiNeuBan(uint8_t addr) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  if (i2cBanDo()) i2cDungLai(addr, -1);
}

inline bool readRegisters(uint8_t addr, uint8_t reg, uint8_t* out, uint8_t len) {
  std::lock_guard<std::recursive_mutex> guard(i2cLock());
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return readFailed(addr, reg), false;
  if (Wire.requestFrom(addr, len, static_cast<uint8_t>(true)) != len) {
    while (Wire.available()) Wire.read();
    // TPS65185 từ chối đọc khi còn ngủ là một phần của bắt tay thức dậy, chuỗi nguồn màn tự xử; không dựng lại giữa chuỗi. Đánh dấu bận để
    // lượt dò kế tiếp dựng lại trước (i2cDungLaiNeuBan).
    if (addr != TPS_ADDR) i2cDungLai(addr, 0);
    else i2cBanDo() = true;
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
  if (!ok) i2cBanDo() = true;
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
