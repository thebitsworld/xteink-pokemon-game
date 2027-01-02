#pragma once

// Read aloud on the Metalio E-Ink4 Plus (CROSSINK_TTS; xteink-pokemon, ported from EchoPoint's
// src/audio/ReadAloudService, MIT): speaks sentences with the vtts engine on the speaker (src/platform/PlusAudio.h).
// The AI's spoken answers and the voice assistant use the same speaker: they stop a session before they open it,
// and start() refuses while one of them has it open.
//
// Ownership: the main loop calls every method except the status getters, which any task may call. While a session
// is open two FreeRTOS tasks run. The synthesis task takes queued utterances, turns text into speech, runs it through
// the speed pipeline and puts 16 kHz PCM in a message buffer. The output task opens the speaker, takes the PCM out
// and keeps a short queue (about 0.4 s) in plusaudio, so playing() follows what is heard. When the output is changed or
// lost it pauses the session (never on through the speaker by itself); resume() goes on with what was not heard, on the
// output set then.
//
// The caller (the reader) owns the text and the position. It keeps a few utterances queued and reads playing() to
// follow the sentence being spoken. After a jump it calls flush() and queues the new text; ids from an older
// generation are stale.

#if CROSSINK_TTS

#include <HalStorage.h>
#include <ReadAloudSpeed.h>
#include <freertos/FreeRTOS.h>
#ifndef SIMULATOR
#include <freertos/message_buffer.h>
#else
using MessageBufferHandle_t = void*;
struct StaticMessageBuffer_t {};
#endif
#include <freertos/semphr.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace audiobook {
class PcmPipeline;
}

namespace readaloud {

// The voice files EchoPoint's release puts in /voices/ on the card.
enum class VoiceId : uint8_t { EnS, EnM, ViS, ViM, ViEnS, ViEnM };
inline constexpr uint8_t VOICE_COUNT = 6;

// Saved choices (CrossPointSettings::readAloudVoice / readAloudVoiceSize / readAloudHighlight). Never renumber.
enum class VoiceChoice : uint8_t { Auto, English, Vietnamese, VietnameseEnglish };
inline constexpr uint8_t VOICE_CHOICE_COUNT = 4;
enum class VoiceSize : uint8_t { S, M };
inline constexpr uint8_t VOICE_SIZE_COUNT = 2;
enum class HighlightStyle : uint8_t { Underline, ShadeLight, ShadeDark, Off };
inline constexpr uint8_t HIGHLIGHT_STYLE_COUNT = 4;

struct Config {
  VoiceId voice = VoiceId::EnS;
  Method method = Method::Sonic;
  uint8_t speedIndex = 1;  // into audiobook::PLAYBACK_SPEEDS
  uint8_t cores = 2;       // 1 or 2
};

enum class Error : uint8_t {
  None,
  VoiceFileMissing,
  LexiconFileMissing,
  NotEnoughMemory,
  EngineInitFailed,
  OutputFailed,
  AudioBusy,  // the AI has the speaker
};

// Loading: the model (and the word list) are read from the card across tick() calls. Active: the tasks run.
enum class State : uint8_t { Idle, Loading, Active };

struct SpeechItem {
  uint32_t id = 0;
  const char* text = "";   // UTF-8; copied by enqueue()
  uint16_t silenceMs = 0;  // with empty text: this much silence (a page with nothing to read)
};

struct Playing {
  uint32_t gen = 0;
  uint32_t id = 0;
  bool valid = false;
};

class ReadAloudService {
 public:
  static ReadAloudService& instance();

  // Logs which engine kernels are linked. Once, at boot.
  static void logBoot();
  // The file `voice` needs in the /voices/ folder of the card, without the folder. For messages.
  static const char* voiceFileName(VoiceId voice);

  // Checks that the voice file (and the word list, when the voice reads English) are on the card.
  Error prepare(const Config& config) const;

  // Opens a session: allocates and starts reading the files (state Loading); the rest follows in tick(). Returns
  // None when loading began. Later problems show in state() (back to Idle) and lastError().
  Error start(const Config& config);
  // Stops the tasks, closes the speaker and frees everything. Safe in any state. Blocks up to about 3 s.
  void stop();

  // A session paused while loading stays silent until resume(). The speaker plays out its short queue.
  void pause();
  void resume();

  // Loading and failure handling. Main loop, every pass.
  void tick();

  // Queues text to speak. False when the queue is full or no session is open. Copies the text.
  bool enqueue(const SpeechItem& utterance);
  // Drops everything queued and buffered. Returns the new generation.
  uint32_t flush();

  // --- status, readable from any task ---
  State state() const { return state_.load(); }
  // A session exists: loading, playing or paused.
  bool isActive() const { return state_.load() != State::Idle; }
  bool isPaused() const { return userPaused_.load(); }
  uint32_t generation() const { return generation_.load(); }
  // The utterance whose audio is heard now. Valid only for the current generation.
  Playing playing() const;
  // Queued, being synthesized, or buffered utterances.
  int outstanding() const { return pending_.load(); }
  // Loading, synthesizing or playing; false while paused (the device may sleep then).
  bool isSynthesizingOrPlaying() const;
  // Synthesis is working or has sentences queued, and less than `ms` of speech is ready to play.
  bool speechBufferBelow(uint32_t ms) const;
  Error lastError() const { return static_cast<Error>(lastError_.load()); }
  // Percent of the files read while Loading.
  uint8_t loadPercent() const;

