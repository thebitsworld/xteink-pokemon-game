#pragma once

#include <cstddef>
#include <string>

class ClippingsManager {
 public:
  static bool saveClipping(const std::string& bookTitle, const std::string& author, const std::string& chapterTitle,
                           int pageNumber, const std::string& selectedText, size_t maxTextBytes = 2000);

  static constexpr const char* CLIPPINGS_PATH = "/My Clippings.txt";
};
