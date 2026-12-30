#pragma once

// Records the Plus's microphone into a WAV file on the card (xteink-pokemon, CROSSINK_VOICE_RECORDER, PLAN 128).
//
// plusaudio's I2S task puts the samples in its 6 s queue in PSRAM; one task here takes them out, 8 KB at a time, and
// writes them, so the card may stall for seconds without a sample lost (lost ones are counted). It opens and closes
// the microphone too. lib/VoiceRecorder keeps the file usable whenever the power goes.
//
// Started only by the recorder's screen on the user's press; stopped by the user, a limit, a problem or sleep. The
// main loop calls every method; the task writes the atomics, and the outcome before the state goes back to Idle.

#if CROSSINK_VOICE_RECORDER

#include <atomic>
#include <cstdint>
#include <string>

namespace voicerec {

enum class RecorderState : uint8_t { Idle, Starting, Recording, Saving };

enum class Ended : uint8_t {
  User,
  Limit,     // MAX_RECORDING_SECONDS
  CardFull,  // the card took no more, but still answers
  Card,      // the card is gone or takes no write at all
  MicStart,  // the microphone did not open
  MicLost,   // it stopped delivering
  Memory,
  Battery,
};

struct Outcome {
  Ended why = Ended::User;
  bool kept = false;  // a file with sound in it is on the card
  uint32_t ms = 0;
  uint32_t lostMs = 0;
};

class VoiceRecorder {
 public:
  static VoiceRecorder& instance();

  // False while the last recording is still being saved, or without memory. The speaker must be free (takeSpeaker()).
  bool start(const std::string& path);
  // Stops and saves, in the background.
  void stop(Ended why = Ended::User);
  // The same, back when the file is closed (a few seconds at most).
  void stopAndWait();

  RecorderState state() const { return state_.load(); }
  bool active() const { return state_.load() != RecorderState::Idle; }
  uint32_t elapsedMs() const { return elapsedMs_.load(); }
  uint32_t lostMs() const { return lostMs_.load(); }
  // Once after each recording.
  bool takeOutcome(Outcome& out);

 private:
  VoiceRecorder() = default;
  static void taskEntry(void* self);
  void run();
  bool openMicrophone();
  // The recording itself, into path_; the microphone is open.
  void record();

  std::string path_;
  Outcome outcome_;
  bool outcomeReady_ = false;
  std::atomic<RecorderState> state_{RecorderState::Idle};
  std::atomic<bool> stop_{false};
  std::atomic<Ended> stopWhy_{Ended::User};
  std::atomic<uint32_t> elapsedMs_{0};
  std::atomic<uint32_t> lostMs_{0};
};

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
