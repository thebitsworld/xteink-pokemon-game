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

enum class CmdType : uint8_t { Scan, Connect, EnsureClock, Play, Speaker, LeaveScreen };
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
std::atomic<bool> s_dropped{false};   // the link went from Connected to Connecting, the stream still open
std::atomic<int64_t> s_musicAtUs{0};  // when AT+PP=1 went out on this link; 0 = not on this link

// Task-only state.
bt_uart::Session* s_port = nullptr;
int64_t s_lastModeUs = 0;    // the last mode command; the chip ignores a switch sooner than MODE_GAP_MS after it
int64_t s_deadlineUs = 0;    // of the running scan or connect
int64_t s_dropEndsUs = 0;    // until when a dropped link may come back under the open stream
bool s_musicSent = false;    // AT+PP=1 toggles: once per link, a second one pauses the stream
bool s_mode2Ack = false, s_mode1Ack = false;
bool s_roundSpeakerStep = false;  // a round's speaker step runs: a link now is not one to play on (EchoPoint: output
                                  // is the speaker then, and it ignores a link)
int s_wakeStep = -1;            // EchoPoint's wake step running (0-2), -1 = none
int64_t s_wakeCheckUs = 0;      // when the step looks for the clock
int64_t s_wakeDeadlineUs = 0;   // until when the step waits for a ready headset

// Retries (owner's choice, 2026-12-05): the chip clocks I2S for a headset only some of the time (EchoPoint: 5 of 22
// tries, each a speaker -> headphones switch and its wake steps). While headphones are wanted (connect() or the boot
// reconnect until useSpeaker(), forget(), a scan or giving up), a link that fails or whose wake steps end without a
// clock starts a round = one such EchoPoint try: speaker mode, headset mode, AT+CONNECT, the wake steps. At most
// kMaxRetryRounds rounds, counted afresh after each clock seen; then back to the speaker.
constexpr int kMaxRetryRounds = 5;
constexpr int kRoundGapMs = 500;
constexpr int kDropGraceMs = 1500;  // below the players' speaker::StallWatch
std::atomic<bool> s_want{false};         // headphones wanted: failures start rounds
std::atomic<bool> s_clockOk{false};      // the I2S clock was seen on this link
std::atomic<int> s_round{0};             // the round running (1..kMaxRetryRounds), 0 = none
std::atomic<bool> s_gaveUp{false};       // the last rounds ended on the speaker
std::atomic<uint32_t> s_cancelGen{0};    // useSpeaker()/forget() bump it: a round not yet started does not start
int64_t s_roundDueUs = 0;                // task-only: when the next round starts; 0 = none due
uint32_t s_roundCancelGen = 0;           // task-only: s_cancelGen when the round was scheduled
Device s_wantDevice;                     // task-only: the headset the rounds connect to

int64_t nowUs() { return esp_timer_get_time(); }

void bump() { s_generation.fetch_add(1, std::memory_order_relaxed); }

