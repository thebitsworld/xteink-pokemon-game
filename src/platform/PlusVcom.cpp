#include "PlusVcom.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <BoardMetalioPlus.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>

#include "PlusAudio.h"
#include "PlusHeadset.h"

namespace plus_vcom {
namespace {

constexpr const char* TAG = "PlusVcom";
constexpr const char* kNs = "plus_vcom";
constexpr const char* kKeyMv = "mv";
constexpr const char* kKeyPanel = "panel";
constexpr const char* kKeyCalMv = "cal_mv";
constexpr const char* kKeyCalKind = "cal_kind";
constexpr const char* kKeyCalTemp = "cal_temp";  // i8, absent when the thermistor gave nothing

namespace plus = freeink::metalio_plus;

enum class State : uint8_t { NotStarted, Reading, Read, Failed };

std::atomic<State> s_state{State::NotStarted};
uint16_t s_cachedMv = 0;  // from NVS at boot, 0 = none
char s_cachedPanel[80] = {};
plusaudio::PanelCalibration s_read;  // written by the task before s_state turns Read / Failed
const char* s_cacheWrite = "";       // "", "saved", "unchanged", "failed"
Calibration s_cal;                   // what NVS holds, kept in step by save/clear

bool loadFromNvs(uint16_t& mv, char* panel, size_t panelSize) {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READONLY, &h) != ESP_OK) return false;
  uint16_t v = 0;
  const bool ok = nvs_get_u16(h, kKeyMv, &v) == ESP_OK && plus::bleChipVcomValid(v);
  size_t len = panelSize;
  if (ok && nvs_get_str(h, kKeyPanel, panel, &len) != ESP_OK) panel[0] = 0;
  nvs_close(h);
  if (ok) mv = v;
  return ok;
}

bool loadCalibration(Calibration& cal) {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READONLY, &h) != ESP_OK) return false;
  uint16_t mv = 0;
  uint8_t kind = 0;
  int8_t temp = 0;
  const bool ok = nvs_get_u16(h, kKeyCalMv, &mv) == ESP_OK && plus::storedVcomValid(mv);
  if (ok) {
    if (nvs_get_u8(h, kKeyCalKind, &kind) != ESP_OK || kind < 1 || kind > 2) kind = 2;
    cal.mv = mv;
    cal.kind = static_cast<CalibrationKind>(kind);
    cal.tempKnown = nvs_get_i8(h, kKeyCalTemp, &temp) == ESP_OK;
    cal.tempC = temp;
  }
  nvs_close(h);
  return ok;
}

bool saveToNvs(uint16_t mv, const char* panel) {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return false;
  const bool ok = nvs_set_u16(h, kKeyMv, mv) == ESP_OK && nvs_set_str(h, kKeyPanel, panel) == ESP_OK &&
                  nvs_commit(h) == ESP_OK;
  nvs_close(h);
  return ok;
}

void readTask(void*) {
  plusaudio::PanelCalibration cal;
  plusaudio::readPanelCalibration(cal);
  if (cal.mv != 0 && plus::setBleChipVcomMv(cal.mv)) {
    if (cal.mv == s_cachedMv && strcmp(cal.panel, s_cachedPanel) == 0) {
      s_cacheWrite = "unchanged";
    } else {
      s_cacheWrite = saveToNvs(cal.mv, cal.panel) ? "saved" : "failed";
    }
    ESP_LOGI(TAG, "VCOM %u mV from the BLE chip (panel %s), cache %s; next panel power-up uses it",
             static_cast<unsigned>(cal.mv), cal.panel, s_cacheWrite);
    s_read = cal;
    s_state.store(State::Read);
  } else {
    // A chip that did not answer this time keeps the cached value: the record does not change on a unit.
    ESP_LOGW(TAG, "no VCOM record from the BLE chip (%s): running %u mV (%s)", cal.error ? cal.error : "?",
             static_cast<unsigned>(plus::vcomMv()), plus::vcomSourceName(plus::vcomSource()));
    s_read = cal;
    s_state.store(State::Failed);
  }
  // The chip's port is free now: reconnect saved Bluetooth headphones (PlusHeadset) only after the panel record.
  plus_headset::begin();
  vTaskDelete(nullptr);
}

}  // namespace

void loadCached() {
  static bool done = false;
  if (done) return;
  done = true;
  if (loadCalibration(s_cal)) {
    plus::setVcomMv(s_cal.mv);
    ESP_LOGI(TAG, "calibrated VCOM %u mV (%s)", static_cast<unsigned>(s_cal.mv),
             s_cal.kind == CalibrationKind::Measured ? "measured" : "entered");
  }
  if (!loadFromNvs(s_cachedMv, s_cachedPanel, sizeof(s_cachedPanel))) {
    s_cachedMv = 0;
    s_cachedPanel[0] = 0;
    return;
  }
  plus::setBleChipVcomMv(s_cachedMv);
  ESP_LOGI(TAG, "cached VCOM %u mV (panel %s)", static_cast<unsigned>(s_cachedMv), s_cachedPanel);
}

void startRead() {
  State expected = State::NotStarted;
  if (!s_state.compare_exchange_strong(expected, State::Reading)) return;
  // Internal-RAM stack (xTaskCreate): the task writes NVS, which a PSRAM stack must not do.
  if (xTaskCreate(readTask, "plus_vcom", 4096, nullptr, 2, nullptr) != pdPASS) {
    s_read.error = "task not started";
    s_state.store(State::Failed);
  }
}

