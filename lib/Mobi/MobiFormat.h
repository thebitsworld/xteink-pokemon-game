#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "Mobi.h"

// The container: PDB records, the PalmDOC / MOBI / EXTH headers, text decompression and the INDX tables.
namespace mobi {
namespace format {

constexpr uint32_t NONE = 0xFFFFFFFFu;

using Bytes = std::vector<uint8_t>;

class Book {
 public:
  explicit Book(Source& source) : source_(source) {}
  // The record table; false when the file is not a MOBI book (see `result`).
  bool open();
  Result result() const { return result_; }
  size_t recordCount() const { return offsets_.empty() ? 0 : offsets_.size() - 1; }
  size_t recordSize(size_t index) const;
  bool record(size_t index, Bytes& out);
  bool recordHead(size_t index, uint8_t* out, size_t length);
  bool copyRecord(size_t index, Sink& sink);

 private:
  Source& source_;
  std::vector<uint32_t> offsets_;  // recordCount + 1 (the file size last)
  Result result_ = Result::Ok;
};

struct Header {
  size_t base = 0;  // record 0 of this part (the KF8 part of a combined file starts later)
  uint16_t compression = 0;
  uint32_t textLength = 0;
  uint16_t textRecords = 0;
  uint16_t encryption = 0;
  uint32_t length = 0;
  uint32_t encoding = 0;
  uint32_t version = 0;
  uint32_t firstNonBook = NONE;
  uint32_t firstImage = NONE;
  uint32_t huffRecord = NONE;
  uint32_t huffCount = 0;
  uint16_t extraFlags = 0;
  uint32_t ncx = NONE;
  uint32_t fdst = NONE;
  uint32_t frag = NONE;
  uint32_t skel = NONE;
  bool kf8 = false;
  std::string fullName;
  std::map<uint32_t, std::vector<Bytes>> exth;

  bool utf8() const { return encoding == 65001; }
  bool exthInt(uint32_t type, uint32_t& value) const;
  std::string exthString(uint32_t type) const;  // UTF-8
};

bool readHeader(Book& book, size_t base, Header& out, Result& result);

// Bytes of trailing entries at the end of a text record.
size_t trailingSize(const uint8_t* record, size_t size, uint16_t flags);
// PalmDOC (LZ77) into `out` (appended). False on a bad back reference.
bool palmdoc(const uint8_t* data, size_t size, Bytes& out);

// HUFF/CDIC decompression.
class Huffcdic {
 public:
  bool load(Book& book, const Header& header);
  bool unpack(const uint8_t* data, size_t size, Bytes& out, int depth = 0);

 private:
  uint32_t dict1_[256] = {};
  uint32_t minCode_[33] = {};
  uint32_t maxCode_[33] = {};
  struct Phrase {
    Bytes bytes;
    bool flat = false;
  };
  std::vector<Phrase> dictionary_;
};

// The book's text (all text records decompressed), at most `maxBytes`.
Result bookText(Book& book, const Header& header, size_t maxBytes, Bytes& out);

// Forward variable-width integer (INDX values); 0 bytes used = out of data.
uint32_t decint(const uint8_t* data, size_t size, size_t& used);

struct IndexEntry {
  std::string label;
  std::map<uint8_t, std::vector<uint32_t>> tags;
};
struct Index {
  std::vector<IndexEntry> entries;
  std::map<uint32_t, std::string> cncx;  // strings by offset
};
bool readIndex(Book& book, size_t record, bool utf8, Index& out);

// cp1252 -> UTF-8.
std::string toUtf8(const uint8_t* data, size_t size, bool utf8);

}  // namespace format
}  // namespace mobi
