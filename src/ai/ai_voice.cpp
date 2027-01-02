#include "ai_voice.h"

#if CROSSINK_AI_VOICE

#include <algorithm>
#include <deque>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#if CROSSINK_SERIAL_INPUT
#include <esp_netif.h>
#include <lwip/netdb.h>
#include <ping/ping_sock.h>
#endif
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <opus_decoder.h>
#include <opus_encoder.h>

#include "ai_config.h"
#include "ai_net.h"
#include "ai_provider.h"
#include "ai_xiaozhi.h"
#include "network/WifiPowerSaveGuard.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"

#define TAG "AiVoice"

// xteink-pokemon: voice timing diagnostics for test builds (CROSSINK_SERIAL_INPUT), through the ROM console
// (ESP_LOGx does not reach the serial port in these builds).
#if CROSSINK_SERIAL_INPUT
#include <esp_rom_sys.h>
#define VDIAG(fmt, ...) esp_rom_printf("[VDIAG %lu] " fmt "\n", (unsigned long)(esp_timer_get_time() / 1000), ##__VA_ARGS__)
#else
#define VDIAG(fmt, ...) ((void)0)
#endif


namespace {

constexpr int kFrame = 960;              // 60 ms at 16 kHz: one Opus frame, one uplink piece
constexpr int kMaxTalkSamples = 16000 * 30; // a held button is cut after 30 s
constexpr size_t kMaxLines = 40;
// The answer's voice arrives in bursts, and a panel refresh holds both cores
// for ~0.7 s: playback starts only with this much queued (or the whole answer
// in), and when the queue runs dry mid-answer it waits for kRebuffer again.
// What is written goes into the BSP's queue (4 s), which plays on through a refresh.
// xiaozhi sends its voice about as fast as it plays, with pauses between
// sentences (seen on the device: 30 s of voice over ~40 s), so the margin is wide.
// xteink-pokemon: 1.5 s / 0.3 s (inkdesk 2 s / 1.5 s). After its first second a Gemini Live answer comes at about
// the pace it plays, so what is gathered first is the cushion for the rest: a panel refresh on the Plus stops the
// network for ~0.7 s (the transcript is redrawn while it talks).
constexpr size_t kPrebuffer = 16000 * 15 / 10;  // 1.5 s
constexpr size_t kRebuffer = 16000 * 3 / 10;   // 0.3 s: a longer wait made gaps between sentences
// Mid-answer the amplifier stays on through a pause up to this long.
constexpr int64_t kMidAnswerQuietUs = 8000 * 1000;
constexpr const char* kGeminiLiveUrl =
    "wss://generativelanguage.googleapis.com/ws/google.ai.generativelanguage.v1beta.GenerativeService.BidiGenerateContent";

std::string VoiceSystemPrompt() {
    return AiSystemPrompt() +
           " Your answer is spoken aloud: talk naturally, in full sentences rather than bullet points, and say all "
           "of it. "
           "You have tools to read the book being read (its open page, or where the user stopped in the last book), "
           "the selected passage, tell the weather where the reader is, list the library's books and open one, set "
           "alarms and reminders (and list or cancel them), and save a note (into the open book, or with no book open "
           "into the voice notes file); use them when the user asks about those things. When the user asks you to "
           "read the book or the page aloud, read the text get_current_page returns word for word and in full, in its own language, without "
           "summarising or commenting; at its end call get_current_page with part \"next\" and go on reading until "
           "the user stops you. When you tell the weather, say which place it is for. For the date or the time, call "
           "get_time: it gives the reader's local time and time zone (yours is UTC).";
}

int64_t Now() { return esp_timer_get_time(); }

} // namespace

// ---- What the task, the sessions and the screen share ----------------------------------

struct AiVoice::Shared {
    std::mutex mu;
    bool interpret = false;  // live interpreting (PLAN 42): its own prompt, no tools
    std::string Prompt() const { return interpret ? AiInterpretPrompt() : VoiceSystemPrompt(); }
    View view;
    int user_line = -1, answer_line = -1;
    std::deque<ToolCall> tools;
    struct Result {
        ToolCall call;
        std::string text;
        bool error;
    };
    std::deque<Result> results;
    std::atomic<bool> stop{false}, talk{false}, running{false};
    std::atomic<int64_t> activity{0};
    PcmRing ring{16000 * 60}; // the answer's voice, 16 kHz, up to a minute queued

