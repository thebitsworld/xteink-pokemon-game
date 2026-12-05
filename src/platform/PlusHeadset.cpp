// xteink-pokemon: see PlusHeadset.h.
#include "PlusHeadset.h"

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <BtModuleProtocol.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <nvs.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>

#include "PlusAudio.h"
#include "PlusBtUart.h"

#define TAG "PlusHeadset"

namespace plus_headset {
namespace {

namespace btmod = metalio_bt;

constexpr char kNs[] = "plus_hs";
constexpr int kPortWaitMs = 5000;  // a mode-1 exchange of PlusAudio may hold the port this long

enum class CmdType : uint8_t { Scan, Connect, Speaker, LeaveScreen };
struct Cmd {
  CmdType type;
  Device device;
};

QueueHandle_t s_queue = nullptr;
TaskHandle_t s_task = nullptr;
std::mutex s_lock;  // s_devices, s_current
Device s_devices[kMaxDevices];
int s_deviceCount = 0;
Device s_current;
std::atomic<Link> s_link{Link::Speaker};
std::atomic<uint32_t> s_generation{0};
std::atomic<int64_t> s_musicAtUs{0};  // when AT+PP=1 went out on this link; 0 = not on this link
std::atomic<int64_t> s_musicDueUs{0};  // connected, music commands not sent yet: send by then; 0 = none due

// Task-only state.
bt_uart::Session* s_port = nullptr;
int64_t s_lastModeUs = 0;    // the last mode command; the chip ignores a switch sooner than MODE_GAP_MS after it
int64_t s_deadlineUs = 0;    // of the running scan or connect
bool s_musicSent = false;    // AT+PP=1 toggles: once per link, a second one pauses the stream
bool s_mode2Ack = false, s_mode1Ack = false;
char s_roleReply = 0;  // the digit of the last "AT+TX=<d>" / "AT+RX=<d>" reply, 0 = none since cleared

int64_t nowUs() { return esp_timer_get_time(); }

void bump() { s_generation.fetch_add(1, std::memory_order_relaxed); }

void setLink(Link link) {
  if (s_link.exchange(link) != link) bump();
}

void trace(const char* dir, const char* line) {
#if CROSSINK_SERIAL_INPUT
  esp_rom_printf("[BTHS] %s %s\n", dir, line);
#else
  (void)dir;
  ESP_LOGD(TAG, "%s %s", dir, line);
#endif
}

// ---- NVS: the saved headset ----

void saveHeadset(const Device& d, bool prefer) {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_str(h, "addr", d.address);
  nvs_set_str(h, "name", d.name);
  nvs_set_u8(h, "prefer", prefer ? 1 : 0);
  nvs_commit(h);
  nvs_close(h);
}

void savePrefer(bool prefer) {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return;
  nvs_set_u8(h, "prefer", prefer ? 1 : 0);
  nvs_commit(h);
  nvs_close(h);
}

bool loadHeadset(Device& d, bool& prefer) {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READONLY, &h) != ESP_OK) return false;
  size_t len = sizeof(d.address);
  bool ok = nvs_get_str(h, "addr", d.address, &len) == ESP_OK && btmod::isValidAddress(d.address);
  len = sizeof(d.name);
  if (nvs_get_str(h, "name", d.name, &len) != ESP_OK) d.name[0] = 0;
  uint8_t p = 0;
  nvs_get_u8(h, "prefer", &p);
  prefer = p != 0;
  nvs_close(h);
  return ok;
}

// ---- the chip ----

bool send(const char* line) {
  char shown[48];
  snprintf(shown, sizeof(shown), "%.*s", static_cast<int>(strcspn(line, "\r\n")), line);
  trace(">", shown);
  return s_port && s_port->Send(line, true);
}

void disconnectedToSpeaker();
void pump(int ms);

// A2DP music to the connected headset, the vendor's sequence: AT+BTSCO=0, 200 ms, AT+PP=1 (once per link: it toggles).
void startMusic() {
  s_musicDueUs.store(0);
  if (s_musicSent) return;
  s_musicSent = true;
  send(btmod::CMD_MUSIC_PROFILE);
  pump(btmod::MUSIC_STEP_DELAY_MS);
  send(btmod::CMD_MUSIC_START);
  s_musicAtUs.store(nowUs());
}

