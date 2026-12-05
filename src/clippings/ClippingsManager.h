#pragma once

#include <cstddef>
#include <string>

class ClippingsManager {
 public:
  static bool saveClipping(const std::string& bookTitle, const std::string& author, const std::string& chapterTitle,
                           int pageNumber, const std::string& selectedText, size_t maxTextBytes = 2000);

  // xteink-pokemon: a note from Ask AI or the voice assistant. Appended to My Clippings.txt like a highlight and kept
  // with the EPUB's clippings (Bookmarks & Clippings, /notes/<title>.md) at `pageNumber` (1-based) of spine item
  // `spineIndex`. An empty `bookPath` writes the .txt only.
  static bool saveNote(const std::string& bookPath, const std::string& bookTitle, const std::string& author,
                       const std::string& chapterTitle, int spineIndex, int pageNumber, int pageCount,
                       const std::string& text, size_t maxTextBytes = 2000);

  static constexpr const char* CLIPPINGS_PATH = "/My Clippings.txt";
};
