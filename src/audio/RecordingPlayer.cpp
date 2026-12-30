#include "RecordingPlayer.h"

#if CROSSINK_VOICE_RECORDER

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>

#include "audio/RecorderAudio.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"

namespace voicerec {
namespace {
constexpr size_t CHUNK_SAMPLES = 2048;
constexpr size_t QUEUE_TARGET = plusaudio::kRate * 2;  // rides over a card stall
constexpr unsigned long PAUSE_RELEASE_MS = 60 * 1000;
constexpr unsigned long END_WAIT_MS = 5000;

uint32_t toBytes(const uint32_t ms) { return static_cast<uint32_t>(uint64_t(ms) * WAV_BYTES_PER_SECOND / 1000) & ~1u; }
uint32_t toMs(const uint32_t bytes) { return static_cast<uint32_t>(uint64_t(bytes) * 1000 / WAV_BYTES_PER_SECOND); }
}  // namespace

RecordingPlayer& RecordingPlayer::instance() {
  static RecordingPlayer player;
  return player;
}

uint32_t RecordingPlayer::positionMs() const { return toMs(heardBytes_.load()); }
uint32_t RecordingPlayer::lengthMs() const { return toMs(dataBytes_); }

void RecordingPlayer::fail(const PlayError error) {
  error_ = error;
  wantPlaying_ = false;
  state_ = PlayState::Error;
}

bool RecordingPlayer::load(const std::string& path) {
  stop();
  const WavInfo info = openRecording(path);
  path_ = path;
  dataOffset_ = info.dataOffset;
  dataBytes_ = info.playable ? info.dataBytes : 0;
  if (dataBytes_ > 0) return true;
  fail(PlayError::File);
  return false;
}

void RecordingPlayer::endTask() {
  quit_ = true;
  if (alive_.load()) plusaudio::cancelOpen();  // it may be waiting for the headphones
  const unsigned long since = millis();
  while (alive_.load() && millis() - since < END_WAIT_MS) delay(10);
  if (alive_.load()) LOG_ERR("REC", "The playback task did not stop");
}

void RecordingPlayer::stop() {
  wantPlaying_ = false;
  endTask();
  heardBytes_ = 0;
  seekBytes_ = UINT32_MAX;
  error_ = PlayError::None;
  state_ = PlayState::Stopped;
}

void RecordingPlayer::play() {
  if (dataBytes_ == 0 || keepsAwake()) return;
  if (alive_.load() && !quit_.load()) {  // paused, the speaker still open (or opening)
    wantPlaying_ = true;
    state_ = plusaudio::isOpen() ? PlayState::Playing : PlayState::Starting;
    return;
  }
  endTask();  // one that is just ending
  if (alive_.load() || !takeSpeaker()) {
    fail(PlayError::Busy);
    return;
  }
  error_ = PlayError::None;
  quit_ = false;
  alive_ = true;
  wantPlaying_ = true;
  state_ = PlayState::Starting;
  if (startAudioTask(taskEntry, "voice_play", this)) return;
  alive_ = false;
  fail(PlayError::Memory);
}

void RecordingPlayer::pause() {
  if (!keepsAwake()) return;
  wantPlaying_ = false;
  pausedSince_ = millis();
  state_ = PlayState::Paused;
}

void RecordingPlayer::seekTo(const uint32_t ms) {
  const uint32_t target = std::min(toBytes(ms), dataBytes_);
  heardBytes_ = target;
  if (alive_.load()) seekBytes_ = target;
}

void RecordingPlayer::tick() {
  // A paused recording gives the speaker back after a while; play() goes on from the same place.
  if (state_.load() == PlayState::Paused && alive_.load() && millis() - pausedSince_ >= PAUSE_RELEASE_MS) endTask();
}

void RecordingPlayer::taskEntry(void* self) {
  auto* player = static_cast<RecordingPlayer*>(self);
  player->run();
  player->alive_ = false;
  endAudioTask();
}

void RecordingPlayer::run() {
  auto chunk = makeUniqueNoThrow<int16_t[]>(CHUNK_SAMPLES);
  if (!chunk) {
    fail(PlayError::Memory);
    return;
  }
  HalFile file;
  if (!Storage.openFileForRead("REC", path_, file)) {
    fail(PlayError::File);
    return;
  }
  plus_auto_output::choose(true, &quit_);
  if (quit_.load() || !plusaudio::open()) {
    if (!quit_.load()) fail(PlayError::Output);
    return;
  }
  uint32_t sent = heardBytes_.load();  // read from the file and queued so far
  bool queued = false;
  // Empties the queue; the next samples must not go in before the speaker's task has seen it.
  const auto flush = [&] {
    plusaudio::playFlush();
    for (int i = 0; i < 20 && plusaudio::playPending() > 0; ++i) delay(5);
    queued = false;
  };
  bool ok = file.seek(dataOffset_ + sent);
  while (ok && !quit_.load()) {
    const uint32_t target = seekBytes_.exchange(UINT32_MAX);
    if (target != UINT32_MAX) {
      flush();
      sent = target;
      ok = file.seek(dataOffset_ + sent);
      continue;
    }
    const uint32_t pending = static_cast<uint32_t>(plusaudio::playPending()) * 2;
    if (!wantPlaying_.load()) {
      if (queued) {
        sent -= std::min(sent, pending);  // goes on with what was not heard
        flush();
        plusaudio::playFinish(50);  // the amplifier off
        ok = file.seek(dataOffset_ + sent);
        if (seekBytes_.load() == UINT32_MAX) heardBytes_ = sent;
      }
      delay(20);
      continue;
    }
    // Only from Starting: a pause meanwhile stays one.
    PlayState starting = PlayState::Starting;
    state_.compare_exchange_strong(starting, PlayState::Playing);
    if (seekBytes_.load() == UINT32_MAX) heardBytes_ = sent - std::min(sent, pending);
    if (sent >= dataBytes_) {
      if (pending > 0) {
        delay(20);
        continue;
      }
      // Played to its end: the next play() starts over.
      plusaudio::playFinish(200);
      wantPlaying_ = false;
      heardBytes_ = 0;
      state_ = PlayState::Stopped;
      break;
    }
    if (pending >= QUEUE_TARGET * 2) {
      delay(20);
      continue;
    }
    const int bytes = file.read(chunk.get(), std::min<uint32_t>(CHUNK_SAMPLES * 2, dataBytes_ - sent));
    ok = bytes >= 2;
    if (!ok) break;
    const size_t samples = static_cast<size_t>(bytes) / 2;
    size_t done = 0;
    while (done < samples && !quit_.load() && wantPlaying_.load() && seekBytes_.load() == UINT32_MAX) {
      done += plusaudio::write(chunk.get() + done, samples - done, 50);
    }
    sent += static_cast<uint32_t>(done) * 2;
    queued = queued || done > 0;
    if (done < samples) ok = file.seek(dataOffset_ + sent);
  }
  plusaudio::playFlush();
  plusaudio::playFinish(100);
  plusaudio::close();
  if (!ok) fail(PlayError::File);
  LOG_INF("REC", "Playback closed at %lu ms", static_cast<unsigned long>(positionMs()));
}

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
