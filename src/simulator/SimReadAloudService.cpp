#include "audio/ReadAloudService.h"

// Read aloud in the simulator (pokemon-metalio-plus-simulator): no engine and no sound. Each sentence "plays" for a
// time that follows its length, so following, page moves, chapter changes and the screen-off mode run as on the Plus.
// CROSSINK_SIM_TTS_CHAR_MS: milliseconds a byte of text takes (default 60).

#if CROSSINK_TTS && defined(SIMULATOR)

#include <Arduino.h>
#include <Logging.h>

#include <cstdlib>
#include <cstring>
#include <deque>

namespace readaloud {
namespace {
struct Utterance {
  uint32_t id;
  uint32_t ms;
};
std::deque<Utterance> queue;  // main loop only; the front one is heard
unsigned long lastTickMs = 0;
uint32_t playedMs = 0;  // of the front one

uint32_t charMs() {
  const char* value = std::getenv("CROSSINK_SIM_TTS_CHAR_MS");
  return value ? static_cast<uint32_t>(std::strtoul(value, nullptr, 10)) : 60;
}
}  // namespace

ReadAloudService& ReadAloudService::instance() {
  static ReadAloudService service;
  return service;
}

void ReadAloudService::logBoot() {}
const char* ReadAloudService::voiceFileName(VoiceId) { return "simulator.vtts"; }
Error ReadAloudService::prepare(const Config&) const { return Error::None; }

Error ReadAloudService::start(const Config& config) {
  stop();
  config_ = config;
  userPaused_ = false;
  ++generation_;
  lastTickMs = millis();
  state_ = State::Active;
  LOG_INF("TTS", "Simulated voice: session open");
  return Error::None;
}

void ReadAloudService::stop() {
  if (state_.load() == State::Idle) return;
  state_ = State::Idle;
  queue.clear();
  pending_ = 0;
  playedMs = 0;
  playing_ = UINT64_MAX;
  LOG_INF("TTS", "Simulated voice: session closed");
}

void ReadAloudService::pause() {
  if (isActive()) userPaused_ = true;
}

void ReadAloudService::resume() { userPaused_ = false; }

void ReadAloudService::tick() {
  const unsigned long now = millis();
  const uint32_t elapsed = now - lastTickMs;
  lastTickMs = now;
  if (!isActive() || isPaused() || queue.empty()) return;
  const uint64_t heard = (static_cast<uint64_t>(generation_.load()) << 32) | queue.front().id;
  if (playing_.exchange(heard) != heard) return;
  playedMs += elapsed;
  if (playedMs < queue.front().ms) return;
  queue.pop_front();
  playedMs = 0;
  pending_ = static_cast<int32_t>(queue.size());
}

bool ReadAloudService::enqueue(const SpeechItem& utterance) {
  if (!isActive()) return false;
  const size_t length = std::strlen(utterance.text);
  queue.push_back({utterance.id, length ? static_cast<uint32_t>(length) * charMs() : utterance.silenceMs});
  pending_ = static_cast<int32_t>(queue.size());
  return true;
}

uint32_t ReadAloudService::flush() {
  queue.clear();
  pending_ = 0;
  playedMs = 0;
  return ++generation_;
}

Playing ReadAloudService::playing() const {
  const uint64_t packed = playing_.load();
  if (packed == UINT64_MAX) return {};
  return {static_cast<uint32_t>(packed >> 32), static_cast<uint32_t>(packed & 0xFFFFFFFFu), true};
}

bool ReadAloudService::isSynthesizingOrPlaying() const { return isActive() && !isPaused() && outstanding() > 0; }
bool ReadAloudService::speechBufferBelow(uint32_t) const { return false; }
uint8_t ReadAloudService::loadPercent() const { return 100; }

}  // namespace readaloud

#endif