void setLink(Link link) {
  const Link before = s_link.exchange(link);
  if (before == link) return;
  // Out of range, switched off, or another headset picked: nobody hears what plays now.
  if (before == Link::Connected && link == Link::Connecting) s_dropEndsUs = nowUs() + int64_t(kDropGraceMs) * 1000;
  s_dropped.store(before == Link::Connected && link == Link::Connecting);
  bump();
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
void linkFailed(const char* why);

// As EchoPoint (hva-org/echopoint plus-2.2.0-echo.2, lib/hal/HalAudio.cpp), the only firmware heard playing on the
// owner's unit: AT+PP=1 once per link, on "CONNECT SUCCESS" (it toggles play/pause; EchoPoint never sends a lone one),
// then its wake steps (pollWake): step 0 looks for the clock once the headset is ready (linked, AT+PP=1 sent
// kMusicSettleMs ago); step 1 waits kWakeCheckMs and looks again; step 2 drops the link (the headset-mode commands
// again) and connects, waits for the new link (up to kWakeReconnectMs) and looks again; no clock then = this try
// failed. Every EchoPoint success on the unit came at step 2.
constexpr int kMusicSettleMs = 300;
constexpr int kWakeCheckMs = 1500;
constexpr int kWakeReadyMs = 10000;
constexpr int kWakeReconnectMs = 25000;

void doConnect(const Device& device);

void sendPlay() {
  send(btmod::CMD_MUSIC_START);
  s_musicSent = true;
  s_musicAtUs.store(nowUs());
}

void startWake() {
  if (s_wakeStep >= 0 || s_clockOk.load()) return;
  s_wakeStep = 0;
  s_wakeCheckUs = nowUs();
  s_wakeDeadlineUs = s_wakeCheckUs + int64_t(kWakeReadyMs) * 1000;
}

// A2DP music to the connected headset, as EchoPoint sends it on "CONNECT SUCCESS": AT+BTSCO=0, 20 ms, AT+PP=1.
// The first link of a try starts the wake steps (EchoPoint runs them before every stream).
void startMusic() {
  if (s_musicSent) return;
  send(btmod::CMD_MUSIC_PROFILE);
  pump(btmod::MUSIC_STEP_DELAY_MS);
  sendPlay();
  startWake();
}

bool headsetReady() {
  const int64_t at = s_musicAtUs.load();
  return s_link.load() == Link::Connected && s_musicSent && at && nowUs() - at >= int64_t(kMusicSettleMs) * 1000;
}

void pollWake() {
  if (s_wakeStep < 0 || nowUs() < s_wakeCheckUs) return;
  if (!headsetReady()) {
    if (nowUs() >= s_wakeDeadlineUs || s_link.load() == Link::Failed) {
      trace("!", "wake: headset not ready");
      s_wakeStep = -1;
      linkFailed("headset not ready");
    }
    return;
  }
  char note[64];
  if (plusaudio::clockRunning()) {
    snprintf(note, sizeof(note), "clock ok (step %d, round %d)", s_wakeStep, s_round.load());
    trace("~", note);
    ESP_LOGI(TAG, "headphones play (step %d, round %d)", s_wakeStep, s_round.load());
    s_wakeStep = -1;
    s_clockOk.store(true);
    s_round.store(0);  // a later failure starts the count again
    s_gaveUp.store(false);
    bump();
    return;
  }
  ++s_wakeStep;
  s_wakeCheckUs = nowUs() + int64_t(kWakeCheckMs) * 1000;
  s_wakeDeadlineUs = nowUs() + int64_t(kWakeReadyMs) * 1000;
  if (s_wakeStep == 1) {
    trace("!", "no clock: waiting");  // a stream just started may need a moment
  } else if (s_wakeStep == 2) {
    // Headset mode as at boot, then a connect: the step after which EchoPoint played on the owner's unit.
    trace("!", "no clock: reconnect");
    Device d;
    {
      std::lock_guard<std::mutex> lock(s_lock);
      d = s_current;
    }
    s_musicSent = false;
    s_musicAtUs.store(0);
    setLink(Link::Switching);
    bt_uart::ForgetMode();  // toHeadsetMode() sends AT+TX=1 / AT+MODE=2 again: they drop the link
    doConnect(d);
    s_wakeCheckUs = nowUs() + int64_t(kWakeCheckMs) * 1000;  // counted from the last command, as EchoPoint
    s_wakeDeadlineUs = nowUs() + int64_t(kWakeReconnectMs) * 1000;
  } else {
    trace("!", "no clock after all steps");
    ESP_LOGW(TAG, "headphones connected but the chip gives no I2S clock");
    s_wakeStep = -1;
    linkFailed("no I2S clock");
  }
}

void stopWanting() {
  s_want.store(false);
  s_round.store(0);
  s_roundDueUs = 0;
  bump();
}

// A link that failed or plays nothing: the next round while headphones are wanted, else back to the speaker.
void linkFailed(const char* why) {
  s_wakeStep = -1;
  if (!s_want.load()) {
    disconnectedToSpeaker();
    setLink(Link::Failed);
    return;
  }
  if (s_roundDueUs) return;  // one is due already
  if (s_round.load() >= kMaxRetryRounds) {
    char note[64];
    snprintf(note, sizeof(note), "%s after %d rounds: back to the speaker", why, kMaxRetryRounds);
    trace("!", note);
    ESP_LOGW(TAG, "headphones: %s after %d rounds, speaker", why, kMaxRetryRounds);
    stopWanting();
    s_gaveUp.store(true);
    disconnectedToSpeaker();
    return;
  }
  char note[64];
  snprintf(note, sizeof(note), "%s: round %d of %d next", why, s_round.load() + 1, kMaxRetryRounds);
  trace("!", note);
  s_roundCancelGen = s_cancelGen.load();
  s_roundDueUs = nowUs() + int64_t(kRoundGapMs) * 1000;
}

// A name the chip gave for an address (scan line): the current and the saved headset take it when they have none
// (one connected over serial by address alone was saved nameless and showed as "unnamed" everywhere). Under s_lock.
void learnName(const char* address, const char* name) {
  if (strcmp(s_current.address, address) == 0 && strcmp(s_current.name, name) != 0) {
    snprintf(s_current.name, sizeof(s_current.name), "%s", name);
  }
  Device saved;
  bool prefer = false;
  if (loadHeadset(saved, prefer) && strcmp(saved.address, address) == 0 && strcmp(saved.name, name) != 0) {
    snprintf(saved.name, sizeof(saved.name), "%s", name);
    saveHeadset(saved, prefer);
  }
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
      if (event.name[0]) learnName(event.address, event.name);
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
      // As EchoPoint: also the chip retrying a link it lost; the link that follows gets its own AT+PP=1.
      s_musicSent = false;
      s_musicAtUs.store(0);
      s_clockOk.store(false);
      // Repeats keep the deadline: the chip may relink in a loop without ever linking.
      if (link != Link::Scanning && link != Link::Connecting) {
        setLink(Link::Connecting);
        s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
      }
      break;
    case btmod::EventType::Connected:
      if (s_musicSent) break;  // a repeat: a second AT+PP=1 would pause the stream
      if (s_roundSpeakerStep || (!s_want.load() && (link == Link::Speaker || link == Link::Failed))) {
        trace("!", "late connect ignored");
        break;
      }
      s_clockOk.store(false);
      if (link != Link::Scanning) setLink(Link::Connected);
      {
        std::lock_guard<std::mutex> lock(s_lock);
        Device saved;
        bool prefer = false;
        if (!s_current.name[0] && loadHeadset(saved, prefer) && strcmp(saved.address, s_current.address) == 0) {
          snprintf(s_current.name, sizeof(s_current.name), "%s", saved.name);  // never save over a name with none
        }
        saveHeadset(s_current, true);
      }
      ESP_LOGI(TAG, "headphones connected: %s", s_current.address);
      startMusic();
      break;
    case btmod::EventType::Disconnected:
      s_musicSent = false;
      s_musicAtUs.store(0);
      s_clockOk.store(false);
      // As EchoPoint: the chip stays in mode 2 and retries the link itself ("RECONNECT"); back to the speaker only if
      // nothing comes within CONNECT_TIMEOUT_MS (checkDeadlines). Fewer mode switches, which this chip handles badly.
      // Only a link that was up starts the deadline: "REMOTE DISCON" came dozens of times a second on the owner's unit
      // when the headset refused the chip's key, and each must not push the deadline on.
      if (link == Link::Connected) {
        setLink(Link::Connecting);
        s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
      }
      break;
    case btmod::EventType::ConnectTimeout:
      if (link == Link::Connecting) {
        s_musicSent = false;
        linkFailed("connect timeout");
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
      static constexpr char kRelink[] = "RECONNECT DEVICE NAME:";
      if (strncmp(line, kRelink, sizeof(kRelink) - 1) == 0 && line[sizeof(kRelink) - 1]) {
        std::lock_guard<std::mutex> lock(s_lock);
        if (!s_current.name[0]) snprintf(s_current.name, sizeof(s_current.name), "%s", line + sizeof(kRelink) - 1);
      }
      handleEvent(btmod::parseLine(line));
    }
  } while (nowUs() < until);
}