void handleEvent(const btmod::Event& event) {
  const Link link = s_link.load();
  switch (event.type) {
    case btmod::EventType::ModeSet:
      if (event.mode == 2) s_mode2Ack = true;
      if (event.mode == 1) s_mode1Ack = true;
      break;
    case btmod::EventType::DeviceFound: {
      std::lock_guard<std::mutex> lock(s_lock);
      for (int i = 0; i < s_deviceCount; ++i) {
        if (strcmp(s_devices[i].address, event.address) == 0) {
          if (event.name[0]) snprintf(s_devices[i].name, sizeof(s_devices[i].name), "%s", event.name);
          bump();
          return;
        }
      }
      if (s_deviceCount < kMaxDevices) {
        Device& d = s_devices[s_deviceCount++];
        snprintf(d.address, sizeof(d.address), "%s", event.address);
        snprintf(d.name, sizeof(d.name), "%s", event.name);
        bump();
      }
      break;
    }
    case btmod::EventType::ScanDone:
      if (link == Link::Scanning) setLink(Link::Ready);
      break;
    case btmod::EventType::Connecting:
    case btmod::EventType::Reconnect:
      if (link != Link::Scanning && link != Link::Connected) {
        setLink(Link::Connecting);
        s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
      }
      break;
    case btmod::EventType::Connected:
      if (s_musicSent || s_musicDueUs.load()) break;  // a repeat
      // The music commands follow "SLC CONNECT SUCCESS" (or MUSIC_AFTER_CONNECT_MS), as late as the vendor's
      // firmware sends them (on a user action), not at once after the connect.
      s_musicDueUs.store(nowUs() + int64_t(btmod::MUSIC_AFTER_CONNECT_MS) * 1000);
      setLink(Link::Connected);
      {
        std::lock_guard<std::mutex> lock(s_lock);
        saveHeadset(s_current, true);
      }
      ESP_LOGI(TAG, "headphones connected: %s", s_current.address);
      break;
    case btmod::EventType::ServiceLinkUp:
      if (s_musicDueUs.load()) startMusic();
      break;
    case btmod::EventType::Disconnected:
      s_musicSent = false;
      s_musicAtUs.store(0);
      s_musicDueUs.store(0);
      if (link == Link::Connected || link == Link::Connecting) disconnectedToSpeaker();
      break;
    case btmod::EventType::ConnectTimeout:
      if (link == Link::Connecting) {
        s_musicSent = false;
        disconnectedToSpeaker();
        setLink(Link::Failed);
      }
      break;
    default:
      break;
  }
}

// Reads and handles the chip's lines for `ms` (at least one poll).
void pump(int ms) {
  if (!s_port) {
    vTaskDelay(pdMS_TO_TICKS(ms));
    return;
  }
  const int64_t until = nowUs() + int64_t(ms) * 1000;
  char line[128];
  do {
    if (s_port->ReadLine(line, sizeof(line), 10)) {
      trace("<", line);
      if ((strncmp(line, "AT+TX=", 6) == 0 || strncmp(line, "AT+RX=", 6) == 0) && line[6]) s_roleReply = line[6];
      handleEvent(btmod::parseLine(line));
    }
  } while (nowUs() < until);
}

// The role command (AT+TX=1 before mode 2, AT+RX=2 before mode 1) flips a flag in the V1.00 chip, answered as
// "AT+TX=0"/"AT+TX=1" (or AT+RX=...) in turn: after a "=1" answer the mode command is never acknowledged, and after
// AT+MODE=2 the chip went silent on its UART until its power was cut (owner's unit, 2026-12-05, every other switch).
// So the role command goes out again until the chip answers "=0".
bool sendRole(const char* role) {
  for (int attempt = 0; attempt < 3; ++attempt) {
    s_roleReply = 0;
    if (!send(role)) return false;
    pump(btmod::ROLE_TO_MODE_DELAY_MS);
    if (s_roleReply != '1') return true;  // "=0", or no answer: go on as before
    ESP_LOGW(TAG, "role answered 1: sending it again");
  }
  return true;
}

