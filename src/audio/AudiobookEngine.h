#pragma once

// MP3 audiobook playback on the Metalio E-INK4 Plus (CROSSINK_AUDIOBOOK; xteink-pokemon, after EchoPoint's
// AudiobookService, MIT, hva-org/echopoint). One book (a list of chapter files) at a time, owned by the player screen.
//
// On the Plus a decode task (stack in PSRAM: it must never write flash or NVS) reads MP3 frames from the card
// (lib/Audiobook Mp3Reader), decodes them with minimp3, downmixes, resamples to 16 kHz and changes the speed without
// changing the pitch (PcmPipeline = Sonic, third_party/ReadAloudText) and writes the PCM to plusaudio, about a second
// ahead. A short-lived task with an internal-RAM stack opens the speaker (up to ~3 s the first time after boot).
// PlusAudio sends the sound to the speaker or the Bluetooth headphones by itself. When the output is changed or lost
// under a playing book it pauses at what was heard last (never on through the speaker by itself); play() goes on from
// there with the output set then.
//
// Elsewhere (the Plus simulator) there is no sound: the place advances with the clock at the chosen speed, so the
// screens, the saved places and the reading credit behave as on the device.
//
// Every method runs on the main loop; the getters read atomics the task writes.

#if CROSSINK_AUDIOBOOK

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace audiobook {

enum class EngineState : uint8_t {
  Idle,      // nothing asked yet (paused at the start place)
  Starting,  // play asked, the speaker is opening
  Playing,
  Paused,
  Finished,  // the last chapter played to its end
  Error,
};

enum class EngineError : uint8_t { None, Busy, Output, File, Memory };

class AudiobookEngine {
 public:
  AudiobookEngine() = default;
  ~AudiobookEngine();
  AudiobookEngine(const AudiobookEngine&) = delete;
  AudiobookEngine& operator=(const AudiobookEngine&) = delete;

  // The chapters (full paths, in order) and where to start: paused there until play().
  void begin(std::vector<std::string> chapterPaths, uint16_t chapter, uint32_t positionMs, uint64_t positionByte);
  // Stops the sound, closes the speaker and ends the task. Blocks up to a few seconds.
  void end();

  void play();
  void pause();
  // Moves to `positionMs` in `chapter` (clamped to the chapter); keeps playing or paused as it was.
  void seekTo(uint16_t chapter, uint32_t positionMs);
  void setSpeed(float speed);
  // Sleep timer "end of chapter": pause at the start of the next chapter instead of playing it.
  void setStopAtChapterEnd(bool stop) { stopAtChapterEnd_ = stop; }

  // Main loop, every pass: the simulator's clock, the speaker opening, problems.
  void tick();

  EngineState state() const { return state_.load(); }
  EngineError error() const { return error_.load(); }
  bool playing() const { return state_.load() == EngineState::Playing; }
  uint16_t chapter() const { return chapter_.load(); }
  uint16_t chapterCount() const { return static_cast<uint16_t>(paths_.size()); }
  // What is heard now, in the chapter.
  uint32_t positionMs() const { return positionMs_.load(); }
  // The MP3 frame heard now (byte offset in the chapter's file); 0 when unknown.
  uint64_t positionByte() const { return positionByte_.load(); }
  // 0 while unknown.
  uint32_t chapterLengthMs() const { return chapterMs_.load(); }
  // True once after the player paused itself at a chapter's end (sleep timer "end of chapter").
  bool takeChapterStop() { return chapterStopped_.exchange(false); }

 private:
  std::vector<std::string> paths_;
  std::atomic<EngineState> state_{EngineState::Idle};
  std::atomic<EngineError> error_{EngineError::None};
  std::atomic<uint16_t> chapter_{0};
  std::atomic<uint32_t> positionMs_{0};
  std::atomic<uint32_t> positionByte_{0};
  std::atomic<uint32_t> chapterMs_{0};
  std::atomic<float> speed_{1.0f};
  std::atomic<bool> stopAtChapterEnd_{false};
  std::atomic<bool> chapterStopped_{false};

  void fail(EngineError error);

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  // --- the decode task ---
  struct Command {
    uint16_t chapter = 0;
    uint32_t ms = 0;
    uint32_t byte = 0;  // 0 = seek by time
  };
  void* commandMutex_ = nullptr;  // SemaphoreHandle_t
  Command command_;
  std::atomic<uint32_t> commandGen_{0};
  std::atomic<bool> wantPlaying_{false};
  std::atomic<bool> quit_{false};
  std::atomic<bool> taskAlive_{false};
  std::atomic<bool> openerAlive_{false};
  std::atomic<bool> speakerReady_{false};
  std::atomic<bool> speakerFailed_{false};
  std::atomic<bool> keepOutput_{false};  // the output was changed or lost: the next play() does not pick it again
  bool speakerOpened_ = false;  // we opened it (main loop)
  void* task_ = nullptr;        // TaskHandle_t

  bool startTask();
  void postCommand(uint16_t chapter, uint32_t ms, uint32_t byte);
  static void taskEntry(void* self);
  static void openerEntry(void* self);
  void taskLoop();
#else
  // --- the simulator's clock ---
  unsigned long lastTickMs_ = 0;
  uint32_t subMs_ = 0;  // fraction carried between ticks, in 1/1000 ms
  void loadChapterLength();
#endif
};

// The length of an MP3 file from its headers (0 when it cannot be read). Reads the card: main loop.
uint32_t probeMp3LengthMs(const std::string& path);

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
