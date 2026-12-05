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
std::atomic<int64_t> s_musicAtUs{0};  // when AT+PP=1 went out on this link; 0 = not on this link

// Task-only state.
bt_uart::Session* s_port = nullptr;
int64_t s_lastModeUs = 0;    // the last mode command; the chip ignores a switch sooner than MODE_GAP_MS after it
int64_t s_deadlineUs = 0;    // of the running scan or connect
bool s_musicSent = false;    // AT+PP=1 toggles: once per link, a second one pauses the stream
int64_t s_clockCheckUs = 0;  // when to look for the I2S clock after an AT+PP=1; 0 = no check due
int s_playToggles = 0;       // AT+PP=1 sent again on this link to start the clock
bool s_mode2Ack = false, s_mode1Ack = false;
// Only a link the chip makes for our AT+CONNECT plays: in 22 tries with EchoPoint on the owner's unit (2026-12-05)
// every link that played began with the chip answering AT+CONNECT with "CONNECTING"; every link the chip made by
// itself ("RECONNECT DEVICE NAME", then "CONNECT SUCCESS" with AT+CONNECT unanswered) stayed without an I2S clock.
bool s_connectSent = false;      // AT+CONNECT went out on this attempt
bool s_connectAnswered = false;  // and the chip answered "CONNECTING"
int64_t s_answerDueUs = 0;       // "CONNECTING" must come by then, else the next round; 0 = not waiting
constexpr int kConnectAnswerMs = 4000;

// Retries (owner's choice, 2026-12-05): the chip clocks I2S for a headset only some of the time (EchoPoint: 5 of 22).
// While headphones are wanted (connect() or the boot reconnect until useSpeaker(), forget(), a scan or giving up), a
// link that fails, that the chip made by itself, or that stays without a clock starts a round: EchoPoint's wake step
// 2 - the headset-mode commands again (they drop the chip's link) and AT+CONNECT. No chip power reset (it never
// linked). At most kMaxRetryRounds rounds, counted afresh after each clock seen; then back to the speaker.
constexpr int kMaxRetryRounds = 5;
constexpr int kRoundGapMs = 500;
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
void linkFailed(const char* why);

// The chip clocks I2S in mode 2 only while the headset's A2DP stream plays, and AT+PP=1 toggles play/pause: on the
// owner's unit (2026-12-05) AT+PP=1 sent every ~6 s turned BCLK on, off, on. Where a link starts (playing or paused)
// varies, so after each AT+PP=1 the clock is looked for every second for kClockWaitMs, and only then is AT+PP=1 sent
// again: sent every 1.5 s it never started.
constexpr int kClockStepMs = 1000;
constexpr int kClockWaitMs = 8000;
constexpr int kMaxPlayToggles = 2;

void sendPlay() {
  send(btmod::CMD_MUSIC_START);
  s_musicSent = true;
  s_musicAtUs.store(nowUs());
  s_clockCheckUs = nowUs() + int64_t(kClockStepMs) * 1000;
}

// A2DP music to the connected headset, as EchoPoint sends it on "CONNECT SUCCESS": AT+BTSCO=0, 20 ms, AT+PP=1.
void startMusic() {
  if (s_musicSent) return;
  s_playToggles = 0;
  send(btmod::CMD_MUSIC_PROFILE);
  pump(btmod::MUSIC_STEP_DELAY_MS);
  sendPlay();
}