void reportLines(void (*emit)(const char* line)) {
  char line[200];
  std::snprintf(line, sizeof(line), "vcom cache mv=%u panel=%s", static_cast<unsigned>(s_cachedMv),
                s_cachedPanel[0] ? s_cachedPanel : "-");
  emit(line);
  const State st = s_state.load();
  if (st == State::Read) {
    std::snprintf(line, sizeof(line), "vcom ble_chip mv=%u panel=%s chip=%s cache=%s", static_cast<unsigned>(s_read.mv),
                  s_read.panel, s_read.chipVersion[0] ? s_read.chipVersion : "?", s_cacheWrite);
  } else if (st == State::Failed) {
    std::snprintf(line, sizeof(line), "vcom ble_chip none (%s) chip=%s", s_read.error ? s_read.error : "?",
                  s_read.chipVersion[0] ? s_read.chipVersion : "?");
  } else {
    std::snprintf(line, sizeof(line), "vcom ble_chip %s", st == State::Reading ? "reading" : "not started");
  }
  emit(line);
  std::snprintf(line, sizeof(line), "vcom calibration mv=%u kind=%u temp=%d%s", static_cast<unsigned>(s_cal.mv),
                static_cast<unsigned>(s_cal.kind), s_cal.tempC, s_cal.tempKnown ? "C" : "?");
  emit(line);
}

bool supported() { return true; }

InUse inUse() {
  InUse u;
  u.mv = plus::vcomMv();
  switch (plus::vcomSource()) {
    case plus::VcomSource::BleChip:
    case plus::VcomSource::Factory:
      u.source = InUse::Source::Factory;
      break;
    case plus::VcomSource::Stored:
      u.source = InUse::Source::Calibrated;
      break;
    case plus::VcomSource::Command:
      u.source = InUse::Source::Test;
      break;
    default:
      u.source = InUse::Source::Default;
      break;
  }
  return u;
}

Calibration calibration() { return s_cal; }

Measurement measure(const int runs) {
  Measurement m;
  m.runs = runs;
  uint32_t sum = 0;
  uint16_t lo = 0xFFFF, hi = 0;
  for (int i = 0; i < runs; ++i) {
    plus::KickbackRun r;
    plus::measureVcomKickback(r);
    if (r.tempRead) {
      m.tempKnown = true;
      m.tempC = r.tempC;
    }
    if (r.ok) {
      ++m.okRuns;
      sum += r.mv;
      lo = std::min(lo, r.mv);
      hi = std::max(hi, r.mv);
    } else if (m.error == nullptr) {
      m.error = r.error ? r.error : "failed";
    }
    if (i + 1 < runs) vTaskDelay(pdMS_TO_TICKS(300));
  }
  if (m.okRuns > 0) {
    m.mv = static_cast<uint16_t>((sum / m.okRuns + 5) / 10 * 10);
    m.spread = static_cast<uint16_t>(hi - lo);
  }
  ESP_LOGI(TAG, "kick-back %d/%d runs, %u mV, spread %u mV, temp %d%s", m.okRuns, m.runs, static_cast<unsigned>(m.mv),
           static_cast<unsigned>(m.spread), m.tempC, m.tempKnown ? " C" : " ?");
  return m;
}

bool saveCalibration(const Calibration& cal) {
  if (!plus::storedVcomValid(cal.mv) || cal.kind == CalibrationKind::None) return false;
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return false;
  bool ok = nvs_set_u16(h, kKeyCalMv, cal.mv) == ESP_OK &&
            nvs_set_u8(h, kKeyCalKind, static_cast<uint8_t>(cal.kind)) == ESP_OK;
  if (ok && cal.tempKnown) ok = nvs_set_i8(h, kKeyCalTemp, cal.tempC) == ESP_OK;
  if (ok && !cal.tempKnown) nvs_erase_key(h, kKeyCalTemp);  // absent when it was not measured; may not exist
  ok = ok && nvs_commit(h) == ESP_OK;
  nvs_close(h);
  if (!ok) return false;
  s_cal = cal;
  plus::setVcomMv(cal.mv);
  ESP_LOGI(TAG, "VCOM calibration saved: %u mV", static_cast<unsigned>(cal.mv));
  return true;
}

bool clearCalibration() {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return false;
  nvs_erase_key(h, kKeyCalMv);
  nvs_erase_key(h, kKeyCalKind);
  nvs_erase_key(h, kKeyCalTemp);
  const bool ok = nvs_commit(h) == ESP_OK;
  nvs_close(h);
  if (!ok) return false;
  s_cal = Calibration{};
  plus::setVcomMv(0);  // the board ignores 0: back to the chip's record or 1700
  return true;
}

}  // namespace plus_vcom

#else  // not the Plus

namespace plus_vcom {
void loadCached() {}
void startRead() {}
void reportLines(void (*)(const char*)) {}
bool supported() { return false; }
InUse inUse() { return {}; }
Calibration calibration() { return {}; }
Measurement measure(int) {
  Measurement m;
  m.error = "not supported";
  return m;
}
bool saveCalibration(const Calibration&) { return false; }
bool clearCalibration() { return false; }
}  // namespace plus_vcom

#endif

namespace plus_vcom {
bool Measurement::usable() const {
  return okRuns > 0 && okRuns * 5 >= runs * 4 && spread <= 30 && mv >= 1200 && mv <= 3000;
}
}  // namespace plus_vcom
