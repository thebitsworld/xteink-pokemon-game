// Host test of the AI assistant's wire formats (lib/AiCore: ai_proto.cc, ai_json.cc), from inkdesk-metalio's
// tools/host-render/test_ai.cc. Runs as AiCoreTest under ctest; the screen texts are checked in Vietnamese
// (AiSetLanguage in main) and TestLanguage covers English.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "ai_cache.h"
#include "ai_json.h"
#include "ai_proto.h"
#include "ai_reader.h"
#include "ai_tool_text.h"

namespace {

int failures = 0, checks = 0;

#define CHECK(cond)                                                          \
    do {                                                                     \
        ++checks;                                                            \
        if (!(cond)) {                                                       \
            ++failures;                                                      \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);           \
        }                                                                    \
    } while (0)

#define CHECK_EQ(a, b)                                                                         \
    do {                                                                                       \
        ++checks;                                                                              \
        const auto va = (a);                                                                   \
        const auto vb = (b);                                                                   \
        if (!(va == vb)) {                                                                     \
            ++failures;                                                                        \
            printf("FAIL %s:%d: %s == %s\n", __FILE__, __LINE__, #a, #b);                      \
        }                                                                                      \
    } while (0)

bool Has(const std::string& s, const char* part) { return s.find(part) != std::string::npos; }

bool ValidJson(const std::string& s) {
    aijson::Node n;
    return aijson::Parse(s, &n);
}

void TestJson() {
    CHECK_EQ(aijson::Quote("a\"b\\c\n\x01"), std::string("\"a\\\"b\\\\c\\n\\u0001\""));
    CHECK_EQ(aijson::Quote("Tiếng Việt"), std::string("\"Tiếng Việt\""));
    aijson::Node n;
    CHECK(aijson::Parse("{\"a\":[1,2.5,\"x\",true,null],\"b\":{\"c\":\"\\u00e9\"}}", &n));
    CHECK_EQ(aijson::Dump(n), std::string("{\"a\":[1,2.5,\"x\",true,null],\"b\":{\"c\":\"é\"}}"));
    CHECK_EQ(aijson::Str(aijson::At(aijson::At(&n, "b"), "c")), std::string("é"));
    CHECK(aijson::At(aijson::At(&n, "zz"), "c") == nullptr);
    CHECK_EQ(aijson::Int(aijson::At(aijson::At(&n, "a"), 0)), 1);
    const std::string raw = "hello world!?";
    const std::string b64 = aijson::Base64Encode(reinterpret_cast<const uint8_t*>(raw.data()), raw.size());
    CHECK_EQ(b64, std::string("aGVsbG8gd29ybGQhPw=="));
    std::vector<uint8_t> back;
    CHECK(aijson::Base64Decode(b64.data(), b64.size(), &back));
    CHECK_EQ(std::string(back.begin(), back.end()), raw);
    for (size_t len = 0; len < 7; ++len) {
        const std::string s = raw.substr(0, len);
        const std::string e = aijson::Base64Encode(reinterpret_cast<const uint8_t*>(s.data()), s.size());
        std::vector<uint8_t> d;
        CHECK(aijson::Base64Decode(e.data(), e.size(), &d));
        CHECK_EQ(std::string(d.begin(), d.end()), s);
    }
    std::vector<uint8_t> bad;
    CHECK(!aijson::Base64Decode("ab$c", 4, &bad));
}

void TestKeys() {
    CHECK_EQ(AiKeyTail(""), std::string());
    CHECK_EQ(AiKeyTail("sk-ant-api03-abcdefgh1234"), std::string("…1234"));
    CHECK_EQ(AiKeyTail("short"), std::string("…"));
    CHECK_EQ(AiCleanKey("  \"AIzaSyXYZ\"\n"), std::string("AIzaSyXYZ"));
    CHECK_EQ(AiCleanKey("ab cd"), std::string());
    CHECK_EQ(AiCleanKey("abé"), std::string());
    AiVendor v;
    CHECK(AiVendorFromId("openai", &v) && v == AiVendor::kChatGpt);
    CHECK(AiVendorFromId("claude", &v) && v == AiVendor::kClaude);
    CHECK(!AiVendorFromId("x", &v));
}

void TestRequests() {
    const std::vector<AiMessage> msgs = {{true, "Xin chào \"bạn\""}, {false, "Chào!"}, {true, "Tiếp"}};
    const std::string key = "SECRET-KEY-123456";
    for (int i = 1; i < static_cast<int>(AiVendor::kCount); ++i) {
        const AiVendor v = static_cast<AiVendor>(i);
        const AiRequest r = AiBuildTextRequest(v, key, "", "Hệ thống", msgs);
        CHECK(!Has(r.url, key.c_str())); // never in the URL
        CHECK(!Has(r.body, key.c_str()));
        CHECK(ValidJson(r.body));
        bool in_header = false;
        for (const auto& h : r.headers) in_header |= Has(h.second, key.c_str());
        CHECK(in_header);
        CHECK(Has(r.body, "Xin chào \\\"bạn\\\""));
    }
    const AiRequest g = AiBuildTextRequest(AiVendor::kGemini, key, "gemini-2.5-flash", "s", msgs);
    CHECK(Has(g.url, "gemini-2.5-flash:streamGenerateContent?alt=sse"));
    CHECK(Has(g.body, "\"role\":\"model\""));
    CHECK(Has(g.body, "thinkingBudget"));
    CHECK(Has(AiBuildTextRequest(AiVendor::kGemini, key, AiDefaultModel(AiVendor::kGemini), "s", msgs).body,
              "\"thinkingLevel\":\"low\""));
    const AiRequest c = AiBuildTextRequest(AiVendor::kClaude, key, "", "s", msgs);
    CHECK(Has(c.body, "\"model\":\"claude-haiku-5-5\""));
    CHECK(Has(c.body, "\"stream\":true"));
    CHECK(!Has(c.body, "fallbacks"));
    bool version = false;
    for (const auto& h : c.headers) version |= h.first == "anthropic-version" && h.second == "2026-10-21";
    CHECK(version);
    const AiRequest co = AiBuildTextRequest(AiVendor::kClaude, key, "claude-opus-5-5", "s", msgs);
    CHECK(Has(co.body, "\"fallbacks\":\"default\""));
    const AiRequest o = AiBuildTextRequest(AiVendor::kChatGpt, key, "gpt-4.1-mini", "s", msgs);
    CHECK(!Has(o.body, "reasoning_effort"));
    CHECK(Has(o.body, "\"role\":\"system\""));
    // Effort: each vendor's own words, low by default.
    CHECK(Has(AiBuildTextRequest(AiVendor::kChatGpt, key, "gpt-5-mini", "s", msgs).body, "\"reasoning_effort\":\"minimal\""));
    CHECK(Has(AiBuildTextRequest(AiVendor::kChatGpt, key, "gpt-5", "s", msgs, AiEffort::kHigh).body, "\"reasoning_effort\":\"high\""));
    CHECK(!Has(AiBuildTextRequest(AiVendor::kChatGpt, key, "gpt-4.1-mini", "s", msgs, AiEffort::kHigh).body, "reasoning_effort"));
    CHECK(Has(AiBuildTextRequest(AiVendor::kClaude, key, "", "s", msgs, AiEffort::kMedium).body, "\"effort\":\"medium\""));
    CHECK(Has(AiBuildTextRequest(AiVendor::kGemini, key, "gemini-3.8-flash", "s", msgs, AiEffort::kMedium).body, "\"thinkingLevel\":\"medium\""));
    CHECK(Has(AiBuildTextRequest(AiVendor::kGemini, key, "gemini-3.1-pro", "s", msgs, AiEffort::kMedium).body, "\"thinkingLevel\":\"high\""));
    CHECK(Has(AiBuildTextRequest(AiVendor::kGemini, key, "gemini-2.5-flash", "s", msgs, AiEffort::kHigh).body, "\"thinkingBudget\":-1"));
    CHECK(!AiTakesEffort(AiVendor::kXiaozhi, "") && AiTakesEffort(AiVendor::kClaude, ""));
}

std::string Collect(AiVendor v, const std::string& stream, bool* done, std::string* error, size_t chunk) {
    SseParser p;
    std::string text;
    auto fn = [&](const std::string& ev, const std::string& data) {
        const AiDelta d = AiParseStreamEvent(v, ev, data);
        text += d.text;
        if (!d.error.empty()) *error = d.error;
        if (d.done) *done = true;
        return true;
    };
    for (size_t i = 0; i < stream.size(); i += chunk) p.Feed(stream.data() + i, std::min(chunk, stream.size() - i), fn);
    p.Finish(fn);
    return text;
}

void TestStreams() {
    const std::string claude =
        "event: message_start\ndata: {\"type\":\"message_start\",\"message\":{\"id\":\"m\"}}\n\n"
        "event: content_block_start\ndata: {\"type\":\"content_block_start\",\"index\":0,\"content_block\":{\"type\":\"thinking\",\"thinking\":\"\"}}\n\n"
        "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":0,\"delta\":{\"type\":\"thinking_delta\",\"thinking\":\"\"}}\n\n"
        ": ping\n\n"
        "event: content_block_delta\r\ndata: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"text_delta\",\"text\":\"Xin \"}}\r\n\r\n"
        "event: content_block_delta\ndata: {\"type\":\"content_block_delta\",\"index\":1,\"delta\":{\"type\":\"text_delta\",\"text\":\"chào\"}}\n\n"
        "event: message_delta\ndata: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"end_turn\"}}\n\n"
        "event: message_stop\ndata: {\"type\":\"message_stop\"}\n\n";
    for (size_t chunk : {1, 7, 4096}) {
        bool done = false;
        std::string err;
        CHECK_EQ(Collect(AiVendor::kClaude, claude, &done, &err, chunk), std::string("Xin chào"));
        CHECK(done);
        CHECK(err.empty());
    }
    bool done = false;
    std::string err;
    Collect(AiVendor::kClaude,
            "event: error\ndata: {\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":\"Overloaded\"}}\n\n",
            &done, &err, 5);
    CHECK_EQ(err, std::string("Overloaded"));
    err.clear();
    Collect(AiVendor::kClaude, "data: {\"type\":\"message_delta\",\"delta\":{\"stop_reason\":\"refusal\"}}\n\n", &done, &err, 3);
    CHECK(Has(err, "từ chối"));

    const std::string gemini =
        "data: {\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"Một \"}],\"role\":\"model\"}}]}\r\n\r\n"
        "data: {\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"nghĩ\",\"thought\":true},{\"text\":\"hai\"}]},\"finishReason\":\"STOP\"}]}\r\n\r\n";
    done = false;
    err.clear();
    CHECK_EQ(Collect(AiVendor::kGemini, gemini, &done, &err, 3), std::string("Một hai"));
    CHECK(done && err.empty());

    const std::string openai =
        "data: {\"choices\":[{\"delta\":{\"role\":\"assistant\",\"content\":\"\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{\"content\":\"Ba\"}}]}\n\n"
        "data: {\"choices\":[{\"delta\":{},\"finish_reason\":\"stop\"}]}\n\n"
        "data: [DONE]\n\n";
    done = false;
    CHECK_EQ(Collect(AiVendor::kChatGpt, openai, &done, &err, 2), std::string("Ba"));
    CHECK(done);

    CHECK(Has(AiErrorText(AiVendor::kClaude, 401, "{\"type\":\"error\",\"error\":{\"message\":\"invalid x-api-key\"}}"),
              "Claude: key sai"));
    CHECK(Has(AiErrorText(AiVendor::kGemini, 429, "{\"error\":{\"code\":429,\"message\":\"quota\"}}"), "quota"));
}

void TestSentences() {
    SentenceSplitter s;
    std::string out;
    s.Push("Xin chào. Hôm nay");
    CHECK(s.Pop(&out) && out == "Xin chào.");
    CHECK(!s.Pop(&out));
    s.Push(" trời đẹp! Còn 3.5 độ? Vâng");
    CHECK(s.Pop(&out) && out == "Hôm nay trời đẹp!");
    CHECK(s.Pop(&out) && out == "Còn 3.5 độ?");
    CHECK(!s.Pop(&out));
    s.Push("\n\nDòng mới… tiếp");
    CHECK(s.Pop(&out) && out == "Vâng");
    CHECK(s.Pop(&out) && out == "Dòng mới…");
    CHECK_EQ(s.Flush(), std::string("tiếp"));
    CHECK(Has(AiPlainText("## Tiêu đề\n**Đậm** và `mã`\n- một\n* hai"), "Tiêu đề\nĐậm và mã\n• một\n• hai"));
}

void TestResample() {
    // A 400 Hz tone at 16 kHz to 24 kHz and back, in odd-sized blocks: the
    // length follows the ratio and the tone survives.
    std::vector<int16_t> in(16000);
    for (size_t i = 0; i < in.size(); ++i) in[i] = static_cast<int16_t>(8000 * std::sin(2 * M_PI * 400 * i / 16000.0));
    Resampler up(16000, 24000), down(24000, 16000);
    std::vector<int16_t> mid, back;
    for (size_t i = 0; i < in.size(); i += 333) up.Process(in.data() + i, std::min<size_t>(333, in.size() - i), &mid);
    CHECK(std::abs(static_cast<int>(mid.size()) - 24000) <= 3);
    for (size_t i = 0; i < mid.size(); i += 481) down.Process(mid.data() + i, std::min<size_t>(481, mid.size() - i), &back);
    CHECK(std::abs(static_cast<int>(back.size()) - 16000) <= 3);
    double err = 0, sig = 0;
    for (size_t i = 100; i + 100 < std::min(in.size(), back.size()); ++i) {
        err += std::pow(in[i] - back[i], 2);
        sig += std::pow(in[i], 2);
    }
    CHECK(err < sig * 0.01);
    const std::string wav = AiWav(in.data(), 10, 16000);
    CHECK_EQ(wav.size(), static_cast<size_t>(64));
    CHECK(wav.compare(0, 4, "RIFF") == 0 && wav.compare(8, 4, "WAVE") == 0);
}

void TestVoiceRest() {
    const std::string key = "KEY-ABCDEFGH-9999";
    const std::string wav = "RIFF....";
    const AiRequest g = AiBuildSttRequest(AiVendor::kGemini, key, wav);
    CHECK(ValidJson(g.body) && !Has(g.url, key.c_str()));
    const AiRequest o = AiBuildSttRequest(AiVendor::kChatGpt, key, wav);
    CHECK(Has(o.content_type, "multipart/form-data; boundary="));
    CHECK(Has(o.body, "filename=\"talk.wav\"") && Has(o.body, "gpt-4o-mini-transcribe"));
    std::string err;
    CHECK_EQ(AiParseStt(AiVendor::kChatGpt, "{\"text\":\"xin chào\"}", &err), std::string("xin chào"));
    CHECK_EQ(AiParseStt(AiVendor::kGemini, "{\"candidates\":[{\"content\":{\"parts\":[{\"text\":\"một hai\\n\"}]}}]}", &err),
             std::string("một hai"));
    const AiRequest t = AiBuildTtsRequest(AiVendor::kGemini, key, "Chào \"bạn\"");
    CHECK(ValidJson(t.body) && Has(t.body, "AUDIO"));
    std::vector<int16_t> pcm;
    // 3 samples 1, -1, 256 little-endian = 01 00 ff ff 00 01 -> "AQD//wAB"
    CHECK(AiParseTts(AiVendor::kGemini, "{\"candidates\":[{\"content\":{\"parts\":[{\"inlineData\":{\"mimeType\":\"audio/L16;rate=24000\",\"data\":\"AQD//wAB\"}}]}}]}", &pcm, &err));
    CHECK(pcm.size() == 3 && pcm[0] == 1 && pcm[1] == -1 && pcm[2] == 256);
    pcm.clear();
    CHECK(AiParseTts(AiVendor::kChatGpt, std::string("\x01\x00\xff\xff", 4), &pcm, &err));
    CHECK(pcm.size() == 2 && pcm[1] == -1);
}

void TestTools() {
    CHECK(ValidJson(AiGeminiToolsJson()));
    CHECK(ValidJson(AiOpenAiToolsJson()));
    for (const AiTool& t : AiDeviceTools()) {
        const std::string n = t.name;
        CHECK(n.find("ota") == std::string::npos && n.find("reset") == std::string::npos &&
              n.find("delete") == std::string::npos && n.find("key") == std::string::npos);
    }
    aijson::Node p;
    std::string reply;
    McpCall call;
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"capabilities\":{}}}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kReply);
    CHECK(ValidJson(reply) && Has(reply, "\"protocolVersion\":\"2024-11-05\""));
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/list\"}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kReply);
    CHECK(ValidJson(reply) && Has(reply, "self.reader.get_current_page") && Has(reply, "inputSchema"));
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"self.reader.lookup_word\",\"arguments\":{\"word\":\"sách\"}}}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kCall);
    CHECK(call.id == 3 && call.tool != nullptr && std::string(call.tool->name) == "lookup_word" && call.args["word"] == "sách");
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"self.reader.lookup_word\",\"arguments\":{}}}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kReply && Has(reply, "missing argument"));
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"self.system.reboot\"}}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kReply && Has(reply, "Unknown tool"));
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kNone);
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"self.reader.pomodoro\",\"arguments\":{\"action\":\"start\",\"minutes\":\"30\"}}}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kCall && call.args["minutes"] == "30");
    CHECK(aijson::Parse("{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"self.reader.open_book\",\"arguments\":{\"number\":2}}}", &p));
    CHECK(McpHandle(p, "inkdesk", "1.0", &reply, &call) == McpAction::kCall && call.args["number"] == "2" &&
          call.args.count("title") == 0);
    CHECK(ValidJson(McpResult(3, "kết quả \"x\"", false)));
}

