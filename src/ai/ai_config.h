#pragma once

// xteink-pokemon: from inkdesk-metalio (main/ai_config.*). Built only with CROSSINK_AI.
//
// The assistant's settings, in NVS namespace "ai" (plain NVS: encrypting it
// needs eFuses, which inkdesk never writes). The keys of Gemini, ChatGPT and
// Claude are kept here only: never logged, never in a URL or a file on the
// card; the screen shows their last four characters (AiKeyTail).
// Thread-safe: the web page (CrossPointWebServer's /ai) writes keys from its task. On the Metalio Plus the NVS
// partition is shared with the vendor app: "ai" is a namespace of its own, which PlusNvsGuard leaves writable.

#include <mutex>
#include <string>
#include <vector>

#include <ai_proto.h>

class AiConfig {
public:
    static AiConfig& Get();
    void Load();

    /** The assistant used by the reader and the assistant screen (default xiaozhi). */
    AiVendor Provider() const;
    void SetProvider(AiVendor v);
    /** Who answers the reader's typed questions: the one picked for them, else the provider, except that with
     *  xiaozhi (built for speech) a vendor with a key answers (Gemini, ChatGPT, Claude). */
    AiVendor TextProvider() const;
    /** Pick who answers typed questions; kCount: follow the provider. */
    void SetTextProvider(AiVendor v);

    /** The models the key may use, as last fetched (empty: never; the built-in choices then). */
    std::vector<std::string> ModelList(AiVendor v, bool live) const;
    void SetModelList(AiVendor v, bool live, const std::vector<std::string>& list);

    /** How hard the vendor's text model thinks (default low: fast, cheap). */
    AiEffort Effort(AiVendor v) const;
    void SetEffort(AiVendor v, AiEffort e);

    bool HasKey(AiVendor v) const;
    std::string Key(AiVendor v) const;
    /** Saved as given after AiCleanKey; false if it is not a plausible key. */
    bool SetKey(AiVendor v, const std::string& key);
    void ClearKey(AiVendor v);
    std::string KeyTail(AiVendor v) const;

    /** Text model ("" = AiDefaultModel). */
    std::string Model(AiVendor v) const;
    void SetModel(AiVendor v, const std::string& model);
    /** Live voice model of Gemini / ChatGPT ("" = AiDefaultVoiceModel). */
    std::string VoiceModel(AiVendor v) const;
    void SetVoiceModel(AiVendor v, const std::string& model);

    /** Who lends Claude a voice: kGemini, kChatGpt, or kXiaozhi for none. Only a vendor with a key counts. */
    AiVendor ClaudeVoice() const;
    void SetClaudeVoice(AiVendor v);

    /** Read text answers aloud (with the provider's voice, or Claude's borrowed one). */
    bool ReadAloud() const;
    void SetReadAloud(bool on);

    /**
     * Whose voice reads answers aloud (PLAN 106a): kAuto (the reader's own read-aloud voices when they are on the
     * card, else the AI service's), kReader (offline, no API call), kService (the vendor's text to speech).
     */
    enum class AnswerVoice : uint8_t { kAuto, kReader, kService, kCount };
    AnswerVoice GetAnswerVoice() const;
    void SetAnswerVoice(AnswerVoice v);

    /** The OpenAI-compatible service (kCustom): its Chat Completions base URL ("" = none set). */
    std::string CustomUrl() const;
    /** Saved after AiCleanBaseUrl; false (nothing changed) if it is not an http(s) URL. "" clears it. */
    bool SetCustomUrl(const std::string& url);

    /** The language the assistant is spoken to and answers in, a UI language code ("vi", "en"...); "" = the menus'. */
    std::string Language() const;
    void SetLanguage(const std::string& code);

    /** xiaozhi's OTA (configuration) address; "" = the public server. */
    std::string XiaozhiServer() const;
    void SetXiaozhiServer(const std::string& url);
    /** Client-Id sent to xiaozhi, made once (a random UUID). */
    std::string XiaozhiUuid();
    /** Bound to an account at xiaozhi.me (seen once without an activation code). */
    bool XiaozhiActivated() const;
    void SetXiaozhiActivated(bool on);

    /** Something changed (keys arriving from the web page), counted up. */
    int Version() const;
    /** Write what a background task changed (call on a task with its stack in internal RAM). */
    void Flush();

private:
    AiConfig() = default;
    std::string GetStr(const char* key) const; // under mu_
    void PutStr(const char* key, const std::string& value);
    void PutU8(const char* key, int value);
    static bool OnPsramStack();
    static void WriteStr(const char* key, const std::string& value);
    static void WriteU8(const char* key, int value);
    struct Pending {
        std::string key, text;
        int u8;
        bool is_u8;
    };
    std::vector<Pending> pending_; // under mu_

    mutable std::mutex mu_;
    bool loaded_ = false;
    int provider_ = 0;
    int text_provider_ = static_cast<int>(AiVendor::kCount); // kCount: follow provider_
    int claude_voice_ = 0;
    int efforts_[static_cast<int>(AiVendor::kCount)] = {};
    bool read_aloud_ = false;
    int answer_voice_ = 0;
    std::string custom_url_;
    std::string language_;
    bool activated_ = false;
    int version_ = 0;
    std::string keys_[static_cast<int>(AiVendor::kCount)];
    std::string models_[static_cast<int>(AiVendor::kCount)];
    std::string voice_models_[static_cast<int>(AiVendor::kCount)];
    std::string lists_[2][static_cast<int>(AiVendor::kCount)]; // [live], one model a line
    std::string server_, uuid_;
};
