#include "ai_config.h"

#if CROSSINK_AI

#include <cstdio>

#include <esp_log.h>
#include <esp_random.h>
#include <esp_memory_utils.h>
#include <nvs.h>

#define TAG "AiConfig"

namespace {

constexpr const char* kNs = "ai";
constexpr int kVendors = static_cast<int>(AiVendor::kCount);
constexpr size_t kMaxKey = 300;

// NVS key names: k<i> key, m<i> model, v<i> voice model.
std::string Name(char kind, AiVendor v) { return std::string(1, kind) + std::to_string(static_cast<int>(v)); }

bool Keyed(AiVendor v) {
    return v == AiVendor::kGemini || v == AiVendor::kChatGpt || v == AiVendor::kClaude || v == AiVendor::kCustom;
}

// "tp": who answers typed questions, 255 = follow the provider. The older "tprov" stored 4 (the vendor count then)
// for that, which is kCustom now: read once and moved.
constexpr uint8_t kFollowProvider = 255;

} // namespace

AiConfig& AiConfig::Get() {
    static AiConfig c;
    return c;
}

std::string AiConfig::GetStr(const char* key) const {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READONLY, &h) != ESP_OK) return {};
    size_t len = 0;
    std::string out;
    if (nvs_get_str(h, key, nullptr, &len) == ESP_OK && len > 0 && len <= 1024) {
        out.resize(len);
        if (nvs_get_str(h, key, out.data(), &len) == ESP_OK) out.resize(len - 1);
        else out.clear();
    }
    nvs_close(h);
    return out;
}

// Writing flash turns the cache off, and a task whose stack is in PSRAM
// cannot run then (it asserts in spi_flash). The assistant's tasks have
// PSRAM stacks: what they change is kept here and written by Flush() on
// the app's task.
bool AiConfig::OnPsramStack() {
    int here = 0;
    return esp_ptr_external_ram(&here);
}

void AiConfig::Flush() {
    if (OnPsramStack()) return;
    std::vector<Pending> todo;
    {
        std::lock_guard<std::mutex> lock(mu_);
        todo.swap(pending_);
    }
    for (const Pending& p : todo) {
        if (p.is_u8) WriteU8(p.key.c_str(), p.u8);
        else WriteStr(p.key.c_str(), p.text);
    }
}

void AiConfig::PutStr(const char* key, const std::string& value) {
    if (OnPsramStack()) {
        pending_.push_back({key, value, 0, false});
        return;
    }
    WriteStr(key, value);
}

void AiConfig::PutU8(const char* key, int value) {
    if (OnPsramStack()) {
        pending_.push_back({key, {}, value, true});
        return;
    }
    WriteU8(key, value);
}

void AiConfig::WriteStr(const char* key, const std::string& value) {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return;
    if (value.empty()) nvs_erase_key(h, key);
    else nvs_set_str(h, key, value.c_str());
    nvs_commit(h);
    nvs_close(h);
}

void AiConfig::WriteU8(const char* key, int value) {
    nvs_handle_t h;
    if (nvs_open(kNs, NVS_READWRITE, &h) != ESP_OK) return;
    nvs_set_u8(h, key, static_cast<uint8_t>(value));
    nvs_commit(h);
    nvs_close(h);
}

