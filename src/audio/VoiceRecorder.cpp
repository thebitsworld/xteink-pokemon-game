#include "VoiceRecorder.h"

#if CROSSINK_VOICE_RECORDER

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdlib>

#include "audio/RecorderAudio.h"
#include "platform/PlusAudio.h"
#include "platform/PlusHeadset.h"

namespace voicerec {
namespace {
constexpr size_t BLOCK_SAMPLES = 4096;  // 8 KB, a quarter of a second
constexpr unsigned long NO_SOUND_MS = 3000;
constexpr unsigned long HEADSET_OFF_MS = 8000;  // PlusHeadset back in the chip's speaker + microphone mode
constexpr unsigned long STOP_WAIT_MS = 15000;

static_assert(plusaudio::kRate == static_cast<int>(WAV_RATE));

class CardSink final : public RecordingSink {
 public:
  bool open(const std::string& path) {
    file_ = Storage.open(path.c_str(), O_RDWR | O_CREAT | O_EXCL);
    return static_cast<bool>(file_);
  }
  void close() {
    if (file_) file_.close();
  }
  bool write(const void* data, const size_t bytes) override {
#ifdef SIMULATOR
    // CROSSINK_SIM_REC_FULL_BYTES: the card takes that much of a recording.
    static const char* full = std::getenv("CROSSINK_SIM_REC_FULL_BYTES");
    if (full && file_.position() + bytes > std::strtoul(full, nullptr, 10)) return false;
#endif
    return file_.write(data, bytes) == bytes;
  }
  bool seek(const uint32_t position) override { return file_.seek(position); }
  bool sync() override {
#ifdef SIMULATOR
    // CROSSINK_SIM_REC_STALL_MS: every flush holds the card this long.
    static const char* stall = std::getenv("CROSSINK_SIM_REC_STALL_MS");
    if (stall) delay(std::strtoul(stall, nullptr, 10));
#endif
    return file_.sync();
  }