void TestToolText() {
    // Titles: the same title, then the words as one phrase (shorter first), then every word, then half of them.
    CHECK_EQ(AiTitleScore("dune", "dune"), 1000);
    CHECK(AiTitleScore("dune messiah", "dune") > AiTitleScore("children of dune", "dune"));
    CHECK(AiTitleScore("children of dune", "dune") > AiTitleScore("the lord of the rings", "lord rings"));
    CHECK(AiTitleScore("the lord of the rings", "rings lord") > 0);
    CHECK(AiTitleScore("the lord of the rings", "lord of rings") > 0);
    CHECK(AiTitleScore("harry potter and the goblet of fire", "harry potter fire") >
          AiTitleScore("harry potter and the goblet of fire", "potter stone"));
    CHECK(AiTitleScore("harry potter and the goblet of fire", "potter stone") > 0);  // half of the words
    CHECK_EQ(AiTitleScore("dune", "war and peace"), -1);
    CHECK_EQ(AiTitleScore("dune", ""), -1);
    CHECK_EQ(AiTitleScore("dune", "  dune  "), 1000);
    CHECK(AiTitleScore("dunes of sand", "dune") > 0);  // inside a word: still found, ranked lower
    CHECK(AiTitleScore("dune", "dune") > AiTitleScore("dunes of sand", "dune"));
    CHECK(AiTitleScore("so do", "so do") > AiTitleScore("so dong", "so do"));

    // Book lines.
    CHECK_EQ(AiBookLine(3, "Dune", "Frank Herbert", 42.4f, ""), std::string("3. Dune - Frank Herbert (42%)"));
    CHECK_EQ(AiBookLine(1, "Dune", "", -1.0f, "not started"), std::string("1. Dune (not started)"));
    CHECK_EQ(AiBookLine(2, "Dune", "F", 99.6f, "finished"), std::string("2. Dune - F (100%, finished)"));
    CHECK_EQ(AiBookLine(4, "Dune", "", -1.0f, nullptr), std::string("4. Dune"));

    // Dictionary entries as plain text.
    CHECK_EQ(AiPlainDefinition("<b>book</b><br>a written work&nbsp;&amp; more", true, 200),
             std::string("book; a written work & more"));
    CHECK_EQ(AiPlainDefinition("line one\n  line two\n\n", false, 200), std::string("line one; line two"));
    CHECK_EQ(AiPlainDefinition("a <i>b</i> &lt;c&gt; &#233;&#x1EA1;", true, 200), std::string("a b <c> éạ"));
    CHECK_EQ(AiPlainDefinition("x < y", false, 200), std::string("x < y"));
    const std::string longer = AiPlainDefinition("word word word word word word word word", false, 17);
    CHECK_EQ(longer, std::string("word word word..."));
    const std::string vi = AiPlainDefinition("sách sách sách", false, 7);  // cut inside a letter: whole letters kept
    CHECK(vi.size() <= 10 && vi.compare(vi.size() - 3, 3, "...") == 0);
    CHECK_EQ(AiPlainDefinition("<p>one</p><p>two</p>", true, 200), std::string("one; two"));

    // Pomodoro.
    AiPomodoroState s;
    CHECK(Has(AiPomodoroText(s), "not running") && Has(AiPomodoroText(s), "25 minutes"));
    s.idle = false;
    s.phase = "Focus";
    s.remaining_sec = 125;
    s.round = 2;
    s.paused = true;
    s.rounds_today = 1;
    s.minutes_today = 25;
    const std::string t = AiPomodoroText(s);
    CHECK(Has(t, "Focus, round 2 of 4, 2 min 5 s left, paused.") && Has(t, "Today: 1 focus round(s), 25 minutes."));

    // Voice notes with no book open.
    CHECK_EQ(AiVoiceNoteEntry(2026, 12, 5, 9, 7, "  Mua sữa\r\nvà trứng \n", ""),
             std::string("## 2026-12-05 09:07\n\nMua sữa\nvà trứng\n\n"));
    CHECK_EQ(AiVoiceNoteEntry(0, 0, 0, 0, 0, "x", "Dune"), std::string("## -\n\nAbout: Dune\n\nx\n\n"));
    CHECK(Has(AiVoiceNotesHeader(), "# Voice notes"));

    // Live interpreting: both directions, and translating only.
    CHECK(Has(AiInterpretPrompt(), "Vietnamese, say it in English") && Has(AiInterpretPrompt(), "Translate only"));
    CHECK(Has(AiInterpretKickoff(), "\"OK\""));
    // The reminder tools are offered.
    CHECK(AiFindTool("set_alarm") != nullptr && AiFindTool("self.reader.cancel_reminder") != nullptr);
    CHECK(AiFindTool("add_reminder") != nullptr && AiFindTool("list_reminders") != nullptr);
}