void AiConfig::Load() {
    std::lock_guard<std::mutex> lock(mu_);
    nvs_handle_t h;
    uint8_t u = 0;
    if (nvs_open(kNs, NVS_READONLY, &h) == ESP_OK) {
        if (nvs_get_u8(h, "prov", &u) == ESP_OK && u < kVendors) provider_ = u;
        if (nvs_get_u8(h, "cvoice", &u) == ESP_OK && u < kVendors) claude_voice_ = u;
        if (nvs_get_u8(h, "tp", &u) == ESP_OK) {
            text_provider_ = u < kVendors ? u : kVendors;
        } else if (nvs_get_u8(h, "tprov", &u) == ESP_OK && u < static_cast<int>(AiVendor::kCustom)) {
            text_provider_ = u; // older builds: 4 meant "follow the provider"
        }
        for (int i = 0; i < kVendors; ++i) {
            if (nvs_get_u8(h, Name('e', static_cast<AiVendor>(i)).c_str(), &u) == ESP_OK &&
                u < static_cast<int>(AiEffort::kCount)) {
                efforts_[i] = u;
            }
        }
        if (nvs_get_u8(h, "aloud", &u) == ESP_OK) read_aloud_ = u != 0;
        if (nvs_get_u8(h, "avoice", &u) == ESP_OK && u < static_cast<int>(AnswerVoice::kCount)) answer_voice_ = u;
        if (nvs_get_u8(h, "xzact", &u) == ESP_OK) activated_ = u != 0;
        nvs_close(h);
    }
    for (int i = 0; i < kVendors; ++i) {
        const AiVendor v = static_cast<AiVendor>(i);
        if (Keyed(v)) keys_[i] = GetStr(Name('k', v).c_str());
        models_[i] = GetStr(Name('m', v).c_str());
        voice_models_[i] = GetStr(Name('v', v).c_str());
        lists_[0][i] = GetStr(Name('l', v).c_str());
        lists_[1][i] = GetStr(Name('L', v).c_str());
    }
    server_ = GetStr("xzsrv");
    custom_url_ = GetStr("curl");
    AiSetCustomName(AiCustomNameFor(custom_url_));
    language_ = GetStr("lang");
    uuid_ = GetStr("xzuuid");
    loaded_ = true;
    if (uuid_.empty()) {
        mu_.unlock();
        XiaozhiUuid(); // made now, on the app's task, so a session never has to write it
        mu_.lock();
    }
    // Which keys are set, never what they are.
    ESP_LOGI(TAG, "provider %s; keys: gemini %d, openai %d, claude %d, custom %d",
             AiVendorId(static_cast<AiVendor>(provider_)), !keys_[1].empty(), !keys_[2].empty(), !keys_[3].empty(),
             !keys_[4].empty());
}

AiVendor AiConfig::Provider() const {
    std::lock_guard<std::mutex> lock(mu_);
    return static_cast<AiVendor>(provider_);
}

AiVendor AiConfig::TextProvider() const {
    std::lock_guard<std::mutex> lock(mu_);
    if (text_provider_ < kVendors) return static_cast<AiVendor>(text_provider_);
    const AiVendor v = static_cast<AiVendor>(provider_);
    if (v != AiVendor::kXiaozhi) return v;
    for (const AiVendor k : {AiVendor::kGemini, AiVendor::kChatGpt, AiVendor::kClaude, AiVendor::kCustom}) {
        if (!keys_[static_cast<int>(k)].empty() && (k != AiVendor::kCustom || !custom_url_.empty())) return k;
    }
#if CROSSINK_AI_VOICE
    // No key: xiaozhi answers typed questions too (PLAN 105, free once the reader is bound at xiaozhi.me).
    return AiVendor::kXiaozhi;
#else
    // No key yet: name Gemini, not xiaozhi (absent on readers without a speaker such as the X4 Pro), so Ask AI says
    // which key to add.
    return AiVendor::kGemini;
#endif
}

void AiConfig::SetTextProvider(AiVendor v) {
    std::lock_guard<std::mutex> lock(mu_);
    text_provider_ = static_cast<int>(v) < kVendors ? static_cast<int>(v) : kVendors;
    PutU8("tp", text_provider_ < kVendors ? text_provider_ : kFollowProvider);
    ++version_;
}

std::vector<std::string> AiConfig::ModelList(AiVendor v, bool live) const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<std::string> out;
    const int i = static_cast<int>(v);
    if (i < 0 || i >= kVendors) return out;
    const std::string& s = lists_[live ? 1 : 0][i];
    for (size_t at = 0; at < s.size();) {
        size_t nl = s.find('\n', at);
        if (nl == std::string::npos) nl = s.size();
        if (nl > at) out.push_back(s.substr(at, nl - at));
        at = nl + 1;
    }
    return out;
}

void AiConfig::SetModelList(AiVendor v, bool live, const std::vector<std::string>& list) {
    const int i = static_cast<int>(v);
    if (i < 0 || i >= kVendors) return;
    std::string joined;
    for (const std::string& m : list) {
        if (m.empty() || m.size() > 80 || joined.size() + m.size() + 1 > 1900) continue; // an NVS string stays small
        if (!joined.empty()) joined += '\n';
        joined += m;
    }
    std::lock_guard<std::mutex> lock(mu_);
    lists_[live ? 1 : 0][i] = joined;
    PutStr(Name(live ? 'L' : 'l', v).c_str(), joined);
    ++version_;
}

AiEffort AiConfig::Effort(AiVendor v) const {
    std::lock_guard<std::mutex> lock(mu_);
    const int i = static_cast<int>(v);
    return i >= 0 && i < kVendors ? static_cast<AiEffort>(efforts_[i]) : AiEffort::kLow;
}