// The role command (AT+TX=1 before mode 2, AT+RX=2 before mode 1) once, then ROLE_TO_MODE_DELAY_MS, as EchoPoint.
bool sendRole(const char* role) {
  if (!send(role)) return false;
  pump(btmod::ROLE_TO_MODE_DELAY_MS);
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
  s_wakeStep = -1;
  s_musicAtUs.store(0);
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
  Device wanted = device;
  Device saved;
  bool prefer = false;
  if (!wanted.name[0] && loadHeadset(saved, prefer) && strcmp(saved.address, wanted.address) == 0) {
    snprintf(wanted.name, sizeof(wanted.name), "%s", saved.name);
  }
  {
    std::lock_guard<std::mutex> lock(s_lock);
    for (int i = 0; !wanted.name[0] && i < s_deviceCount; ++i) {
      if (strcmp(s_devices[i].address, wanted.address) == 0) {
        snprintf(wanted.name, sizeof(wanted.name), "%s", s_devices[i].name);
      }
    }
    if (s_link.load() == Link::Connected && strcmp(s_current.address, wanted.address) == 0) return;
    s_current = wanted;
  }
  s_clockOk.store(false);
  if (!toHeadsetMode(false)) {
    linkFailed("mode 2 failed");
    return;
  }
  if (s_link.load() == Link::Connected) return;  // the chip's own relink finished during the mode switch: music sent
  // Always AT+CONNECT, as EchoPoint's connect(), even while the chip relinks by itself after the mode commands.
  s_musicSent = false;
  s_musicAtUs.store(0);
  if (!send(command)) {
    linkFailed("AT+CONNECT not sent");
    return;
  }
  setLink(Link::Connecting);
  s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
}

