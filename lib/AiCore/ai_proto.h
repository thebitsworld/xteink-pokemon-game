#pragma once

// xteink-pokemon: from inkdesk-metalio (branch claude/feat-ai-8b7455, main/ai_proto.*), made multilingual: what the
// models read is English and asks for answers in the UI language (AiSetLanguage); what the screen shows comes in
// English or Vietnamese (AiText).
//
// The wire formats of the AI assistant, without any I/O: what is sent to and
// read from each vendor (Gemini, ChatGPT, Claude, xiaozhi), the server-sent
// events splitter, sentences cut out of a stream for reading aloud, sample
// rate conversion, the device tools and the MCP server for xiaozhi. The
// network (ai_net.h) and the providers (ai_provider.h) build on this.
// No ESP-IDF here: test/ai_core tests it on the PC.
//
// Keys only ever go into request headers here, never into a URL or a log.

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "ai_json.h"

// kCustom (xteink-pokemon, PLAN 106d): any OpenAI-compatible Chat Completions service at a base URL of the owner's
// (Groq, OpenRouter, Cerebras presets). Appended: the values index NVS keys ("k4", "m4").
enum class AiVendor : int { kXiaozhi = 0, kGemini, kChatGpt, kClaude, kCustom, kCount };

/**
 * The UI language: `english_name` goes into the prompts ("Answer in Vietnamese."), `code` (BCP 47, e.g. "vi-VN")
 * to xiaozhi, and `vietnamese` picks the language of the texts below meant for the screen (else English).
 */
void AiSetLanguage(const std::string& english_name, const std::string& code, bool vietnamese);
/** `en` or `vi` by AiSetLanguage. */
const char* AiText(const char* en, const char* vi);

/** "Xiaozhi", "Gemini", "ChatGPT", "Claude", and for kCustom the name AiSetCustomName gave ("Custom" by default). */
const char* AiVendorName(AiVendor v);
/** What kCustom is called on the screen (a preset's name, "Groq"; "" = "Custom"). */
void AiSetCustomName(const std::string& name);
/** Short id for NVS and the web page: "xiaozhi", "gemini", "openai", "claude", "custom". */
const char* AiVendorId(AiVendor v);
bool AiVendorFromId(const std::string& id, AiVendor* out);
/** Text model used when none is set (the vendor's fast, cheap one, as the owner chose). */
const char* AiDefaultModel(AiVendor v);
/** A few models to pick from on the device (the first is the default). */
std::vector<std::string> AiModelChoices(AiVendor v);
/** Voice (live) model when none is set: Gemini Live, ChatGPT Realtime. */
const char* AiDefaultVoiceModel(AiVendor v);
/** A few voice models to pick from (the first is the default); none for xiaozhi and Claude. */
std::vector<std::string> AiVoiceModelChoices(AiVendor v);

// ---- OpenAI-compatible services (kCustom) ----------------------------------------

/** A ready-made OpenAI-compatible service: its name, Chat Completions base URL (".../v1") and a few models. */
struct AiCustomPreset {
    const char* name;
    const char* base_url;
    std::vector<const char*> models;  // the first is the default
    const char* key_url;              // where a key is made (for the key page)
};
/** Groq, OpenRouter, Cerebras. */
const std::vector<AiCustomPreset>& AiCustomPresets();
/** The preset at `base_url` (trailing slashes ignored), nullptr if none. */
const AiCustomPreset* AiFindCustomPreset(const std::string& base_url);
/** The name for a base URL: the preset's, else the host ("api.example.com"), "" for none. */
std::string AiCustomNameFor(const std::string& base_url);
/** A base URL as typed: spaces and trailing slashes dropped; "" unless it is https:// (or http://) with a host. */
std::string AiCleanBaseUrl(const std::string& url);
/** Models to pick from for kCustom at `base_url` (the preset's; none for an unknown service). */
std::vector<std::string> AiCustomModelChoices(const std::string& base_url);