void AiConfig::SetEffort(AiVendor v, AiEffort e) {
    const int i = static_cast<int>(v);
    if (i < 0 || i >= kVendors || static_cast<int>(e) >= static_cast<int>(AiEffort::kCount)) return;
    std::lock_guard<std::mutex> lock(mu_);
    efforts_[i] = static_cast<int>(e);
    PutU8(Name('e', v).c_str(), efforts_[i]);
    ++version_;
}

void AiConfig::SetProvider(AiVendor v) {
    std::lock_guard<std::mutex> lock(mu_);
    provider_ = static_cast<int>(v);
    PutU8("prov", provider_);
    ++version_;
}

bool AiConfig::HasKey(AiVendor v) const {
    std::lock_guard<std::mutex> lock(mu_);
    // The custom service needs its address too before it can answer.
    return Keyed(v) && !keys_[static_cast<int>(v)].empty() && (v != AiVendor::kCustom || !custom_url_.empty());
}

std::string AiConfig::Key(AiVendor v) const {
    std::lock_guard<std::mutex> lock(mu_);
    return Keyed(v) ? keys_[static_cast<int>(v)] : std::string();
}

bool AiConfig::SetKey(AiVendor v, const std::string& key) {
    if (!Keyed(v)) return false;
    const std::string k = AiCleanKey(key);
    if (k.size() < 16 || k.size() > kMaxKey) return false;
    std::lock_guard<std::mutex> lock(mu_);
    keys_[static_cast<int>(v)] = k;
    PutStr(Name('k', v).c_str(), k);
    ++version_;
    ESP_LOGI(TAG, "%s key saved", AiVendorId(v)); // not the key
    return true;
}

void AiConfig::ClearKey(AiVendor v) {
    if (!Keyed(v)) return;
    std::lock_guard<std::mutex> lock(mu_);
    keys_[static_cast<int>(v)].clear();
    PutStr(Name('k', v).c_str(), "");
    ++version_;
    ESP_LOGI(TAG, "%s key removed", AiVendorId(v));
}

std::string AiConfig::KeyTail(AiVendor v) const { return AiKeyTail(Key(v)); }

std::string AiConfig::CustomUrl() const {
    std::lock_guard<std::mutex> lock(mu_);
    return custom_url_;
}

bool AiConfig::SetCustomUrl(const std::string& url) {
    const std::string u = AiCleanBaseUrl(url);
    if (u.empty() && !AiCleanKey(url).empty()) return false;
    std::lock_guard<std::mutex> lock(mu_);
    if (u != custom_url_) {
        custom_url_ = u;
        lists_[0][static_cast<int>(AiVendor::kCustom)].clear(); // another service: its own models
        PutStr(Name('l', AiVendor::kCustom).c_str(), "");
    }
    AiSetCustomName(AiCustomNameFor(u));
    PutStr("curl", u);
    ++version_;
    return true;
}

std::string AiConfig::Model(AiVendor v) const {
    std::lock_guard<std::mutex> lock(mu_);
    const std::string& m = models_[static_cast<int>(v)];
    if (m.empty() && v == AiVendor::kCustom) { // the preset's first model
        const std::vector<std::string> choices = AiCustomModelChoices(custom_url_);
        return choices.empty() ? std::string() : choices.front();
    }
    return m.empty() ? std::string(AiDefaultModel(v)) : m;
}

void AiConfig::SetModel(AiVendor v, const std::string& model) {
    std::string m = AiCleanKey(model); // same rule: printable, no spaces
    if (m.size() > 80) m.clear();
    std::lock_guard<std::mutex> lock(mu_);
    models_[static_cast<int>(v)] = m == AiDefaultModel(v) ? std::string() : m;
    PutStr(Name('m', v).c_str(), models_[static_cast<int>(v)]);
    ++version_;
}

std::string AiConfig::VoiceModel(AiVendor v) const {
    std::lock_guard<std::mutex> lock(mu_);
    const std::string& m = voice_models_[static_cast<int>(v)];
    return m.empty() ? std::string(AiDefaultVoiceModel(v)) : m;
}

void AiConfig::SetVoiceModel(AiVendor v, const std::string& model) {
    std::string m = AiCleanKey(model);
    if (m.size() > 80) m.clear();
    std::lock_guard<std::mutex> lock(mu_);
    voice_models_[static_cast<int>(v)] = m == AiDefaultVoiceModel(v) ? std::string() : m;
    PutStr(Name('v', v).c_str(), voice_models_[static_cast<int>(v)]);
    ++version_;
}

