#include "ai_xiaozhi_text.h"

#if CROSSINK_AI_VOICE

#include <ai_reader.h>
#include <esp_log.h>
#include <esp_timer.h>

#include <cstdio>
#include <cstdlib>

#include "ai_xiaozhi.h"

#define TAG "XiaozhiText"

namespace {

int64_t NowMs() { return esp_timer_get_time() / 1000; }

// How long to wait: for the server's MCP tools list after the hello (so the tools are known before the question),
// for anything at all, for the whole answer, and after "tts stop" for another turn (an answer after a tool call).
constexpr int64_t kToolsWaitMs = 3000;
constexpr int64_t kIdleMs = 30000;
constexpr int64_t kTotalMs = 120000;
constexpr int64_t kAfterStopMs = 1500;

class XiaozhiTextProvider : public AiProvider {
 public:
  explicit XiaozhiTextProvider(AiTaskContext context) : ctx_(std::move(context)) {}
  AiVendor Vendor() const override { return AiVendor::kXiaozhi; }

  std::string TextAsk(const std::string&, const std::vector<AiMessage>&, const TextFn& on_text,
                      const std::atomic<bool>* cancel) override {
    errorKind_ = AiErrorKind::kNone;
    const xiaozhi::Status st = xiaozhi::CheckConfig();
    if (st.check == xiaozhi::Check::kNeedsCode) {
      return AiText("Xiaozhi is not linked to an account yet: open Apps > AI assistant once and enter its code at "
                    "xiaozhi.me, then ask again.",
                    "Xiaozhi chưa được liên kết tài khoản: hãy mở Ứng dụng > Trợ lý AI một lần và nhập mã ở "
                    "xiaozhi.me, rồi hỏi lại.");
    }
    if (st.check != xiaozhi::Check::kReady) return st.error;
    xiaozhi::Link link;
    std::string error;
    if (!xiaozhi::Open(st.config, &link, &error)) return error;

    AiXiaozhiAsk ask;
    ask.task = ctx_.task;
    ask.title = ctx_.title;
    ask.selection = ctx_.selection;
    ask.sentence = ctx_.sentence;
    ask.question = ctx_.question;
    const std::string message = AiXiaozhiTaskText(ask);

    const int64_t start = NowMs();
    int64_t lastMessage = start;
    int64_t stoppedAt = 0;  // "tts stop" seen (0: not, or another turn began)
    bool asked = false, toolsListed = false, gotText = false;
    std::string alert;
    int sentences = 0;
    AiWebSocket::Msg m;
    while (true) {
      if (cancel && cancel->load()) break;
      const int64_t now = NowMs();
      if (!asked && (toolsListed || now - start >= kToolsWaitMs)) {
        // The question once the tools are known (xiaozhi lists them right after the hello).
        link.ws.SendText(XzDetect(link.session_id, message));
        asked = true;
        lastMessage = now;
      }
      if (stoppedAt > 0 && now - stoppedAt >= kAfterStopMs) break;
      if (now - start >= kTotalMs) {
        if (!gotText) error = AiText("Xiaozhi took too long to answer.", "Xiaozhi trả lời quá lâu.");
        break;
      }
      if (asked && now - lastMessage >= kIdleMs) {
        if (!gotText) error = AiText("Xiaozhi did not answer.", "Xiaozhi không trả lời.");
        break;
      }
      if (!link.ws.Pop(&m, 200)) {
        if (link.ws.Closed()) {
          if (!gotText) {
            error = AiText("Xiaozhi closed the connection", "Xiaozhi đã đóng kết nối") +
                    (link.ws.CloseReason().empty() ? std::string() : " (" + link.ws.CloseReason() + ")");
          }
          break;
        }
        continue;
      }
      lastMessage = NowMs();
      if (m.binary) continue;  // the answer's voice: not played (the screen reads the words)
      XzMessage x;
      if (!XzParse(m.data, &x)) continue;
      if (x.type == "tts") {
        if (x.state == "start") {
          stoppedAt = 0;
        } else if (x.state == "sentence_start" && !x.text.empty()) {
          stoppedAt = 0;
          ++sentences;
          gotText = true;
          on_text((sentences > 1 ? " " : "") + x.text);
        } else if (x.state == "stop") {
          stoppedAt = NowMs();
        }
      } else if (x.type == "mcp") {
        const aijson::Node* payload = aijson::At(&x.root, "payload");
        if (payload == nullptr) continue;
        std::string reply;
        McpCall call;
        switch (McpHandle(*payload, "xteink-pokemon", "1", &reply, &call)) {
          case McpAction::kReply:
            if (aijson::Str(aijson::At(payload, "method")) == "tools/list") toolsListed = true;
            link.ws.SendText(XzMcp(link.session_id, reply));
            break;
          case McpAction::kCall: {
            bool isError = false;
            const std::string text = RunTool(call, &isError);
            link.ws.SendText(XzMcp(link.session_id, McpResult(call.id, text, isError)));
            stoppedAt = 0;  // the answer comes after the tool
            break;
          }
          default:
            break;
        }
      } else if (x.type == "alert") {
        alert = aijson::Str(aijson::At(&x.root, "message"));
        ESP_LOGW(TAG, "alert: %s", alert.c_str());
      }
    }
    link.ws.Close();
    ESP_LOGI(TAG, "answered: %d sentences in %d ms", sentences, static_cast<int>(NowMs() - start));
    if (cancel && cancel->load()) return {};
    if (!gotText && error.empty()) {
      error = alert.empty() ? std::string(AiText("Xiaozhi gave no answer.", "Xiaozhi không có câu trả lời."))
                            : std::string(AiText("Xiaozhi: ", "Xiaozhi: ")) + alert;
    }
    if (!error.empty()) errorKind_ = AiClassifyError(0, alert.empty() ? error : alert);
    return gotText ? std::string() : error;
  }

