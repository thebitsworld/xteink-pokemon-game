#include "PlusVcom.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <BoardMetalioPlus.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs.h>

#include <atomic>
#include <cstdio>
#include <cstring>

#include "PlusAudio.h"

namespace plus_vcom {
namespace {

constexpr const char* TAG = "PlusVcom";
constexpr const char* kNs = "plus_vcom";
constexpr const char* kKeyMv = "mv";
constexpr const char* kKeyPanel = "panel";

namespace plus = freeink::metalio_plus;

enum class State : uint8_t { NotStarted, Reading, Read, Failed };

std::atomic<State> s_state{State::NotStarted};
uint16_t s_cachedMv = 0;  // from NVS at boot, 0 = none
char s_cachedPanel[80] = {};
plusaudio::PanelCalibration s_read;  // written by the task before s_state turns Read / Failed
const char* s_cacheWrite = "";       // "", "saved", "unchanged", "failed"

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
  vTaskDelete(nullptr);
}

}  // namespace

void loadCached() {
  static bool done = false;
  if (done) return;
  done = true;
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
}

}  // namespace plus_vcom

#else  // not the Plus

namespace plus_vcom {
void loadCached() {}
void startRead() {}
void reportLines(void (*)(const char*)) {}
}  // namespace plus_vcom

#endif
