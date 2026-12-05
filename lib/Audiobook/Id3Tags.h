#pragma once

// The ID3v2 tag at the start of an MP3 (xteink-pokemon, audiobook player): the title (TIT2), the album (TALB), the
// artist (TPE1) and where the embedded cover picture (APIC) lies in the file. v2.2, v2.3 and v2.4; text in
// ISO-8859-1, UTF-16 (with BOM), UTF-16BE or UTF-8, returned as UTF-8. Only frame headers and the small text frames
// are read; the picture stays in the file (offset and length) so a caller can copy it out.

#include <cstdint>
#include <string>

#include "AudioByteSource.h"

namespace audiobook {

struct Id3Picture {
  uint64_t offset = 0;  // the image bytes in the file
  uint32_t length = 0;  // 0 = no picture
  bool png = false;     // else JPEG
};

struct Id3Info {
  bool found = false;  // an ID3v2 tag is there
  std::string title;   // TIT2 / TT2
  std::string album;   // TALB / TAL
  std::string artist;  // TPE1 / TP1
  Id3Picture picture;  // APIC / PIC: the front cover if marked so, else the first
};

// Reads the tag at the start of `source`. False when there is none (or it is damaged before any frame).
bool readId3(ByteSource& source, Id3Info& out);

// Text frame body (encoding byte first) to UTF-8: the first value, trimmed. Exposed for tests.
std::string id3Text(const uint8_t* body, size_t length);

}  // namespace audiobook