 private:
  // The reader's tools as far as a typed question needs them: the page and the passage of this task.
  std::string RunTool(const McpCall& call, bool* isError) {
    *isError = false;
    const std::string name = call.tool ? call.tool->name : "";
    if (name == "get_current_page") {
      const auto part = call.args.find("part");
      if (part != call.args.end() && part->second == "next") {
        return "There is no more text for this question: answer from the page already given.";
      }
      if (ctx_.pageText.empty()) {
        *isError = true;
        return "The page has no text.";
      }
      char head[200];
      std::snprintf(head, sizeof(head), "Book: %s. Chapter: %s. Page %d of the chapter.\n\n", ctx_.title.c_str(),
                    ctx_.chapter.c_str(), ctx_.page);
      return head + ctx_.pageText;
    }
    if (name == "get_selection") {
      if (ctx_.selection.empty()) {
        *isError = true;
        return "Nothing is selected: the question is about the page (get_current_page).";
      }
      return ctx_.selection;
    }
    *isError = true;
    return "Not available while answering a typed question: answer it with the page and the passage only.";
  }

  AiTaskContext ctx_;
};

}  // namespace

std::unique_ptr<AiProvider> AiMakeXiaozhiTextProvider(const AiTaskContext& context, std::string* why) {
  if (!AiXiaozhiTaskSupported(context.task)) {
    *why = AiText("Xiaozhi cannot recap the story (it needs whole chapters): pick Gemini, ChatGPT, Claude or an "
                  "OpenAI-compatible service for this.",
                  "Xiaozhi không tóm tắt truyện được (cần cả chương): hãy chọn Gemini, ChatGPT, Claude hoặc dịch vụ "
                  "kiểu OpenAI cho việc này.");
    return nullptr;
  }
  return std::make_unique<XiaozhiTextProvider>(context);
}

#endif  // CROSSINK_AI_VOICE