    void Changed() { ++view.version; }
    void SetState(State s) {
        std::lock_guard<std::mutex> lock(mu);
        if (view.state == s) return;
        VDIAG("state %d -> %d", static_cast<int>(view.state), static_cast<int>(s));
        view.state = s;
        Changed();
    }
    State GetState() {
        std::lock_guard<std::mutex> lock(mu);
        return view.state;
    }
    void Fail(const std::string& why) {
        std::lock_guard<std::mutex> lock(mu);
        view.state = State::kError;
        view.error = why;
        Changed();
        ESP_LOGW(TAG, "error: %s", why.c_str());
    }
    void NewTurn() {
        std::lock_guard<std::mutex> lock(mu);
        user_line = answer_line = -1;
    }
    void Trim() {
        while (view.lines.size() > kMaxLines) {
            view.lines.erase(view.lines.begin());
            if (user_line >= 0) --user_line;
            if (answer_line >= 0) --answer_line;
        }
    }
    void User(const std::string& text) {
        if (text.empty()) return;
        std::lock_guard<std::mutex> lock(mu);
        if (user_line >= 0 && user_line < static_cast<int>(view.lines.size())) {
            view.lines[user_line].text += text;
        } else if (answer_line >= 0 && answer_line == static_cast<int>(view.lines.size()) - 1) {
            // The words heard came after the answer began (ChatGPT): put them before it.
            view.lines.insert(view.lines.begin() + answer_line, Line{true, text});
            user_line = answer_line++;
        } else {
            view.lines.push_back({true, text});
            user_line = static_cast<int>(view.lines.size()) - 1;
        }
        Trim();
        Changed();
    }
    void Answer(const std::string& text) {
        if (text.empty()) return;
        std::lock_guard<std::mutex> lock(mu);
        if (answer_line >= 0 && answer_line < static_cast<int>(view.lines.size())) {
            view.lines[answer_line].text += text;
        } else {
            view.lines.push_back({false, text});
            answer_line = static_cast<int>(view.lines.size()) - 1;
        }
        Trim();
        Changed();
    }
    void Activation(const std::string& code, const std::string& note) {
        std::lock_guard<std::mutex> lock(mu);
        view.state = State::kActivation;
        view.code = code;
        view.code_note = note;
        Changed();
    }
    void PushTool(ToolCall c) {
        std::lock_guard<std::mutex> lock(mu);
        tools.push_back(std::move(c));
    }
    bool PopResult(Result* out) {
        std::lock_guard<std::mutex> lock(mu);
        if (results.empty()) return false;
        *out = std::move(results.front());
        results.pop_front();
        return true;
    }
    void Touch() { activity = Now(); }
};

namespace {

using Shared = AiVoice::Shared;
using State = AiVoice::State;

// One vendor's conversation. Every call comes from the voice task.
class Session {
public:
    explicit Session(std::shared_ptr<Shared> sh) : owner_(std::move(sh)), sh_(owner_.get()) {}
    virtual ~Session() = default;
    /** Connect (blocking; may show xiaozhi's code and wait). */
    virtual bool Open(std::string* error) = 0;
    virtual void BeginTalk() = 0;
    virtual void Uplink(const int16_t* pcm, size_t n) = 0;
    virtual void EndTalk() = 0;
    /** Handle what arrived; the answer's voice into sh_->ring. */
    virtual void Pump() = 0;
    virtual void ToolResult(const AiVoice::ToolCall& call, const std::string& text, bool error) = 0;
    /** The owner talks over the answer. */
    virtual void Abort() {}
    virtual bool Alive() const = 0;
    /** The answer is over (all its sound has arrived). */
    bool TurnDone() const { return turn_done_; }

protected:
    void PushVoice(const int16_t* pcm, size_t n) {
        const size_t k = sh_->ring.Push(pcm, n);
        if (k < n) ESP_LOGW(TAG, "voice queue full: %u samples dropped", static_cast<unsigned>(n - k));
        sh_->Touch();
    }
    bool CallFromLive(const LiveEvent& e) {
        const AiTool* tool = AiFindTool(e.name);
        AiVoice::ToolCall c;
        c.id = e.call_id;
        c.tool = tool;
        std::string err;
        if (tool == nullptr || !AiToolArgsFrom(*tool, &e.args, &c.args, &err)) {
            c.tool = tool;
            ToolResult(c, tool == nullptr ? AiText("No such tool.", "Không có công cụ này.") : AiText("Wrong arguments: ", "Tham số sai: ") + err, true);
            return false;
        }
        sh_->PushTool(std::move(c));
        return true;
    }
    std::shared_ptr<Shared> owner_; // a turn's own task keeps it alive too (Claude)
    Shared* sh_;
    bool turn_done_ = true;
};

// ---- xiaozhi ------------------------------------------------------------------------

class XiaozhiSession : public Session {
public:
    using Session::Session;

