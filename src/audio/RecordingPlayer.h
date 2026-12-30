#pragma once

// Plays a recording (xteink-pokemon, CROSSINK_VOICE_RECORDER, PLAN 128) through plusaudio: the speaker, the Bluetooth
// headphones or USB-C earbuds, chosen as for an audiobook. One task reads the file and keeps two seconds queued. It
// ends when the recording does, on stop(), and after a minute's pause; the place is kept until stop().
//
// The main loop calls every method; the task writes the atomics.

#if CROSSINK_VOICE_RECORDER

#include <atomic>
#include <cstdint>
#include <string>

namespace voicerec {

enum class PlayState : uint8_t { Stopped, Starting, Playing, Paused, Error };
enum class PlayError : uint8_t { None, Busy, Output, File, Memory };

class RecordingPlayer {
 public:
  static RecordingPlayer& instance();

  // Another recording, stopped at its start. False when it cannot be played.
  bool load(const std::string& path);
  void play();
  void pause();
  // Back at the start, the speaker given back. Blocks up to a few seconds.
  void stop();
  void seekTo(uint32_t ms);
  void tick();

  PlayState state() const { return state_.load(); }
  PlayError error() const { return error_.load(); }
  bool keepsAwake() const { return state_.load() == PlayState::Playing || state_.load() == PlayState::Starting; }
  uint32_t positionMs() const;
  uint32_t lengthMs() const;

 private:
  RecordingPlayer() = default;
  static void taskEntry(void* self);
  void run();
  void endTask();
  void fail(PlayError error);

  std::string path_;
  uint32_t dataOffset_ = 0;
  uint32_t dataBytes_ = 0;
  unsigned long pausedSince_ = 0;
  std::atomic<PlayState> state_{PlayState::Stopped};
  std::atomic<PlayError> error_{PlayError::None};
  std::atomic<uint32_t> heardBytes_{0};       // the place, in bytes of sound
  std::atomic<uint32_t> seekBytes_{UINT32_MAX};  // UINT32_MAX: none asked
  std::atomic<bool> wantPlaying_{false};
  std::atomic<bool> quit_{false};
  std::atomic<bool> alive_{false};
};

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