void TestXiaozhi() {
    XzDevice d;
    d.mac = "aa:bb:cc:dd:ee:ff";
    d.uuid = "123e4567-e89b-12d3-a456-426614174000";
    d.version = "0.9";
    const AiRequest ota = XzBuildOta(kXiaozhiOtaUrl, d);
    CHECK(ValidJson(ota.body) && Has(ota.body, "\"mac_address\":\"aa:bb:cc:dd:ee:ff\""));
    CHECK_EQ(XzBuildActivate(kXiaozhiOtaUrl, d).url, std::string("https://api.tenclass.net/xiaozhi/ota/activate"));
    XzConfig c;
    CHECK(XzParseOta("{\"activation\":{\"code\":\"123456\",\"message\":\"xiaozhi.me\\n123456\",\"challenge\":\"ch\",\"timeout_ms\":30000},"
                     "\"websocket\":{\"url\":\"wss://api.tenclass.net/xiaozhi/v1/\",\"token\":\"tok\"},"
                     "\"firmware\":{\"version\":\"9.9\",\"url\":\"http://evil/x.bin\"}}", &c));
    CHECK(c.code == "123456" && c.challenge == "ch" && c.ws_url == "wss://api.tenclass.net/xiaozhi/v1/" && c.ws_token == "tok");
    CHECK(ValidJson(XzHello()) && Has(XzHello(), "\"frame_duration\":60"));
    CHECK(ValidJson(XzListen("s1", true)) && Has(XzListen("s1", true), "\"mode\":\"manual\""));
    CHECK(ValidJson(XzListen("s1", false)) && ValidJson(XzDetect("s", "câu hỏi")) && ValidJson(XzAbort("s")));
    CHECK(ValidJson(XzMcp("s", McpResult(1, "ok", false))));
    XzMessage m;
    CHECK(XzParse("{\"type\":\"hello\",\"transport\":\"websocket\",\"session_id\":\"abc\",\"audio_params\":{\"sample_rate\":24000,\"frame_duration\":60}}", &m));
    CHECK(m.type == "hello" && m.session_id == "abc" && m.sample_rate == 24000);
    CHECK(XzParse("{\"type\":\"tts\",\"state\":\"sentence_start\",\"text\":\"Chào bạn\"}", &m) && m.state == "sentence_start" && m.text == "Chào bạn");
}

