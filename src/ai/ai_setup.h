#pragma once

#include <string>

// xteink-pokemon: what every AI screen does first (CROSSINK_AI): the settings loaded from NVS once, and the UI language
// handed to lib/AiCore (prompts ask for answers in it; error texts come in English or Vietnamese).
// The assistant's language (Settings > System > AI) overrides the UI language for the prompts and the voice.
void aiPrepare();

// The languages the assistant can be set to: a UI language code and its English name.
int aiLanguageCount();
const char* aiLanguageCode(int i);
const char* aiLanguageName(int i);
// The English name of a code ("" = unknown).
const char* aiLanguageNameOf(const std::string& code);

// Who answers, for a "Change AI" chip: "Gemini · gemini-3-flash · Low" (typed questions) or the assistant's vendor and
// live model (voice).
std::string aiPickSummary(bool voice);
