#include "platform/PlusAudio.h"

// The Plus's microphone and speaker in the simulator, for the voice recorder (PLAN 128): the microphone hears a tone
// that swells and fades, the speaker takes samples and plays them into nothing, both at the pace of the clock.
// available() stays false, so everything else that asks for the speaker goes on without it. CROSSINK_SIM_AUDIO_OPEN_MS:
// how long open() takes; releaseForModeSwitch() closes it under whoever uses it, as choosing another output does.

#if CROSSINK_VOICE_RECORDER && defined(SIMULATOR)

#include <Arduino.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <mutex>

#include "CrossPointSettings.h"

namespace plusaudio {
namespace {
constexpr size_t CAPTURE_QUEUE = kRate * 6;  // as PlusAudio.cpp
constexpr size_t PLAY_QUEUE = kRate * 4;

std::mutex mutex;
std::atomic<bool> speakerThere{false};
std::atomic<uint32_t> cancels{0};
bool opened = false;
bool capturing = false;
unsigned long capturedFrom = 0;
uint64_t taken = 0;  // samples read or lost since captureStart()
size_t lost = 0;
size_t queued = 0;  // at playedTo
unsigned long playedTo = 0;

// Samples the microphone has delivered and nobody took; the oldest are kept and the rest lost, as in a full queue.
size_t waiting() {
  if (!capturing) return 0;
  const uint64_t heard = static_cast<uint64_t>(millis() - capturedFrom) * kRate / 1000;
  const size_t behind = static_cast<size_t>(heard - std::min(heard, taken));
  if (behind <= CAPTURE_QUEUE) return behind;
  lost += behind - CAPTURE_QUEUE;
  taken += behind - CAPTURE_QUEUE;
  return CAPTURE_QUEUE;
}

size_t pending() {
  const unsigned long now = millis();
  queued -= std::min<size_t>(queued, static_cast<size_t>(now - playedTo) * kRate / 1000);
  playedTo = now;
  return queued;
}
}  // namespace

bool available() { return speakerThere.load(); }
void simulatorSetAvailable(const bool on) { speakerThere = on; }
bool open() {
  if (isOpen()) return true;
  static const char* slow = std::getenv("CROSSINK_SIM_AUDIO_OPEN_MS");
  const uint32_t before = cancels.load();
  const unsigned long since = millis();
  while (slow && millis() - since < std::strtoul(slow, nullptr, 10)) {
    if (cancels.load() != before) return false;
    delay(5);
  }
  std::lock_guard<std::mutex> lock(mutex);
  if (opened) return true;
  opened = true;
  capturing = false;
  queued = 0;
  playedTo = millis();
  return true;
}
void cancelOpen() { cancels.fetch_add(1); }
void close() {
  std::lock_guard<std::mutex> lock(mutex);
  opened = capturing = false;
  queued = 0;
}
bool isOpen() {
  std::lock_guard<std::mutex> lock(mutex);
  return opened;
}

bool captureStart() {
  std::lock_guard<std::mutex> lock(mutex);
  if (!opened) return false;
  capturing = true;
  capturedFrom = millis();
  taken = 0;
  lost = 0;
  return true;
}
void captureStop() {
  std::lock_guard<std::mutex> lock(mutex);
  capturing = false;
}
size_t captureDropped() {
  std::lock_guard<std::mutex> lock(mutex);
  return lost;
}
size_t read(int16_t* dst, const size_t samples, const uint32_t timeoutMs) {
  const unsigned long start = millis();
  for (;;) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      const size_t n = std::min(samples, waiting());
      for (size_t i = 0; i < n; ++i, ++taken) {
        const double t = static_cast<double>(taken) / kRate;
        dst[i] = static_cast<int16_t>(9000 * (0.55 + 0.45 * std::sin(t * 2.1)) * std::sin(t * 2 * M_PI * 440));
      }
      if (n > 0 || !capturing) return n;
    }
    if (millis() - start >= timeoutMs) return 0;
    delay(5);
  }
}

size_t write(const int16_t*, const size_t samples, const uint32_t timeoutMs) {
  const unsigned long start = millis();
  size_t done = 0;
  for (;;) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (!opened) return done;
      const size_t n = std::min(samples - done, PLAY_QUEUE - pending());
      queued += n;
      done += n;
    }
    if (done == samples || millis() - start >= timeoutMs) return done;
    delay(5);
  }
}
size_t playPending() {
  std::lock_guard<std::mutex> lock(mutex);
  return pending();
}
void playFlush() {
  std::lock_guard<std::mutex> lock(mutex);
  queued = 0;
}
bool playFinish(const uint32_t timeoutMs) {
  const unsigned long start = millis();
  while (playPending() > 0) {
    if (millis() - start >= timeoutMs) return false;
    delay(5);
  }
  return true;
}
int level() {
  std::lock_guard<std::mutex> lock(mutex);
  return capturing ? 60 + static_cast<int>(millis() / 700 % 4) * 7 : 0;
}
void setVolume(int) {}
int volume() { return SETTINGS.plusSpeakerVolume; }
int stepVolume(int) { return volume(); }
void releaseForModeSwitch() { close(); }
uint32_t txUnderruns() { return 0; }
bool clockRunning() { return false; }
void debugCounts(uint32_t& rxBlocks, uint32_t& txFrames, bool& txPaced) {
  rxBlocks = txFrames = 0;
  txPaced = false;
}
bool resetChipPower() { return false; }
bool readPanelCalibration(PanelCalibration& out) {
  out = PanelCalibration{};
  out.error = "not a Metalio Plus";
  return false;
}

}  // namespace plusaudio

#endif
