#pragma once

// xteink-pokemon: highlights and notes as files people can keep (PLAN 29). Pure text work, no I/O, host-tested in
// test/reader_notes:
// - the Markdown written to /notes/<book title>.md (one file per book, rewritten when its clippings or bookmarks
//   change),
// - a reader for Kindle's "My Clippings.txt" (also what this firmware appends to), record by record, so a file of
//   any size is read line by line.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace readernotes {

// ---- Markdown ----

// "<title>.md" with the characters FAT refuses (and control characters) replaced, trimmed, at most ~80 bytes on a
// UTF-8 boundary. An empty title gives "Untitled.md".
std::string markdownFileName(std::string_view title);

// "# Title\n\n*Author*\n\n" (no author line when it is empty).
std::string markdownHeader(std::string_view title, std::string_view author);

// "## Highlights\n\n" and so on: the section headings, given the (translated) words.
std::string markdownSection(std::string_view heading);

// A saved passage may carry a note after it: "passage\n\nNote: note" (the voice assistant's add_note and Ask AI's
// "Save to notes" save that way). Splits it; a text without one leaves note empty. A text that is only
// "Note: ..." gives an empty quote.
void splitNote(std::string_view text, std::string_view& quote, std::string_view& note);

// "2026-12-05 14:03" for a Unix time shifted by the local offset; empty for 0 (no clock when it was saved).
std::string formatLocalDate(uint32_t unixTime, int utcOffsetMinutes);

struct Highlight {
  std::string_view chapter;
  int page = 0;  // 1-based page in the chapter, 0 = unknown
  uint32_t unixTime = 0;
  int utcOffsetMinutes = 0;
  std::string_view text;  // the passage, maybe with "\n\nNote: ..." (splitNote)
};
// "### Chapter - p. 12 - 2026-12-05 14:03\n\n> passage lines\n\n**Note:** note\n\n". `noteWord` is the
// translated "Note", `pageWord` the page abbreviation ("p.").
std::string markdownHighlight(const Highlight& h, std::string_view noteWord = "Note", std::string_view pageWord = "p.");

struct Bookmark {
  std::string_view chapter;
  int percent = -1;  // place in the chapter, -1 = unknown
  std::string_view snippet;
};
// "- Chapter (40%): snippet\n".
std::string markdownBookmark(const Bookmark& b);

// ---- Kindle "My Clippings.txt" ----

enum class KindleKind : uint8_t { Highlight, Note, Bookmark, Unknown };

struct KindleEntry {
  std::string title;
  std::string author;
  KindleKind kind = KindleKind::Unknown;
  int page = -1;
  int locStart = -1;
  int locEnd = -1;
  // Seconds since 1970 of the "Added on" wall time, read as if it were UTC (0 = none); subtract the reader's UTC
  // offset for a real Unix time.
  uint32_t localTime = 0;
  std::string text;
  uint32_t offset = 0;  // the caller's: where the record starts in the file (a merged pair keeps the lower)
};

// "Title (Author)" -> title, author. The last parenthesised group is the author; a line without one is all title.
// A UTF-8 byte-order mark is dropped.
void splitTitleAuthor(std::string_view line, std::string& title, std::string& author);

// "- Your Highlight on page 12 | location 100-102 | Added on Monday, December 5, 2026 2:03:04 PM" (also Kindle's
// older "Location 100-102 |", "Loc. 100", the UK day-first date, and this firmware's "..., 2026, 02:03 PM").
// Returns false when the line is not a meta line (does not start with "- ").
bool parseKindleMeta(std::string_view line, KindleEntry& entry);

// Seconds of the date in an "Added on ..." text (see KindleEntry::localTime), 0 when none is found.
uint32_t parseKindleAddedOn(std::string_view text);

// Line-by-line reader. feedLine() takes one line (without its line end; a trailing '\r' is dropped) and returns
// true when `out` holds a record that ended at this line (the "==========" separator). finish() returns a last
// record that had no separator. Records with no title are dropped.
class KindleParser {
 public:
  bool feedLine(std::string_view line, KindleEntry& out);
  bool finish(KindleEntry& out);
  // Text past this many bytes is dropped (cut on a UTF-8 boundary).
  void setMaxTextBytes(size_t bytes) { maxText = bytes; }

 private:
  enum class State : uint8_t { Title, Meta, Text };
  State state = State::Title;
  KindleEntry current;
  bool sawText = false;
  size_t maxText = 8192;
  bool take(KindleEntry& out);
};

// Kindle writes a note as its own record next to its highlight (before or after it). push() pairs a note with the
// highlight beside it (same book, the note's location inside the highlight's, or the same page when there are no
// locations) into one entry "passage\n\nNote: note"; everything else passes through. Bookmarks pass through too.
// push() returns true when `out` holds a finished entry; flush() gives the last one held back.
class KindleNoteMerger {
 public:
  bool push(KindleEntry&& entry, KindleEntry& out);
  bool flush(KindleEntry& out);

 private:
  KindleEntry held;
  bool holding = false;
};

// Folded for matching titles and authors: ASCII lower case, runs of spaces/punctuation to one space, trimmed.
std::string foldForMatch(std::string_view text);

// True when a book on the card (title/author from its metadata or file name) is the book of a clipping. Titles
// must fold equal (or the card's starts with the clipping's followed by a subtitle - ":" / " - "); when both
// sides name an author, one folded author must contain the other.
bool kindleBookMatches(std::string_view clipTitle, std::string_view clipAuthor, std::string_view bookTitle,
                       std::string_view bookAuthor);

// FNV-1a of a passage for spotting one already saved: the first `prefixBytes` bytes with '\r' dropped and the
// ends trimmed, so a copy cut shorter elsewhere (My Clippings keeps 2000 bytes, the store 4096) still matches.
uint32_t passageKey(std::string_view text, size_t prefixBytes = 1000);

}  // namespace readernotes