void checkDeadlines() {
  const Link link = s_link.load();
  if (s_dropped.load() && nowUs() > s_dropEndsUs) {
    ESP_LOGW(TAG, "headphones gone: the stream is closed");
    plusaudio::releaseForModeSwitch();  // the players pause
    s_dropped.store(false);
  }

  if ((link == Link::Scanning || link == Link::Connecting) && nowUs() > s_deadlineUs) {
    if (link == Link::Scanning) {
      setLink(Link::Ready);
    } else {
      ESP_LOGW(TAG, "connect timed out");
      s_deadlineUs = INT64_MAX;  // linkFailed() may only schedule a round: no second timeout meanwhile
      linkFailed("no link");
    }
  }
}

bool openPort() {
  if (s_port) return true;
  s_port = new bt_uart::Session(kPortWaitMs);
  if (s_port->ok()) return true;
  ESP_LOGW(TAG, "chip port busy");
  delete s_port;
  s_port = nullptr;
  return false;
}

// One retry round = one EchoPoint try as counted on the owner's unit: Audio Output to the speaker (mode 1), back to
// the headphones (mode 2, AT+CONNECT), then the wake steps once the link plays.
void runRound() {
  s_roundDueUs = 0;
  if (!s_want.load() || s_roundCancelGen != s_cancelGen.load()) return;
  const int round = s_round.fetch_add(1) + 1;
  bump();
  char note[48];
  snprintf(note, sizeof(note), "retry round %d of %d", round, kMaxRetryRounds);
  trace("!", note);
  ESP_LOGW(TAG, "headphones: %s", note);
  s_musicSent = false;
  s_musicAtUs.store(0);
  s_wakeStep = -1;
  s_clockOk.store(false);
  if (!openPort()) {
    stopWanting();
    s_gaveUp.store(true);
    setLink(Link::Failed);
    return;
  }
  setLink(Link::Switching);
  s_roundSpeakerStep = true;
  toSpeakerMode();
  s_roundSpeakerStep = false;
  s_musicSent = false;
  setLink(Link::Switching);
  doConnect(s_wantDevice);
}

