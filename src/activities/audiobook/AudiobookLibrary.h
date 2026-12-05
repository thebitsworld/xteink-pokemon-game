#pragma once

// The audiobooks on the card (xteink-pokemon, CROSSINK_AUDIOBOOK): each folder under /audiobooks (or /Audiobooks) is
// a book, each .mp3 in it a chapter, in natural order of the file names ("2" before "10"). Their saved places live in
// one small file, /.crosspoint/audiobooks.txt (lib/Audiobook AudiobookProgress).

#if CROSSINK_AUDIOBOOK

#include <AudiobookProgress.h>

#include <cstdint>
#include <string>
#include <vector>

namespace audiobook {

struct BookEntry {
  std::string folder;  // the folder's name: the book's title
  std::string path;    // its full path
  uint16_t chapters = 0;
};

// The audiobooks folder that exists ("" when none).
std::string audiobooksRoot();
// Books with at least one .mp3, sorted by name.
std::vector<BookEntry> scanBooks();
// The chapter files of a book folder (names, sorted).
std::vector<std::string> chapterFiles(const std::string& folderPath);

std::vector<BookProgress> loadAllProgress();
bool saveAllProgress(const std::vector<BookProgress>& books);

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