 private:
  ReadAloudService() = default;

  enum class MessageType : uint8_t { Marker, Pcm, End };
  struct MessageHeader {
    MessageType type;
    uint8_t reserved;
    uint16_t samples;  // Pcm: 16-bit samples that follow
    uint32_t generation;
    uint32_t id;
  };
  struct Slot;
  struct Engine;
  struct UtteranceRun;

  // --- main loop ---
  bool allocateSession();
  void freeSession();
  void loadStep();
  void finishLoading();
  bool startTasks();
  bool joinTasks();
  void releaseEngine();
  void fail(Error error);
  void setError(Error error);
  void logSessionEnd();

  static void synthEntry(void* self);
  static void outputEntry(void* self);
  void synthLoop();
  void outputLoop();

  // --- synthesis task ---
  bool takeSlot(Slot*& slot);
  void releaseSlot();
  bool stale(uint32_t generation) const;
  bool sendMessage(MessageType type, uint32_t generation, uint32_t id, const int16_t* samples, size_t count,
                   UtteranceRun* run);
  bool sendSamples(const int16_t* samples, size_t count, UtteranceRun& run);
  bool feedEngine(const float* pcm, size_t count, UtteranceRun& run);
  bool feedSilence(uint32_t engineSamples, UtteranceRun& run);
  bool drainPipeline(UtteranceRun& run);
  bool speakText(const Slot& slot, UtteranceRun& run);
  void speakUtterance(const Slot& slot, audiobook::PcmPipeline& pipeline);
  void logUtterance(const UtteranceRun& run, bool completed, const Slot& slot);
  static int onIds(const int32_t* ids, int count, void* user);
  static int onPcm(const float* pcm, long count, void* user);

  // --- main loop state ---
  Config config_;
  bool tasksStuck_ = false;
  bool needsLex_ = false;
  unsigned long sessionStartedMs_ = 0;
  unsigned long loadStartedMs_ = 0;
  HalFile loadFile_;               // the model, then the word list
  uint8_t* loadBuffer_ = nullptr;  // internal-RAM bounce buffer for the card reads, while loading
  size_t modelBytes_ = 0;
  size_t lexBytes_ = 0;
  size_t loaded_ = 0;  // bytes of the model, then of model + word list
  size_t arenaBytes_ = 0;
  size_t arenaReserve_ = 0;
  size_t runtimeBytes_ = 0;
  float lengthScale_ = 1.0f;
  float pipelineSpeed_ = 1.0f;
  float gain_ = 1.0f;
  bool parOk_ = false;
  bool fastScratch_ = false;

  // --- shared with the tasks ---
  std::atomic<State> state_{State::Idle};
  std::atomic<bool> userPaused_{false};
  uint8_t silentFailures_ = 0;  // synth task only: utterances in a row that failed with no sound
  std::atomic<uint32_t> generation_{0};
  // Utterances queued, being synthesized, or buffered. Each enqueue is retired exactly once: by flush() (still
  // queued), by the synthesis task (stale or stopped), or by the output task (its End message, of any generation).
  std::atomic<int32_t> pending_{0};
  std::atomic<uint64_t> playing_{UINT64_MAX};  // generation << 32 | id
  std::atomic<uint8_t> lastError_{static_cast<uint8_t>(Error::None)};
  std::atomic<bool> quit_{false};
  std::atomic<bool> streamOn_{false};  // output task: writing to the speaker
  std::atomic<bool> synthAlive_{false};
  std::atomic<bool> outAlive_{false};
  std::atomic<bool> synthWorking_{false};  // holds a slot
  std::atomic<bool> synthBlocked_{false};  // waiting for room in the message buffer
  std::atomic<int32_t> bufferedSamples_{0};  // 16 kHz samples sent and not yet handed to the speaker or dropped
  std::atomic<uint32_t> underruns_{0};
  std::atomic<uint32_t> sentEnds_{0};
  std::atomic<uint32_t> totalUtterances_{0};
  std::atomic<uint32_t> totalEngineMs_{0};
  std::atomic<uint32_t> totalSynthMs_{0};
  std::atomic<uint32_t> synthStackFree_{0};
  std::atomic<uint32_t> outStackFree_{0};

  // Slot ring, under slotMutex_.
  uint8_t slotRead_ = 0;
  uint8_t slotWrite_ = 0;
  std::atomic<int> slotQueued_{0};
  int8_t slotTaken_ = -1;

  Engine* engine_ = nullptr;
  uint8_t* model_ = nullptr;
  uint8_t* lex_ = nullptr;
  uint8_t* arena_ = nullptr;
  uint8_t* messageStorage_ = nullptr;
  uint8_t* runtime_ = nullptr;
  uint8_t* fast_ = nullptr;
  Slot* slots_ = nullptr;
  StaticMessageBuffer_t messageControl_{};
  MessageBufferHandle_t messages_ = nullptr;
  void* slotMutex_ = nullptr;  // SemaphoreHandle_t
  TaskHandle_t synthTask_ = nullptr;
  TaskHandle_t outTask_ = nullptr;
};

}  // namespace readaloud

#define READ_ALOUD readaloud::ReadAloudService::instance()

#endif