void checkClock() {
  if (!s_clockCheckUs || nowUs() < s_clockCheckUs) return;
  s_clockCheckUs = 0;
  if (s_link.load() != Link::Connected) return;
  const int64_t sinceMs = (nowUs() - s_musicAtUs.load()) / 1000;
  char note[64];
  if (plusaudio::clockRunning()) {
    snprintf(note, sizeof(note), "I2S clock running, %d ms after AT+PP=1 (round %d)", static_cast<int>(sinceMs),
             s_round.load());
    trace("!", note);
    ESP_LOGI(TAG, "headphones play (round %d)", s_round.load());
    s_clockOk.store(true);
    s_round.store(0);  // a later failure starts the count again
    s_gaveUp.store(false);
    bump();
  } else if (sinceMs < kClockWaitMs) {
    s_clockCheckUs = nowUs() + int64_t(kClockStepMs) * 1000;  // not yet: look again
  } else if (s_playToggles < kMaxPlayToggles) {
    ++s_playToggles;
    trace("!", "no I2S clock: AT+PP=1 again");
    sendPlay();
  } else {
    trace("!", "no I2S clock after the last AT+PP=1");
    ESP_LOGW(TAG, "headphones connected but the chip gives no I2S clock");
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
  s_clockCheckUs = 0;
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
      if (s_connectSent && !s_connectAnswered) {
        s_connectAnswered = true;
        s_answerDueUs = 0;
        trace("!", "the chip answered AT+CONNECT");
      }
      [[fallthrough]];
    case btmod::EventType::Reconnect:
      // Repeats keep the deadline: the chip may relink in a loop without ever linking.
      if (link != Link::Scanning && link != Link::Connected && link != Link::Connecting) {
        setLink(Link::Connecting);
        s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
      }
      break;
    case btmod::EventType::Connected:
      if (s_musicSent) break;  // a repeat: a second AT+PP=1 would pause the stream
      if (s_roundDueUs) break;  // a round is coming: it drops this link
      if (!s_connectAnswered) {
        trace("!", "chip linked by itself, not for AT+CONNECT: drop it");
        s_deadlineUs = INT64_MAX;
        linkFailed("relink");
        break;
      }
      s_clockOk.store(false);
      setLink(Link::Connected);
      {
        std::lock_guard<std::mutex> lock(s_lock);
        saveHeadset(s_current, true);
      }
      ESP_LOGI(TAG, "headphones connected: %s", s_current.address);
      startMusic();
      break;
    case btmod::EventType::Disconnected:
      s_musicSent = false;
      s_musicAtUs.store(0);
      s_clockCheckUs = 0;
      s_clockOk.store(false);
      s_connectAnswered = false;  // the chip's own relink that follows plays nothing: a round instead
      s_connectSent = false;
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
    if (s_link.load() == Link::Connected && strcmp(s_current.address, wanted.address) == 0) return;
    s_current = wanted;
  }
  s_connectSent = false;
  s_connectAnswered = false;
  s_answerDueUs = 0;
  s_clockOk.store(false);
  if (!toHeadsetMode(false)) {
    linkFailed("mode 2 failed");
    return;
  }
  if (s_roundDueUs) return;  // the chip linked by itself during the mode switch: the round drops it
  // Always AT+CONNECT, as EchoPoint's wake step 2 (the only step that played on the owner's unit). The chip's own
  // relink that the mode commands start is not waited for: it never played.
  s_musicSent = false;
  s_connectSent = true;
  if (!send(command)) {
    linkFailed("AT+CONNECT not sent");
    return;
  }
  setLink(Link::Connecting);
  s_answerDueUs = nowUs() + int64_t(kConnectAnswerMs) * 1000;
  s_deadlineUs = nowUs() + int64_t(btmod::CONNECT_TIMEOUT_MS) * 1000;
}

void checkDeadlines() {
  const Link link = s_link.load();
  if (s_answerDueUs && nowUs() > s_answerDueUs) {
    s_answerDueUs = 0;
    if (!s_connectAnswered && link != Link::Connected) {
      s_deadlineUs = INT64_MAX;
      linkFailed("AT+CONNECT unanswered");
      return;
    }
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

// One retry round, EchoPoint's wake step 2: the headset-mode commands again although the chip is in mode 2 (they drop
// the link it holds), then AT+CONNECT.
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
  s_clockCheckUs = 0;
  s_clockOk.store(false);
  if (!openPort()) {
    stopWanting();
    s_gaveUp.store(true);
    setLink(Link::Failed);
    return;
  }
  setLink(Link::Switching);
  bt_uart::ForgetMode();  // toHeadsetMode() sends AT+TX=1 / AT+MODE=2 again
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
          // PlusAudio found no clock: AT+PP=1 now unless a check is already due or the clock came meanwhile.
          if (s_link.load() == Link::Connected && !s_clockCheckUs && !plusaudio::clockRunning()) {
            trace("!", "no I2S clock (audio): AT+PP=1 again");
            sendPlay();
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
      checkClock();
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
Device current() { return Device{}; }
void startScan() {}
int devices(Device*, int) { return 0; }
void connect(const Device&) {}
void ensureClock() {}
void playToggle() {}
void useSpeaker() {}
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
