#include "ai_provider.h"

#if CROSSINK_AI

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "ai_config.h"
#include "ai_net.h"
#include "platform/PlusAudio.h"
#if CROSSINK_AI_VOICE
#include "ai_xiaozhi_text.h"
#endif

#define TAG "AiProvider"

namespace {

// Gemini, ChatGPT, Claude: straight from the reader with the owner's key (inkdesk's DirectProvider).
class DirectProvider : public AiProvider {
 public:
  DirectProvider(AiVendor v, std::string key, std::string model, AiEffort effort, std::string baseUrl)
      : v_(v), key_(std::move(key)), model_(std::move(model)), effort_(effort), baseUrl_(std::move(baseUrl)) {}
  AiVendor Vendor() const override { return v_; }

  std::string TextAsk(const std::string& system, const std::vector<AiMessage>& messages, const TextFn& on_text,
                      const std::atomic<bool>* cancel) override {
    errorKind_ = AiErrorKind::kNone;
    const AiRequest req = AiBuildTextRequest(v_, key_, model_, system, messages, effort_, baseUrl_);
    SseParser sse;
    std::string stream_error;
    const SseParser::Fn on_event = [&](const std::string& ev, const std::string& data) {
      const AiDelta d = AiParseStreamEvent(v_, ev, data);
      if (!d.text.empty()) on_text(d.text);
      if (!d.error.empty()) stream_error = d.error;
      return d.error.empty();
    };
    bool streamed = false;
    AiHttpResult r;
    // Busy (503, 500, 429 "high demand", seen on Gemini): tried again twice, a few seconds apart.
    for (int attempt = 0; attempt < 3; ++attempt) {
      if (attempt > 0) {
        ESP_LOGW(TAG, "%s busy (%d), again in %d s", AiVendorId(v_), r.status, 2 * attempt);
        for (int i = 0; i < 20 * attempt; ++i) {
          if (cancel && cancel->load()) return {};
          vTaskDelay(pdMS_TO_TICKS(100));
        }
      }
      r = AiHttp(
          req,
          [&](const char* data, size_t len) {
            streamed = true;
            return sse.Feed(data, len, on_event);
          },
          cancel);
      // A 429 over the quota ("exceeded your current quota") stays so: not tried again (PLAN 106b: the screen offers
      // another AI instead).
      const AiErrorKind kind = AiClassifyError(r.status, r.body);
      const bool busy = kind == AiErrorKind::kBusy || kind == AiErrorKind::kRate;
      if (!busy || streamed) break;
    }
    if (r.status == -1) return {};
    if (r.status >= 200 && r.status < 300) sse.Finish(on_event);
    if (r.status <= 0) return r.error;
    if (r.status < 200 || r.status >= 300) {
      errorKind_ = AiClassifyError(r.status, r.body);
      return AiErrorText(v_, r.status, r.body);
    }
    if (!stream_error.empty()) {
      errorKind_ = AiClassifyError(0, stream_error);
      if (AiErrorSwitchable(errorKind_)) return AiSwitchableErrorText(v_, errorKind_) + " (" + stream_error + ")";
    }
    return stream_error;
  }

 private:
  AiVendor v_;
  std::string key_, model_;
  AiEffort effort_;
  std::string baseUrl_;  // kCustom: the service's Chat Completions base URL
};

std::string NoKeyText(AiVendor v) {
  return std::string(AiText("No ", "Chưa có key ")) + AiVendorName(v) +
         AiText(" key yet. Add one in Settings > AI.", ". Hãy thêm key trong Cài đặt > AI.");
}

#if CROSSINK_AI_SPEAK
// Push all of `pcm` into `ring`, waiting for room (the speaker drains it).
bool PushAll(PcmRing* ring, const int16_t* pcm, size_t n, const std::atomic<bool>* cancel) {
  size_t done = 0;
  while (done < n) {
    if (cancel && cancel->load()) return false;
    const size_t k = ring->Push(pcm + done, n - done);
    done += k;
    if (k == 0) vTaskDelay(pdMS_TO_TICKS(30));
  }
  return true;
}
#endif

struct TaskArg {
  std::function<void()> fn;
};

void TaskMain(void* p) {
  std::unique_ptr<TaskArg> arg(static_cast<TaskArg*>(p));
  arg->fn();
  arg.reset();  // what fn captured is released here, on this task
  vTaskDeleteWithCaps(nullptr);
}

}  // namespace