    bool Open(std::string* error) override {
        xiaozhi::Status st = xiaozhi::CheckConfig();
        if (st.check == xiaozhi::Check::kNeedsCode) {
            sh_->Activation(st.code, st.message);
            // Poll until the owner types the code at xiaozhi.me (as the vendor: every few seconds).
            int64_t next = 0;
            const int64_t until = Now() + 10LL * 60 * 1000 * 1000;
            while (!sh_->stop.load() && Now() < until) {
                if (Now() >= next) {
                    std::string poll_error;
                    if (xiaozhi::PollActivation(&poll_error)) break;
                    if (!poll_error.empty()) ESP_LOGW(TAG, "activation poll: %s", poll_error.c_str());
                    next = Now() + 5 * 1000 * 1000;
                }
                vTaskDelay(pdMS_TO_TICKS(100));
            }
            if (sh_->stop.load()) return false;
            sh_->SetState(State::kConnecting);
            st = xiaozhi::CheckConfig();
            if (st.check == xiaozhi::Check::kNeedsCode) {
                *error = AiText("The code was not entered at xiaozhi.me (timed out)", "Chưa nhập mã ở xiaozhi.me (hết giờ chờ)");
                return false;
            }
        }
        if (st.check != xiaozhi::Check::kReady) {
            *error = st.error;
            return false;
        }
        if (!xiaozhi::Open(st.config, &link_, error)) return false;
        // xiaozhi takes no system prompt from the device: interpreting is asked for as the first words.
        if (sh_->interpret) link_.ws.SendText(XzDetect(link_.session_id, AiInterpretKickoff()));
        encoder_ = std::make_unique<OpusEncoderWrapper>(16000, 1, 60);
        encoder_->SetComplexity(3); // the default took 13 ms a 60 ms frame; lighter, the pump keeps up
        decoder_ = std::make_unique<OpusDecoderWrapper>(link_.server_rate, 1, link_.server_frame_ms);
        down_ = std::make_unique<Resampler>(link_.server_rate, 16000);
        return true;
    }
    void BeginTalk() override {
        if (!turn_done_) link_.ws.SendText(XzAbort(link_.session_id));
        link_.ws.SendText(XzListen(link_.session_id, true));
    }
    void Uplink(const int16_t* pcm, size_t n) override {
        std::vector<uint8_t> packet;
        if (encoder_->Encode(std::vector<int16_t>(pcm, pcm + n), packet) && !packet.empty()) {
            link_.ws.SendBinary(packet.data(), packet.size());
        }
    }
    void EndTalk() override {
        link_.ws.SendText(XzListen(link_.session_id, false));
        turn_done_ = false;
    }
    void Abort() override {
        if (!turn_done_) link_.ws.SendText(XzAbort(link_.session_id));
    }
    void Pump() override {
        AiWebSocket::Msg m;
        for (int i = 0; i < 16 && link_.ws.Pop(&m, 0); ++i) {
            sh_->Touch();
            if (m.binary) {
                ++rx_frames_;
                pcm_.clear();
                if (!decoder_->Decode(std::vector<uint8_t>(m.data.begin(), m.data.end()), pcm_)) {
                    ++bad_frames_;
                    continue;
                }
                pcm16_.clear();
                down_->Process(pcm_.data(), pcm_.size(), &pcm16_);
                PushVoice(pcm16_.data(), pcm16_.size());
                continue;
            }
            XzMessage x;
            if (!XzParse(m.data, &x)) continue;
            if (x.type == "stt") {
                ESP_LOGI(TAG, "xiaozhi heard %u bytes of words", static_cast<unsigned>(x.text.size()));
                sh_->User(x.text);
                VDIAG("xiaozhi heard: %s", x.text.c_str());
            } else if (x.type == "tts") {
                if (x.state == "start") {
                    turn_done_ = false;
                    rx_frames_ = bad_frames_ = sentences_ = 0;
                } else if (x.state == "sentence_start") {
                    ++sentences_;
                    sh_->Answer(x.text + " ");
                    VDIAG("xiaozhi says: %s", x.text.c_str());
                } else if (x.state == "stop") {
                    turn_done_ = true;
                    ESP_LOGI(TAG, "xiaozhi answered: %d sentences, %d Opus frames (%d undecodable)", sentences_,
                             rx_frames_, bad_frames_);
                }
            } else if (x.type == "mcp") {
                // xteink-pokemon: "mcp" used to come after the catch-all "not llm" branch (now below) and was never reached:
                // xiaozhi got no answer to initialize / tools/list, so it knew no device tool and could not read
                // the book. It comes first now.
                const aijson::Node* payload = aijson::At(&x.root, "payload");
                if (payload == nullptr) continue;
                std::string reply;
                McpCall call;
                switch (McpHandle(*payload, "xteink-pokemon", "1", &reply, &call)) {
                case McpAction::kReply:
                    link_.ws.SendText(XzMcp(link_.session_id, reply));
                    break;
                case McpAction::kCall: {
                    AiVoice::ToolCall c;
                    c.id = std::to_string(call.id);
                    c.tool = call.tool;
                    c.args = std::move(call.args);
                    sh_->PushTool(std::move(c));
                    break;
                }
                default:
                    break;
                }
            } else if (x.type != "llm") {  // anything else, for the log
                ESP_LOGI(TAG, "xiaozhi message \"%s\" (%s)", x.type.c_str(), x.state.c_str());
            }
            if (x.type == "alert") {
                ESP_LOGW(TAG, "xiaozhi alert: status \"%s\", message \"%s\"",
                         aijson::Str(aijson::At(&x.root, "status")).c_str(), aijson::Str(aijson::At(&x.root, "message")).c_str());
            }
            // "system" (reboot and the like) and "alert" do nothing more: the server never runs the device.
        }
    }
    void ToolResult(const AiVoice::ToolCall& call, const std::string& text, bool error) override {
        link_.ws.SendText(XzMcp(link_.session_id, McpResult(atoi(call.id.c_str()), text, error)));
    }
    bool Alive() const override { return link_.ws.Connected(); }

private:
    xiaozhi::Link link_;
    std::unique_ptr<OpusEncoderWrapper> encoder_;
    std::unique_ptr<OpusDecoderWrapper> decoder_;
    std::unique_ptr<Resampler> down_;
    std::vector<int16_t> pcm_, pcm16_;
    int rx_frames_ = 0, bad_frames_ = 0, sentences_ = 0;
};

// ---- Gemini Live -----------------------------------------------------------------------

class GeminiSession : public Session {
public:
    using Session::Session;

