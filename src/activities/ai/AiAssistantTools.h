#pragma once

#if CROSSINK_AI_VOICE

#include <string>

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

// Up to 40 titles from the library index, those containing `query` (any case) when it is not empty.
std::string listBooks(const std::string& query);

// The library book whose title best contains `title` (any case); false when none does.
bool findBook(const std::string& title, std::string* path, std::string* shownTitle);

// The weather where Desk is set up (Settings > System > Desk): the cached forecast when it is under an hour old,
// else a new fetch (Wi-Fi is up while the assistant runs).
std::string weather(bool* error);

// The reader's local date and time, from its clock and the time zone in Settings (the assistant's own sense of time
// is UTC).
std::string localTime(bool* error);

}  // namespace aitools

#endif  // CROSSINK_AI_VOICE