AiVendor AiConfig::ClaudeVoice() const {
    std::lock_guard<std::mutex> lock(mu_);
    auto has = [this](AiVendor v) { return !keys_[static_cast<int>(v)].empty(); };
    // Stored: 0 never chosen, 1 Gemini, 2 ChatGPT, 3 "none".
    const AiVendor chosen = static_cast<AiVendor>(claude_voice_);
    if (chosen == AiVendor::kClaude) return AiVendor::kXiaozhi;
    if ((chosen == AiVendor::kGemini || chosen == AiVendor::kChatGpt) && has(chosen)) return chosen;
    // Not chosen, or its key is gone: the first vendor with a key lends it.
    if (has(AiVendor::kGemini)) return AiVendor::kGemini;
    if (has(AiVendor::kChatGpt)) return AiVendor::kChatGpt;
    return AiVendor::kXiaozhi; // none: Claude is text only
}

void AiConfig::SetClaudeVoice(AiVendor v) {
    std::lock_guard<std::mutex> lock(mu_);
    // kClaude stands for "chosen: none" (0 means never chosen).
    claude_voice_ = v == AiVendor::kXiaozhi ? static_cast<int>(AiVendor::kClaude) : static_cast<int>(v);
    PutU8("cvoice", claude_voice_);
    ++version_;
}

bool AiConfig::ReadAloud() const {
    std::lock_guard<std::mutex> lock(mu_);
    return read_aloud_;
}

void AiConfig::SetReadAloud(bool on) {
    std::lock_guard<std::mutex> lock(mu_);
    read_aloud_ = on;
    PutU8("aloud", on ? 1 : 0);
    ++version_;
}

AiConfig::AnswerVoice AiConfig::GetAnswerVoice() const {
    std::lock_guard<std::mutex> lock(mu_);
    return static_cast<AnswerVoice>(answer_voice_);
}

void AiConfig::SetAnswerVoice(AnswerVoice v) {
    if (static_cast<int>(v) >= static_cast<int>(AnswerVoice::kCount)) return;
    std::lock_guard<std::mutex> lock(mu_);
    answer_voice_ = static_cast<int>(v);
    PutU8("avoice", answer_voice_);
    ++version_;
}

std::string AiConfig::Language() const {
    std::lock_guard<std::mutex> lock(mu_);
    return language_;
}

void AiConfig::SetLanguage(const std::string& code) {
    std::lock_guard<std::mutex> lock(mu_);
    language_ = code.size() <= 8 ? code : std::string();
    PutStr("lang", language_);
    ++version_;
}

std::string AiConfig::XiaozhiServer() const {
    std::lock_guard<std::mutex> lock(mu_);
    return server_;
}

void AiConfig::SetXiaozhiServer(const std::string& url) {
    std::string u = AiCleanKey(url);
    if (u.size() > 200 || (!u.empty() && u.rfind("https://", 0) != 0 && u.rfind("http://", 0) != 0)) u.clear();
    if (u == kXiaozhiOtaUrl) u.clear();
    std::lock_guard<std::mutex> lock(mu_);
    if (u != server_) activated_ = false; // another server: bind again
    server_ = u;
    PutStr("xzsrv", u);
    PutU8("xzact", activated_ ? 1 : 0);
    ++version_;
}

std::string AiConfig::XiaozhiUuid() {
    std::lock_guard<std::mutex> lock(mu_);
    if (uuid_.empty()) {
        uint8_t b[16];
        esp_fill_random(b, sizeof(b));
        b[6] = (b[6] & 0x0F) | 0x40; // version 4
        b[8] = (b[8] & 0x3F) | 0x80; // variant
        char s[40];
        snprintf(s, sizeof(s), "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", b[0], b[1], b[2],
                 b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]);
        uuid_ = s;
        PutStr("xzuuid", uuid_);
    }
    return uuid_;
}

bool AiConfig::XiaozhiActivated() const {
    std::lock_guard<std::mutex> lock(mu_);
    return activated_;
}

void AiConfig::SetXiaozhiActivated(bool on) {
    std::lock_guard<std::mutex> lock(mu_);
    if (activated_ == on) return;
    activated_ = on;
    PutU8("xzact", on ? 1 : 0);
    ++version_;
}

int AiConfig::Version() const {
    std::lock_guard<std::mutex> lock(mu_);
    return version_;
}

#endif  // CROSSINK_AI
