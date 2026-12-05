#include "Id3Tags.h"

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
