#pragma once

#include <cstdint>
#include <string>

#include "Mobi.h"

// xteink-pokemon: lib/Mobi on the card's files (HalStorage). CROSSINK_MOBI builds only.
namespace mobifile {

// Title and author from the book's own header (the Library, before the book is converted).
bool readInfo(const std::string& bookPath, std::string& title, std::string& author);

// Called while converting with the share of the book file read so far, 0-99 (images come last and are copied
// whole, so it moves evenly); called again only when the percent changes.
using Progress = void (*)(void* context, uint8_t percent);

// Converts bookPath into epubPath: a temporary file, renamed when complete. Nothing is left behind on failure.
mobi::Result convert(const std::string& bookPath, const std::string& epubPath, mobi::Info* info = nullptr,
                     Progress progress = nullptr, void* progressContext = nullptr);

}  // namespace mobifile
