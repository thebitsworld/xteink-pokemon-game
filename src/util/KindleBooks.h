#pragma once

#include <cstdint>
#include <string>

#include <MobiFile.h>

// xteink-pokemon: MOBI / AZW3 books become EPUBs on their first open (CROSSINK_MOBI, PLAN 142).
// <folder>/<name>.epub is written beside the book, then the book and every Kindle file of the same name
// (.azw3 / .azw / .mobi / .prc) move to /.converted/<their path>. An existing <name>.epub is kept: the Kindle
// files only move away. Of several Kindle files of one name, .azw3 (KF8) is converted first.
namespace kindlebooks {

enum class Status : uint8_t { Ok, Drm, Unreadable, OutOfMemory, WriteFailed };

// Where the converted originals go, at the card's root (hidden from the Library and Folders).
constexpr const char* CONVERTED_ROOT = "/.converted";

// bookPath: the Kindle book being opened. epubPath: the EPUB to open instead (set on Ok). progress: see
// mobifile::Progress (per file converted).
Status prepare(const std::string& bookPath, std::string& epubPath, uint32_t* elapsedMs = nullptr,
               mobifile::Progress progress = nullptr, void* progressContext = nullptr);

}  // namespace kindlebooks
