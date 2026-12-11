#pragma once

#include <cstdint>
#include <string>

// xteink-pokemon: MOBI / AZW3 books read through an EPUB converted into the book's own cache folder (PLAN 142,
// docs/development/cbz-mobi-proposal.md). The book keeps its .mobi path everywhere (progress, recents, stats);
// only the EPUB class opens the converted ZIP. Built on CROSSINK_MOBI firmwares (readers with PSRAM).
namespace mobiarchive {

enum class Status : uint8_t {
  Ok,
  Drm,          // encrypted: never converted
  Unreadable,   // not a MOBI book, damaged, or an unknown compression
  OutOfMemory,  // the text did not fit
  WriteFailed,  // the card refused the copy
};

// The converted copy inside a book cache folder.
std::string archivePath(const std::string& cachePath);

// Whether the copy exists and was made from this file (size, time) by this converter version.
bool upToDate(const std::string& bookPath, const std::string& cachePath);

// Converts the book into cachePath (created if missing). Writes a temporary file, then renames it.
Status convert(const std::string& bookPath, const std::string& cachePath, uint32_t* elapsedMs = nullptr);

// Title and author from the book's own header, without converting (Library listing before the first open).
bool readInfo(const std::string& bookPath, std::string& title, std::string& author);

}  // namespace mobiarchive
