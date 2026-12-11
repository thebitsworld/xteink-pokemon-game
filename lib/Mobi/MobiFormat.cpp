#include "MobiFormat.h"

#include <algorithm>
#include <cstring>

namespace mobi {
namespace format {
namespace {

uint16_t be16(const uint8_t* p) { return static_cast<uint16_t>(p[0] << 8 | p[1]); }
uint32_t be32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) << 24 | static_cast<uint32_t>(p[1]) << 16 | static_cast<uint32_t>(p[2]) << 8 |
         p[3];
}
uint32_t be32at(const Bytes& b, size_t off) { return off + 4 <= b.size() ? be32(b.data() + off) : NONE; }
uint16_t be16at(const Bytes& b, size_t off) { return off + 2 <= b.size() ? be16(b.data() + off) : 0; }

void appendUtf8(std::string& out, uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | cp >> 6);
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xE0 | cp >> 12);
    out += static_cast<char>(0x80 | (cp >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

// Windows-1252's 0x80-0x9F (0 = unused: U+FFFD).
constexpr uint16_t CP1252[32] = {0x20AC, 0,      0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
                                 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0,      0x017D, 0,
                                 0,      0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
                                 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0,      0x017E, 0x0178};

}  // namespace

// --- PDB ---

bool Book::open() {
  uint8_t head[78];
  const size_t size = source_.size();
  if (size < sizeof(head) || !source_.read(0, head, sizeof(head))) {
    result_ = Result::NotMobi;
    return false;
  }
  if (std::memcmp(head + 60, "BOOKMOBI", 8) != 0 && std::memcmp(head + 60, "TEXtREAd", 8) != 0) {
    result_ = Result::NotMobi;
    return false;
  }
  const uint16_t count = be16(head + 76);
  if (count == 0 || 78u + 8u * count > size) {
    result_ = Result::Corrupt;
    return false;
  }
  Bytes table(8u * count);
  if (!source_.read(78, table.data(), table.size())) {
    result_ = Result::Corrupt;
    return false;
  }
  offsets_.resize(count + 1u);
  for (uint16_t i = 0; i < count; ++i) offsets_[i] = be32(table.data() + 8u * i);
  offsets_[count] = static_cast<uint32_t>(size);
  for (uint16_t i = 0; i < count; ++i) {
    if (offsets_[i] > offsets_[i + 1u] || offsets_[i] > size) {
      result_ = Result::Corrupt;
      return false;
    }
  }
  return true;
}

size_t Book::recordSize(const size_t index) const {
  return index + 1 < offsets_.size() ? offsets_[index + 1] - offsets_[index] : 0;
}

bool Book::record(const size_t index, Bytes& out) {
  if (index + 1 >= offsets_.size()) return false;
  out.resize(recordSize(index));
  return out.empty() || source_.read(offsets_[index], out.data(), out.size());
}

bool Book::recordHead(const size_t index, uint8_t* out, const size_t length) {
  if (index + 1 >= offsets_.size() || recordSize(index) < length) return false;
  return source_.read(offsets_[index], out, length);
}

bool Book::copyRecord(const size_t index, Sink& sink) {
  if (index + 1 >= offsets_.size()) return false;
  uint8_t buffer[2048];
  size_t at = offsets_[index];
  size_t left = recordSize(index);
  while (left > 0) {
    const size_t n = std::min(left, sizeof(buffer));
    if (!source_.read(at, buffer, n) || !sink.write(buffer, n)) return false;
    at += n;
    left -= n;
  }
  return true;
}

// --- headers ---

bool Header::exthInt(const uint32_t type, uint32_t& value) const {
  const auto it = exth.find(type);
  if (it == exth.end() || it->second.empty() || it->second[0].size() < 4) return false;
  value = be32(it->second[0].data());
  return true;
}

std::string Header::exthString(const uint32_t type) const {
  const auto it = exth.find(type);
  if (it == exth.end() || it->second.empty()) return {};
  return toUtf8(it->second[0].data(), it->second[0].size(), utf8());
}

bool readHeader(Book& book, const size_t base, Header& h, Result& result) {
  Bytes r0;
  if (!book.record(base, r0) || r0.size() < 0x84 || std::memcmp(r0.data() + 16, "MOBI", 4) != 0) {
    result = Result::Corrupt;
    return false;
  }
  h = Header{};
  h.base = base;
  h.compression = be16at(r0, 0);
  h.textLength = be32at(r0, 4);
  h.textRecords = be16at(r0, 8);
  h.encryption = be16at(r0, 12);
  h.length = be32at(r0, 20);
  h.encoding = be32at(r0, 28);
  h.version = be32at(r0, 0x24);
  h.firstNonBook = be32at(r0, 0x50);
  const uint32_t nameOffset = be32at(r0, 0x54);
  const uint32_t nameLength = be32at(r0, 0x58);
  if (nameOffset != NONE && nameLength != NONE && nameOffset < r0.size() && nameLength <= r0.size() - nameOffset) {
    h.fullName = toUtf8(r0.data() + nameOffset, nameLength, h.encoding == 65001);
  }
  h.firstImage = be32at(r0, 0x6C);
  h.huffRecord = be32at(r0, 0x70);
  h.huffCount = be32at(r0, 0x74);
  const uint32_t exthFlags = be32at(r0, 0x80);
  if (h.length >= 0xE4) h.extraFlags = be16at(r0, 0xF2);
  if (h.length >= 0xE8) h.ncx = be32at(r0, 0xF4);
  h.kf8 = h.version >= 8;
  if (h.kf8) {
    h.fdst = be32at(r0, 0xC0);
    h.frag = be32at(r0, 0xF8);
    h.skel = be32at(r0, 0xFC);
  }
  if (exthFlags != NONE && (exthFlags & 0x40) != 0) {
    size_t e = 16u + h.length;
    if (e + 12 <= r0.size() && std::memcmp(r0.data() + e, "EXTH", 4) == 0) {
      const uint32_t count = be32at(r0, e + 8);
      size_t p = e + 12;
      for (uint32_t i = 0; i < count && p + 8 <= r0.size(); ++i) {
        const uint32_t type = be32at(r0, p);
        const uint32_t len = be32at(r0, p + 4);
        if (len < 8 || len > r0.size() - p) break;
        h.exth[type].emplace_back(r0.begin() + static_cast<long>(p + 8), r0.begin() + static_cast<long>(p + len));
        p += len;
      }
    }
  }
  return true;
}

// --- text ---

size_t trailingSize(const uint8_t* rec, const size_t size, const uint16_t flags) {
  size_t end = size;
  for (uint16_t f = flags >> 1; f != 0; f >>= 1) {
    if ((f & 1) == 0) continue;
    // A backward variable-width integer: the entry's own size.
    uint32_t value = 0;
    int shift = 0;
    size_t pos = end;
    while (pos > 0) {
      const uint8_t b = rec[--pos];
      value |= static_cast<uint32_t>(b & 0x7F) << shift;
      shift += 7;
      if ((b & 0x80) != 0 || shift >= 28) break;
    }
    if (value > end) return 0;
    end -= value;
  }
  if ((flags & 1) != 0 && end > 0) {
    const size_t multibyte = (rec[end - 1] & 3u) + 1u;
    end = multibyte > end ? 0 : end - multibyte;
  }
  return end;
}

bool palmdoc(const uint8_t* data, const size_t size, Bytes& out) {
  const size_t start = out.size();
  size_t i = 0;
  while (i < size) {
    const uint8_t c = data[i++];
    if (c == 0 || (c >= 9 && c <= 0x7F)) {
      out.push_back(c);
    } else if (c <= 8) {
      if (c > size - i) return false;
      out.insert(out.end(), data + i, data + i + c);
      i += c;
    } else if (c >= 0xC0) {
      out.push_back(' ');
      out.push_back(static_cast<uint8_t>(c ^ 0x80));
    } else {
      if (i >= size) return false;
      const uint16_t pair = static_cast<uint16_t>(c << 8 | data[i++]);
      const size_t distance = pair >> 3 & 0x7FF;
      const size_t length = (pair & 7u) + 3u;
      if (distance == 0 || distance > out.size() - start) return false;
      for (size_t k = 0; k < length; ++k) out.push_back(out[out.size() - distance]);
    }
  }
  return true;
}

bool Huffcdic::load(Book& book, const Header& h) {
  if (h.huffRecord == NONE || h.huffCount < 2) return false;
  const size_t base = (h.kf8 && h.base != 0 ? h.base : 0) + h.huffRecord;
  Bytes huff;
  if (!book.record(base, huff) || huff.size() < 24 || std::memcmp(huff.data(), "HUFF", 4) != 0) return false;
  const uint32_t off1 = be32at(huff, 8);
  const uint32_t off2 = be32at(huff, 12);
  if (off1 == NONE || off2 == NONE || off1 + 256u * 4u > huff.size() || off2 + 64u * 4u > huff.size()) return false;
  for (int i = 0; i < 256; ++i) dict1_[i] = be32at(huff, off1 + 4u * i);
  minCode_[0] = maxCode_[0] = 0;
  for (int len = 1; len <= 32; ++len) {
    const uint64_t lo = be32at(huff, off2 + 8u * (len - 1));
    const uint64_t hi = be32at(huff, off2 + 8u * (len - 1) + 4u);
    minCode_[len] = static_cast<uint32_t>(lo << (32 - len));
    maxCode_[len] = static_cast<uint32_t>(((hi + 1) << (32 - len)) - 1);
  }
  dictionary_.clear();
  for (uint32_t k = 1; k < h.huffCount; ++k) {
    Bytes cdic;
    if (!book.record(base + k, cdic) || cdic.size() < 16 || std::memcmp(cdic.data(), "CDIC", 4) != 0) return false;
    const uint32_t phrases = be32at(cdic, 8);
    const uint32_t bits = be32at(cdic, 12);
    if (bits > 16 || phrases < dictionary_.size()) return false;
    const size_t n = std::min<size_t>(size_t{1} << bits, phrases - dictionary_.size());
    for (size_t j = 0; j < n; ++j) {
      const size_t off = be16at(cdic, 16 + 2 * j);
      if (16 + off + 2 > cdic.size()) return false;
      const uint16_t blen = be16at(cdic, 16 + off);
      const size_t len = blen & 0x7FFFu;
      if (18 + off + len > cdic.size()) return false;
      Phrase phrase;
      phrase.bytes.assign(cdic.begin() + static_cast<long>(18 + off), cdic.begin() + static_cast<long>(18 + off + len));
      phrase.flat = (blen & 0x8000u) != 0;
      dictionary_.push_back(std::move(phrase));
    }
  }
  return !dictionary_.empty();
}

bool Huffcdic::unpack(const uint8_t* data, const size_t size, Bytes& out, const int depth) {
  if (depth > 32) return false;
  Bytes padded(data, data + size);
  padded.resize(size + 8, 0);
  int64_t bitsLeft = static_cast<int64_t>(size) * 8;
  size_t pos = 0;
  const auto load64 = [&](size_t at) {
    uint64_t x = 0;
    for (int k = 0; k < 8; ++k) x = x << 8 | (at + k < padded.size() ? padded[at + k] : 0);
    return x;
  };
  uint64_t x = load64(0);
  int n = 32;
  while (true) {
    if (n <= 0) {
      pos += 4;
      x = load64(pos);
      n += 32;
    }
    const uint32_t code = static_cast<uint32_t>(x >> n);
    const uint32_t v = dict1_[code >> 24];
    uint32_t codeLen = v & 0x1F;
    if (codeLen == 0) return false;
    uint64_t maxCode = (((static_cast<uint64_t>(v >> 8)) + 1) << (32 - codeLen)) - 1;
    if ((v & 0x80) == 0) {
      while (codeLen < 32 && code < minCode_[codeLen]) ++codeLen;
      maxCode = maxCode_[codeLen];
    }
    n -= static_cast<int>(codeLen);
    bitsLeft -= codeLen;
    if (bitsLeft < 0) break;
    const uint64_t r = (maxCode - code) >> (32 - codeLen);
    if (r >= dictionary_.size()) return false;
    Phrase& phrase = dictionary_[r];
    if (!phrase.flat) {
      Bytes unpacked;
      if (!unpack(phrase.bytes.data(), phrase.bytes.size(), unpacked, depth + 1)) return false;
      phrase.bytes = std::move(unpacked);
      phrase.flat = true;
    }
    out.insert(out.end(), phrase.bytes.begin(), phrase.bytes.end());
  }
  return true;
}

Result bookText(Book& book, const Header& h, const size_t maxBytes, Bytes& out) {
  if (h.encryption != 0) return Result::Drm;
  Huffcdic huff;
  if (h.compression == 17480) {
    if (!huff.load(book, h)) return Result::Corrupt;
  } else if (h.compression != 1 && h.compression != 2) {
    return Result::UnsupportedCompression;
  }
  if (h.textLength > maxBytes) return Result::TooLarge;
  out.clear();
  out.reserve(h.textLength);
  Bytes rec;
  for (size_t i = 1; i <= h.textRecords; ++i) {
    if (!book.record(h.base + i, rec)) return Result::Corrupt;
    const size_t size = trailingSize(rec.data(), rec.size(), h.extraFlags);
    bool ok = true;
    if (h.compression == 1) {
      out.insert(out.end(), rec.begin(), rec.begin() + static_cast<long>(size));
    } else if (h.compression == 2) {
      ok = palmdoc(rec.data(), size, out);
    } else {
      ok = huff.unpack(rec.data(), size, out);
    }
    if (!ok) return Result::Corrupt;
    if (out.size() > maxBytes + 4096) return Result::TooLarge;
  }
  if (out.size() > h.textLength) out.resize(h.textLength);
  return Result::Ok;
}

// --- INDX ---

uint32_t decint(const uint8_t* data, const size_t size, size_t& used) {
  uint32_t value = 0;
  used = 0;
  while (used < size && used < 5) {
    const uint8_t c = data[used++];
    value = value << 7 | (c & 0x7Fu);
    if ((c & 0x80) != 0) return value;
  }
  used = 0;
  return 0;
}

namespace {
struct IndxHeader {
  uint32_t start = 0;
  uint32_t count = 0;
  uint32_t ncncx = 0;
  uint32_t tagx = 0;
};
bool indxHeader(const Bytes& rec, IndxHeader& h) {
  if (rec.size() < 4 + 45 * 4 || std::memcmp(rec.data(), "INDX", 4) != 0) return false;
  h.start = be32at(rec, 4 + 4 * 4);
  h.count = be32at(rec, 4 + 5 * 4);
  h.ncncx = be32at(rec, 4 + 12 * 4);
  h.tagx = be32at(rec, 4 + 44 * 4);
  return true;
}
}  // namespace

bool readIndex(Book& book, const size_t record, const bool utf8, Index& out) {
  out = Index{};
  Bytes rec;
  IndxHeader h;
  if (!book.record(record, rec) || !indxHeader(rec, h)) return false;
  for (uint32_t k = 0; k < h.ncncx; ++k) {
    Bytes raw;
    if (!book.record(record + h.count + 1 + k, raw)) return false;
    size_t pos = 0;
    while (pos < raw.size()) {
      size_t used = 0;
      const uint32_t len = decint(raw.data() + pos, raw.size() - pos, used);
      if (used == 0) break;
      if (len > 0 && pos + used + len <= raw.size()) {
        out.cncx[static_cast<uint32_t>(pos + k * 0x10000u)] = toUtf8(raw.data() + pos + used, len, utf8);
      }
      pos += used + len;
    }
  }
  const size_t t = h.tagx;
  if (t + 12 > rec.size() || std::memcmp(rec.data() + t, "TAGX", 4) != 0) return false;
  const uint32_t first = be32at(rec, t + 4);
  const uint32_t controlCount = be32at(rec, t + 8);
  if (first > rec.size() - t || controlCount == 0 || controlCount > 8) return false;
  struct Tag {
    uint8_t tag, values, mask, eof;
  };
  std::vector<Tag> tags;
  for (size_t i = 12; i + 4 <= first; i += 4) {
    tags.push_back({rec[t + i], rec[t + i + 1], rec[t + i + 2], rec[t + i + 3]});
  }
  for (uint32_t r = 1; r <= h.count; ++r) {
    Bytes data;
    IndxHeader hh;
    if (!book.record(record + r, data) || !indxHeader(data, hh)) return false;
    const size_t idxt = hh.start;
    if (idxt + 4 + 2 * hh.count > data.size()) return false;
    std::vector<size_t> positions;
    for (uint32_t j = 0; j < hh.count; ++j) positions.push_back(be16at(data, idxt + 4 + 2 * j));
    positions.push_back(idxt);
    for (uint32_t j = 0; j < hh.count; ++j) {
      const size_t a = positions[j];
      const size_t b = positions[j + 1];
      if (a >= b || b > data.size()) return false;
      const uint8_t* e = data.data() + a;
      const size_t size = b - a;
      const size_t labelLength = e[0];
      if (1 + labelLength + controlCount > size) return false;
      IndexEntry entry;
      entry.label = toUtf8(e + 1, labelLength, utf8);
      size_t p = 1 + labelLength;
      std::vector<uint8_t> control(e + p, e + p + controlCount);
      p += controlCount;
      struct Pending {
        uint8_t tag;
        uint32_t count;  // values * per entry, or 0 when `bytes` is set
        uint32_t bytes;
        uint8_t perEntry;
      };
      std::vector<Pending> pending;
      size_t ci = 0;
      for (const Tag& tag : tags) {
        if (tag.eof == 1) {
          ++ci;
          continue;
        }
        if (ci >= control.size()) break;
        uint32_t value = control[ci] & tag.mask;
        if (value == 0) continue;
        if (value == tag.mask) {
          if (__builtin_popcount(tag.mask) > 1) {
            size_t used = 0;
            const uint32_t bytes = decint(e + p, size - p, used);
            if (used == 0) return false;
            p += used;
            pending.push_back({tag.tag, 0, bytes, tag.values});
          } else {
            pending.push_back({tag.tag, 1, 0, tag.values});
          }
        } else {
          uint8_t mask = tag.mask;
          while ((mask & 1) == 0) {
            mask >>= 1;
            value >>= 1;
          }
          pending.push_back({tag.tag, value, 0, tag.values});
        }
      }
      for (const Pending& pt : pending) {
        std::vector<uint32_t>& values = entry.tags[pt.tag];
        if (pt.count != 0) {
          for (uint32_t k = 0; k < pt.count * pt.perEntry; ++k) {
            size_t used = 0;
            const uint32_t v = decint(e + p, size - p, used);
            if (used == 0) return false;
            p += used;
            values.push_back(v);
          }
        } else {
          size_t consumed = 0;
          while (consumed < pt.bytes) {
            size_t used = 0;
            const uint32_t v = decint(e + p, size - p, used);
            if (used == 0) return false;
            p += used;
            consumed += used;
            values.push_back(v);
          }
        }
      }
      out.entries.push_back(std::move(entry));
    }
  }
  return true;
}

std::string toUtf8(const uint8_t* data, const size_t size, const bool utf8) {
  if (utf8) return std::string(reinterpret_cast<const char*>(data), size);
  std::string out;
  out.reserve(size + size / 8);
  for (size_t i = 0; i < size; ++i) {
    const uint8_t c = data[i];
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (c < 0xA0) {
      appendUtf8(out, CP1252[c - 0x80] != 0 ? CP1252[c - 0x80] : 0xFFFD);
    } else {
      appendUtf8(out, c);
    }
  }
  return out;
}

}  // namespace format
}  // namespace mobi
