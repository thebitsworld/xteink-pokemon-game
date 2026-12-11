#pragma once

#include <FsHelpers.h>

#include <string>

namespace library {
enum FileType : uint8_t { FileEpub = 1, FileXtc = 2, FileTxt = 4, FileMarkdown = 8 };

inline uint8_t fileTypeFor(const std::string& name) {
  // A Kindle book (CROSSINK_MOBI) is listed with the EPUBs: opening it converts it into one.
  if (FsHelpers::checkFileExtension(name, ".epub") || FsHelpers::isKindleBook(name)) return FileEpub;
  // A CBZ comic (CROSSINK_COMIC) is read by the XTC reader.
  if (FsHelpers::checkFileExtension(name, ".xtc") || FsHelpers::checkFileExtension(name, ".xtch") ||
      FsHelpers::isComicBook(name))
    return FileXtc;
  if (FsHelpers::checkFileExtension(name, ".txt")) return FileTxt;
  if (FsHelpers::checkFileExtension(name, ".md")) return FileMarkdown;
  return 0;
}
}  // namespace library