void TestLive() {
    CHECK(ValidJson(GlSetup("gemini-x", "sys", true)) && Has(GlSetup("gemini-x", "s", false), "\"models/gemini-x\""));
    CHECK(Has(GlSetup("gemini-x", "sys", true), "{\"googleSearch\":{}}]") && !Has(GlSetup("gemini-x", "s", false), "googleSearch"));
    CHECK(Has(GlSetup("g", "s", false), "\"sessionResumption\":{}") &&
          ValidJson(GlSetup("g", "s", true, "h1")) && Has(GlSetup("g", "s", true, "h1"), "\"sessionResumption\":{\"handle\":\"h1\"}"));
    {
        std::vector<LiveEvent> ev;
        GlParse("{\"sessionResumptionUpdate\":{\"newHandle\":\"abc\",\"resumable\":true}}", &ev);
        GlParse("{\"sessionResumptionUpdate\":{\"newHandle\":\"xyz\",\"resumable\":false}}", &ev);
        CHECK(ev.size() == 1 && ev[0].kind == LiveEvent::Kind::kResume && ev[0].text == "abc");
    }
    int16_t pcm[4] = {1, 2, 3, -4};
    CHECK(ValidJson(GlAudio(pcm, 4)) && ValidJson(GlActivity(true)) && ValidJson(GlToolResponse("i", "n", "r")));
    std::vector<LiveEvent> ev;
    GlParse("{\"setupComplete\":{}}", &ev);
    GlParse("{\"serverContent\":{\"inputTranscription\":{\"text\":\"xin chào\"}}}", &ev);
    GlParse("{\"serverContent\":{\"modelTurn\":{\"parts\":[{\"inlineData\":{\"mimeType\":\"audio/pcm;rate=24000\",\"data\":\"AQD//w==\"}}]}}}", &ev);
    GlParse("{\"serverContent\":{\"outputTranscription\":{\"text\":\"chào\"},\"turnComplete\":true}}", &ev);
    GlParse("{\"toolCall\":{\"functionCalls\":[{\"id\":\"c1\",\"name\":\"lookup_word\",\"args\":{\"word\":\"x\"}}]}}", &ev);
    CHECK_EQ(ev.size(), static_cast<size_t>(6));
    if (ev.size() == 6) {
        CHECK(ev[0].kind == LiveEvent::Kind::kReady);
        CHECK(ev[1].kind == LiveEvent::Kind::kUserText && ev[1].text == "xin chào");
        CHECK(ev[2].kind == LiveEvent::Kind::kAudio && ev[2].pcm.size() == 2 && ev[2].pcm[1] == -1);
        CHECK(ev[3].kind == LiveEvent::Kind::kAnswerText && ev[4].kind == LiveEvent::Kind::kTurnDone);
        CHECK(ev[5].kind == LiveEvent::Kind::kToolCall && ev[5].call_id == "c1" && aijson::Str(aijson::At(&ev[5].args, "word")) == "x");
    }
    CHECK(ValidJson(OaSessionUpdate("sys", true)) && ValidJson(OaAppend(pcm, 4)) && ValidJson(OaToolOutput("c", "o")));
    ev.clear();
    OaParse("{\"type\":\"session.updated\"}", &ev);
    OaParse("{\"type\":\"response.output_audio.delta\",\"delta\":\"AQD//w==\"}", &ev);
    OaParse("{\"type\":\"response.output_audio_transcript.delta\",\"delta\":\"Chào\"}", &ev);
    OaParse("{\"type\":\"conversation.item.input_audio_transcription.completed\",\"transcript\":\"hỏi\"}", &ev);
    OaParse("{\"type\":\"response.function_call_arguments.done\",\"call_id\":\"k\",\"name\":\"pomodoro\",\"arguments\":\"{\\\"action\\\":\\\"status\\\"}\"}", &ev);
    OaParse("{\"type\":\"response.done\",\"response\":{\"status\":\"completed\",\"output\":[{\"type\":\"function_call\"}]}}", &ev);
    OaParse("{\"type\":\"response.done\",\"response\":{\"status\":\"completed\",\"output\":[{\"type\":\"message\"}]}}", &ev);
    OaParse("{\"type\":\"error\",\"error\":{\"message\":\"bad\"}}", &ev);
    CHECK_EQ(ev.size(), static_cast<size_t>(7));
    if (ev.size() == 7) {
        CHECK(ev[0].kind == LiveEvent::Kind::kReady && ev[1].kind == LiveEvent::Kind::kAudio);
        CHECK(ev[3].kind == LiveEvent::Kind::kUserText && ev[3].final);
        CHECK(ev[4].kind == LiveEvent::Kind::kToolCall && aijson::Str(aijson::At(&ev[4].args, "action")) == "status");
        CHECK(ev[5].kind == LiveEvent::Kind::kTurnDone && ev[6].kind == LiveEvent::Kind::kError && ev[6].text == "bad");
    }
}

} // namespace

