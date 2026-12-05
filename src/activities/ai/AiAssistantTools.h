#pragma once

#if CROSSINK_AI_VOICE

#include <string>
#include <vector>

struct AiBookContext;

// xteink-pokemon: the device tools of the voice assistant that read the SD card or the network (AiDeviceTools in
// lib/AiCore). They run on the app's task, called from AiAssistantActivity::runTool.
namespace aitools {

// The last book read (APP_STATE.openEpubPath), for an assistant opened outside the reader: title, author, chapter and
// the chapter's text around the saved reading position (taken from the EPUB itself, not the reader's layout).
bool loadLastBook(AiBookContext* out, std::string* why);
// The part after the one given last (into pageText), into the next chapter at a chapter's end; false at the book's end.
bool nextPart(AiBookContext* book);
// The book open on the reader, read on past the page shown (`pageText`): the EPUB's chapter from the saved position,
// with the part after the page's last words in pageText. Where those words are not found (the layout's text differs
// from the EPUB's), the part starts at the saved position, so nothing is skipped (some of the page comes again).
bool loadAfterPage(const std::string& shownPage, AiBookContext* out, std::string* why);

// A book list_books gave, by its number (open_book's "number").
struct ListedBook {
  std::string path, title;
};

// list_books: numbered lines "title - author (progress, state)". filter: all (by title), reading (the Library tab's
// Reading: recent books not finished, newest first), unread or finished; `query` keeps books whose title or author
// contains it (diacritics and case ignored); at most `limit` (20 when 0, up to 40) go into `listed`.
std::string listBooks(const std::string& filter, const std::string& query, int limit, std::vector<ListedBook>* listed);

// The library book whose title matches `title` best (AiTitleScore over folded text); false when none does.
bool findBook(const std::string& title, std::string* path, std::string* shownTitle);

// lookup_word: the definition from the dictionary the reader uses for the last book (else any installed one), as
// plain text of at most ~700 bytes, headed by the dictionary's name and the entry's headword.
std::string lookupWord(const std::string& word, bool* error);

#if CROSSINK_DESK
// pomodoro: start (with `minutes` for the focus round, else 25) / resume, pause, stop or status of Desk's timer
// (desk::sharedPomodoro); the answer ends with the timer's state.
std::string pomodoro(const std::string& action, const std::string& minutes, bool* error);
#endif

// The weather where Desk is set up (Settings > System > Desk): the cached forecast when it is under an hour old,
// else a new fetch (Wi-Fi is up while the assistant runs).
std::string weather(bool* error);

// The reader's local date and time, from its clock and the time zone in Settings (the assistant's own sense of time
// is UTC).
std::string localTime(bool* error);

// add_note with no book open (PLAN 41): appends the note to /notes/voice-notes.md with the local date and time
// (`book`: the last book read, when the talk was about it). False when the card cannot be written.
bool saveVoiceNote(const std::string& text, const std::string& book);
constexpr const char* kVoiceNotesPath = "/notes/voice-notes.md";

}  // namespace aitools

#endif  // CROSSINK_AI_VOICE