/** How hard the model thinks before it answers: low is fast and cheap. */
enum class AiEffort { kLow, kMedium, kHigh, kCount };
/** "Low", "Medium", "High" (AiText). */
const char* AiEffortName(AiEffort e);
/** The text model takes an effort (thinking) setting (Gemini 2.5 / 3.x, GPT-5, Claude). */
bool AiTakesEffort(AiVendor v, const std::string& model);
/** "…ab12" (the last four characters only), "" for no key. */
std::string AiKeyTail(const std::string& key);
/** A key as pasted: spaces, quotes and line breaks around it dropped; "" if it holds other control characters. */
std::string AiCleanKey(const std::string& key);

using AiHeaders = std::vector<std::pair<std::string, std::string>>;

struct AiMessage {
    bool user = true;
    std::string text;
};

// ---- Reader tasks -------------------------------------------------------------

// The reader's Ask AI list. kSummarize is no longer offered there (kept for AiTaskPrompt). The tasks from kRecap on
// take the reading position and more of the book: their questions come from ai_reader.h.
enum class AiTask { kExplain, kTranslate, kSummarize, kAsk, kRecap, kWhoWhat, kMeaning, kAskPage, kVocabulary };
/** "Explain", "Translate", "Summarize", "Ask", "Recap the story so far", "Who or what is this?", ... (AiText). */
const char* AiTaskName(AiTask t);
/** The English name of the language answers are asked in (AiSetLanguage). */
const std::string& AiLanguageName();
/** The system prompt every text answer uses (the UI language, short, plain text). */
std::string AiSystemPrompt();
/**
 * Live interpreting (the assistant screen's "Interpret" mode): the system prompt that makes a live voice model
 * translate Vietnamese to English and English to Vietnamese, and nothing else.
 */
std::string AiInterpretPrompt();
/** The same for xiaozhi, which takes no system prompt from the device: sent as the session's first words. */
std::string AiInterpretKickoff();
/** The question for a task on `text` from the book `title` (`text` is cut to a sane size). */
std::string AiTaskPrompt(AiTask t, const std::string& text, const std::string& title);
/** Answer text made fit for the e-ink page: Markdown marks (**, #, `, bullets) dropped. */
std::string AiPlainText(const std::string& s);

// ---- Text requests (streamed) --------------------------------------------------

struct AiRequest {
    std::string method = "POST";
    std::string url;     // never holds a key
    AiHeaders headers;   // the key is here
    std::string body;
    std::string content_type = "application/json";
};

/** The models a key may use: Gemini models.list, OpenAI /v1/models, Claude /v1/models, `base_url`/models (GET). */
AiRequest AiBuildModelsRequest(AiVendor v, const std::string& key, const std::string& base_url = std::string());
/**
 * The models in a models-list answer: `text` the ones for typed questions,
 * `live` the voice (live) ones (Gemini bidiGenerateContent, OpenAI
 * realtime); speech, image, embedding and dated snapshot models left out.
 * Newest first (by name), at most `max` each. False if it is not such a list.
 */
bool AiParseModels(AiVendor v, const std::string& body, std::vector<std::string>* text, std::vector<std::string>* live,
                   size_t max = 40);

/**
 * A streamed text answer: Gemini streamGenerateContent, Chat Completions (ChatGPT; kCustom at `base_url`/chat/completions),
 * Claude Messages.
 */
AiRequest AiBuildTextRequest(AiVendor v, const std::string& key, const std::string& model,
                             const std::string& system, const std::vector<AiMessage>& messages,
                             AiEffort effort = AiEffort::kLow, const std::string& base_url = std::string());

/** Splits a server-sent event stream into (event, data) pairs. */
class SseParser {
public:
    /** Return false from `fn` to stop. */
    using Fn = std::function<bool(const std::string& event, const std::string& data)>;
    /** Feed bytes; false once `fn` asked to stop. */
    bool Feed(const char* data, size_t len, const Fn& fn);
    /** The last event if the stream ended without a blank line. */
    bool Finish(const Fn& fn);

private:
    bool Line(const std::string& line, const Fn& fn);
    std::string line_, event_, data_;
    bool has_data_ = false;
};