void waitModeGap() {
  const int64_t ready = s_lastModeUs + int64_t(btmod::MODE_GAP_MS) * 1000;
  if (s_lastModeUs && nowUs() < ready) pump(static_cast<int>((ready - nowUs()) / 1000) + 1);
}

bool toHeadsetMode(bool forScan) {
  if (bt_uart::CurrentMode() == 2) return true;
  setLink(Link::Switching);
  waitModeGap();
  s_musicSent = false;
  s_mode2Ack = false;
  plusaudio::releaseForModeSwitch();  // a mode-1 stream ends: the chip's clock goes away
  if (!sendRole(btmod::CMD_HEADSET_ROLE)) return false;
  if (!send(btmod::CMD_HEADSET_MODE)) return false;
  s_lastModeUs = nowUs();
  bt_uart::SetMode(2);
  // The chip may never say "SET MODE 2"; a scan waits for it a little longer than a connect.
  const int64_t until = nowUs() + int64_t(forScan ? btmod::SCAN_MODE_WAIT_MS : btmod::HEADSET_MODE_SETTLE_MS) * 1000;
  while (!s_mode2Ack && nowUs() < until) pump(20);
  return true;
}

bool toSpeakerMode() {
  if (bt_uart::CurrentMode() == 1) return true;
  waitModeGap();
  s_musicSent = false;
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (attempt) pump(1000);
    s_mode1Ack = false;
    plusaudio::releaseForModeSwitch();  // a mode-2 stream drives the clock pins, which the chip takes back in mode 1
    if (!sendRole(btmod::CMD_SPEAKER_ROLE)) break;
    if (!send(btmod::CMD_SPEAKER_MODE)) break;
    s_lastModeUs = nowUs();
    const int64_t until = nowUs() + 1000 * 1000;
    while (!s_mode1Ack && nowUs() < until) pump(20);
    if (s_mode1Ack) {
      bt_uart::SetMode(1);
      return true;
    }
  }
  // Unconfirmed: PlusAudio sets mode 1 itself when it next opens.
  ESP_LOGW(TAG, "mode 1 not confirmed");
  bt_uart::SetMode(0);
  return false;
}

void disconnectedToSpeaker() {
  s_musicAtUs.store(0);
  s_musicDueUs.store(0);
  setLink(Link::Switching);
  toSpeakerMode();
  setLink(Link::Speaker);
}

void doScan() {
  {
    std::lock_guard<std::mutex> lock(s_lock);
    s_deviceCount = 0;
  }
  bump();
  if (!toHeadsetMode(true) || !send(btmod::CMD_SCAN)) {
    setLink(Link::Failed);
    return;
  }
  setLink(Link::Scanning);
  s_deadlineUs = nowUs() + int64_t(btmod::SCAN_TIMEOUT_MS) * 1000;
}

void doConnect(const Device& device) {
  char command[32];
  if (btmod::formatConnect(device.address, command, sizeof(command)) == 0) return;
  {
    std::lock_guard<std::mutex> lock(s_lock);
    if (s_link.load() == Link::Connected && strcmp(s_current.address, device.address) == 0) return;
    s_current = device;
  }
  if (!toHeadsetMode(false) || !send(command)) {
    disconnectedToSpeaker();
    setLink(Link::Failed);
    return;
  }
  s_musicSent = false;
  setLink(Link::Connecting);
  s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
}

void checkDeadlines() {
  const Link link = s_link.load();
  if ((link == Link::Scanning || link == Link::Connecting) && nowUs() > s_deadlineUs) {
    if (link == Link::Scanning) {
      setLink(Link::Ready);
    } else {
      ESP_LOGW(TAG, "connect timed out");
      disconnectedToSpeaker();
      setLink(Link::Failed);
    }
  }
}