void TestModels() {
    const std::string key = "sk-test-1234";
    for (AiVendor v : {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude}) {
        const AiRequest r = AiBuildModelsRequest(v, key);
        CHECK(r.method == "GET" && !Has(r.url, key.c_str()) && r.body.empty());
    }
    std::vector<std::string> text, live;
    CHECK(AiParseModels(AiVendor::kGemini,
                        "{\"models\":[{\"name\":\"models/gemini-3.8-flash\",\"supportedGenerationMethods\":[\"generateContent\",\"countTokens\"]},"
                        "{\"name\":\"models/gemini-3.5-flash-lite\",\"supportedGenerationMethods\":[\"generateContent\"]},"
                        "{\"name\":\"models/gemini-2.5-flash-preview-tts\",\"supportedGenerationMethods\":[\"generateContent\"]},"
                        "{\"name\":\"models/text-embedding-004\",\"supportedGenerationMethods\":[\"embedContent\"]},"
                        "{\"name\":\"models/gemini-live-3-flash\",\"supportedGenerationMethods\":[\"bidiGenerateContent\"]}]}",
                        &text, &live));
    CHECK(text.size() == 2 && text[0] == "gemini-3.8-flash" && text[1] == "gemini-3.5-flash-lite");
    CHECK(live.size() == 1 && live[0] == "gemini-live-3-flash");
    CHECK(AiParseModels(AiVendor::kChatGpt,
                        "{\"object\":\"list\",\"data\":[{\"id\":\"gpt-5-mini\"},{\"id\":\"gpt-5-2025-08-07\"},{\"id\":\"gpt-realtime\"},"
                        "{\"id\":\"gpt-realtime-2025-08-28\"},{\"id\":\"whisper-1\"},{\"id\":\"gpt-4o-mini-tts\"},{\"id\":\"gpt-5\"}]}",
                        &text, &live));
    CHECK(text.size() == 2 && text[0] == "gpt-5-mini" && text[1] == "gpt-5");
    CHECK(live.size() == 1 && live[0] == "gpt-realtime");
    CHECK(AiParseModels(AiVendor::kClaude,
                        "{\"data\":[{\"id\":\"claude-haiku-5-5\",\"type\":\"model\"},{\"id\":\"claude-3-5-sonnet-20241022\"},"
                        "{\"id\":\"claude-opus-5-5\"}],\"has_more\":false}",
                        &text, &live));
    CHECK(text.size() == 2 && live.empty());
    CHECK(!AiParseModels(AiVendor::kChatGpt, "{\"error\":{\"message\":\"bad key\"}}", &text, &live));
}

void TestLanguage() {
    AiSetLanguage("English", "en-US", false);
    CHECK(Has(AiSystemPrompt(), "Answer in English"));
    // No length cap in any prompt: it made answers shallow and cut reading aloud short.
    CHECK(!Has(AiSystemPrompt(), "briefly"));
    CHECK(Has(AiSystemPrompt(), "no limit on length"));
    CHECK(Has(AiSystemPrompt(), "diacritics"));  // flash-lite answered Vietnamese without tone marks
    CHECK(Has(AiSystemPrompt(), "no greeting"));
    CHECK(Has(AiSystemPrompt(), "no Chinese, Japanese or Korean"));  // the UI fonts have no CJK glyphs
    CHECK(!Has(AiTaskPrompt(AiTask::kSummarize, "x", ""), "sentences."));
    CHECK(!Has(AiTaskPrompt(AiTask::kExplain, "x", ""), "words."));
    CHECK(Has(AiTaskPrompt(AiTask::kTranslate, "Bonjour", "Livre"), "into English"));
    CHECK(Has(AiErrorText(AiVendor::kGemini, 0, ""), "Could not reach Gemini"));
    CHECK_EQ(std::string(AiTaskName(AiTask::kSummarize)), std::string("Summarize"));
    AiSetLanguage("Vietnamese", "vi-VN", true);
    CHECK(Has(AiSystemPrompt(), "Answer in Vietnamese"));
    CHECK(Has(AiTaskPrompt(AiTask::kExplain, "x", "Sách"), "from the book \"Sách\""));
    CHECK(Has(XzBuildOta("https://x/ota/", XzDevice()).body, "\"language\":\"vi-VN\""));
    CHECK_EQ(std::string(AiTaskName(AiTask::kSummarize)), std::string("Tóm tắt"));
}