struct AiDelta {
    std::string text;  // answer text to append
    bool done = false; // the answer is complete
    std::string error; // the server said something went wrong (for the screen, AiText)
};
/** One event of a text stream (Gemini, ChatGPT, Claude). */
AiDelta AiParseStreamEvent(AiVendor v, const std::string& event, const std::string& data);
/** Why a request failed, for the screen (AiText), from its status and body. */
std::string AiErrorText(AiVendor v, int status, const std::string& body);

/**
 * What kind of failure (PLAN 106b): the quota used up (Gemini RESOURCE_EXHAUSTED "quota", OpenAI insufficient_quota,
 * OpenRouter 402, Anthropic's credit balance), requests too fast (429 rate limits), the service overloaded (5xx,
 * Anthropic 529, Gemini's "high demand"), the key refused, or anything else. `status` 0 with `body` = an error the
 * stream itself reported (its message).
 */
enum class AiErrorKind : uint8_t { kNone, kQuota, kRate, kBusy, kAuth, kOther };
AiErrorKind AiClassifyError(int status, const std::string& body);
/** Quota, rate or overload: worth asking another AI instead. */
bool AiErrorSwitchable(AiErrorKind k);
/** The screen's words for a switchable kind: "Gemini's quota is used up - try again later or switch AI." (AiText). */
std::string AiSwitchableErrorText(AiVendor v, AiErrorKind k);

// ---- Reading aloud -----------------------------------------------------------------

/** Cuts finished sentences out of streamed text (". ", "! ", "? ", "…", line breaks). */
class SentenceSplitter {
public:
    void Push(const std::string& text);
    /** The next finished sentence; false if none yet. */
    bool Pop(std::string* sentence);
    /** What is left (the stream ended). */
    std::string Flush();
    /** Text without an end mark is cut at a comma past this many bytes (default 200). */
    void SetCommaCut(size_t bytes) { comma_cut_ = bytes; }

private:
    std::string buf_;
    size_t comma_cut_ = 200;
};

/** Linear sample rate conversion of a stream (16 kHz mic to 24 kHz, 24 kHz voices to 16 kHz). */
class Resampler {
public:
    Resampler(int in_rate, int out_rate) : in_(in_rate), out_(out_rate) {}
    void Process(const int16_t* in, size_t n, std::vector<int16_t>* out);
    void Reset() { pos_ = 0; have_last_ = false; }

private:
    int in_, out_;
    uint64_t pos_ = 0; // output samples produced (position in units of 1/out_ s)
    uint64_t consumed_ = 0; // input samples consumed before the current block
    int16_t last_ = 0;
    bool have_last_ = false;
};

/** A 16-bit mono WAV file around `pcm`. */
std::string AiWav(const int16_t* pcm, size_t samples, int rate);

// ---- Speech to text and text to speech over REST (Claude's borrowed voice) --------

AiRequest AiBuildSttRequest(AiVendor v, const std::string& key, const std::string& wav);
/** The words heard, "" if none (or `error` set). */
std::string AiParseStt(AiVendor v, const std::string& body, std::string* error);
/** 24 kHz 16-bit mono PCM of `text` (Gemini TTS, OpenAI speech). */
AiRequest AiBuildTtsRequest(AiVendor v, const std::string& key, const std::string& text);
bool AiParseTts(AiVendor v, const std::string& body, std::vector<int16_t>* pcm24k, std::string* error);
constexpr int kAiTtsRate = 24000;

// ---- Device tools ------------------------------------------------------------------

struct AiToolParam {
    const char* name;
    const char* type; // "string" or "integer"
    const char* description;
    bool required;
};
struct AiTool {
    const char* name; // plain name (Gemini, OpenAI); "self.reader.<name>" over MCP
    const char* description;
    std::vector<AiToolParam> params;
};
/**
 * What the assistant may do on the device: read the page and the selection,
 * add a note, look a word up, the Pomodoro timer, list and open books.
 * Never OTA, reset, keys or deleting anything.
 */
const std::vector<AiTool>& AiDeviceTools();
const AiTool* AiFindTool(const std::string& name);
using AiToolArgs = std::map<std::string, std::string>;
/** Arguments of a call checked against the tool's parameters (integers as text); false with `error`. */
bool AiToolArgsFrom(const AiTool& tool, const aijson::Node* args, AiToolArgs* out, std::string* error);