    bool Open(std::string* error) override {
        AiConfig& cfg = AiConfig::Get();
        if (!ws_.Connect(kGeminiLiveUrl, {{"x-goog-api-key", cfg.Key(AiVendor::kGemini)}}, 15000, error)) return false;
        ws_.SendText(GlSetup(cfg.VoiceModel(AiVendor::kGemini), sh_->Prompt(), !sh_->interpret, resume_handle_));
        return WaitReady(error, [](const std::string& m, std::vector<LiveEvent>* ev) { GlParse(m, ev); });
    }
    // Talking over an answer: the server generates far ahead of a slow link (a book read aloud: over a minute queued
    // behind its "interrupted"), and all of it would play before the new question is heard. A new connection drops
    // that; session resumption keeps the conversation.
    void Abort() override {
        // Without a resumption handle yet (the server sends one between turns) the new connection starts afresh: the
        // conversation is lost, but the answer stops.
        if (turn_done_) return;
        VDIAG("abort: reconnecting to drop the queued answer (%s)", resume_handle_.empty() ? "new session" : "resumed");
        ws_.Close();
        sh_->ring.Clear();
        std::string error;
        if (!Open(&error)) VDIAG("abort: reconnect failed: %s", error.c_str());
        turn_done_ = true;
    }
    void BeginTalk() override {
        sh_->ring.Clear();
        ws_.SendText(GlActivity(true));
    }
    void Uplink(const int16_t* pcm, size_t n) override { ws_.SendText(GlAudio(pcm, n)); }
    void EndTalk() override {
        ws_.SendText(GlActivity(false));
        turn_done_ = false;
    }
    void Pump() override {
        AiWebSocket::Msg m;
        std::vector<LiveEvent> ev;
        for (int i = 0; i < 16 && ws_.Pop(&m, 0); ++i) {
            sh_->Touch();
            ev.clear();
            GlParse(m.data, &ev);
            Handle(ev);
        }
    }
    void ToolResult(const AiVoice::ToolCall& call, const std::string& text, bool error) override {
        ws_.SendText(GlToolResponse(call.id, call.tool ? call.tool->name : "", error ? "Lỗi: " + text : text));
    }
    bool Alive() const override { return ws_.Connected(); }

protected:
    template <typename Parse>
    bool WaitReady(std::string* error, Parse parse) {
        const int64_t until = Now() + 12 * 1000 * 1000;
        AiWebSocket::Msg m;
        std::vector<LiveEvent> ev;
        while (Now() < until && !sh_->stop.load()) {
            if (!ws_.Pop(&m, 300)) {
                if (ws_.Closed()) break;
                continue;
            }
            ev.clear();
            parse(m.data, &ev);
            for (const LiveEvent& e : ev) {
                if (e.kind == LiveEvent::Kind::kReady) return true;
                if (e.kind == LiveEvent::Kind::kError) {
                    *error = e.text;
                    return false;
                }
            }
        }
        *error = AiText("The server is not ready", "Máy chủ không sẵn sàng") + (ws_.CloseReason().empty() ? std::string() : " (" + ws_.CloseReason() + ")");
        return false;
    }
    void Handle(const std::vector<LiveEvent>& ev) {
        for (const LiveEvent& e : ev) {
            switch (e.kind) {
            case LiveEvent::Kind::kUserText: sh_->User(e.text); break;
            case LiveEvent::Kind::kAnswerText: sh_->Answer(e.text); break;
            case LiveEvent::Kind::kAudio: {
                pcm16_.clear();
                down_.Process(e.pcm.data(), e.pcm.size(), &pcm16_);
                PushVoice(pcm16_.data(), pcm16_.size());
                const int64_t now = Now();
                VDIAG("audio %u ms, gap %d ms, ring %u ms", (unsigned)(pcm16_.size() / 16),
                      last_audio_ ? (int)((now - last_audio_) / 1000) : -1, (unsigned)(sh_->ring.Size() / 16));
                last_audio_ = now;
                break;
            }
            case LiveEvent::Kind::kResume: resume_handle_ = e.text; break;
            case LiveEvent::Kind::kTurnDone:
                VDIAG("turn done");
                turn_done_ = true;
                last_audio_ = 0;
                break;
            case LiveEvent::Kind::kInterrupted:
                VDIAG("interrupted by the server: ring of %u ms dropped", (unsigned)(sh_->ring.Size() / 16));
                sh_->ring.Clear();
                break;
            case LiveEvent::Kind::kToolCall: CallFromLive(e); break;
            case LiveEvent::Kind::kError:
                sh_->Answer("[" + e.text + "]");
                turn_done_ = true;
                break;
            default: break;
            }
        }
    }
    AiWebSocket ws_;
    std::string resume_handle_;  // Gemini session resumption (sessionResumptionUpdate)
    int64_t last_audio_ = 0;
    Resampler down_{24000, 16000};
    std::vector<int16_t> pcm16_;
};

// ---- ChatGPT Realtime -------------------------------------------------------------------

class OpenAiSession : public GeminiSession {
public:
    using GeminiSession::GeminiSession;

    bool Open(std::string* error) override {
        AiConfig& cfg = AiConfig::Get();
        const std::string url = "wss://api.openai.com/v1/realtime?model=" + cfg.VoiceModel(AiVendor::kChatGpt);
        if (!ws_.Connect(url, {{"Authorization", "Bearer " + cfg.Key(AiVendor::kChatGpt)}}, 15000, error)) return false;
        ws_.SendText(OaSessionUpdate(sh_->Prompt(), !sh_->interpret));
        return WaitReady(error, [](const std::string& m, std::vector<LiveEvent>* ev) { OaParse(m, ev); });
    }
    void BeginTalk() override {
        if (!turn_done_) ws_.SendText(OaCancel());
        sh_->ring.Clear();
        ws_.SendText(OaClear());
        up_.Reset();
    }
    void Uplink(const int16_t* pcm, size_t n) override {
        pcm24_.clear();
        up_.Process(pcm, n, &pcm24_);
        ws_.SendText(OaAppend(pcm24_.data(), pcm24_.size()));
    }
    void EndTalk() override {
        ws_.SendText(OaCommit());
        ws_.SendText(OaResponseCreate());
        turn_done_ = false;
    }
    void Pump() override {
        AiWebSocket::Msg m;
        std::vector<LiveEvent> ev;
        for (int i = 0; i < 16 && ws_.Pop(&m, 0); ++i) {
            sh_->Touch();
            ev.clear();
            OaParse(m.data, &ev);
            Handle(ev);
        }
    }
    void ToolResult(const AiVoice::ToolCall& call, const std::string& text, bool error) override {
        ws_.SendText(OaToolOutput(call.id, error ? "Lỗi: " + text : text));
        ws_.SendText(OaResponseCreate());
    }
    void Abort() override {
        if (!turn_done_) ws_.SendText(OaCancel());
    }

private:
    Resampler up_{16000, 24000};
    std::vector<int16_t> pcm24_;
};

// ---- Claude with a borrowed voice --------------------------------------------------------

class ClaudeSession : public Session {
public:
    using Session::Session;
    ~ClaudeSession() override {
        if (turn_) turn_->cancel = true;
    }