std::string AiRefreshModels(AiVendor v) {
  AiConfig& cfg = AiConfig::Get();
  if (v == AiVendor::kXiaozhi) return AiText("Xiaozhi picks its model on xiaozhi.me", "Xiaozhi chọn mô hình trên xiaozhi.me");
  if (!cfg.HasKey(v)) return NoKeyText(v);
  const AiHttpResult r =
      AiHttp(AiBuildModelsRequest(v, cfg.Key(v), cfg.CustomUrl()), nullptr, nullptr, 15000, 512 * 1024);
  if (r.status <= 0) return r.error.empty() ? AiText("Could not connect", "Không kết nối được") : r.error;
  if (r.status < 200 || r.status >= 300) return AiErrorText(v, r.status, r.body);
  std::vector<std::string> text, live;
  if (!AiParseModels(v, r.body, &text, &live)) return AiText("The model list could not be read", "Danh sách mô hình không đọc được");
  ESP_LOGI(TAG, "%s models: %u text, %u live", AiVendorId(v), static_cast<unsigned>(text.size()),
           static_cast<unsigned>(live.size()));
  if (text.empty() && live.empty()) return AiText("This key can use no model", "Key này không dùng được mô hình nào");
  cfg.SetModelList(v, false, text);
  cfg.SetModelList(v, true, live);
  return {};
}

std::unique_ptr<AiProvider> AiMakeProvider(AiVendor v, std::string* why, const AiTaskContext* context) {
  AiConfig& cfg = AiConfig::Get();
  if (v == AiVendor::kXiaozhi) {
#if CROSSINK_AI_VOICE
    if (context != nullptr && context->task >= 0) return AiMakeXiaozhiTextProvider(*context, why);
#endif
    (void)context;
    *why = AiText("Xiaozhi answers by voice only: add a Gemini, ChatGPT, Claude or OpenAI-compatible key for typed "
                  "questions.",
                  "Xiaozhi chỉ trả lời bằng giọng nói: hãy thêm key Gemini, ChatGPT, Claude hoặc dịch vụ kiểu OpenAI "
                  "để hỏi bằng chữ.");
    return nullptr;
  }
  if (v == AiVendor::kCustom && !cfg.Key(v).empty() && cfg.CustomUrl().empty()) {
    *why = AiText("The OpenAI-compatible service has no address yet: set it on the key page (Settings > AI).",
                  "Dịch vụ kiểu OpenAI chưa có địa chỉ: hãy đặt trên trang key (Cài đặt > AI).");
    return nullptr;
  }
  if (!cfg.HasKey(v)) {
    *why = NoKeyText(v);
    return nullptr;
  }
  if (v == AiVendor::kCustom && cfg.Model(v).empty()) {
    *why = AiText("Pick a model for the OpenAI-compatible service first (Settings > AI > Model).",
                  "Hãy chọn mô hình cho dịch vụ kiểu OpenAI trước (Cài đặt > AI > Mô hình).");
    return nullptr;
  }
  return std::make_unique<DirectProvider>(v, cfg.Key(v), cfg.Model(v), cfg.Effort(v),
                                          v == AiVendor::kCustom ? cfg.CustomUrl() : std::string());
}

bool AiCanAnswerText(AiVendor v) {
  if (v == AiVendor::kXiaozhi) {
#if CROSSINK_AI_VOICE
    return true;
#else
    return false;
#endif
  }
  return AiConfig::Get().HasKey(v);
}

bool AiCanSpeak() {
#if CROSSINK_AI_SPEAK
  return plusaudio::available();
#else
  return false;
#endif
}

AiVendor AiSpeakerFor(AiVendor v) {
  if (!AiCanSpeak()) return AiVendor::kCount;
  AiConfig& cfg = AiConfig::Get();
  switch (v) {
    case AiVendor::kGemini:
    case AiVendor::kChatGpt:
      return cfg.HasKey(v) ? v : AiVendor::kCount;
    case AiVendor::kClaude: {
      const AiVendor lender = cfg.ClaudeVoice();
      return lender == AiVendor::kXiaozhi ? AiVendor::kCount : lender;
    }
    default:
      return AiVendor::kCount;
  }
}

