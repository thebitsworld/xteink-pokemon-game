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

#define TAG "AiProvider"

namespace {

// Gemini, ChatGPT, Claude: straight from the reader with the owner's key (inkdesk's DirectProvider).
class DirectProvider : public AiProvider {
 public:
  DirectProvider(AiVendor v, std::string key, std::string model, AiEffort effort)
      : v_(v), key_(std::move(key)), model_(std::move(model)), effort_(effort) {}
  AiVendor Vendor() const override { return v_; }

  std::string TextAsk(const std::string& system, const std::vector<AiMessage>& messages, const TextFn& on_text,
                      const std::atomic<bool>* cancel) override {
    const AiRequest req = AiBuildTextRequest(v_, key_, model_, system, messages, effort_);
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
      // A 429 over the quota ("exceeded your current quota") stays so: not tried again.
      const bool quota = r.status == 429 && r.body.find("quota") != std::string::npos;
      const bool busy = !quota && (r.status == 503 || r.status == 500 || r.status == 429);
      if (!busy || streamed) break;
    }
    if (r.status == -1) return {};
    if (r.status >= 200 && r.status < 300) sse.Finish(on_event);
    if (r.status <= 0) return r.error;
    if (r.status < 200 || r.status >= 300) return AiErrorText(v_, r.status, r.body);
    return stream_error;
  }

 private:
  AiVendor v_;
  std::string key_, model_;
  AiEffort effort_;
};

std::string NoKeyText(AiVendor v) {
  return std::string(AiText("No ", "Chưa có key ")) + AiVendorName(v) +
         AiText(" key yet. Add one in Settings > AI.", ". Hãy thêm key trong Cài đặt > AI.");
}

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
  const AiHttpResult r = AiHttp(AiBuildModelsRequest(v, cfg.Key(v)), nullptr, nullptr, 15000, 512 * 1024);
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

std::unique_ptr<AiProvider> AiMakeProvider(AiVendor v, std::string* why) {
  AiConfig& cfg = AiConfig::Get();
  if (v == AiVendor::kXiaozhi) {
    *why = AiText("Xiaozhi answers by voice only: add a Gemini, ChatGPT or Claude key for typed questions.",
                  "Xiaozhi chỉ trả lời bằng giọng nói: hãy thêm key Gemini, ChatGPT hoặc Claude để hỏi bằng chữ.");
    return nullptr;
  }
  if (!cfg.HasKey(v)) {
    *why = NoKeyText(v);
    return nullptr;
  }
  return std::make_unique<DirectProvider>(v, cfg.Key(v), cfg.Model(v), cfg.Effort(v));
}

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
                                            const std::vector<AiMessage>& messages, std::string* why) {
  std::unique_ptr<AiProvider> provider = AiMakeProvider(vendor, why);
  if (!provider) return nullptr;
  std::shared_ptr<AiTextJob> job(new (std::nothrow) AiTextJob());
  if (!job) {
    *why = AiText("Not enough memory", "Không đủ bộ nhớ");
    return nullptr;
  }
  // The task holds the provider and a reference to the job until it ends.
  auto* raw = provider.release();
  ++running_;
  if (!AiRunTask("ai_text", 32 * 1024, [job, raw, system, messages]() mutable {
        job->Run(std::unique_ptr<AiProvider>(raw), std::move(system), std::move(messages));
      })) {
    delete raw;
    --running_;
    *why = AiText("Not enough memory to ask", "Không đủ bộ nhớ để hỏi");
    return nullptr;
  }
  return job;
}

void AiTextJob::Run(std::unique_ptr<AiProvider> provider, std::string system, std::vector<AiMessage> messages) {
  const int64_t t0 = esp_timer_get_time();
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
          std::lock_guard<std::mutex> lock(mu_);
          snap_.text = AiPlainText(raw);
          ++snap_.version;
        },
        &cancel_);
  }
  {
    std::lock_guard<std::mutex> lock(mu_);
    snap_.error = cancel_.load() ? std::string() : error;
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

AiTextJob::Snapshot AiTextJob::Get() const {
  std::lock_guard<std::mutex> lock(mu_);
  return snap_;
}

#endif  // CROSSINK_AI
