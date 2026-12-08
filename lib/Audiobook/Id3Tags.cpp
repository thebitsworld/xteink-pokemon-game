#include "Id3Tags.h"

#include <algorithm>
#include <cstring>

namespace audiobook {
namespace {

constexpr size_t MAX_TEXT_BYTES = 512;
constexpr size_t MAX_PICTURE_HEADER = 320;
constexpr int MAX_FRAMES = 256;

uint32_t syncsafe(const uint8_t* p) {
  return static_cast<uint32_t>(p[0] & 0x7F) << 21 | static_cast<uint32_t>(p[1] & 0x7F) << 14 |
         static_cast<uint32_t>(p[2] & 0x7F) << 7 | (p[3] & 0x7F);
}

void appendUtf8(std::string& out, const uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

std::string trim(const std::string& s) {
  size_t a = 0, b = s.size();
  while (a < b && static_cast<unsigned char>(s[a]) <= ' ') ++a;
  while (b > a && static_cast<unsigned char>(s[b - 1]) <= ' ') --b;
  return s.substr(a, b - a);
}

// Bytes taken by a NUL-terminated string in `encoding` starting at p (terminator included); `length` if none.
size_t terminatedLength(const uint8_t* p, const size_t length, const uint8_t encoding) {
  if (encoding == 1 || encoding == 2) {
    for (size_t i = 0; i + 1 < length; i += 2) {
      if (p[i] == 0 && p[i + 1] == 0) return i + 2;
    }
    return length;
  }
  for (size_t i = 0; i < length; ++i) {
    if (p[i] == 0) return i + 1;
  }
  return length;
}

}  // namespace

std::string id3Text(const uint8_t* body, const size_t length) {
  if (length < 1) return {};
  const uint8_t encoding = body[0];
  const uint8_t* p = body + 1;
  size_t n = length - 1;
  std::string out;
  if (encoding == 1 || encoding == 2) {
    bool bigEndian = encoding == 2;
    if (encoding == 1 && n >= 2) {
      if (p[0] == 0xFF && p[1] == 0xFE) {
        bigEndian = false;
        p += 2;
        n -= 2;
      } else if (p[0] == 0xFE && p[1] == 0xFF) {
        bigEndian = true;
        p += 2;
        n -= 2;
      }
    }
    for (size_t i = 0; i + 1 < n; i += 2) {
      uint32_t unit = bigEndian ? (p[i] << 8 | p[i + 1]) : (p[i + 1] << 8 | p[i]);
      if (unit == 0) break;
      if (unit >= 0xD800 && unit < 0xDC00 && i + 3 < n) {
        const uint32_t low = bigEndian ? (p[i + 2] << 8 | p[i + 3]) : (p[i + 3] << 8 | p[i + 2]);
        if (low >= 0xDC00 && low < 0xE000) {
          unit = 0x10000 + ((unit - 0xD800) << 10) + (low - 0xDC00);
          i += 2;
        }
      }
      appendUtf8(out, unit);
    }
  } else if (encoding == 3) {
    for (size_t i = 0; i < n && p[i] != 0; ++i) out += static_cast<char>(p[i]);
  } else {
    for (size_t i = 0; i < n && p[i] != 0; ++i) appendUtf8(out, p[i]);  // ISO-8859-1
  }
  return trim(out);
}

bool readId3(ByteSource& source, Id3Info& out) {
  out = Id3Info{};
  uint8_t header[10];
  if (!readExact(source, 0, header, sizeof(header)) || std::memcmp(header, "ID3", 3) != 0) return false;
  const uint8_t version = header[3];
  if (version < 2 || version > 4) return false;
  const uint8_t flags = header[5];
  const bool unsynchronised = (flags & 0x80) != 0;  // tag-wide: picture offsets would be wrong
  const uint64_t end = 10 + static_cast<uint64_t>(syncsafe(header + 6));
  out.found = true;

  uint64_t pos = 10;
  if (version >= 3 && (flags & 0x40)) {
    uint8_t ext[4];
    if (!readExact(source, pos, ext, 4)) return true;
    pos += version == 4 ? syncsafe(ext) : 4 + be32(ext);
  }

  const size_t headerSize = version == 2 ? 6 : 10;
  bool frontCover = false;
  for (int frames = 0; frames < MAX_FRAMES && pos + headerSize <= end; ++frames) {
    uint8_t fh[10];
    if (!readExact(source, pos, fh, headerSize)) break;
    if (fh[0] == 0) break;  // padding
    char id[5] = {};
    uint32_t size = 0;
    uint8_t formatFlags = 0;
    if (version == 2) {
      std::memcpy(id, fh, 3);
      size = static_cast<uint32_t>(fh[3]) << 16 | static_cast<uint32_t>(fh[4]) << 8 | fh[5];
    } else {
      std::memcpy(id, fh, 4);
      size = version == 4 ? syncsafe(fh + 4) : be32(fh + 4);
      formatFlags = fh[9];
    }
    uint64_t body = pos + headerSize;
    const uint64_t next = body + size;
    if (size == 0 || next > end) break;
    pos = next;

    uint32_t length = size;
    bool skip = false;
    if (version == 4) {
      if (formatFlags & 0x0C) skip = true;  // compressed or encrypted
      if (formatFlags & 0x02) skip = true;  // unsynchronised frame
      if (formatFlags & 0x01) {              // data length indicator
        body += 4;
        length = length > 4 ? length - 4 : 0;
      }
    } else if (version == 3) {
      if (formatFlags & 0xC0) skip = true;  // compressed or encrypted
      if (formatFlags & 0x20) {             // grouping identity
        body += 1;
        length = length > 1 ? length - 1 : 0;
      }
    }
    if (skip || length == 0) continue;

    std::string* text = nullptr;
    if (!std::strcmp(id, "TIT2") || !std::strcmp(id, "TT2")) text = &out.title;
    if (!std::strcmp(id, "TALB") || !std::strcmp(id, "TAL")) text = &out.album;
    if (!std::strcmp(id, "TPE1") || !std::strcmp(id, "TP1")) text = &out.artist;
    if (text) {
      if (!text->empty()) continue;
      uint8_t buffer[MAX_TEXT_BYTES];
      const size_t n = length < MAX_TEXT_BYTES ? length : MAX_TEXT_BYTES;
      if (readExact(source, body, buffer, n)) *text = id3Text(buffer, n);
      continue;
    }

    const bool apic = !std::strcmp(id, "APIC");
    const bool pic = !std::strcmp(id, "PIC");
    if ((apic || pic) && !unsynchronised && !frontCover) {
      uint8_t buffer[MAX_PICTURE_HEADER];
      const size_t n = length < MAX_PICTURE_HEADER ? length : MAX_PICTURE_HEADER;
      if (!readExact(source, body, buffer, n) || n < 4) continue;
      const uint8_t encoding = buffer[0];
      size_t at = 1;
      bool png = false;
      if (apic) {
        const size_t mime = terminatedLength(buffer + at, n - at, 0);
        std::string type(reinterpret_cast<const char*>(buffer + at), mime > 0 ? mime - 1 : 0);
        for (auto& c : type) c = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
        png = type.find("png") != std::string::npos;
        at += mime;
      } else {
        png = (buffer[at] == 'P' || buffer[at] == 'p');
        at += 3;
      }
      if (at >= n) continue;
      const uint8_t pictureType = buffer[at++];
      at += terminatedLength(buffer + at, n - at, encoding);
      if (at >= n || at >= length) continue;
      const bool isFront = pictureType == 3;
      if (out.picture.length == 0 || isFront) {
        out.picture.offset = body + at;
        out.picture.length = length - static_cast<uint32_t>(at);
        out.picture.png = png;
        frontCover = isFront;
      }
    }
  }
  return true;
}

}  // namespace audiobook

namespace audiobook {
namespace {

constexpr size_t MAX_CHAP_BYTES = 1024;  // the CHAP's fixed part and its first sub-frames (a TIT2 comes first)
constexpr size_t MAX_CTOC_BYTES = 4096;

struct ChapterEntry {
  std::string element;
  Id3Chapter chapter;
};

// The first TIT2 among the sub-frames in body[at, length) (tag version 3 or 4).
std::string subframeTitle(const uint8_t* body, size_t at, const size_t length, const uint8_t version) {
  while (at + 10 <= length) {
    const uint8_t* fh = body + at;
    if (fh[0] == 0) break;
    const uint32_t size = version == 4 ? syncsafe(fh + 4) : be32(fh + 4);
    const size_t start = at + 10;
    if (size == 0) break;
    const size_t avail = start < length ? length - start : 0;
    if (std::memcmp(fh, "TIT2", 4) == 0) {
      const uint8_t flags = fh[9];
      if (version == 4 ? (flags & 0x0F) != 0 : (flags & 0xE0) != 0) return {};  // compressed, grouped, ...
      return id3Text(fh + 10, size < avail ? size : avail);
    }
    if (size >= avail) break;
    at = start + size;
  }
  return {};
}

}  // namespace

bool readId3Chapters(ByteSource& source, std::vector<Id3Chapter>& out, const size_t maxChapters) {
  out.clear();
  uint8_t header[10];
  if (!readExact(source, 0, header, sizeof(header)) || std::memcmp(header, "ID3", 3) != 0) return false;
  const uint8_t version = header[3];
  if (version < 3 || version > 4) return false;  // CHAP came with the v2.3 addendum
  const uint8_t flags = header[5];
  if (flags & 0x80) return false;  // tag-wide unsynchronisation: not handled
  const uint64_t end = 10 + static_cast<uint64_t>(syncsafe(header + 6));

  uint64_t pos = 10;
  if (flags & 0x40) {
    uint8_t ext[4];
    if (!readExact(source, pos, ext, 4)) return false;
    pos += version == 4 ? syncsafe(ext) : 4 + be32(ext);
  }

  std::vector<ChapterEntry> found;
  std::vector<std::string> order;  // the top-level CTOC's children
  std::vector<uint8_t> buffer;
  for (int frames = 0; frames < MAX_FRAMES * 4 && pos + 10 <= end; ++frames) {
    uint8_t fh[10];
    if (!readExact(source, pos, fh, 10) || fh[0] == 0) break;
    const uint32_t size = version == 4 ? syncsafe(fh + 4) : be32(fh + 4);
    const uint64_t body = pos + 10;
    if (size == 0 || body + size > end) break;
    pos = body + size;
    const uint8_t formatFlags = fh[9];
    if (version == 4 ? (formatFlags & 0x0F) != 0 : (formatFlags & 0xE0) != 0) continue;

    const bool chap = std::memcmp(fh, "CHAP", 4) == 0;
    const bool ctoc = std::memcmp(fh, "CTOC", 4) == 0;
    if (!chap && !ctoc) continue;
    if (chap && found.size() >= maxChapters) continue;
    const size_t n = std::min<size_t>(size, chap ? MAX_CHAP_BYTES : MAX_CTOC_BYTES);
    buffer.resize(n);
    if (!readExact(source, body, buffer.data(), n)) break;
    const size_t idLength = terminatedLength(buffer.data(), n, 0);
    if (idLength == 0 || buffer[idLength - 1] != 0) continue;  // element id runs past what was read
    std::string element(reinterpret_cast<const char*>(buffer.data()), idLength - 1);

    if (chap) {
      if (idLength + 16 > n) continue;
      ChapterEntry entry;
      entry.element = std::move(element);
      entry.chapter.startMs = be32(buffer.data() + idLength);
      entry.chapter.endMs = be32(buffer.data() + idLength + 4);
      entry.chapter.title = subframeTitle(buffer.data(), idLength + 16, n, version);
      found.push_back(std::move(entry));
    } else if (order.empty()) {
      if (idLength + 2 > n) continue;
      const uint8_t ctocFlags = buffer[idLength];
      if (!(ctocFlags & 0x02)) continue;  // only the top-level table orders the chapters
      int count = buffer[idLength + 1];
      size_t at = idLength + 2;
      while (count-- > 0 && at < n) {
        const size_t len = terminatedLength(buffer.data() + at, n - at, 0);
        if (len == 0 || buffer[at + len - 1] != 0) break;
        order.emplace_back(reinterpret_cast<const char*>(buffer.data() + at), len - 1);
        at += len;
      }
    }
  }
  if (found.empty()) return false;

  if (!order.empty()) {
    for (const auto& element : order) {
      for (auto& entry : found) {
        if (!entry.element.empty() && entry.element == element) {
          out.push_back(std::move(entry.chapter));
          entry.element.clear();  // taken
          break;
        }
      }
    }
  }
  if (out.empty()) {
    std::stable_sort(found.begin(), found.end(), [](const ChapterEntry& a, const ChapterEntry& b) {
      return a.chapter.startMs < b.chapter.startMs;
    });
    for (auto& entry : found) out.push_back(std::move(entry.chapter));
  }
  return true;
}

int id3ChapterAt(const std::vector<Id3Chapter>& chapters, const uint32_t ms) {
  int at = -1;
  for (size_t i = 0; i < chapters.size(); ++i) {
    if (chapters[i].startMs <= ms && (at < 0 || chapters[i].startMs >= chapters[static_cast<size_t>(at)].startMs)) {
      at = static_cast<int>(i);
    }
  }
  return at;
}

int id3ChapterStep(const std::vector<Id3Chapter>& chapters, const uint32_t ms, const int delta,
                   const uint32_t restartMs) {
  if (chapters.size() < 2 || delta == 0) return -1;
  const int count = static_cast<int>(chapters.size());
  const int current = id3ChapterAt(chapters, ms);
  if (delta < 0) {
    if (current < 0) return -1;
    if (ms - chapters[static_cast<size_t>(current)].startMs > restartMs) return current;
    const int target = current + delta;
    return target >= 0 ? target : -1;
  }
  const int target = current + delta;  // before the first chapter, current is -1: +1 goes to the first
  return target < count ? target : -1;
}

}  // namespace audiobook