    bool Open(std::string* error) override {
        lender_ = AiConfig::Get().ClaudeVoice();
        if (!AiConfig::Get().HasKey(AiVendor::kClaude)) {
            *error = AiText("No Claude key", "Chưa có key Claude");
            return false;
        }
        if (lender_ == AiVendor::kXiaozhi) {
            *error = AiText("Claude has no voice of its own: add a Gemini or ChatGPT key to borrow one (Settings > Apps & features > AI).", "Claude không có giọng riêng: thêm key Gemini hoặc ChatGPT để mượn giọng (Cài đặt > Ứng dụng & tính năng > AI).");
            return false;
        }
        return true;
    }
    void BeginTalk() override {
        Abort();
        heard_.clear();
    }
    void Uplink(const int16_t* pcm, size_t n) override { heard_.insert(heard_.end(), pcm, pcm + n); }
    void EndTalk() override {
        if (heard_.size() < 16000 / 3) { // shorter than a third of a second: a slip
            heard_.clear();
            turn_done_ = true;
            return;
        }
        turn_done_ = false;
        auto turn = std::make_shared<Turn>();
        turn_ = turn;
        turn->pcm.swap(heard_);
        turn->history = history_;
        std::shared_ptr<Shared> sh = owner_;
        const AiVendor lender = lender_;
        // The three steps on a task of their own, so the voice task keeps playing meanwhile.
        if (!AiRunTask("ai_claude", 16 * 1024, [turn, sh, lender]() { RunTurn(turn, sh.get(), lender); })) {
            sh_->Answer(AiText("[Not enough memory]", "[Không đủ bộ nhớ]"));
            turn_done_ = true;
        }
    }
    void Pump() override {
        if (turn_ && turn_->done.load()) {
            if (!turn_->question.empty() && !turn_->answer.empty()) {
                history_.push_back({true, turn_->question});
                history_.push_back({false, turn_->answer});
                if (history_.size() > 12) history_.erase(history_.begin(), history_.begin() + 2);
            }
            turn_.reset();
            turn_done_ = true;
        }
    }
    void ToolResult(const AiVoice::ToolCall&, const std::string&, bool) override {}
    void Abort() override {
        if (turn_) {
            turn_->cancel = true;
            turn_.reset();
        }
        sh_->ring.Clear();
        turn_done_ = true;
    }
    bool Alive() const override { return true; }

private:
    struct Turn {
        std::vector<int16_t> pcm;
        std::vector<AiMessage> history;
        std::string question, answer;
        std::atomic<bool> cancel{false}, done{false};
    };

    static void RunTurn(const std::shared_ptr<Turn>& t, Shared* sh, AiVendor lender) {
        std::string error;
        t->question = AiTranscribe(lender, t->pcm.data(), t->pcm.size(), &t->cancel, &error);
        t->pcm = std::vector<int16_t>();
        if (t->cancel.load()) {
            t->done = true;
            return;
        }
        if (t->question.empty()) {
            sh->Answer(error.empty() ? AiText("[Did not catch that, please say it again]", "[Không nghe rõ, nói lại nhé]") : "[" + error + "]");
            t->done = true;
            return;
        }
        sh->User(t->question);
        std::string why;
        std::unique_ptr<AiProvider> claude = AiMakeProvider(AiVendor::kClaude, &why);
        if (!claude) {
            sh->Answer("[" + why + "]");
            t->done = true;
            return;
        }
        std::vector<AiMessage> messages = t->history;
        messages.push_back({true, t->question});
        SentenceSplitter splitter;
        std::string speak_error;
        auto speak = [&](const std::string& s) {
            if (!s.empty() && speak_error.empty() && !t->cancel.load()) {
                AiSpeak(lender, AiPlainText(s), &sh->ring, &t->cancel, &speak_error);
                sh->Touch();
            }
        };
        const std::string err = claude->TextAsk(
            sh->Prompt(), messages,
            [&](const std::string& delta) {
                if (t->cancel.load()) return;
                t->answer += delta;
                sh->Answer(AiPlainText(delta));
                splitter.Push(delta);
                std::string s;
                while (splitter.Pop(&s)) speak(s); // each sentence read as it is finished
            },
            &t->cancel);
        speak(splitter.Flush());
        if (!err.empty() && !t->cancel.load()) sh->Answer("[" + err + "]");
        if (!speak_error.empty()) ESP_LOGW(TAG, "Claude's borrowed voice: %s", speak_error.c_str());
        t->done = true;
    }

    AiVendor lender_ = AiVendor::kXiaozhi;
    std::vector<int16_t> heard_;
    std::vector<AiMessage> history_;
    std::shared_ptr<Turn> turn_;
};

std::unique_ptr<Session> MakeSession(AiVendor v, const std::shared_ptr<Shared>& sh) {
    switch (v) {
    case AiVendor::kXiaozhi: return std::make_unique<XiaozhiSession>(sh);
    case AiVendor::kGemini: return std::make_unique<GeminiSession>(sh);
    case AiVendor::kChatGpt: return std::make_unique<OpenAiSession>(sh);
    case AiVendor::kClaude: return std::make_unique<ClaudeSession>(sh);
    default: return nullptr;
    }
}

} // namespace

// ---- AiVoice ------------------------------------------------------------------------------

AiVoice::AiVoice() = default;

AiVoice::~AiVoice() { Stop(); }