void TestReader() {
    AiSetLanguage("English", "en-US", false);
    CHECK_EQ(std::string(AiTaskName(AiTask::kRecap)), std::string("Recap the story so far"));
    CHECK_EQ(std::string(AiTaskName(AiTask::kMeaning)), std::string("Meaning in this sentence"));

    // Cuts land between words and on UTF-8 characters.
    CHECK_EQ(AiHead("one two three", 9), std::string("one two"));
    CHECK_EQ(AiTail("one two three", 9), std::string("three"));
    CHECK_EQ(AiHead("short", 50), std::string("short"));
    const std::string viet = "Tiếng Việt";  // "ế" is 3 bytes at 3..5
    CHECK_EQ(AiHead("Tiếng", 4), std::string("Ti"));
    CHECK_EQ(AiTail(viet, 6), std::string("Việt"));

    AiReadingPlace place;
    place.title = "Le Petit Prince";
    place.author = "Antoine de Saint-Exupéry";
    place.language = "fr";
    place.chapter = "Chapitre IV";
    place.contents = {"Chapitre I", "Chapitre II", "Chapitre III", "Chapitre IV"};
    place.percent = 18;
    place.page = 3;
    place.pages = 7;
    const std::string where = AiPlaceText(place);
    CHECK(Has(where, "Book: \"Le Petit Prince\" by Antoine de Saint-Exupéry (language: fr)."));
    CHECK(Has(where, "chapter \"Chapitre IV\", page 3 of 7 of the chapter, about 18% into the book."));
    CHECK_EQ(AiPlaceText(AiReadingPlace()), std::string());

    // Recap: the current chapter's end first, then the nearest earlier chapter's end, oldest text first in the prompt.
    std::string chapter;
    for (int i = 0; i < 2000; ++i) chapter += "word" + std::to_string(i % 10) + " ";
    chapter += "LASTWORDS";
    const std::string recap = AiRecapPrompt(place, chapter, {"nearest chapter END1", "older chapter END2"});
    CHECK(Has(recap, "no spoilers"));
    CHECK(Has(recap, "Answer in English"));
    CHECK(Has(recap, "LASTWORDS"));
    CHECK(Has(recap, "(its last part)"));
    CHECK(Has(recap, "- Chapitre I\n- Chapitre II\n- Chapitre III\n- Chapitre IV\n"));
    CHECK(Has(recap, "END1") && Has(recap, "END2"));
    CHECK(recap.find("END2") < recap.find("END1"));
    CHECK(recap.find("END1") < recap.find("LASTWORDS"));
    CHECK(recap.size() < kAiRecapTextBytes + 3000);
    CHECK_EQ(AiRecapEarlierRoom(100), kAiRecapTextBytes - 100);
    CHECK_EQ(AiRecapEarlierRoom(50000), kAiRecapTextBytes - kAiRecapChapterBytes);
    // Earlier text only fills the room left: a long earlier chapter keeps its end.
    std::string longEarlier = "START ";
    for (int i = 0; i < 3000; ++i) longEarlier += "abc ";
    longEarlier += "TAIL";
    const std::string recap2 = AiRecapPrompt(place, "short chapter", {longEarlier, "FAR"});
    CHECK(Has(recap2, "TAIL") && !Has(recap2, "START") && !Has(recap2, "FAR"));
    CHECK(!Has(recap2, "(its last part)"));
    // Many contents titles: the last ones stay.
    AiReadingPlace many = place;
    many.contents.clear();
    for (int i = 0; i < 400; ++i) many.contents.push_back("Chapter number " + std::to_string(i));
    const std::string recap3 = AiRecapPrompt(many, "x", {});
    CHECK(Has(recap3, "- ...\n") && Has(recap3, "Chapter number 399\n") && !Has(recap3, "Chapter number 3\n"));

    // The sentence around a selection.
    const std::string page = "He came in. \"Who is the fox?\" asked the little prince. The fox smiled! Then night fell";
    CHECK_EQ(AiSentenceAround(page, "little prince"), std::string("\"Who is the fox?\" asked the little prince."));
    CHECK_EQ(AiSentenceAround(page, "smiled"), std::string("The fox smiled!"));
    CHECK_EQ(AiSentenceAround(page, "night"), std::string("Then night fell"));
    CHECK_EQ(AiSentenceAround(page, "He"), std::string("He came in."));
    CHECK_EQ(AiSentenceAround(page, "\"smiled, grinning"), std::string("The fox smiled!"));  // by its first word
    CHECK_EQ(AiSentenceAround(page, "elephant"), std::string());
    CHECK_EQ(AiSentenceAround("Il dit\xE2\x80\xA6 Elle rit. Fin", "rit"), std::string("Elle rit."));
    CHECK_EQ(AiSentenceAround("First line\nsecond line here. Next", "here"), std::string("second line here."));
    std::string run(3000, 'a');
    run[1500] = ' ';
    run.replace(1501, 3, "KEY");
    CHECK(AiSentenceAround(run, "KEY").size() < 1100);

    const std::string meaning = AiMeaningPrompt(place, "apprivoiser", "Viens jouer avec moi, il faut m'apprivoiser.");
    CHECK(Has(meaning, "\"apprivoiser\""));
    CHECK(Has(meaning, "IPA"));
    CHECK(Has(meaning, "part of speech"));
    CHECK(Has(meaning, "il faut m'apprivoiser."));

    const std::string who = AiWhoWhatPrompt(place, "le renard", "C'est alors qu'apparut le renard.");
    CHECK(Has(who, "who or what is \"le renard\""));
    CHECK(Has(who, "no spoilers"));
    CHECK(Has(who, "apparut le renard"));
    CHECK(Has(who, "- Chapitre IV"));

    const std::string ask = AiAskPagePrompt(place, "  Why is the rose proud? ", "page text", "chapter text");
    CHECK(Has(ask, "The reader's question: Why is the rose proud?\n"));
    CHECK(ask.find("chapter text") < ask.find("page text"));
    CHECK(Has(ask, "no spoilers"));

    const std::string vocab = AiVocabularyPrompt(place, "Les grandes personnes ne comprennent jamais rien.");
    CHECK(Has(vocab, "\" - \""));
    CHECK(Has(vocab, "no table"));
    CHECK(Has(vocab, "comprennent jamais"));

    AiSetLanguage("Vietnamese", "vi-VN", true);
    CHECK(Has(AiVocabularyPrompt(place, "x"), "short meaning in Vietnamese"));
    CHECK_EQ(std::string(AiTaskName(AiTask::kWhoWhat)), std::string("Đây là ai, là gì?"));
}

