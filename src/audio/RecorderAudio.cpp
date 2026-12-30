#include "RecorderAudio.h"

#if CROSSINK_VOICE_RECORDER

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#ifndef SIMULATOR
#include <esp_heap_caps.h>
#endif

#include "activities/audiobook/AudiobookPower.h"
#include "audio/ReadAloudService.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"
#include "platform/PlusHeadset.h"

namespace voicerec {
namespace {
constexpr uint32_t STACK_BYTES = 12 * 1024;
constexpr int PRIORITY = 5;  // as the audiobook's
constexpr int CORE = 0;
constexpr uint32_t OPENER_STACK_BYTES = 6 * 1024;  // as the audiobook's
constexpr unsigned long OUTPUT_SETTLE_MS = 15000;  // the headphones being switched to or away from

struct Opener {
  bool choose;
  const std::atomic<bool>& quit;
  bool ok = false;
  std::atomic<bool> done{false};
};

void openerEntry(void* self) {
  auto* opener = static_cast<Opener*>(self);
  if (opener->choose) {
    plus_auto_output::choose(true, &opener->quit);
  } else {
    using plus_headset::Link;
    const auto changing = [] {
      const Link link = plus_headset::link();
      return link == Link::Switching || link == Link::Scanning || link == Link::Connecting;
    };
    const unsigned long since = millis();
    while (changing() && !opener->quit.load() && millis() - since < OUTPUT_SETTLE_MS) delay(50);
  }
  opener->ok = !opener->quit.load() && plusaudio::open();
  opener->done = true;  // the caller may drop *opener now
  vTaskDelete(nullptr);
}
}  // namespace

bool openSpeaker(const bool choose, const std::atomic<bool>& quit) {
  Opener opener{choose, quit};
  TaskHandle_t handle = nullptr;
#ifdef SIMULATOR
  const bool started = xTaskCreate(openerEntry, "voice_open", OPENER_STACK_BYTES, &opener, PRIORITY, &handle) == pdPASS;
#else
  const bool started = xTaskCreatePinnedToCore(openerEntry, "voice_open", OPENER_STACK_BYTES, &opener, PRIORITY,
                                               &handle, CORE) == pdPASS;
#endif
  if (!started) return false;
  while (!opener.done.load()) delay(10);
  return opener.ok;
}

bool startAudioTask(void (*fn)(void*), const char* name, void* self) {
  TaskHandle_t handle = nullptr;
#ifdef SIMULATOR
  return xTaskCreate(fn, name, STACK_BYTES, self, PRIORITY, &handle) == pdPASS;
#else
  return xTaskCreatePinnedToCoreWithCaps(fn, name, STACK_BYTES, self, PRIORITY, &handle, CORE,
                                         MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS;
#endif
}

void endAudioTask() {
#ifdef SIMULATOR
  vTaskDelete(nullptr);
#else
  vTaskDeleteWithCaps(nullptr);
#endif
}

bool takeSpeaker() {
  audiobook::releaseSpeaker();
#if CROSSINK_TTS
  if (READ_ALOUD.isActive()) READ_ALOUD.stop();
#endif
  return !plusaudio::isOpen();
}

WavInfo openRecording(const std::string& path) {
  WavInfo info;
  auto head = makeUniqueNoThrow<uint8_t[]>(WAV_PROBE_BYTES);
  HalFile file;
  if (!head || !Storage.openFileForRead("REC", path, file)) return info;
  const int n = file.read(head.get(), WAV_PROBE_BYTES);
  info = parseWav(head.get(), n > 0 ? static_cast<size_t>(n) : 0, file.fileSize64());
  file.close();
  if (!info.needsRepair) return info;
  buildWavHeader(head.get(), info.dataBytes);
  file = Storage.open(path.c_str(), O_RDWR);
  const bool ok = file && file.seek(0) && file.write(head.get(), WAV_HEADER_BYTES) == WAV_HEADER_BYTES && file.sync();
  if (file) file.close();
  LOG_INF("REC", "%s: header put right, %lu ms (%s)", path.c_str(), static_cast<unsigned long>(info.lengthMs()),
          ok ? "saved" : "the card took no write");
  info.needsRepair = !ok;
  return info;
}

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