bool AiVoice::Start(AiVendor vendor, std::string* why) {
    Stop();
    AiConfig& cfg = AiConfig::Get();
    if ((vendor == AiVendor::kGemini || vendor == AiVendor::kChatGpt || vendor == AiVendor::kClaude) && !cfg.HasKey(vendor)) {
        *why = std::string(AiText("No key for ", "Chưa có key ")) + AiVendorName(vendor) + AiText(". Add one in Settings > Apps & features > AI.", ". Vào Cài đặt > Ứng dụng & tính năng > AI.");
        return false;
    }
    sh_ = std::make_shared<Shared>();
    if (!sh_->ring.Ok()) {
        *why = AiText("Not enough memory", "Không đủ bộ nhớ");
        sh_.reset();
        return false;
    }
    vendor_ = vendor;
    sh_->interpret = interpret_;
    sh_->view.state = State::kConnecting;
    sh_->running = true;
    TaskHandle_t t = nullptr;
    // Opus encoding needs a deep stack (as opus_check): 32 KB, in PSRAM.
    if (xTaskCreateWithCaps(&AiVoice::TaskMain, "ai_voice", 32 * 1024, this, 6, &t, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        sh_->running = false;
        *why = AiText("Not enough memory", "Không đủ bộ nhớ");
        return false;
    }
    task_ = t;
    return true;
}

void AiVoice::TaskMain(void* arg) {
    auto* self = static_cast<AiVoice*>(arg);
    self->Run();
    self->sh_->running = false;
    vTaskSuspend(nullptr); // deleted by Stop()
}

void AiVoice::Talk(bool down) {
    if (sh_) sh_->talk = down;
}

bool AiVoice::Running() const { return sh_ && sh_->running.load(); }

void AiVoice::Stop() {
    if (task_ == nullptr) return;
    sh_->stop = true;
    // The task leaves within a pump or two (a connection being made may take longer).
    for (int i = 0; i < 2000 && sh_->running.load(); ++i) vTaskDelay(pdMS_TO_TICKS(10));
    if (sh_->running.load()) ESP_LOGW(TAG, "voice task still busy after 20 s");
    while (sh_->running.load()) vTaskDelay(pdMS_TO_TICKS(50));
    vTaskDeleteWithCaps(static_cast<TaskHandle_t>(task_));
    task_ = nullptr;
}

AiVoice::View AiVoice::Get() const {
    if (!sh_) return View();
    std::lock_guard<std::mutex> lock(sh_->mu);
    return sh_->view;
}

bool AiVoice::PopTool(ToolCall* out) {
    if (!sh_) return false;
    std::lock_guard<std::mutex> lock(sh_->mu);
    if (sh_->tools.empty()) return false;
    *out = std::move(sh_->tools.front());
    sh_->tools.pop_front();
    return true;
}

void AiVoice::ToolDone(const ToolCall& call, const std::string& result, bool error) {
    if (!sh_) return;
    std::lock_guard<std::mutex> lock(sh_->mu);
    sh_->results.push_back({call, result, error});
}

#if CROSSINK_SERIAL_INPUT
// Test builds: the round trip to a host (5 pings), so a slow voice can be told apart from a slow link.
static void DiagPing(const char* label, const ip_addr_t& target) {
    struct Stats {
        int got = 0, lost = 0;
        uint32_t sum = 0, worst = 0;
        SemaphoreHandle_t done = xSemaphoreCreateBinary();
    } st;
    esp_ping_config_t cfg = ESP_PING_DEFAULT_CONFIG();
    cfg.target_addr = target;
    cfg.count = 5;
    cfg.interval_ms = 200;
    cfg.timeout_ms = 1500;
    esp_ping_callbacks_t cbs = {};
    cbs.cb_args = &st;
    cbs.on_ping_success = [](esp_ping_handle_t h, void* a) {
        auto* s = static_cast<Stats*>(a);
        uint32_t ms = 0;
        esp_ping_get_profile(h, ESP_PING_PROF_TIMEGAP, &ms, sizeof(ms));
        ++s->got;
        s->sum += ms;
        s->worst = std::max(s->worst, ms);
    };
    cbs.on_ping_timeout = [](esp_ping_handle_t, void* a) { ++static_cast<Stats*>(a)->lost; };
    cbs.on_ping_end = [](esp_ping_handle_t, void* a) { xSemaphoreGive(static_cast<Stats*>(a)->done); };
    esp_ping_handle_t h = nullptr;
    if (esp_ping_new_session(&cfg, &cbs, &h) == ESP_OK) {
        esp_ping_start(h);
        xSemaphoreTake(st.done, pdMS_TO_TICKS(10000));
        esp_ping_delete_session(h);
        VDIAG("ping %s: %d ok, %d lost, avg %u ms, worst %u ms", label, st.got, st.lost,
              st.got ? (unsigned)(st.sum / st.got) : 0u, (unsigned)st.worst);
    }
    vSemaphoreDelete(st.done);
}

static void DiagLink() {
    esp_netif_t* sta = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    esp_netif_ip_info_t ip = {};
    if (sta && esp_netif_get_ip_info(sta, &ip) == ESP_OK) {
        ip_addr_t gw = {};
        gw.type = IPADDR_TYPE_V4;
        gw.u_addr.ip4.addr = ip.gw.addr;
        DiagPing("gateway", gw);
    }
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    addrinfo* res = nullptr;
    if (getaddrinfo("generativelanguage.googleapis.com", nullptr, &hints, &res) == 0 && res) {
        ip_addr_t g = {};
        g.type = IPADDR_TYPE_V4;
        g.u_addr.ip4.addr = reinterpret_cast<sockaddr_in*>(res->ai_addr)->sin_addr.s_addr;
        freeaddrinfo(res);
        DiagPing("gemini", g);
    }
}
#endif

void AiVoice::Run() {
    Shared& sh = *sh_;
    const int64_t t0 = Now();
    // Wi-Fi power save off for the session: with modem sleep the answer's voice came 40 ms every 1-3 s (the access
    // point holds the frames until the next beacon) and the speaker ran dry (measured on the Plus with Gemini Live).
    WifiPowerSaveGuard noPowerSave;
    // xteink-pokemon: USB-C earbuds when they are there (Bluetooth's headset mode has no microphone), chosen before the
    // TLS connect so the USB host takes its internal RAM first.
    plus_auto_output::choose(false, &sh.stop);
    ESP_LOGI(TAG, "%s session: connecting (internal heap %u, largest %u)", AiVendorId(vendor_),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
#if CROSSINK_SERIAL_INPUT
    DiagLink();
#endif
    std::unique_ptr<Session> s = MakeSession(vendor_, sh_);
    std::string error;
    if (!s || !s->Open(&error)) {
        if (!sh.stop.load()) sh.Fail(error.empty() ? AiText("Could not connect", "Không kết nối được") : error);
        return;
    }
    if (!plusaudio::open()) {
        sh.Fail(AiText("The microphone and speaker did not start", "Không bật được mic và loa"));
        return;
    }
    ESP_LOGI(TAG, "%s session ready in %d ms (internal heap %u, min %u)", AiVendorId(vendor_),
             static_cast<int>((Now() - t0) / 1000), static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
             static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
    sh.SetState(State::kReady);
    sh.Touch();
    bool talking = false, amp_on = false;
    int talked = 0, fill = 0;
    // What a turn looked like, for the log: frames sent, the longest pause of this loop and of one send.
    int frames_sent = 0;
    int64_t talk_at = 0, last_iter = 0, worst_gap = 0, worst_send = 0;
    // One frame's send taking longer than this: the link is stalled (a panel refresh costs well under 2 s).
    constexpr int64_t kStalledSendUs = 5 * 1000 * 1000;
    bool link_stalled = false;
    size_t played = 0;
    bool buffering = true;
    size_t need = kPrebuffer;
    int underruns = 0;
    std::vector<int16_t> frame(kFrame);
    int16_t out[480];
    size_t out_n = 0, out_at = 0; // popped from the ring, not yet written
    int64_t quiet_since = 0;
#if CROSSINK_SERIAL_INPUT
    int64_t net_diag_at = 0;
#endif
    while (!sh.stop.load()) {
#if CROSSINK_SERIAL_INPUT
        if (Now() - net_diag_at > 2000 * 1000) { // the link and the internal RAM Wi-Fi's buffers come from
            net_diag_at = Now();
            wifi_ap_record_t ap = {};
            wifi_ps_type_t ps = WIFI_PS_NONE;
            esp_wifi_get_ps(&ps);
            const bool linked = esp_wifi_sta_get_ap_info(&ap) == ESP_OK;
            VDIAG("net: rssi %d ch %d ps %d, internal %u (largest %u, min %u), dma %u", linked ? ap.rssi : 0,
                  linked ? ap.primary : 0, (int)ps, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
                  (unsigned)heap_caps_get_free_size(MALLOC_CAP_DMA));
        }
#endif
        if (!plusaudio::isOpen()) {  // changed or lost: neither the microphone nor the voice work any more
            sh.Fail(AiText("The sound output changed: try again", "Nơi phát âm thanh vừa đổi: hãy thử lại"));
            break;
        }
        const bool want = sh.talk.load();
        if (want && !talking) { // the button went down: talk over anything playing
            sh.ring.Clear();
            out_n = out_at = 0;
            buffering = true;
            need = kPrebuffer;
            plusaudio::playFlush();
            // The mic first: Abort may reconnect (Gemini), and what is said meanwhile waits in the capture queue.
            const bool capturing = plusaudio::captureStart();
            if (capturing) sh.SetState(State::kListening);
            s->Abort();
            sh.NewTurn();
            VDIAG("talk starts");
            if (capturing) {
                s->BeginTalk();
                talking = true;
                talked = fill = 0;
                frames_sent = 0;
                talk_at = last_iter = Now();
                worst_gap = worst_send = 0;
                sh.SetState(State::kListening);
            }
        }
        if (talking && (!want || talked >= kMaxTalkSamples)) { // let go (or held too long)
            // What the mic holds still goes out first: the button may come up while Abort reconnects (~2-3 s), all
            // of the question then waiting in the capture queue.
            for (int guard = 0; guard < 200; ++guard) {
                const size_t n = plusaudio::read(frame.data() + fill, kFrame - fill, 0);
                if (n == 0) break;
                fill += static_cast<int>(n);
                talked += static_cast<int>(n);
                if (fill == kFrame) {
                    const int64_t t = Now();
                    s->Uplink(frame.data(), kFrame);
                    ++frames_sent;
                    fill = 0;
                    if (Now() - t > kStalledSendUs) {
                        link_stalled = true;
                        break;
                    }
                }
            }
            VDIAG("talk ends (%s): %d frames, %d ms", want ? "too long" : "button up", frames_sent, talked / 16);
            plusaudio::captureStop();
            if (fill > 0) { // the last part of a frame, padded with silence
                std::fill(frame.begin() + fill, frame.end(), 0);
                s->Uplink(frame.data(), kFrame);
            }
            s->EndTalk();
            talking = false;
            ESP_LOGI(TAG, "talked %d ms: %d frames sent, loop paused at most %d ms, a send took at most %d ms",
                     static_cast<int>((Now() - talk_at) / 1000), frames_sent, static_cast<int>(worst_gap / 1000),
                     static_cast<int>(worst_send / 1000));
            sh.SetState(s->TurnDone() ? State::kReady : State::kThinking);
            sh.Touch();
            if (want) sh.talk = false; // held too long: let go for the user
        }
        if (talking) {
            worst_gap = std::max(worst_gap, Now() - last_iter);
            last_iter = Now();
            // At most a few frames per pass, and only while the button is held: when sending fell behind the mic this
            // loop never ran dry, so the release (and the 30 s cut) went unseen and the screen stayed on "Listening".
            for (int pass = 0; pass < 8 && sh.talk.load() && talked < kMaxTalkSamples; ++pass) {
                const size_t n = plusaudio::read(frame.data() + fill, kFrame - fill, 0);
                if (n == 0) break;
                fill += static_cast<int>(n);
                talked += static_cast<int>(n);
                if (fill == kFrame) {
                    const int64_t t = Now();
                    s->Uplink(frame.data(), kFrame);
                    const int64_t took = Now() - t;
                    worst_send = std::max(worst_send, took);
                    if (took > 200 * 1000) VDIAG("uplink send took %d ms", (int)(took / 1000));
                    if (took > kStalledSendUs) {
                        link_stalled = true;
                        break;
                    }
                    ++frames_sent;
                    if (frames_sent % 25 == 0) VDIAG("listening: %d frames sent, %d ms of speech", frames_sent, talked / 16);
                    fill = 0;
                }
            }
        }
        s->Pump();
        Shared::Result r;
        while (sh.PopResult(&r)) s->ToolResult(r.call, r.text, r.error);
        // The answer's voice to the speaker, without waiting (the mic is read in this loop too).
        bool wrote = false;
        if (buffering && (sh.ring.Size() >= need || (s->TurnDone() && sh.ring.Size() > 0))) {
            buffering = false;
            VDIAG("playing: ring %u ms, i2s queue %u ms", (unsigned)(sh.ring.Size() / 16),
                  (unsigned)(plusaudio::playPending() / 16));
        }
        if (!buffering && !talking && out_at == out_n && sh.ring.Size() == 0 && !s->TurnDone() && amp_on &&
            plusaudio::playPending() < 16000 / 10) {
            buffering = true; // ran dry mid-answer: gather some again before going on
            need = kRebuffer;
            ++underruns;
            VDIAG("ran dry mid-answer (played %u ms so far)", (unsigned)(played / 16));
        }
        while (!talking && !buffering) {
            if (out_at == out_n) {
                out_n = sh.ring.Pop(out, sizeof(out) / sizeof(out[0]));
                out_at = 0;
                if (out_n == 0) break;
            }
            const size_t k = plusaudio::write(out + out_at, out_n - out_at, 0);
            if (k == 0) break;
            out_at += k;
            played += k;
            wrote = true;
            amp_on = true;
        }
        const bool sound = wrote || out_at < out_n || sh.ring.Size() > 0 || (amp_on && plusaudio::playPending() > 0);
        if (!talking) {
            const State st = sh.GetState();
            if (sound && (st == State::kThinking || st == State::kReady)) sh.SetState(State::kSpeaking);
            if (!sound && st == State::kSpeaking && s->TurnDone()) sh.SetState(State::kReady);
            if (!sound && st == State::kThinking && s->TurnDone()) sh.SetState(State::kReady);
        }
        if (sound) {
            quiet_since = 0;
            sh.Touch();
        } else if (amp_on) {
            if (quiet_since == 0) quiet_since = Now();
            const int64_t quiet_for = s->TurnDone() ? 400 * 1000 : kMidAnswerQuietUs;
            if (Now() - quiet_since > quiet_for) { // played out: the amplifier off until the next answer
                ESP_LOGI(TAG, "played %u ms of answer (volume %d%%, ran dry %d times)", static_cast<unsigned>(played / 16),
                         plusaudio::volume(), underruns);
                played = 0;
                underruns = 0;
                buffering = true;
                need = kPrebuffer;
                plusaudio::playFinish(100);
                amp_on = false;
            }
        }
        if (!s->Alive()) {
            sh.Fail(AiText("Lost the connection to the server", "Mất kết nối với máy chủ"));
            break;
        }
        // xteink-pokemon: a send that hung for seconds means the link is stalled (seen on the Plus with a weak
        // signal: 3.5 s for one frame, then the session sat for ~50 s with the button released unseen, which looked
        // like a frozen reader). Say so and end the session instead; talking again starts a new one.
        if (link_stalled) {
            if (talking) plusaudio::captureStop();
            VDIAG("uplink stalled: session ends");
            sh.Fail(AiText("The network is too slow: try again closer to the Wi-Fi",
                           "Mạng quá chậm: hãy thử lại ở gần Wi-Fi hơn"));
            break;
        }
        // Quiet for a while after the last turn: close, radio and audio off.
        if (!talking && !sound && s->TurnDone() && Now() - sh.activity.load() > idle_close_s_ * 1000000LL) {
            std::lock_guard<std::mutex> lock(sh.mu);
            sh.view.closed_idle = true;
            sh.view.state = State::kIdle;
            sh.Changed();
            ESP_LOGI(TAG, "closed after %d s without a turn", idle_close_s_);
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(talking ? 10 : 15));
    }
    if (talking) plusaudio::captureStop();
    plusaudio::playFlush();
    plusaudio::playFinish(100);
    plusaudio::close();
    s.reset(); // the connection closed here
    ESP_LOGI(TAG, "%s session over after %d s (internal heap min %u)", AiVendorId(vendor_),
             static_cast<int>((Now() - t0) / 1000000), static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL)));
}

#endif  // CROSSINK_AI_VOICE