 private:
  HalFile file_;
};

uint32_t toMs(const uint64_t samples) { return static_cast<uint32_t>(samples * 1000 / WAV_RATE); }
}  // namespace

VoiceRecorder& VoiceRecorder::instance() {
  static VoiceRecorder recorder;
  return recorder;
}

bool VoiceRecorder::start(const std::string& path) {
  if (active()) return false;
  path_ = path;
  outcome_ = Outcome{};
  outcomeReady_ = false;
  stop_ = false;
  stopWhy_ = Ended::User;
  elapsedMs_ = 0;
  lostMs_ = 0;
  state_ = RecorderState::Starting;
  if (startAudioTask(taskEntry, "voice_rec", this)) return true;
  state_ = RecorderState::Idle;
  LOG_ERR("REC", "Could not start the recording task");
  return false;
}

void VoiceRecorder::stop(const Ended why) {
  if (!active() || stop_.load()) return;
  stopWhy_ = why;
  stop_ = true;
  if (state_.load() == RecorderState::Starting) plusaudio::cancelOpen();
}

void VoiceRecorder::stopAndWait() {
  stop();
  const unsigned long since = millis();
  while (active() && millis() - since < STOP_WAIT_MS) {
    if (state_.load() == RecorderState::Starting) plusaudio::cancelOpen();  // open() may begin after stop() looked
    delay(10);
  }
  if (active()) LOG_ERR("REC", "The recording did not close in time");
}

bool VoiceRecorder::takeOutcome(Outcome& out) {
  if (active() || !outcomeReady_) return false;
  outcomeReady_ = false;
  out = outcome_;
  return true;
}

void VoiceRecorder::taskEntry(void* self) {
  auto* recorder = static_cast<VoiceRecorder*>(self);
  recorder->run();
  recorder->outcomeReady_ = true;
  recorder->state_ = RecorderState::Idle;
  endAudioTask();
}

bool VoiceRecorder::openMicrophone() {
  // The chip's Bluetooth headphone mode has no microphone: back to the speaker. The headphones stay saved, and playing
  // a recording connects them again.
  using plus_headset::Link;
  const auto onSpeaker = [] {
    const Link link = plus_headset::link();
    return link == Link::Speaker || link == Link::Failed;
  };
  if (plus_headset::available() && !onSpeaker()) {
    plus_headset::stopTrying();
    const unsigned long since = millis();
    while (!onSpeaker() && !stop_.load() && millis() - since < HEADSET_OFF_MS) delay(50);
  }
  if (stop_.load() || !plusaudio::open()) return false;
  uint32_t rxBlocks = 0, txFrames = 0;
  bool headsetMode = false;
  plusaudio::debugCounts(rxBlocks, txFrames, headsetMode);
  if (!headsetMode && plusaudio::captureStart()) return true;
  plusaudio::close();
  return false;
}

void VoiceRecorder::run() {
  if (!openMicrophone()) {
    outcome_.why = stop_.load() ? stopWhy_.load() : Ended::MicStart;
    LOG_ERR("REC", "The microphone did not open%s", stop_.load() ? " (stopped)" : "");
    return;
  }
  record();
  plusaudio::captureStop();
  plusaudio::close();
  LOG_INF("REC", "%s: %lu ms, ended %u, %s, lost %lu ms", path_.c_str(), static_cast<unsigned long>(outcome_.ms),
          static_cast<unsigned>(outcome_.why), outcome_.kept ? "kept" : "nothing kept",
          static_cast<unsigned long>(outcome_.lostMs));
}

void VoiceRecorder::record() {
  auto block = makeUniqueNoThrow<int16_t[]>(BLOCK_SAMPLES);  // PSRAM: over the small-allocation limit
  if (!block) {
    outcome_.why = Ended::Memory;
    return;
  }
  CardSink card;
  RecordingWriter writer(card);
  // The microphone already runs into its queue: what is said while the card makes the file is not lost.
  const bool made = Storage.ensureDirectoryExists(RECORDINGS_DIR) && card.open(path_);
  if (!made || !writer.begin()) {
    card.close();
    if (made) Storage.remove(path_.c_str());  // never one that was there before
    outcome_.why = Ended::Card;
    return;
  }
  state_ = RecorderState::Recording;

  auto status = RecordingWriter::Status::Ok;
  size_t filled = 0;
  uint64_t heard = 0;
  bool draining = false;  // the microphone is off, its queue still holds sound
  unsigned long lastSound = millis();
  outcome_.why = Ended::User;
  while (status == RecordingWriter::Status::Ok) {
    if (!draining && stop_.load()) {
      outcome_.why = stopWhy_.load();
      state_ = RecorderState::Saving;
      plusaudio::captureStop();
      draining = true;
    }
    const size_t n = plusaudio::read(block.get() + filled, BLOCK_SAMPLES - filled, 100);
    filled += n;
    heard += n;
    elapsedMs_ = toMs(heard);
    lostMs_ = toMs(plusaudio::captureDropped());
    if (n > 0) {
      lastSound = millis();
    } else if (!draining) {
      // Closed under us (the audio chip changed its mode) read() returns at once: never spin on it.
      if (!plusaudio::isOpen() || millis() - lastSound >= NO_SOUND_MS) stop(Ended::MicLost);
      delay(10);
    }
    const bool last = draining && n == 0;
    if (filled == BLOCK_SAMPLES || (last && filled > 0)) {
      status = writer.append(block.get(), filled);
      filled = 0;
    }
    if (last) break;
  }
  state_ = RecorderState::Saving;
  plusaudio::captureStop();
  outcome_.lostMs = toMs(plusaudio::captureDropped());
  outcome_.ms = toMs(writer.dataBytes() / 2);

  const bool finished = status != RecordingWriter::Status::Failed && writer.finish();
  card.close();
  if (status == RecordingWriter::Status::Limit) outcome_.why = Ended::Limit;
  if (!finished) {
    // The file's handle takes nothing more after a failed write. Opened again, a full card still lets the header be
    // put right; a card that was pulled does not (the list repairs the file when the card is back).
    const WavInfo left = openRecording(path_);
    outcome_.why = left.playable && !left.needsRepair ? Ended::CardFull : Ended::Card;
    if (left.playable) outcome_.ms = left.lengthMs();
  }
  outcome_.kept = outcome_.ms > 0;
  if (!outcome_.kept) Storage.remove(path_.c_str());
}

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
