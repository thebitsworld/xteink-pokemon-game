#pragma once

// xteink-pokemon: inkdesk-metalio's main/ai_provider.* without xiaozhi's typed path (Gemini, ChatGPT, Claude straight
// from the reader with the owner's key). Answers can be read aloud on the Metalio Plus (src/platform/PlusAudio):
// Gemini's or ChatGPT's text to speech, sentence by sentence; Claude borrows one of them (AiConfig::ClaudeVoice).
//
// - AiProvider::TextAsk: a question (with the conversation so far), the answer streamed piece by piece.
// - AiTextJob: TextAsk on a task of its own (stack in PSRAM), for a screen that polls Get().

#include <ai_proto.h>

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

// Answers read aloud need a speaker: built only where there is one (the Metalio Plus, beside the voice assistant).
// Elsewhere (X4 Pro) Ask AI is text only, without the TTS code or the 90 s speech queue (~2.9 MB of PSRAM per job).
#ifndef CROSSINK_AI_SPEAK
#if CROSSINK_AI_VOICE
#define CROSSINK_AI_SPEAK 1
#else
#define CROSSINK_AI_SPEAK 0
#endif
#endif

#if CROSSINK_AI_SPEAK
#include "ai_audio.h"
#endif

/**
 * What a reader task is about, beside its question (PLAN 105): xiaozhi is not sent the long question but a short
 * message, and reads the page and the passage with the reader's MCP tools, which these fields answer.
 */
struct AiTaskContext {
  int task = -1;  // AiTask; -1: not a reader task (xiaozhi cannot answer it in writing)
  std::string title, chapter;
  int page = 0;  // 1-based page in the chapter
  std::string pageText, selection, sentence, question;
};

class AiProvider {
 public:
  using TextFn = std::function<void(const std::string& delta)>;
  virtual ~AiProvider() = default;
  virtual AiVendor Vendor() const = 0;
  /** Ask; the answer goes to `on_text` as it streams. Blocking; "" when answered, else why not. `cancel` stops it. */
  virtual std::string TextAsk(const std::string& system, const std::vector<AiMessage>& messages, const TextFn& on_text,
                              const std::atomic<bool>* cancel) = 0;
  /** What kind of failure the last TextAsk ended with (quota, rate... PLAN 106b). */
  AiErrorKind LastErrorKind() const { return errorKind_; }

 protected:
  AiErrorKind errorKind_ = AiErrorKind::kNone;
};

/**
 * The provider for `v`; nullptr when it cannot work yet (`why` says what is missing). xiaozhi answers in writing only
 * a reader task (`context`), on the Metalio Plus (CROSSINK_AI_VOICE).
 */
std::unique_ptr<AiProvider> AiMakeProvider(AiVendor v, std::string* why, const AiTaskContext* context = nullptr);
/** `v` can answer typed questions now (a key, or xiaozhi where it can answer them). */
bool AiCanAnswerText(AiVendor v);

/** Ask the vendor which models the key may use and keep the lists in AiConfig. Wi-Fi up; blocking. "" when done. */
std::string AiRefreshModels(AiVendor v);

/** Who reads `v`'s text answers aloud: itself, Claude's lender, or kCount for nobody. */
AiVendor AiSpeakerFor(AiVendor v);
#if CROSSINK_AI_SPEAK
/** `text` read aloud by `voice` (Gemini or ChatGPT) into `out` at 16 kHz; blocks until queued. */
bool AiSpeak(AiVendor voice, const std::string& text, PcmRing* out, const std::atomic<bool>* cancel, std::string* error);
/** Words heard in 16 kHz `pcm` by `voice` (Gemini or ChatGPT); "" with `error` set on failure. */
std::string AiTranscribe(AiVendor voice, const int16_t* pcm, size_t n, const std::atomic<bool>* cancel,
                         std::string* error);
#endif
/** The speaker can play here (the Metalio Plus). */
bool AiCanSpeak();

/** Run `fn` on a new task (stack in PSRAM, deleted when `fn` returns); false if it could not start. */
bool AiRunTask(const char* name, int stack_bytes, std::function<void()> fn);

/** Waits for Wi-Fi (the screen starts it: AiWifiBegin), then TextAsk, on a task of its own. */
class AiTextJob {
 public:
  enum class Phase : uint8_t { Connecting, Asking, Done };
  struct Snapshot {
    std::string text;   // the answer so far (plain text)
    std::string error;  // why it failed
    Phase phase = Phase::Connecting;
    bool speaking = false;
    bool voicePaused = false;  // the sound output was changed or lost: ResumeVoice() goes on
    bool textDone = false;  // the whole answer is in (reading aloud may go on)
    AiErrorKind errorKind = AiErrorKind::kNone;  // with `error`: quota, rate, overload... (PLAN 106b)
    int version = 0;  // counted up on every change
  };
  /**
   * Start asking `vendor`; with `speak` the answer is also read aloud by the AI service's voice (when someone can).
   * `context`: the reader task (xiaozhi needs it). Null if it could not start.
   */
  static std::shared_ptr<AiTextJob> Start(AiVendor vendor, const std::string& system,
                                          const std::vector<AiMessage>& messages, bool speak, std::string* why,
                                          const AiTaskContext* context = nullptr);
  Snapshot Get() const;
  /** Stop asking and speaking (returns at once; the task ends soon after). */
  void Cancel() {
    cancel_ = true;
#if CROSSINK_AI_SPEAK
    ring_.Clear();
#endif
  }
#if CROSSINK_AI_SPEAK
  void ResumeVoice() { speaker_.Resume(); }
  ~AiTextJob() { speaker_.Stop(); }
#endif
  /** Jobs whose task still runs (Bluetooth waits for them before it starts again: bt::resumeAfterWifi). */
  static bool AnyRunning() { return running_.load() > 0; }

 private:
#if CROSSINK_AI_SPEAK
  AiTextJob() : ring_(16000 * 90) {}  // 90 s of speech queued at most (PSRAM)
#else
  AiTextJob() = default;
#endif
  void Run(std::unique_ptr<AiProvider> provider, std::string system, std::vector<AiMessage> messages, AiVendor voice);
#if CROSSINK_AI_SPEAK
  // Reading aloud runs beside the text stream: Run() queues finished sentences, SpeakLoop() turns each into speech
  // (an HTTPS request per sentence), so a slow voice never holds the text back.
  void SpeakLoop(AiVendor voice);
  std::mutex speak_mu_;
  std::vector<std::string> speak_queue_;
  std::atomic<bool> speak_done_{false};      // no more sentences will come
  std::atomic<bool> speak_running_{false};
#endif
  std::weak_ptr<AiTextJob> self_;
  mutable std::mutex mu_;
  Snapshot snap_;
  std::atomic<bool> cancel_{false};
#if CROSSINK_AI_SPEAK
  PcmRing ring_;
  AiSpeaker speaker_;
#endif
  static std::atomic<int> running_;
};
