#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

// xteink-pokemon: MOBI (KF7) and AZW3 (KF8) books without DRM, turned into an EPUB 2 the EPUB reader opens.
// Plain C++ (host-tested); the reader wraps its SD files in Source / Sink. Reference: scripts/dev/mobi2epub.py.
namespace mobi {

// The book file: random reads.
class Source {
 public:
  virtual ~Source() = default;
  virtual size_t size() const = 0;
  virtual bool read(size_t offset, uint8_t* out, size_t length) = 0;
};

// The EPUB being written: bytes in order.
class Sink {
 public:
  virtual ~Sink() = default;
  virtual bool write(const uint8_t* data, size_t length) = 0;
};

enum class Result : uint8_t {
  Ok,
  NotMobi,                 // not a MOBI / AZW / PRC book
  Drm,                     // encrypted: never converted
  UnsupportedCompression,  // not none / PalmDOC / HUFF-CDIC
  Corrupt,                 // a header, a record or a table out of bounds
  TooLarge,                // the text would not fit the limit
  OutOfMemory,
  WriteFailed,
};

const char* resultName(Result result);

struct Info {
  std::string title;
  std::string author;
  std::string language;
  bool kf8 = false;
  size_t parts = 0;
  size_t images = 0;
  size_t tocEntries = 0;
};

// Reads the book's title and author only (Library listing), without converting.
Result readInfo(Source& source, Info& info);

// The whole conversion. `maxTextBytes` bounds the decompressed text (a novel is 1-3 MB).
Result convertToEpub(Source& source, Sink& sink, Info* info = nullptr, size_t maxTextBytes = 12u * 1024u * 1024u);

// Whether a file name ends in .mobi, .azw3, .azw or .prc (case-insensitive).
bool hasMobiExtension(const char* path);

}  // namespace mobi