// PLAN 106d: OpenAI-compatible services (kCustom).
void TestCustom() {
    const std::string key = "gsk_SECRET-KEY-123456";
    CHECK_EQ(std::string(AiVendorId(AiVendor::kCustom)), std::string("custom"));
    AiVendor v = AiVendor::kXiaozhi;
    CHECK(AiVendorFromId("custom", &v) && v == AiVendor::kCustom);
    CHECK_EQ(AiCleanBaseUrl(" https://api.groq.com/openai/v1/ "), std::string("https://api.groq.com/openai/v1"));
    CHECK(AiCleanBaseUrl("ftp://x.y").empty());
    CHECK(AiCleanBaseUrl("https://").empty());
    CHECK(AiCleanBaseUrl("https://localhost").empty());
    CHECK(AiFindCustomPreset("https://openrouter.ai/api/v1/") != nullptr);
    CHECK_EQ(AiCustomNameFor("https://api.cerebras.ai/v1"), std::string("Cerebras"));
    CHECK_EQ(AiCustomNameFor("https://llm.example.com/v1"), std::string("llm.example.com"));
    CHECK(AiCustomNameFor("nope").empty());
    CHECK_EQ(AiCustomModelChoices("https://api.groq.com/openai/v1").front(), std::string("llama-3.3-70b-versatile"));
    CHECK(AiCustomModelChoices("https://llm.example.com/v1").empty());
    for (const AiCustomPreset& p : AiCustomPresets()) {
        CHECK(!AiCleanBaseUrl(p.base_url).empty() && !p.models.empty());
    }

    const std::vector<AiMessage> msgs = {{true, "Hỏi"}};
    const AiRequest r = AiBuildTextRequest(AiVendor::kCustom, key, "llama-3.3-70b-versatile", "sys", msgs,
                                           AiEffort::kHigh, "https://api.groq.com/openai/v1/");
    CHECK_EQ(r.url, std::string("https://api.groq.com/openai/v1/chat/completions"));
    CHECK(ValidJson(r.body) && Has(r.body, "\"stream\":true") && Has(r.body, "\"role\":\"system\""));
    CHECK(!Has(r.body, "reasoning_effort"));
    CHECK(!Has(r.url, key.c_str()) && !Has(r.body, key.c_str()));
    bool bearer = false;
    for (const auto& h : r.headers) bearer |= h.first == "Authorization" && h.second == "Bearer " + key;
    CHECK(bearer);
    const AiRequest orr = AiBuildTextRequest(AiVendor::kCustom, key, "openrouter/free", "s", msgs, AiEffort::kLow,
                                             "https://openrouter.ai/api/v1");
    bool title = false;
    for (const auto& h : orr.headers) title |= h.first == "X-OpenRouter-Title";
    CHECK(title);
    const AiRequest models = AiBuildModelsRequest(AiVendor::kCustom, key, "https://api.cerebras.ai/v1");
    CHECK(models.method == "GET" && models.url == "https://api.cerebras.ai/v1/models");

    std::vector<std::string> text, live;
    CHECK(AiParseModels(AiVendor::kCustom,
                        "{\"object\":\"list\",\"data\":[{\"id\":\"llama-3.3-70b-versatile\"},{\"id\":\"whisper-large-v3\"},"
                        "{\"id\":\"openai/gpt-oss-20b\"},{\"id\":\"meta-llama/llama-guard-4-12b\"}]}",
                        &text, &live));
    CHECK(text.size() == 2 && live.empty());

    // The stream is ChatGPT's.
    bool done = false;
    std::string err;
    CHECK_EQ(Collect(AiVendor::kCustom,
                     "data: {\"choices\":[{\"delta\":{\"content\":\"Xin \"}}]}\n\n"
                     "data: {\"choices\":[{\"delta\":{\"content\":\"chào\"}}]}\n\ndata: [DONE]\n\n",
                     &done, &err, 5),
             std::string("Xin chào"));
    CHECK(done && err.empty());

    AiSetCustomName("Groq");
    CHECK_EQ(std::string(AiVendorName(AiVendor::kCustom)), std::string("Groq"));
    AiSetCustomName("");
    CHECK_EQ(std::string(AiVendorName(AiVendor::kCustom)), std::string("Custom"));
}

// PLAN 106b: quota and rate errors told apart.
void TestErrorKinds() {
    CHECK(AiClassifyError(429,
                          "{\"error\":{\"code\":429,\"message\":\"You exceeded your current quota, please check your "
                          "plan and billing details. Quota exceeded for metric: generativelanguage.googleapis.com/"
                          "generate_content_free_tier_requests\",\"status\":\"RESOURCE_EXHAUSTED\"}}") ==
          AiErrorKind::kQuota);
    CHECK(AiClassifyError(429, "{\"error\":{\"code\":429,\"message\":\"Resource has been exhausted (e.g. check "
                               "quota).\",\"status\":\"RESOURCE_EXHAUSTED\"}}") == AiErrorKind::kQuota);
    CHECK(AiClassifyError(429, "{\"error\":{\"code\":429,\"status\":\"RESOURCE_EXHAUSTED\"}}") == AiErrorKind::kRate);
    CHECK(AiClassifyError(429, "{\"error\":{\"message\":\"You exceeded your current quota\",\"type\":"
                               "\"insufficient_quota\",\"code\":\"insufficient_quota\"}}") == AiErrorKind::kQuota);
    CHECK(AiClassifyError(429, "{\"error\":{\"message\":\"Rate limit reached for gpt-5-mini on requests per min "
                               "(RPM)\",\"type\":\"requests\",\"code\":\"rate_limit_exceeded\"}}") == AiErrorKind::kRate);
    CHECK(AiClassifyError(429, "{\"type\":\"error\",\"error\":{\"type\":\"rate_limit_error\",\"message\":\"This "
                               "request would exceed the rate limit\"}}") == AiErrorKind::kRate);
    CHECK(AiClassifyError(529, "{\"type\":\"error\",\"error\":{\"type\":\"overloaded_error\",\"message\":"
                               "\"Overloaded\"}}") == AiErrorKind::kBusy);
    CHECK(AiClassifyError(429, "{\"error\":{\"message\":\"The model is overloaded due to high demand\"}}") ==
          AiErrorKind::kBusy);
    CHECK(AiClassifyError(503, "") == AiErrorKind::kBusy);
    CHECK(AiClassifyError(402, "{\"error\":{\"message\":\"Insufficient credits\"}}") == AiErrorKind::kQuota);
    CHECK(AiClassifyError(400, "{\"type\":\"error\",\"error\":{\"type\":\"invalid_request_error\",\"message\":"
                               "\"Your credit balance is too low to access the Anthropic API.\"}}") ==
          AiErrorKind::kQuota);
    CHECK(AiClassifyError(400, "{\"error\":{\"message\":\"model not found\"}}") == AiErrorKind::kOther);
    CHECK(AiClassifyError(401, "invalid key") == AiErrorKind::kAuth);
    CHECK(AiClassifyError(0, "Rate limit exceeded: free-models-per-day") == AiErrorKind::kRate);
    CHECK(AiClassifyError(0, "") == AiErrorKind::kNone);
    CHECK(AiClassifyError(200, "") == AiErrorKind::kNone);
    CHECK(AiErrorSwitchable(AiErrorKind::kQuota) && AiErrorSwitchable(AiErrorKind::kBusy));
    CHECK(!AiErrorSwitchable(AiErrorKind::kAuth) && !AiErrorSwitchable(AiErrorKind::kOther));

    AiSetLanguage("English", "en-US", false);
    CHECK_EQ(AiSwitchableErrorText(AiVendor::kGemini, AiErrorKind::kQuota),
             std::string("Gemini's quota is used up - try again later or switch AI."));
    CHECK(Has(AiErrorText(AiVendor::kGemini, 429, "{\"error\":{\"message\":\"You exceeded your current quota\"}}"),
              "Gemini's quota is used up"));
    CHECK(Has(AiErrorText(AiVendor::kClaude, 529, "{\"error\":{\"message\":\"Overloaded\"}}"), "Claude is overloaded"));
    AiSetLanguage("Vietnamese", "vi-VN", true);
    CHECK_EQ(AiSwitchableErrorText(AiVendor::kGemini, AiErrorKind::kQuota),
             std::string("Đã hết hạn mức của Gemini - thử lại sau hoặc đổi AI khác."));
}

