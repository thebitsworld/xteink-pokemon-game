#include "PlusAutoOutput.h"

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <Logging.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "PlusAudio.h"
#include "PlusHeadset.h"
#include "PlusUsbAudio.h"

namespace plus_auto_output {
namespace {

constexpr uint32_t kUsbWaitMs = 6000;        // probe: boost, host, ~2.5 s for a device, teardown
constexpr uint32_t kBluetoothWaitMs = 10000;  // a saved headset in range links in ~3-8 s (EchoPoint's connect: 15 s)
constexpr uint32_t kSpeakerWaitMs = 3000;     // the chip back in mode 1 before PlusAudio opens
constexpr TickType_t kStep = pdMS_TO_TICKS(50);

int64_t nowMs() { return esp_timer_get_time() / 1000; }
bool cancelled(const std::atomic<bool>* cancel) { return cancel && cancel->load(); }

// USB-C earbuds: true when they play.
bool tryUsb(const std::atomic<bool>* cancel) {
  using S = plus_usb_audio::State;
  if (!plus_usb_audio::available()) return false;
  const S before = plus_usb_audio::state();
  if (before == S::Playing) return true;
  if (before != S::Off && before != S::Failed) return false;  // starting or stopping already: leave it alone
  plus_usb_audio::probe();
  const int64_t until = nowMs() + kUsbWaitMs;
  bool started = false;  // the control task took the probe (the state left Off/Failed)
  while (!cancelled(cancel) && nowMs() < until) {
    const S st = plus_usb_audio::state();
    if (st == S::Playing) return true;
    if (st == S::Starting || st == S::Waiting || st == S::Stopping) {
      started = true;
    } else if (started || nowMs() > until - kUsbWaitMs + 1000) {
      return false;  // Off or Failed after the probe ran (or it never started within a second)
    }
    vTaskDelay(kStep);
  }
  return plus_usb_audio::state() == S::Playing;
}

// The saved Bluetooth headset: true when it is linked.
bool tryBluetooth(const std::atomic<bool>* cancel) {
  if (!plus_headset::available()) return false;
  if (plus_headset::connected()) return true;
  plus_headset::Device saved;
  if (!plus_headset::saved(saved)) return false;
  const plus_headset::Link before = plus_headset::link();
  if (before != plus_headset::Link::Speaker && before != plus_headset::Link::Failed &&
      before != plus_headset::Link::Ready) {
    return false;  // a scan or a connect is already running (the Sound output screen)
  }
  LOG_INF("AOUT", "trying the saved headphones %s", saved.address);
  plus_headset::connect(saved);
  const int64_t until = nowMs() + kBluetoothWaitMs;
  while (!cancelled(cancel) && nowMs() < until) {
    if (plus_headset::connected()) return true;
    if (plus_headset::gaveUp()) break;
    vTaskDelay(kStep);
  }
  if (plus_headset::connected()) return true;
  plus_headset::stopTrying();  // not useSpeaker(): no NVS write from a PSRAM stack (the AI's tasks)
  const int64_t speakerBy = nowMs() + kSpeakerWaitMs;
  while (nowMs() < speakerBy && plus_headset::link() != plus_headset::Link::Speaker) vTaskDelay(kStep);
  return false;
}

}  // namespace

void choose(const bool bluetooth, const std::atomic<bool>* cancel) {
  if (plusaudio::isOpen()) return;  // another player has the output: it stays where it is
  if (plus_usb_audio::routing() || plus_headset::connected()) return;
  const int64_t t0 = nowMs();
  const char* where = "speaker";
  if (tryUsb(cancel)) {
    where = "USB-C earbuds";
  } else if (bluetooth && !cancelled(cancel) && tryBluetooth(cancel)) {
    where = "Bluetooth headphones";
  }
  LOG_INF("AOUT", "output: %s (chosen in %ld ms%s)", where, static_cast<long>(nowMs() - t0),
          cancelled(cancel) ? ", cancelled" : "");
}

}  // namespace plus_auto_output

#else

namespace plus_auto_output {
void choose(bool, const std::atomic<bool>*) {}
}  // namespace plus_auto_output

#endif

#if FREEINK_DEVICE_METALIO_PLUS || CROSSINK_VOICE_RECORDER  // the recorder plays in the simulator too

#include <Arduino.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "PlusAudio.h"
#include "PlusHeadset.h"

namespace plus_auto_output {
namespace {
constexpr unsigned long OUTPUT_SETTLE_MS = 15000;  // the headphones being switched to or away from
constexpr uint32_t OPENER_STACK_BYTES = 6 * 1024;  // internal RAM: NVS, UART and I2S set-up
constexpr int OPENER_PRIORITY = 5;                 // as the players'

struct Opener {
  bool pick;
  const std::atomic<bool>& quit;
  bool ok = false;
  std::atomic<bool> done{false};
};

void openerEntry(void* self) {
  auto* opener = static_cast<Opener*>(self);
  opener->ok = open(opener->pick, opener->quit);
  opener->done = true;  // the caller may drop *opener now
  vTaskDelete(nullptr);
}
}  // namespace

bool open(const bool pick, const std::atomic<bool>& quit) {
  if (pick) {
    choose(true, &quit);
  } else {
    using plus_headset::Link;
    const auto changing = [] {
      const Link link = plus_headset::link();
      return link == Link::Switching || link == Link::Scanning || link == Link::Connecting;
    };
    const unsigned long since = millis();
    while (changing() && !quit.load() && millis() - since < OUTPUT_SETTLE_MS) delay(50);
  }
  return !quit.load() && plusaudio::open();
}

bool openFromTask(const bool pick, const std::atomic<bool>& quit) {
  Opener opener{pick, quit};
  TaskHandle_t handle = nullptr;
#ifdef SIMULATOR
  const bool started =
      xTaskCreate(openerEntry, "audio_open", OPENER_STACK_BYTES, &opener, OPENER_PRIORITY, &handle) == pdPASS;
#else
  const bool started = xTaskCreatePinnedToCore(openerEntry, "audio_open", OPENER_STACK_BYTES, &opener, OPENER_PRIORITY,
                                               &handle, 0) == pdPASS;
#endif
  if (!started) return false;
  while (!opener.done.load()) {
    if (quit.load()) plusaudio::cancelOpen();  // it may be waiting for the headphones' retry rounds
    delay(10);
  }
  return opener.ok;
}

}  // namespace plus_auto_output

#endif