#if CROSSINK_AI_SPEAK
bool AiSpeak(AiVendor voice, const std::string& text, PcmRing* out, const std::atomic<bool>* cancel,
             std::string* error) {
  const std::string key = AiConfig::Get().Key(voice);
  if (key.empty()) {
    *error = AiText("No key for the voice", "Không có key cho giọng đọc");
    return false;
  }
  const AiHttpResult r = AiHttp(AiBuildTtsRequest(voice, key, text), nullptr, cancel, 20000, 4 * 1024 * 1024);
  if (r.status == -1) return false;
  if (r.status < 200 || r.status >= 300) {
    *error = r.status <= 0 ? r.error : AiErrorText(voice, r.status, r.body);
    return false;
  }
  std::vector<int16_t> pcm24, pcm16;
  if (!AiParseTts(voice, r.body, &pcm24, error)) return false;
  Resampler down(kAiTtsRate, 16000);
  down.Process(pcm24.data(), pcm24.size(), &pcm16);
  return PushAll(out, pcm16.data(), pcm16.size(), cancel);
}

std::string AiTranscribe(AiVendor voice, const int16_t* pcm, size_t n, const std::atomic<bool>* cancel,
                         std::string* error) {
  const std::string key = AiConfig::Get().Key(voice);
  if (key.empty()) {
    *error = AiText("No key for speech recognition", "Không có key để nhận dạng lời");
    return {};
  }
  const AiHttpResult r =
      AiHttp(AiBuildSttRequest(voice, key, AiWav(pcm, n, 16000)), nullptr, cancel, 20000, 64 * 1024);
  if (r.status == -1) return {};
  if (r.status < 200 || r.status >= 300) {
    *error = r.status <= 0 ? r.error : AiErrorText(voice, r.status, r.body);
    return {};
  }
  return AiParseStt(voice, r.body, error);
}
#endif  // CROSSINK_AI_SPEAK

