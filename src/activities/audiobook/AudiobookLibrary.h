#pragma once

// The audiobooks on the card (xteink-pokemon, CROSSINK_AUDIOBOOK): each folder under /audiobooks (or /Audiobooks) is
// a book, each .mp3 in it a chapter, in natural order of the file names ("2" before "10"). Their saved places live in
// one small file, /.crosspoint/audiobooks.txt (lib/Audiobook AudiobookProgress).
//
// Names and covers come from the MP3s' ID3 tags when they have them: the album (TALB) and artist (TPE1) of the first
// chapter name the book, each chapter's title (TIT2) names the chapter, and the embedded picture (APIC) is the cover,
// else cover.jpg / folder.jpg / cover.png in the folder. What was read is cached per book under
// /.crosspoint/audiobooks/<hash>/: meta.txt (title, author) and the covers as small 1-bit BMPs, made once per size.

#if CROSSINK_AUDIOBOOK

#include <AudiobookProgress.h>

#include <cstdint>
#include <string>
#include <vector>

class GfxRenderer;

namespace audiobook {

struct BookEntry {
  std::string folder;     // the folder's name
  std::string path;       // its full path
  std::string firstFile;  // the first chapter's file name
  uint16_t chapters = 0;
};

struct BookMeta {
  std::string title;   // the album tag, else the folder's name
  std::string author;  // the artist tag, "" when none
};

// The audiobooks folder that exists ("" when none).
std::string audiobooksRoot();
// Books with at least one .mp3, sorted by name.
std::vector<BookEntry> scanBooks();
// The chapter files of a book folder (names, sorted).
std::vector<std::string> chapterFiles(const std::string& folderPath);

std::vector<BookProgress> loadAllProgress();
bool saveAllProgress(const std::vector<BookProgress>& books);

// The cached title and author, false when the book's tags were not read yet (no card access beyond one small file).
bool cachedMeta(const std::string& folderPath, BookMeta& out);
// Reads the first chapter's tags (fallback: the folder's name) and caches them. Reads the card.
BookMeta readMeta(const std::string& folderPath, const std::string& folder, const std::string& firstChapterPath);
// A chapter's title tag, or its file name without ".mp3".
std::string chapterTitleFromFile(const std::string& path, const std::string& fileName);

// The cached cover of the given size: true with its path when made; false when there is none (or not made yet and
// `make` is false). Making decodes the picture once (JPEG/PNG) - about a second; a book without any cover is
// remembered so it is not looked for again.
bool coverThumb(const std::string& folderPath, const std::string& firstChapterPath, int width, int height, bool make,
                std::string& thumbPath);
// Draws a cover made by coverThumb() into the box with a frame. False when it cannot be read.
bool drawCoverThumb(const GfxRenderer& renderer, const std::string& thumbPath, int x, int y, int width, int height);

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