/** Gemini `tools` value: [{"functionDeclarations":[...]}]. */
std::string AiGeminiToolsJson();
/** OpenAI Realtime `tools` value. */
std::string AiOpenAiToolsJson();

/** The MCP server xiaozhi talks to (JSON-RPC 2.0 inside "mcp" messages). */
struct McpCall {
    int id = 0;
    const AiTool* tool = nullptr;
    AiToolArgs args;
};
enum class McpAction { kNone, kReply, kCall };
/**
 * A JSON-RPC payload from the server: initialize and tools/list answered in
 * `reply`; tools/call checked and returned in `call` (the app runs it, then
 * McpResult); anything else answered with an error or ignored.
 */
McpAction McpHandle(const aijson::Node& payload, const std::string& device_name, const std::string& version,
                    std::string* reply, McpCall* call);
std::string McpResult(int id, const std::string& text, bool is_error);
std::string McpError(int id, const std::string& message);

// ---- xiaozhi -------------------------------------------------------------------------

constexpr const char* kXiaozhiOtaUrl = "https://api.tenclass.net/xiaozhi/ota/";

struct XzDevice {
    std::string mac;  // "aa:bb:cc:dd:ee:ff" (Device-Id)
    std::string uuid; // made once and kept (Client-Id)
    std::string version, idf_version, compile_time, elf_sha256;
    std::string chip = "esp32s31", board = "metalio-e-ink4-plus";
    std::string ssid, ip;
    int rssi = 0, channel = 0;
    uint32_t flash_size = 0, free_heap = 0;
};
/** The OTA (configuration) call: POST with these headers and body. */
AiRequest XzBuildOta(const std::string& url, const XzDevice& d);
/** The activation poll (POST <ota url>activate). */
AiRequest XzBuildActivate(const std::string& url, const XzDevice& d);

struct XzConfig {
    std::string code;       // activation code to show (6 digits), "" once bound
    std::string message;    // the server's words with it
    std::string challenge;
    int timeout_ms = 0;
    std::string ws_url, ws_token;
    int ws_version = 1;
};
bool XzParseOta(const std::string& body, XzConfig* out);

std::string XzHello();
std::string XzListen(const std::string& session, bool start);
/** Text given as if it was heard (the server answers it). */
std::string XzDetect(const std::string& session, const std::string& text);
std::string XzAbort(const std::string& session);
std::string XzMcp(const std::string& session, const std::string& payload);

struct XzMessage {
    std::string type, state, text, session_id, emotion;
    int sample_rate = 0, frame_duration = 0;
    aijson::Node root; // the whole message (mcp payload)
};
bool XzParse(const std::string& json, XzMessage* out);

// ---- Live voice: Gemini Live and ChatGPT Realtime ----------------------------------

struct LiveEvent {
    enum class Kind { kReady, kUserText, kAnswerText, kAudio, kTurnDone, kToolCall, kInterrupted, kError, kResume };
    Kind kind = Kind::kError;
    std::string text;          // transcript piece, error; kResume: the session resumption handle
    std::vector<int16_t> pcm;  // kAudio: 24 kHz mono
    std::string call_id, name; // kToolCall
    aijson::Node args;
    bool final = false;        // kUserText: the whole utterance
};

/** Gemini Live setup, with session resumption: `resume_handle` (from a kResume event) carries the conversation on in a
 * new connection. */
std::string GlSetup(const std::string& model, const std::string& system, bool tools,
                    const std::string& resume_handle = std::string());
std::string GlActivity(bool start);
std::string GlAudio(const int16_t* pcm16k, size_t n);
std::string GlToolResponse(const std::string& id, const std::string& name, const std::string& result);
void GlParse(const std::string& msg, std::vector<LiveEvent>* out);

std::string OaSessionUpdate(const std::string& system, bool tools);
std::string OaAppend(const int16_t* pcm24k, size_t n);
std::string OaCommit();
std::string OaClear();
std::string OaResponseCreate();
std::string OaCancel();
std::string OaToolOutput(const std::string& call_id, const std::string& output);
void OaParse(const std::string& msg, std::vector<LiveEvent>* out);
