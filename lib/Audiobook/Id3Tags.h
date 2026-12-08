#pragma once

// The ID3v2 tag at the start of an MP3 (xteink-pokemon, audiobook player): the title (TIT2), the album (TALB), the
// artist (TPE1) and where the embedded cover picture (APIC) lies in the file. v2.2, v2.3 and v2.4; text in
// ISO-8859-1, UTF-16 (with BOM), UTF-16BE or UTF-8, returned as UTF-8. Only frame headers and the small text frames
// are read; the picture stays in the file (offset and length) so a caller can copy it out.

#include <cstdint>
#include <string>
#include <vector>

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

// Chapters inside one file (ID3v2.3/2.4 CHAP frames, the "ID3v2 Chapter Frame Addendum"): where each starts and ends
// in the file's time, and its title (the CHAP's TIT2 sub-frame; may be empty). Ordered by the top-level CTOC when the
// tag has one, else by start time. Single-file audiobooks carry these.
struct Id3Chapter {
  uint32_t startMs = 0;
  uint32_t endMs = 0;
  std::string title;
};

// Reads up to `maxChapters` CHAP frames from the tag at the start of `source`. False (and `out` empty) when the tag
// has none.
bool readId3Chapters(ByteSource& source, std::vector<Id3Chapter>& out, size_t maxChapters = 256);

// The chapter playing at `ms` (the last one starting at or before it), or -1 before the first / for an empty list.
int id3ChapterAt(const std::vector<Id3Chapter>& chapters, uint32_t ms);

// "Previous / next chapter" inside a file: the chapter to seek to from `ms` for `delta` (-1 / +1), or -1 when the step
// leaves the file (the caller moves to the file before / after). Going back more than `restartMs` into a chapter
// returns to its own start first, as the player does with files.
int id3ChapterStep(const std::vector<Id3Chapter>& chapters, uint32_t ms, int delta, uint32_t restartMs);

}  // namespace audiobook