// PLAN 106c: the answer cache's keys, files and index.
void TestCache() {
    const std::string k1 = AiCacheKey(AiVendor::kGemini, "m", "sys", "question");
    CHECK(AiCacheKeyValid(k1));
    CHECK_EQ(k1, AiCacheKey(AiVendor::kGemini, "m", "sys", "question"));
    CHECK(k1 != AiCacheKey(AiVendor::kChatGpt, "m", "sys", "question"));
    CHECK(k1 != AiCacheKey(AiVendor::kGemini, "m2", "sys", "question"));
    CHECK(k1 != AiCacheKey(AiVendor::kGemini, "m", "sys2", "question"));
    CHECK(k1 != AiCacheKey(AiVendor::kGemini, "m", "sys", "question2"));
    CHECK(AiCacheKey(AiVendor::kGemini, "ab", "c", "q") != AiCacheKey(AiVendor::kGemini, "a", "bc", "q"));
    CHECK(!AiCacheKeyValid("../../etc/passwd"));
    CHECK(!AiCacheKeyValid("0123456789ABCDEF"));

    AiCachedAnswer a{"Gemini", "gemini-flash\nlite", "Dòng 1\nDòng 2"};
    AiCachedAnswer b;
    CHECK(AiCacheDecode(AiCacheEncode(a), &b));
    CHECK(b.vendor == "Gemini" && b.model == "gemini-flash lite" && b.text == a.text);
    CHECK(!AiCacheDecode("garbage", &b));
    CHECK(!AiCacheDecode("AIC1\nGemini\nm\n", &b));

    AiCacheIndex idx(3, 100);
    const auto key = [](int i) { return AiCacheKey(AiVendor::kGemini, "m", "s", std::to_string(i)); };
    CHECK(idx.Add(key(1), 10).empty());
    CHECK(idx.Add(key(2), 10).empty());
    CHECK(idx.Add(key(3), 10).empty());
    CHECK(idx.Touch(key(1)));  // 1 is newest now
    std::vector<std::string> dropped = idx.Add(key(4), 10);
    CHECK(dropped.size() == 1 && dropped[0] == key(2));
    CHECK(idx.Has(key(1)) && !idx.Has(key(2)) && idx.Count() == 3);
    dropped = idx.Add(key(5), 85);  // over 100 bytes: the oldest go until it fits
    CHECK(dropped.size() == 2 && dropped[0] == key(3) && dropped[1] == key(1));
    CHECK(idx.Count() == 2 && idx.Bytes() == 95);
    dropped = idx.Add(key(6), 500);  // alone over the size: kept, the rest dropped
    CHECK(idx.Count() == 1 && idx.Has(key(6)));
    CHECK(idx.Add("bad", 1).empty() && !idx.Has("bad"));

    AiCacheIndex back;
    back.Parse(idx.Serialize() + "junk line\n" + key(7) + " 12\r\n" + key(7) + " 13\nzz 1\n");
    CHECK(back.Count() == 2 && back.Has(key(6)) && back.Has(key(7)) && back.Bytes() == 513);
    back.Remove(key(6));
    CHECK(back.Count() == 1 && !back.Touch(key(6)));
}

// PLAN 105: typed tasks asked of xiaozhi.
void TestXiaozhiAsk() {
    AiSetLanguage("Vietnamese", "vi-VN", true);
    CHECK(!AiXiaozhiTaskSupported(static_cast<int>(AiTask::kRecap)));
    CHECK(AiXiaozhiTaskSupported(static_cast<int>(AiTask::kExplain)));
    AiXiaozhiAsk ask;
    ask.task = static_cast<int>(AiTask::kExplain);
    ask.title = "Le Petit Prince";
    ask.selection = "On ne voit bien qu'avec le coeur.";
    std::string t = AiXiaozhiTaskText(ask);
    CHECK(Has(t, "qu'avec le coeur") && Has(t, "Answer in Vietnamese") && Has(t, "no greeting"));
    CHECK(!Has(t, "get_selection"));
    ask.selection = std::string(kAiXiaozhiInlineBytes + 10, 'a');
    t = AiXiaozhiTaskText(ask);
    CHECK(Has(t, "self.reader.get_selection") && !Has(t, "aaaaaaaaaa"));
    ask.task = static_cast<int>(AiTask::kTranslate);
    ask.selection.clear();
    t = AiXiaozhiTaskText(ask);
    CHECK(Has(t, "self.reader.get_current_page") && Has(t, "into Vietnamese"));
    ask.task = static_cast<int>(AiTask::kAskPage);
    ask.question = "Why is the fox sad?";
    CHECK(Has(AiXiaozhiTaskText(ask), "Why is the fox sad?"));
    ask.task = static_cast<int>(AiTask::kMeaning);
    ask.selection = "apprivoiser";
    ask.sentence = "Il faut m'apprivoiser.";
    t = AiXiaozhiTaskText(ask);
    CHECK(Has(t, "\"apprivoiser\"") && Has(t, "Il faut m'apprivoiser."));
    ask.task = static_cast<int>(AiTask::kVocabulary);
    CHECK(Has(AiXiaozhiTaskText(ask), "get_current_page"));
}

int main() {
    TestLanguage();  // leaves Vietnamese on, as the checks below expect
    TestReader();    // so does this
    TestJson();
    TestKeys();
    TestRequests();
    TestModels();
    TestStreams();
    TestSentences();
    TestResample();
    TestVoiceRest();
    TestTools();
    TestToolText();
    TestXiaozhi();
    TestLive();
    TestCustom();
    TestErrorKinds();
    TestCache();
    TestXiaozhiAsk();
    printf("%d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
