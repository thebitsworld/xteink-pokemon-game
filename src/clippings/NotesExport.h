#pragma once

#include <cstdint>
#include <string>

// xteink-pokemon (PLAN 29): every book's highlights, notes and bookmarks as Markdown in /notes/<book title>.md, and
// Kindle's "My Clippings.txt" read back into the saved clippings. The text work is lib/ReaderNotes (host-tested).
namespace notesexport {

constexpr const char* NOTES_DIR = "/notes";

// Rewrites the book's Markdown from what is saved for it: the live stores (CLIPPINGS / BOOKMARKS) when they hold
// this book, else the files on the card. Removes the file when the book has nothing saved. `bookType` is "epub",
// "txt" or "xtc" (only EPUBs have clippings).
bool writeForBook(const std::string& bookPath, const std::string& bookType, const std::string& title,
                  const std::string& author);

// Every book with clippings or bookmarks. `books` counts the files written.
struct ExportResult {
  int books = 0;
  int failed = 0;
};
ExportResult exportAll();

// Kindle's clippings file into the saved clippings of the matching EPUBs on the card (Library index titles and
// authors, then books already holding clippings or bookmarks), skipping passages already saved.
struct ImportResult {
  bool opened = false;
  int added = 0;
  int duplicates = 0;
  int unmatchedBooks = 0;  // titles in the file with no book on the card
  int full = 0;            // passages left out because the book holds the most clippings it can
};
ImportResult importKindle(const std::string& clippingsPath);

// The clippings file on the card's root ("/My Clippings.txt", then a Kindle's "/documents/My Clippings.txt"); empty
// when there is none.
std::string findKindleClippingsFile();

// The reader's UTC offset, in minutes (Settings > Clock).
int utcOffsetMinutes();

}  // namespace notesexport
