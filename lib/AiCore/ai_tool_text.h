#pragma once

// xteink-pokemon: the pure parts of the voice assistant's device tools (src/activities/ai/AiAssistantTools.cpp):
// matching a spoken title against the library, the lines of a book list, a dictionary entry made short and plain
// for the model, and the Pomodoro timer's state in words. No I/O and no ESP-IDF: test/ai_core tests it on the PC.
// The texts are English: the model reads them and answers in the UI language.

#include <cstddef>
#include <cstdint>
#include <string>

/**
 * How well a title matches what the user asked for, both already folded (lower case, no diacritics, punctuation
 * as spaces: library::fold). -1 = no match; higher is better: the same title, then the title containing the words
 * as one phrase (shorter titles first), then every word somewhere in the title, then at least half of the words.
 */
int AiTitleScore(const std::string& folded_title, const std::string& folded_query);

/** One numbered line of list_books: `3. Title - Author (42%)`; percent < 0 = unknown; state "finished" etc. */
std::string AiBookLine(int number, const std::string& title, const std::string& author, float percent,
                       const char* state);

/**
 * A dictionary entry as short plain text: markup removed when `markup` (HTML, Pango), a few entities decoded,
 * white space collapsed (line breaks kept as "; "), cut at a word near `max_bytes` with "..." (UTF-8 safe).
 */
std::string AiPlainDefinition(const std::string& raw, bool markup, size_t max_bytes);

/** What the Pomodoro timer is doing, for the pomodoro tool. */
struct AiPomodoroState {
    const char* phase = "Ready";  // desk::pomodoroPhaseLabel
    bool idle = true;
    bool paused = false;
    uint32_t remaining_sec = 0;
    uint32_t phase_minutes = 25;
    int round = 1;
    int rounds = 4;
    int rounds_today = 0;
    uint32_t minutes_today = 0;
};
std::string AiPomodoroText(const AiPomodoroState& s);

/** The voice notes file (/notes/voice-notes.md) when it is new: a Markdown heading. */
std::string AiVoiceNotesHeader();
/**
 * One note for that file (add_note with no book open): "## 2026-12-05 14:30" (the reader's local time; "## -" when
 * `year` is 0, the clock not set), "About: <book>" when `book` is given, then the text and a blank line.
 */
std::string AiVoiceNoteEntry(int year, int month, int day, int hour, int minute, const std::string& text,
                             const std::string& book);