bool AiRunTask(const char* name, int stack_bytes, std::function<void()> fn) {
  auto* arg = new (std::nothrow) TaskArg{std::move(fn)};
  if (!arg) return false;
  TaskHandle_t t = nullptr;
  if (xTaskCreateWithCaps(TaskMain, name, stack_bytes, arg, 5, &t, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
    delete arg;
    ESP_LOGE(TAG, "no task %s", name);
    return false;
  }
  return true;
}

// ---- AiTextJob ------------------------------------------------------------------------------

std::atomic<int> AiTextJob::running_{0};

std::shared_ptr<AiTextJob> AiTextJob::Start(AiVendor vendor, const std::string& system,
                                            const std::vector<AiMessage>& messages, const bool speak,
                                            std::string* why, const AiTaskContext* context) {
  std::unique_ptr<AiProvider> provider = AiMakeProvider(vendor, why, context);
  if (!provider) return nullptr;
  std::shared_ptr<AiTextJob> job(new (std::nothrow) AiTextJob());
  if (!job) {
    *why = AiText("Not enough memory", "Không đủ bộ nhớ");
    return nullptr;
  }
  job->self_ = job;
  const AiVendor voice = speak ? AiSpeakerFor(vendor) : AiVendor::kCount;
#if CROSSINK_AI_SPEAK
  if (voice != AiVendor::kCount && job->ring_.Ok()) job->speaker_.Start(&job->ring_);
#endif
  // The task holds the provider and a reference to the job until it ends.
  auto* raw = provider.release();
  ++running_;
  if (!AiRunTask("ai_text", 32 * 1024, [job, raw, system, messages, voice]() mutable {
        job->Run(std::unique_ptr<AiProvider>(raw), std::move(system), std::move(messages), voice);
      })) {
    delete raw;
    --running_;
    *why = AiText("Not enough memory to ask", "Không đủ bộ nhớ để hỏi");
    return nullptr;
  }
  return job;
}

void AiTextJob::Run(std::unique_ptr<AiProvider> provider, std::string system, std::vector<AiMessage> messages,
                    AiVendor voice) {
  const int64_t t0 = esp_timer_get_time();
#if CROSSINK_AI_SPEAK
  bool tts = voice != AiVendor::kCount && speaker_.Running();
  if (tts) {
    speak_running_ = true;
    std::shared_ptr<AiTextJob> self = self_.lock();
    if (!self || !AiRunTask("ai_speak", 32 * 1024, [self, voice]() { self->SpeakLoop(voice); })) {
      speak_running_ = false;
      tts = false;
    }
  }
  SentenceSplitter splitter;
  splitter.SetCommaCut(40);  // the first sentence early, at a comma, so the voice starts sooner
  bool firstQueued = false;
  auto queue_ready = [&]() {
    std::string s;
    while (splitter.Pop(&s)) {
      {
        std::lock_guard<std::mutex> lock(speak_mu_);
        speak_queue_.push_back(AiPlainText(s));
      }
      if (!firstQueued) {
        firstQueued = true;
        splitter.SetCommaCut(200);
      }
    }
  };
#else
  (void)voice;  // no speaker here: text only
#endif
  std::string error = AiWifiWait(&cancel_);
  if (error.empty() && !cancel_.load()) {
    {
      std::lock_guard<std::mutex> lock(mu_);
      snap_.phase = Phase::Asking;
      ++snap_.version;
    }
    std::string raw;
    error = provider->TextAsk(
        system, messages,
        [&](const std::string& delta) {
          raw += delta;
          {
            std::lock_guard<std::mutex> lock(mu_);
            snap_.text = AiPlainText(raw);
            ++snap_.version;
          }
#if CROSSINK_AI_SPEAK
          if (tts) {
            splitter.Push(delta);
            queue_ready();
          }
#endif
        },
        &cancel_);
#if CROSSINK_AI_SPEAK
    if (tts && !cancel_.load()) {
      const std::string rest = splitter.Flush();
      if (!rest.empty()) {
        std::lock_guard<std::mutex> lock(speak_mu_);
        speak_queue_.push_back(AiPlainText(rest));
      }
    }
#endif
  }
  // The text is complete: shown now; Wi-Fi stays up (phase not Done yet) until the last sentence's speech came.
  {
    std::lock_guard<std::mutex> lock(mu_);
    snap_.textDone = true;
    ++snap_.version;
  }
#if CROSSINK_AI_SPEAK
  speak_done_ = true;
  while (speak_running_.load()) vTaskDelay(pdMS_TO_TICKS(50));
  speaker_.Finish();
#endif
  {
    std::lock_guard<std::mutex> lock(mu_);
    snap_.error = cancel_.load() ? std::string() : error;
    snap_.errorKind = snap_.error.empty() ? AiErrorKind::kNone : provider->LastErrorKind();
    if (snap_.error.empty() && snap_.text.empty() && !cancel_.load()) {
      snap_.error = AiText("No answer.", "Không có câu trả lời.");
    }
    snap_.phase = Phase::Done;
    ++snap_.version;
  }
  ESP_LOGI(TAG, "%s answered in %d ms%s%s", AiVendorId(provider->Vendor()),
           static_cast<int>((esp_timer_get_time() - t0) / 1000), error.empty() ? "" : "; error: ",
           error.c_str());  // the reason only: never a key
  --running_;
}

#if CROSSINK_AI_SPEAK
void AiTextJob::SpeakLoop(AiVendor voice) {
  std::string speak_error;
  bool first = true;
  while (!cancel_.load()) {
    std::string sentence;
    {
      std::lock_guard<std::mutex> lock(speak_mu_);
      // The first piece alone, so the voice starts soon. After it, every sentence already queued in one request
      // (up to kSpeakJoinBytes): the text comes much faster than speech, and each request costs a TLS handshake and
      // the vendor's synthesis time - one per sentence left gaps between sentences (owner's report on the Plus).
      constexpr size_t kSpeakJoinBytes = 600;
      while (!speak_queue_.empty()) {
        std::string& next = speak_queue_.front();
        if (!sentence.empty() && sentence.size() + 1 + next.size() > kSpeakJoinBytes) break;
        if (!sentence.empty()) sentence += ' ';
        sentence += next;
        speak_queue_.erase(speak_queue_.begin());
        if (first) break;
      }
    }
    if (!sentence.empty()) first = false;
    if (sentence.empty()) {
      if (speak_done_.load()) break;
      vTaskDelay(pdMS_TO_TICKS(30));
      continue;
    }
    if (speak_error.empty() && !AiSpeak(voice, sentence, &ring_, &cancel_, &speak_error)) {
      ESP_LOGW(TAG, "read aloud stopped: %s", speak_error.c_str());
    }
  }
  speak_running_ = false;
}
#endif  // CROSSINK_AI_SPEAK

AiTextJob::Snapshot AiTextJob::Get() const {
  std::lock_guard<std::mutex> lock(mu_);
  Snapshot s = snap_;
#if CROSSINK_AI_SPEAK
  s.voicePaused = !speaker_.Idle() && speaker_.Paused();
  s.speaking = !speaker_.Idle() && !s.voicePaused && (speaker_.Playing() || ring_.Size() > 0);
#endif
  return s;
}

#endif  // CROSSINK_AI
