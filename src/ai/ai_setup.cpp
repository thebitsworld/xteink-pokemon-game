#include "ai_setup.h"

#if CROSSINK_AI

#include <I18n.h>
#include <ai_proto.h>

#include <cctype>
#include <cstring>
#include <string>

#include "ai_config.h"

namespace {

struct LanguageName {
  const char* code;
  const char* english;
  const char* bcp47;
};

// The UI languages by their English names (the models read the prompts in English); others use their own name.
constexpr LanguageName kNames[] = {
    {"en", "English", "en-US"},        {"vi", "Vietnamese", "vi-VN"},    {"es", "Spanish", "es-ES"},
    {"fr", "French", "fr-FR"},         {"de", "German", "de-DE"},        {"cs", "Czech", "cs-CZ"},
    {"pt", "Portuguese", "pt-PT"},     {"ru", "Russian", "ru-RU"},       {"sv", "Swedish", "sv-SE"},
    {"ro", "Romanian", "ro-RO"},       {"ca", "Catalan", "ca-ES"},       {"uk", "Ukrainian", "uk-UA"},
    {"be", "Belarusian", "be-BY"},     {"it", "Italian", "it-IT"},       {"pl", "Polish", "pl-PL"},
    {"fi", "Finnish", "fi-FI"},        {"da", "Danish", "da-DK"},        {"nl", "Dutch", "nl-NL"},
    {"tr", "Turkish", "tr-TR"},        {"kk", "Kazakh", "kk-KZ"},        {"hu", "Hungarian", "hu-HU"},
    {"lt", "Lithuanian", "lt-LT"},     {"sl", "Slovenian", "sl-SI"},     {"he", "Hebrew", "he-IL"},
    {"sk", "Slovak", "sk-SK"},         {"ar", "Arabic", "ar-SA"},        {"pt-br", "Brazilian Portuguese", "pt-BR"},
    {"id", "Indonesian", "id-ID"},     {"no", "Norwegian", "nb-NO"},     {"et", "Estonian", "et-EE"},
    {"bg", "Bulgarian", "bg-BG"},      {"bs", "Bosnian", "bs-BA"},       {"az", "Azerbaijani", "az-AZ"},
    {"fa", "Persian", "fa-IR"},
};

std::string lower(const char* s) {
  std::string out = s ? s : "";
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

}  // namespace

void aiPrepare() {
  static bool loaded = false;
  if (!loaded) {
    AiConfig::Get().Load();
    loaded = true;
  }
  const std::string uiCode = lower(I18N.getCode());
  const std::string chosen = AiConfig::Get().Language();
  const std::string code = chosen.empty() ? uiCode : chosen;
  std::string name = chosen.empty() && I18N.getName() ? I18N.getName() : "English";
  std::string bcp47 = code;
  for (const LanguageName& n : kNames) {
    if (code == n.code) {
      name = n.english;
      bcp47 = n.bcp47;
      break;
    }
  }
  AiSetLanguage(name, bcp47, uiCode == "vi");  // screen texts follow the menus
}

int aiLanguageCount() { return static_cast<int>(sizeof(kNames) / sizeof(kNames[0])); }
const char* aiLanguageCode(const int i) { return kNames[i].code; }
const char* aiLanguageName(const int i) { return kNames[i].english; }
std::string aiPickSummary(const bool voice) {
  aiPrepare();  // the reader's Ask AI menu asks before any AI screen has loaded the saved choice
  const AiConfig& cfg = AiConfig::Get();
  const AiVendor v = voice ? cfg.Provider() : cfg.TextProvider();
  std::string s = AiVendorName(v);
  if (voice && (v == AiVendor::kGemini || v == AiVendor::kChatGpt)) {
    const std::string m = cfg.VoiceModel(v);
    s += " \xC2\xB7 " + (m.empty() ? std::string(AiDefaultVoiceModel(v)) : m);
  } else if (v != AiVendor::kXiaozhi) {
    s += " \xC2\xB7 " + cfg.Model(v);
    if (!voice && AiTakesEffort(v, cfg.Model(v))) s += std::string(" \xC2\xB7 ") + AiEffortName(cfg.Effort(v));
  }
  return s;
}

const char* aiLanguageNameOf(const std::string& code) {
  for (const LanguageName& n : kNames) {
    if (code == n.code) return n.english;
  }
  return "";
}

#endif  // CROSSINK_AI