void task(void*) {
  for (;;) {
    Cmd cmd;
    const TickType_t wait = s_port ? pdMS_TO_TICKS(20) : portMAX_DELAY;
    if (xQueueReceive(s_queue, &cmd, wait) == pdTRUE) {
      if (!s_port) {
        s_port = new bt_uart::Session(kPortWaitMs);
        if (!s_port->ok()) {
          ESP_LOGW(TAG, "chip port busy");
          delete s_port;
          s_port = nullptr;
          setLink(Link::Failed);
          continue;
        }
      }
      switch (cmd.type) {
        case CmdType::Scan:
          doScan();
          break;
        case CmdType::Connect:
          doConnect(cmd.device);
          break;
        case CmdType::Speaker:
          disconnectedToSpeaker();
          break;
        case CmdType::LeaveScreen: {
          const Link link = s_link.load();
          if (link != Link::Connected && link != Link::Connecting) disconnectedToSpeaker();
          break;
        }
      }
    }
    if (s_port) {
      pump(0);
      const int64_t due = s_musicDueUs.load();
      if (due && nowUs() >= due) startMusic();
      checkDeadlines();
      const Link link = s_link.load();
      // Speaker in use and nothing running: let the port go (PlusAudio may need it for mode 1).
      if (bt_uart::CurrentMode() != 2 && (link == Link::Speaker || link == Link::Failed) &&
          uxQueueMessagesWaiting(s_queue) == 0) {
        delete s_port;
        s_port = nullptr;
      }
    }
  }
}

void post(CmdType type, const Device* device = nullptr) {
  if (!s_queue) {
    s_queue = xQueueCreate(4, sizeof(Cmd));
    if (!s_queue) return;
  }
  if (!s_task && xTaskCreate(task, "bt_headset", 4096, nullptr, 3, &s_task) != pdPASS) {
    s_task = nullptr;
    ESP_LOGE(TAG, "task start failed");
    return;
  }
  Cmd cmd{type, {}};
  if (device) cmd.device = *device;
  xQueueSend(s_queue, &cmd, pdMS_TO_TICKS(100));
}

}  // namespace

bool available() { return true; }

void begin() {
  Device saved;
  bool prefer = false;
  if (loadHeadset(saved, prefer) && prefer) {
    ESP_LOGI(TAG, "reconnecting the saved headphones %s", saved.address);
    post(CmdType::Connect, &saved);
  }
}

Link link() { return s_link.load(); }
uint32_t generation() { return s_generation.load(); }
bool connected() { return s_link.load() == Link::Connected; }

Device current() {
  std::lock_guard<std::mutex> lock(s_lock);
  return s_current;
}

void startScan() { post(CmdType::Scan); }

int devices(Device* out, int max) {
  std::lock_guard<std::mutex> lock(s_lock);
  const int n = s_deviceCount < max ? s_deviceCount : max;
  for (int i = 0; i < n; ++i) out[i] = s_devices[i];
  return n;
}

void connect(const Device& device) { post(CmdType::Connect, &device); }

void useSpeaker() {
  savePrefer(false);
  post(CmdType::Speaker);
}

void forget() {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) == ESP_OK) {
    nvs_erase_all(h);
    nvs_commit(h);
    nvs_close(h);
  }
  post(CmdType::Speaker);
}

bool saved(Device& out) {
  bool prefer = false;
  return loadHeadset(out, prefer);
}

void leaveScreen() {
  if (s_task) post(CmdType::LeaveScreen);
}

int64_t musicStartedMsAgo() {
  if (s_musicDueUs.load()) return -2;
  const int64_t at = s_musicAtUs.load();
  return at ? (nowUs() - at) / 1000 : -1;
}

}  // namespace plus_headset

#else  // not the Plus

namespace plus_headset {
bool available() { return false; }
void begin() {}
Link link() { return Link::Speaker; }
uint32_t generation() { return 0; }
bool connected() { return false; }
Device current() { return Device{}; }
void startScan() {}
int devices(Device*, int) { return 0; }
void connect(const Device&) {}
void useSpeaker() {}
void forget() {}
bool saved(Device&) { return false; }
void leaveScreen() {}
int64_t musicStartedMsAgo() { return -1; }
}  // namespace plus_headset

#endif
