#pragma once

// xteink-pokemon: the typed-question half of inkdesk-metalio's main/ai_provider.* (Gemini, ChatGPT, Claude straight
// from the reader with the owner's key). Read-aloud and xiaozhi come with the voice assistant (Metalio Plus).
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

class AiProvider {
 public:
  using TextFn = std::function<void(const std::string& delta)>;
  virtual ~AiProvider() = default;
  virtual AiVendor Vendor() const = 0;
  /** Ask; the answer goes to `on_text` as it streams. Blocking; "" when answered, else why not. `cancel` stops it. */
  virtual std::string TextAsk(const std::string& system, const std::vector<AiMessage>& messages, const TextFn& on_text,
                              const std::atomic<bool>* cancel) = 0;
};

/** The provider for `v`; nullptr when it cannot work yet (`why` says what is missing). */
std::unique_ptr<AiProvider> AiMakeProvider(AiVendor v, std::string* why);

/** Ask the vendor which models the key may use and keep the lists in AiConfig. Wi-Fi up; blocking. "" when done. */
std::string AiRefreshModels(AiVendor v);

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
    int version = 0;  // counted up on every change
  };
  /** Start asking `vendor`. Null if it could not start (`why`). */
  static std::shared_ptr<AiTextJob> Start(AiVendor vendor, const std::string& system,
                                          const std::vector<AiMessage>& messages, std::string* why);
  Snapshot Get() const;
  /** Stop asking (returns at once; the task ends soon after). */
  void Cancel() { cancel_ = true; }
  /** Jobs whose task still runs (Bluetooth waits for them before it starts again: bt::resumeAfterWifi). */
  static bool AnyRunning() { return running_.load() > 0; }

 private:
  AiTextJob() = default;
  void Run(std::unique_ptr<AiProvider> provider, std::string system, std::vector<AiMessage> messages);
  mutable std::mutex mu_;
  Snapshot snap_;
  std::atomic<bool> cancel_{false};
  static std::atomic<int> running_;
};