void task(void*) {
  for (;;) {
    Cmd cmd;
    const TickType_t wait = (s_port || s_roundDueUs) ? pdMS_TO_TICKS(20) : portMAX_DELAY;
    if (xQueueReceive(s_queue, &cmd, wait) == pdTRUE) {
      if (!openPort()) {
        if (cmd.type == CmdType::Connect || cmd.type == CmdType::Scan) stopWanting();
        setLink(Link::Failed);
        continue;
      }
      switch (cmd.type) {
        case CmdType::Scan:
          stopWanting();
          s_gaveUp.store(false);
          doScan();
          break;
        case CmdType::Connect:
          s_want.store(true);
          s_round.store(0);
          s_roundDueUs = 0;
          s_gaveUp.store(false);
          s_wantDevice = cmd.device;
          doConnect(cmd.device);
          break;
        case CmdType::EnsureClock:
          // PlusAudio found no clock: EchoPoint's wakeOutput() - the wake steps, unless they run already.
          if (s_link.load() == Link::Connected && !plusaudio::clockRunning()) {
            s_clockOk.store(false);
            startWake();
          }
          break;
        case CmdType::Play:
          if (s_link.load() == Link::Connected) sendPlay();
          break;
        case CmdType::Speaker:
          stopWanting();
          s_gaveUp.store(false);
          disconnectedToSpeaker();
          break;
        case CmdType::LeaveScreen: {
          const Link link = s_link.load();
          if (link != Link::Connected && link != Link::Connecting && !s_want.load()) disconnectedToSpeaker();
          break;
        }
      }
    }
    if (s_roundDueUs && nowUs() >= s_roundDueUs) runRound();
    if (s_port) {
      pump(0);
      pollWake();
      checkDeadlines();
      const Link link = s_link.load();
      // Speaker in use and nothing running: let the port go (PlusAudio may need it for mode 1).
      if (bt_uart::CurrentMode() != 2 && (link == Link::Speaker || link == Link::Failed) && !s_want.load() &&
          !s_roundDueUs && uxQueueMessagesWaiting(s_queue) == 0) {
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
bool dropped() { return s_dropped.load(); }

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

void playToggle() {
  if (s_link.load() == Link::Connected) post(CmdType::Play);
}

void ensureClock() {
  if (s_link.load() == Link::Connected) post(CmdType::EnsureClock);
}

void useSpeaker() {
  s_cancelGen.fetch_add(1);
  s_want.store(false);  // at once: plusaudio::open() stops waiting for the rounds
  savePrefer(false);
  post(CmdType::Speaker);
}

void stopTrying() {
  s_cancelGen.fetch_add(1);
  s_want.store(false);
  post(CmdType::Speaker);
}

void forget() {
  nvs_handle_t h;
  if (nvs_open(kNs, NVS_READWRITE, &h) == ESP_OK) {
    nvs_erase_all(h);
    nvs_commit(h);
    nvs_close(h);
  }
  s_cancelGen.fetch_add(1);
  s_want.store(false);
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
  const int64_t at = s_musicAtUs.load();
  return at ? (nowUs() - at) / 1000 : -1;
}

int retryRound() { return s_round.load(); }
int maxRetryRounds() { return kMaxRetryRounds; }
bool gaveUp() { return s_gaveUp.load(); }
bool waitingForSound() { return s_want.load() && !s_clockOk.load(); }

}  // namespace plus_headset

#else  // not the Plus

namespace plus_headset {
bool available() { return false; }
void begin() {}
Link link() { return Link::Speaker; }
uint32_t generation() { return 0; }
bool connected() { return false; }
bool dropped() { return false; }
Device current() { return Device{}; }
void startScan() {}
int devices(Device*, int) { return 0; }
void connect(const Device&) {}
void ensureClock() {}
void playToggle() {}
void useSpeaker() {}
void stopTrying() {}
void forget() {}
bool saved(Device&) { return false; }
void leaveScreen() {}
int64_t musicStartedMsAgo() { return -1; }
int retryRound() { return 0; }
int maxRetryRounds() { return 0; }
bool gaveUp() { return false; }
bool waitingForSound() { return false; }
}  // namespace plus_headset

#endif
