// xteink-pokemon: MOBI (KF7) / AZW3 (KF8) -> EPUB 2, ported from scripts/dev/mobi2epub.py.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>

#include "Mobi.h"
#include "MobiFormat.h"
#include "MobiHtml.h"

namespace mobi {
namespace {

using format::Book;
using format::Bytes;
using format::Header;
using format::NONE;

// --- ZIP (stored entries) ---

uint32_t crc32(const uint8_t* data, const size_t size, uint32_t crc = 0) {
  static uint32_t table[256];
  static bool ready = false;
  if (!ready) {
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      table[i] = c;
    }
    ready = true;
  }
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

class ZipWriter {
 public:
  explicit ZipWriter(Sink& sink) : sink_(sink) {}

  bool add(const std::string& name, const uint8_t* data, const size_t size) {
    Entry e{name, crc32(data, size), static_cast<uint32_t>(size), offset_};
    uint8_t h[30] = {};
    le32(h, 0x04034b50);
    le16(h + 4, 20);
    le16(h + 10, 0);     // time
    le16(h + 12, 0x21);  // 1980-01-01
    le32(h + 14, e.crc);
    le32(h + 18, e.size);
    le32(h + 22, e.size);
    le16(h + 26, static_cast<uint16_t>(name.size()));
    if (!put(h, sizeof(h)) || !put(name.data(), name.size()) || !put(data, size)) return false;
    entries_.push_back(std::move(e));
    return true;
  }
  bool add(const std::string& name, const std::string& text) {
    return add(name, reinterpret_cast<const uint8_t*>(text.data()), text.size());
  }

  bool finish() {
    const uint32_t start = offset_;
    for (const Entry& e : entries_) {
      uint8_t h[46] = {};
      le32(h, 0x02014b50);
      le16(h + 4, 20);
      le16(h + 6, 20);
      le16(h + 14, 0x21);
      le32(h + 16, e.crc);
      le32(h + 20, e.size);
      le32(h + 24, e.size);
      le16(h + 28, static_cast<uint16_t>(e.name.size()));
      le32(h + 42, e.offset);
      if (!put(h, sizeof(h)) || !put(e.name.data(), e.name.size())) return false;
    }
    uint8_t end[22] = {};
    le32(end, 0x06054b50);
    le16(end + 8, static_cast<uint16_t>(entries_.size()));
    le16(end + 10, static_cast<uint16_t>(entries_.size()));
    le32(end + 12, offset_ - start);
    le32(end + 16, start);
    return put(end, sizeof(end));
  }

 private:
  struct Entry {
    std::string name;
    uint32_t crc;
    uint32_t size;
    uint32_t offset;
  };
  static void le16(uint8_t* p, const uint16_t v) {
    p[0] = static_cast<uint8_t>(v);
    p[1] = static_cast<uint8_t>(v >> 8);
  }
  static void le32(uint8_t* p, const uint32_t v) {
    for (int i = 0; i < 4; ++i) p[i] = static_cast<uint8_t>(v >> (8 * i));
  }
  bool put(const void* data, const size_t size) {
    if (size == 0) return true;
    if (!sink_.write(static_cast<const uint8_t*>(data), size)) return false;
    offset_ += static_cast<uint32_t>(size);
    return true;
  }

  Sink& sink_;
  uint32_t offset_ = 0;
  std::vector<Entry> entries_;
};

// --- small helpers ---

std::string escaped(const std::string& text, const bool attribute = false) {
  std::string out;
  html::appendEscaped(out, html::sanitizeUtf8(text), attribute);
  return out;
}

std::string numbered(const char* format, const unsigned value) {
  char buffer[48];
  std::snprintf(buffer, sizeof(buffer), format, value);
  return buffer;
}

bool startsWithNoCase(const std::string& s, const size_t at, const char* word) {
  const size_t n = std::strlen(word);
  if (at + n > s.size()) return false;
  for (size_t i = 0; i < n; ++i) {
    if (std::tolower(static_cast<unsigned char>(s[at + i])) != word[i]) return false;
  }
  return true;
}

bool isB32(const char c) { return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'V'); }
uint32_t b32(const std::string& s, size_t from, const size_t to) {
  uint32_t v = 0;
  for (; from < to; ++from) v = v * 32 + static_cast<uint32_t>(s[from] <= '9' ? s[from] - '0' : s[from] - 'A' + 10);
  return v;
}
// The base-32 run at `at`; its end (== at when there is none).
size_t b32Run(const std::string& s, size_t at) {
  while (at < s.size() && isB32(s[at])) ++at;
  return at;
}

struct ImageInfo {
  const char* ext;
  const char* mime;
};

bool imageKind(const uint8_t* head, const size_t size, ImageInfo& out) {
  if (size >= 3 && head[0] == 0xFF && head[1] == 0xD8 && head[2] == 0xFF) {
    out = {"jpg", "image/jpeg"};
  } else if (size >= 8 && std::memcmp(head, "\x89PNG\r\n\x1a\n", 8) == 0) {
    out = {"png", "image/png"};
  } else if (size >= 4 && std::memcmp(head, "GIF8", 4) == 0) {
    out = {"gif", "image/gif"};
  } else if (size >= 2 && head[0] == 'B' && head[1] == 'M') {
    out = {"bmp", "image/bmp"};
  } else {
    return false;
  }
  return true;
}

std::string imageHref(const std::map<uint32_t, ImageInfo>& images, const uint32_t index) {
  const auto it = images.find(index);
  return numbered("images/img%05u.", index) + (it == images.end() ? "jpg" : it->second.ext);
}

std::string xhtmlDocument(const std::string& title, const std::string& body) {
  return "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<html xmlns=\"http://www.w3.org/1999/xhtml\">\n<head><title>" +
         escaped(title) + "</title></head>\n<body>\n" + body + "\n</body>\n</html>\n";
}

struct Nav {
  uint32_t depth;
  std::string label;
  std::string href;
};

// What both conversions hand to the EPUB writer besides the parts they already wrote.
struct Book2 {
  Book& book;
  const Header& header;  // the part converted (KF8 of a combined file)
  const Header& first;   // record 0's
  std::map<uint32_t, ImageInfo> images;
  std::vector<std::string> partNames;
  std::vector<std::string> cssNames;
  std::vector<Nav> navs;
  std::string title;
};

// --- KF7 ---

// "name=" then an optional quote and a decimal number (leading zeros skipped): the number and the match's end.
bool numberAttribute(const std::string& s, const size_t at, const char* name, uint32_t& value, size_t& end,
                     const bool closingQuote) {
  const size_t n = std::strlen(name);
  if (s.compare(at, n, name) != 0) return false;
  size_t p = at + n;
  if (p < s.size() && (s[p] == '"' || s[p] == '\'')) ++p;
  const size_t digits = p;
  uint64_t v = 0;
  while (p < s.size() && s[p] >= '0' && s[p] <= '9') {
    v = std::min<uint64_t>(v * 10 + static_cast<uint64_t>(s[p] - '0'), 0xFFFFFFFEull);
    ++p;
  }
  if (p == digits) return false;
  if (closingQuote && p < s.size() && (s[p] == '"' || s[p] == '\'')) ++p;
  value = static_cast<uint32_t>(v);
  end = p;
  return true;
}

bool visibleText(const std::string& body) {
  if (body.find("<img") != std::string::npos) return true;
  bool inTag = false;
  for (size_t i = 0; i < body.size(); ++i) {
    const char c = body[i];
    if (c == '<') {
      inTag = true;
    } else if (c == '>') {
      inTag = false;
    } else if (!inTag) {
      if (c == '\xC2' && i + 1 < body.size() && body[i + 1] == '\xA0') {
        ++i;
        continue;
      }
      if (!std::isspace(static_cast<unsigned char>(c))) return true;
    }
  }
  return false;
}

Result convertKf7(Book2& b, Bytes&& textBytes, ZipWriter& zip) {
  const Header& h = b.header;
  std::string text(textBytes.begin(), textBytes.end());
  Bytes().swap(textBytes);

  // Link targets: filepos links and the contents' positions (filepos counts bytes of the text as stored).
  std::set<uint32_t> targets;
  for (size_t at = text.find("filepos="); at != std::string::npos; at = text.find("filepos=", at + 1)) {
    uint32_t v;
    size_t end;
    if (numberAttribute(text, at, "filepos=", v, end, false)) targets.insert(v);
  }
  struct TocEntry {
    uint32_t depth;
    std::string label;
    uint32_t pos;
  };
  std::vector<TocEntry> toc;
  if (h.ncx != NONE && h.ncx < b.book.recordCount()) {
    format::Index index;
    if (format::readIndex(b.book, h.ncx, h.utf8(), index)) {
      for (const auto& e : index.entries) {
        const auto pos = e.tags.find(1);
        const auto label = e.tags.find(3);
        if (pos == e.tags.end() || label == e.tags.end() || pos->second.empty() || label->second.empty()) continue;
        const auto depth = e.tags.find(4);
        const auto name = index.cncx.find(label->second[0]);
        targets.insert(pos->second[0]);
        toc.push_back({depth == e.tags.end() || depth->second.empty() ? 0u : depth->second[0],
                       name == index.cncx.end() ? std::string() : name->second, pos->second[0]});
      }
    }
  }

  // Anchors at every target (moved to the start of a tag they fall in), links and images rewritten, on the
  // original bytes; then into UTF-8.
  std::vector<std::pair<size_t, uint32_t>> anchors;  // insert position, target
  for (const uint32_t pos : targets) {
    if (pos > text.size()) continue;
    size_t p = pos;
    const size_t lt = text.rfind('<', pos);
    const size_t gt = text.rfind('>', pos);
    if (lt != std::string::npos && (gt == std::string::npos || lt > gt)) p = lt;
    anchors.emplace_back(p, pos);
  }
  std::string marked;
  marked.reserve(text.size() + anchors.size() * 28 + text.size() / 32);
  size_t ai = 0;
  for (size_t i = 0; i <= text.size();) {
    while (ai < anchors.size() && anchors[ai].first <= i) {
      marked += numbered("<a id=\"filepos%u\"></a>", anchors[ai].second);
      ++ai;
    }
    if (i == text.size()) break;
    uint32_t v;
    size_t end;
    if (text[i] == 'f' && numberAttribute(text, i, "filepos=", v, end, true)) {
      marked += numbered("href=\"#filepos%u\"", v);
      i = end;
    } else if (text[i] == 'r' && numberAttribute(text, i, "recindex=", v, end, true)) {
      marked += "src=\"" + imageHref(b.images, v) + "\"";
      i = end;
    } else {
      marked += text[i++];
    }
  }
  std::string().swap(text);
  if (!h.utf8()) {
    std::string utf8 = format::toUtf8(reinterpret_cast<const uint8_t*>(marked.data()), marked.size(), false);
    marked.swap(utf8);
  }

  // Chunks between <mbp:pagebreak/> tags.
  std::vector<std::pair<size_t, size_t>> chunks;
  size_t chunkStart = 0;
  for (size_t at = marked.find('<'); at != std::string::npos; at = marked.find('<', at + 1)) {
    if (!startsWithNoCase(marked, at + 1, "mbp:pagebreak")) continue;
    size_t p = at + 14;
    while (p < marked.size() && std::isspace(static_cast<unsigned char>(marked[p]))) ++p;
    if (p < marked.size() && marked[p] == '/') ++p;
    if (p >= marked.size() || marked[p] != '>') continue;
    chunks.emplace_back(chunkStart, at);
    chunkStart = p + 1;
  }
  chunks.emplace_back(chunkStart, marked.size());

  const auto tidyChunk = [&](const std::pair<size_t, size_t>& c) {
    return html::tidy(html::sanitizeUtf8(marked.substr(c.first, c.second - c.first)));
  };

  // Pass 1: which chunks are kept, and the part each anchor lands in.
  std::vector<int> partOf(chunks.size(), -1);
  std::map<uint32_t, int> anchorPart;
  int parts = 0;
  for (size_t c = 0; c < chunks.size(); ++c) {
    const std::string body = tidyChunk(chunks[c]);
    if (!visibleText(body)) continue;
    partOf[c] = parts;
    for (size_t at = body.find("id=\"filepos"); at != std::string::npos; at = body.find("id=\"filepos", at + 1)) {
      uint32_t v = 0;
      size_t p = at + 11;
      if (p >= body.size() || !std::isdigit(static_cast<unsigned char>(body[p]))) continue;
      while (p < body.size() && std::isdigit(static_cast<unsigned char>(body[p]))) v = v * 10 + (body[p++] - '0');
      anchorPart.emplace(v, parts);
    }
    ++parts;
  }
  if (parts == 0) return Result::Corrupt;
  for (int i = 0; i < parts; ++i) b.partNames.push_back(numbered("part%04u.xhtml", static_cast<unsigned>(i)));

  // Pass 2: links to their part, written.
  for (size_t c = 0; c < chunks.size(); ++c) {
    if (partOf[c] < 0) continue;
    const std::string body = tidyChunk(chunks[c]);
    std::string linked;
    linked.reserve(body.size() + 256);
    size_t last = 0;
    for (size_t at = body.find("href=\"#filepos"); at != std::string::npos;
         at = body.find("href=\"#filepos", at + 1)) {
      size_t p = at + 14;
      uint32_t v = 0;
      while (p < body.size() && std::isdigit(static_cast<unsigned char>(body[p]))) v = v * 10 + (body[p++] - '0');
      const auto it = anchorPart.find(v);
      linked.append(body, last, at + 6 - last);
      if (it != anchorPart.end()) linked += b.partNames[static_cast<size_t>(it->second)];
      last = at + 6;
    }
    linked.append(body, last, std::string::npos);
    if (!zip.add("OEBPS/" + b.partNames[static_cast<size_t>(partOf[c])], xhtmlDocument(b.title, linked))) {
      return Result::WriteFailed;
    }
  }
  for (const TocEntry& t : toc) {
    const auto it = anchorPart.find(t.pos);
    b.navs.push_back({t.depth, t.label,
                      b.partNames[it == anchorPart.end() ? 0 : static_cast<size_t>(it->second)] +
                          numbered("#filepos%u", t.pos)});
  }
  return Result::Ok;
}

// --- KF8 ---

// The value of attribute `name` in the tag text (matched after whitespace, as `\sname\s*=\s*["']([^"']+)["']`).
bool attrValue(const std::string& s, const size_t from, const size_t to, const char* name, std::string& value,
               size_t* attrStart = nullptr) {
  const size_t n = std::strlen(name);
  for (size_t p = from; p + n < to; ++p) {
    if (!std::isspace(static_cast<unsigned char>(s[p])) || s.compare(p + 1, n, name) != 0) continue;
    size_t q = p + 1 + n;
    while (q < to && std::isspace(static_cast<unsigned char>(s[q]))) ++q;
    if (q >= to || s[q] != '=') continue;
    ++q;
    while (q < to && std::isspace(static_cast<unsigned char>(s[q]))) ++q;
    if (q >= to || (s[q] != '"' && s[q] != '\'')) continue;
    const size_t vs = ++q;
    while (q < to && s[q] != '"' && s[q] != '\'') ++q;
    if (q >= to || q == vs) continue;
    value = s.substr(vs, q - vs);
    if (attrStart != nullptr) *attrStart = p;
    return true;
  }
  return false;
}

struct Fragment {
  uint32_t insert;
  uint32_t length;
};

struct Kf8 {
  std::vector<std::string> parts;                     // assembled, links not yet rewritten
  std::vector<std::pair<uint32_t, uint32_t>> ranges;  // each part's [start, stop) in the main flow
  std::vector<Fragment> frags;
  std::vector<std::set<std::string>> neededAids;
  struct Target {
    size_t part;
    std::string anchor;
  };
  std::map<uint64_t, Target> cache;

  const Target& target(const uint32_t fid, const uint32_t off) {
    const uint64_t key = static_cast<uint64_t>(fid) << 32 | off;
    const auto found = cache.find(key);
    if (found != cache.end()) return found->second;
    Target t{0, {}};
    if (fid < frags.size()) {
      const uint64_t pos = static_cast<uint64_t>(frags[fid].insert) + off;
      size_t i = 0;
      while (i < ranges.size() && !(ranges[i].first <= pos && pos < ranges[i].second)) ++i;
      if (i < ranges.size()) {
        t.part = i;
        const std::string& block = parts[i];
        size_t npos = std::min<size_t>(static_cast<size_t>(pos - ranges[i].first), block.size());
        const size_t gt = block.find('>', npos);
        const size_t lt = block.find('<', npos);
        if (gt != std::string::npos && (lt == npos || lt == std::string::npos || gt < lt)) npos = gt + 1;
        // The last tag before npos with an id, a name or Amazon's aid.
        size_t end = npos;
        while (end > 0) {
          const size_t open = block.rfind('<', end - 1);
          if (open == std::string::npos) break;
          const size_t close = block.find('>', open);
          end = open;
          if (close == std::string::npos || close >= npos || open + 1 >= block.size() ||
              !std::isalpha(static_cast<unsigned char>(block[open + 1]))) {
            continue;
          }
          std::string v;
          if (attrValue(block, open, close, "id", v) || attrValue(block, open, close, "name", v)) {
            t.anchor = v;
            break;
          }
          if (attrValue(block, open, close, "aid", v)) {
            t.anchor = v;
            neededAids[i].insert(v);
            break;
          }
        }
      }
    }
    return cache.emplace(key, std::move(t)).first->second;
  }
};

// kindle:pos / kindle:embed / kindle:flow links rewritten to the EPUB's files.
std::string rewriteLinks(const std::string& in, Kf8& kf8, Book2& b) {
  std::string out;
  out.reserve(in.size() + in.size() / 16);
  size_t last = 0;
  for (size_t at = in.find("kindle:"); at != std::string::npos; at = in.find("kindle:", at + 1)) {
    const size_t p = at + 7;
    std::string replacement;
    size_t end = 0;
    if (in.compare(p, 8, "pos:fid:") == 0) {
      const size_t fidEnd = b32Run(in, p + 8);
      if (fidEnd > p + 8 && in.compare(fidEnd, 5, ":off:") == 0) {
        const size_t offEnd = b32Run(in, fidEnd + 5);
        if (offEnd > fidEnd + 5) {
          const auto& t = kf8.target(b32(in, p + 8, fidEnd), b32(in, fidEnd + 5, offEnd));
          replacement = b.partNames[t.part] + (t.anchor.empty() ? "" : "#" + t.anchor);
          end = offEnd;
        }
      }
    } else if (in.compare(p, 6, "embed:") == 0 || in.compare(p, 5, "flow:") == 0) {
      const bool embed = in[p] == 'e';
      const size_t numStart = p + (embed ? 6 : 5);
      const size_t numEnd = b32Run(in, numStart);
      if (numEnd > numStart) {
        const uint32_t n = b32(in, numStart, numEnd);
        replacement = embed ? imageHref(b.images, n) : numbered("styles/flow%04u.css", n);
        end = numEnd;
        if (in.compare(end, 6, "?mime=") == 0) {
          end += 6;
          while (end < in.size() && in[end] != '"' && in[end] != '\'' && in[end] != ')') ++end;
        }
      }
    }
    if (end == 0) continue;
    out.append(in, last, at - last);
    out += replacement;
    last = end;
    at = end - 1;
  }
  out.append(in, last, std::string::npos);
  return out;
}

// Every kindle:pos link resolved once, so the aids used as anchors are known before any part is written.
void resolveLinks(const std::string& in, Kf8& kf8) {
  for (size_t at = in.find("kindle:pos:fid:"); at != std::string::npos; at = in.find("kindle:pos:fid:", at + 1)) {
    const size_t fidEnd = b32Run(in, at + 15);
    if (fidEnd == at + 15 || in.compare(fidEnd, 5, ":off:") != 0) continue;
    const size_t offEnd = b32Run(in, fidEnd + 5);
    if (offEnd > fidEnd + 5) kf8.target(b32(in, at + 15, fidEnd), b32(in, fidEnd + 5, offEnd));
  }
}

// An aid used as an anchor becomes its tag's id.
std::string addAidIds(const std::string& body, const std::set<std::string>& aids) {
  if (aids.empty()) return body;
  std::set<std::string> left = aids;
  std::string out;
  out.reserve(body.size() + aids.size() * 16);
  size_t last = 0;
  for (size_t open = body.find('<'); open != std::string::npos && !left.empty(); open = body.find('<', open + 1)) {
    if (open + 1 >= body.size() || !std::isalpha(static_cast<unsigned char>(body[open + 1]))) continue;
    const size_t close = body.find('>', open);
    if (close == std::string::npos) break;
    std::string v;
    size_t attrStart = 0;
    if (attrValue(body, open, close, "aid", v, &attrStart) && left.erase(v) > 0) {
      out.append(body, last, attrStart - last);
      out += " id=\"" + escaped(v, true) + "\"";
      last = attrStart;
    }
    open = close;
  }
  out.append(body, last, std::string::npos);
  return out;
}

Result convertKf8(Book2& b, Bytes&& text, ZipWriter& zip) {
  const Header& h = b.header;
  // Flows: the main text, then CSS (and SVG) flows.
  std::vector<std::pair<uint32_t, uint32_t>> flows;
  if (h.fdst != NONE) {
    Bytes f;
    if (!b.book.record(h.base + h.fdst, f) || f.size() < 12 || std::memcmp(f.data(), "FDST", 4) != 0) {
      return Result::Corrupt;
    }
    const auto u32 = [&](const size_t o) {
      return static_cast<uint32_t>(f[o]) << 24 | static_cast<uint32_t>(f[o + 1]) << 16 |
             static_cast<uint32_t>(f[o + 2]) << 8 | f[o + 3];
    };
    const uint32_t start = u32(4);
    const uint32_t count = u32(8);
    if (count == 0 || start > f.size() || count > (f.size() - start) / 8) return Result::Corrupt;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t a = std::min<uint32_t>(u32(start + 8 * i), static_cast<uint32_t>(text.size()));
      const uint32_t z = std::min<uint32_t>(u32(start + 8 * i + 4), static_cast<uint32_t>(text.size()));
      flows.emplace_back(a, std::max(a, z));
    }
  } else {
    flows.emplace_back(0, static_cast<uint32_t>(text.size()));
  }

  format::Index skel;
  format::Index frag;
  if (h.skel == NONE || h.frag == NONE || !format::readIndex(b.book, h.base + h.skel, true, skel) ||
      !format::readIndex(b.book, h.base + h.frag, true, frag)) {
    return Result::Corrupt;
  }
  Kf8 kf8;
  for (const auto& e : frag.entries) {
    const auto pos = e.tags.find(6);
    if (pos == e.tags.end() || pos->second.size() < 2) return Result::Corrupt;
    kf8.frags.push_back({static_cast<uint32_t>(std::strtoul(e.label.c_str(), nullptr, 10)), pos->second[1]});
  }

  // Parts: each skeleton with its fragments put in.
  const uint8_t* main = text.data() + flows[0].first;
  const size_t mainSize = flows[0].second - flows[0].first;
  const auto slice = [&](const size_t from, const size_t length) {
    const size_t a = std::min(from, mainSize);
    return std::string(reinterpret_cast<const char*>(main) + a, std::min(length, mainSize - a));
  };
  size_t fi = 0;
  for (size_t s = 0; s < skel.entries.size(); ++s) {
    const auto& tags = skel.entries[s].tags;
    const auto count = tags.find(1);
    const auto pos = tags.find(6);
    if (count == tags.end() || count->second.empty() || pos == tags.end() || pos->second.size() < 2) {
      return Result::Corrupt;
    }
    const uint32_t spos = pos->second[0];
    size_t base = static_cast<size_t>(spos) + pos->second[1];
    std::string part = slice(spos, pos->second[1]);
    for (uint32_t k = 0; k < count->second[0] && fi < kf8.frags.size(); ++k, ++fi) {
      const Fragment& fr = kf8.frags[fi];
      const size_t at = fr.insert >= spos ? std::min<size_t>(fr.insert - spos, part.size()) : 0;
      part.insert(at, slice(base, fr.length));
      base += fr.length;
    }
    kf8.parts.push_back(std::move(part));
    kf8.ranges.emplace_back(spos, static_cast<uint32_t>(base));
    b.partNames.push_back(numbered("part%04u.xhtml", static_cast<unsigned>(s)));
  }
  if (kf8.parts.empty()) return Result::Corrupt;
  kf8.neededAids.resize(kf8.parts.size());
  std::vector<std::string> css;
  for (size_t j = 1; j < flows.size(); ++j) {
    css.emplace_back(reinterpret_cast<const char*>(text.data()) + flows[j].first, flows[j].second - flows[j].first);
    b.cssNames.push_back(numbered("styles/flow%04u.css", static_cast<unsigned>(j)));
  }
  Bytes().swap(text);

  // Every target first (links, stylesheets, contents), then the parts written one by one.
  for (const std::string& part : kf8.parts) resolveLinks(part, kf8);
  for (const std::string& sheet : css) resolveLinks(sheet, kf8);
  if (h.ncx != NONE) {
    format::Index ncx;
    if (format::readIndex(b.book, h.base + h.ncx, true, ncx)) {
      for (const auto& e : ncx.entries) {
        const auto pos = e.tags.find(6);
        const auto label = e.tags.find(3);
        if (pos == e.tags.end() || pos->second.size() < 2 || label == e.tags.end() || label->second.empty()) {
          continue;
        }
        const auto depth = e.tags.find(4);
        const auto name = ncx.cncx.find(label->second[0]);
        const auto& t = kf8.target(pos->second[0], pos->second[1]);
        b.navs.push_back({depth == e.tags.end() || depth->second.empty() ? 0u : depth->second[0],
                          name == ncx.cncx.end() ? std::string() : name->second,
                          b.partNames[t.part] + (t.anchor.empty() ? "" : "#" + t.anchor)});
      }
    }
  }
  for (size_t i = 0; i < kf8.parts.size(); ++i) {
    const std::string body = addAidIds(rewriteLinks(kf8.parts[i], kf8, b), kf8.neededAids[i]);
    if (!zip.add("OEBPS/" + b.partNames[i], body)) return Result::WriteFailed;
  }
  for (size_t j = 0; j < css.size(); ++j) {
    if (!zip.add("OEBPS/" + b.cssNames[j], rewriteLinks(css[j], kf8, b))) return Result::WriteFailed;
  }
  return Result::Ok;
}

// --- EPUB around the parts ---

uint64_t fnv1a(const std::string& s) {
  uint64_t h = 1469598103934665603ull;
  for (const char c : s) {
    h ^= static_cast<uint8_t>(c);
    h *= 1099511628211ull;
  }
  return h;
}

struct Opened {
  Header first;
  Header header;
};

Result openBook(Book& book, Opened& o) {
  if (!book.open()) return book.result();
  Result r = Result::Ok;
  if (!format::readHeader(book, 0, o.first, r)) return r;
  o.header = o.first;
  uint32_t boundary = NONE;
  if (o.first.exthInt(121, boundary) && boundary != NONE && boundary > 0 && boundary < book.recordCount()) {
    Header kf8;
    if (format::readHeader(book, boundary, kf8, r)) o.header = kf8;  // the KF8 part of a combined file
  }
  return Result::Ok;
}

std::string titleOf(const Header& h) {
  std::string t = h.exthString(503);
  return t.empty() ? h.fullName : t;
}

Result convert(Source& source, Sink& sink, Info* info, const size_t maxTextBytes) {
  Book book(source);
  Opened o;
  Result r = openBook(book, o);
  if (r != Result::Ok) return r;
  if (o.first.encryption != 0 || o.header.encryption != 0) return Result::Drm;
  Bytes text;
  r = format::bookText(book, o.header, maxTextBytes, text);
  if (r != Result::Ok) return r;

  Book2 b{book, o.header, o.first, {}, {}, {}, {}, titleOf(o.header)};
  const uint32_t firstImage = o.first.firstImage != NONE ? o.first.firstImage : o.first.firstNonBook;
  if (firstImage != NONE) {
    for (size_t k = firstImage; k < book.recordCount(); ++k) {
      uint8_t head[8] = {};
      const size_t n = std::min<size_t>(sizeof(head), book.recordSize(k));
      ImageInfo kind;
      if (n > 0 && book.recordHead(k, head, n) && imageKind(head, n, kind)) {
        b.images.emplace(static_cast<uint32_t>(k - firstImage + 1), kind);
      }
    }
  }

  ZipWriter zip(sink);
  static const char MIMETYPE[] = "application/epub+zip";
  if (!zip.add("mimetype", reinterpret_cast<const uint8_t*>(MIMETYPE), sizeof(MIMETYPE) - 1) ||
      !zip.add("META-INF/container.xml",
               "<?xml version=\"1.0\"?>\n<container version=\"1.0\" "
               "xmlns=\"urn:oasis:names:tc:opendocument:xmlns:container\"><rootfiles><rootfile "
               "full-path=\"OEBPS/content.opf\" media-type=\"application/oebps-package+xml\"/></rootfiles>"
               "</container>\n")) {
    return Result::WriteFailed;
  }
  r = o.header.kf8 ? convertKf8(b, std::move(text), zip) : convertKf7(b, std::move(text), zip);
  if (r != Result::Ok) return r;

  uint32_t cover = NONE;
  if (o.first.exthInt(201, cover) && cover != NONE) ++cover;
  std::string manifest;
  std::string spine;
  for (size_t i = 0; i < b.partNames.size(); ++i) {
    manifest += numbered("<item id=\"p%u\" href=\"", static_cast<unsigned>(i)) + b.partNames[i] +
                "\" media-type=\"application/xhtml+xml\"/>";
    spine += numbered("<itemref idref=\"p%u\"/>", static_cast<unsigned>(i));
  }
  for (size_t i = 0; i < b.cssNames.size(); ++i) {
    manifest +=
        numbered("<item id=\"c%u\" href=\"", static_cast<unsigned>(i)) + b.cssNames[i] + "\" media-type=\"text/css\"/>";
  }
  std::string coverId;
  Bytes image;
  for (const auto& [index, kind] : b.images) {
    const std::string href = imageHref(b.images, index);
    if (!book.record(firstImage + index - 1, image)) return Result::Corrupt;
    if (!zip.add("OEBPS/" + href, image.data(), image.size())) return Result::WriteFailed;
    const std::string id = numbered("i%u", index);
    if (index == cover) coverId = id;
    manifest += "<item id=\"" + id + "\" href=\"" + href + "\" media-type=\"" + kind.mime + "\"/>";
  }
  Bytes().swap(image);
  manifest += "<item id=\"ncx\" href=\"toc.ncx\" media-type=\"application/x-dtbncx+xml\"/>";

  const std::string author = o.header.exthString(100).empty() ? o.first.exthString(100) : o.header.exthString(100);
  std::string language = o.header.exthString(524);
  if (language.empty()) language = "en";
  const std::string uid = numbered("mobi-%u", static_cast<unsigned>(fnv1a(b.title + "\n" + author) % 1000000000u));
  std::string meta = "<dc:title>" + escaped(b.title) + "</dc:title><dc:creator>" + escaped(author) +
                     "</dc:creator><dc:language>" + escaped(language) + "</dc:language><dc:identifier id=\"uid\">" +
                     uid + "</dc:identifier>";
  if (!coverId.empty()) meta += "<meta name=\"cover\" content=\"" + coverId + "\"/>";
  const std::string opf =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<package xmlns=\"http://www.idpf.org/2007/opf\" version=\"2.0\" "
      "unique-identifier=\"uid\"><metadata xmlns:dc=\"http://purl.org/dc/elements/1.1/\">" +
      meta + "</metadata><manifest>" + manifest + "</manifest><spine toc=\"ncx\">" + spine + "</spine></package>\n";
  if (!zip.add("OEBPS/content.opf", opf)) return Result::WriteFailed;

  std::vector<Nav> navs = b.navs;
  if (navs.empty()) navs.push_back({0, b.title, b.partNames[0]});
  std::string points;
  std::vector<uint32_t> stack;
  for (size_t n = 0; n < navs.size(); ++n) {
    while (!stack.empty() && stack.back() >= navs[n].depth) {
      points += "</navPoint>";
      stack.pop_back();
    }
    points += numbered("<navPoint id=\"n%u\" ", static_cast<unsigned>(n)) +
              numbered("playOrder=\"%u\"><navLabel><text>", static_cast<unsigned>(n + 1)) + escaped(navs[n].label) +
              "</text></navLabel><content src=\"" + escaped(navs[n].href, true) + "\"/>";
    stack.push_back(navs[n].depth);
  }
  for (size_t k = 0; k < stack.size(); ++k) points += "</navPoint>";
  const std::string ncx =
      "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n<ncx xmlns=\"http://www.daisy.org/z3986/2005/ncx/\" "
      "version=\"2005-1\"><head><meta name=\"dtb:uid\" content=\"" +
      uid + "\"/></head><docTitle><text>" + escaped(b.title) + "</text></docTitle><navMap>" + points +
      "</navMap></ncx>\n";
  if (!zip.add("OEBPS/toc.ncx", ncx) || !zip.finish()) return Result::WriteFailed;

  if (info != nullptr) {
    info->title = html::sanitizeUtf8(b.title);
    info->author = html::sanitizeUtf8(author);
    info->language = html::sanitizeUtf8(language);
    info->kf8 = o.header.kf8;
    info->parts = b.partNames.size();
    info->images = b.images.size();
    info->tocEntries = b.navs.size();
  }
  return Result::Ok;
}

}  // namespace

const char* resultName(const Result result) {
  switch (result) {
    case Result::Ok:
      return "ok";
    case Result::NotMobi:
      return "not a MOBI book";
    case Result::Drm:
      return "DRM";
    case Result::UnsupportedCompression:
      return "unsupported compression";
    case Result::Corrupt:
      return "corrupt";
    case Result::TooLarge:
      return "too large";
    case Result::OutOfMemory:
      return "out of memory";
    case Result::WriteFailed:
      return "write failed";
  }
  return "?";
}

Result readInfo(Source& source, Info& info) {
  Book book(source);
  Opened o;
  const Result r = openBook(book, o);
  if (r != Result::Ok) return r;
  info = Info{};
  info.title = html::sanitizeUtf8(titleOf(o.header));
  info.author = html::sanitizeUtf8(o.header.exthString(100).empty() ? o.first.exthString(100)
                                                                     : o.header.exthString(100));
  info.language = html::sanitizeUtf8(o.header.exthString(524));
  info.kf8 = o.header.kf8;
  return o.first.encryption != 0 || o.header.encryption != 0 ? Result::Drm : Result::Ok;
}

Result convertToEpub(Source& source, Sink& sink, Info* info, const size_t maxTextBytes) {
#if defined(__cpp_exceptions)
  try {
    return convert(source, sink, info, maxTextBytes);
  } catch (const std::bad_alloc&) {
    return Result::OutOfMemory;
  }
#else
  return convert(source, sink, info, maxTextBytes);
#endif
}

bool hasMobiExtension(const char* path) {
  if (path == nullptr) return false;
  const char* dot = std::strrchr(path, '.');
  if (dot == nullptr) return false;
  std::string ext(dot + 1);
  for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return ext == "mobi" || ext == "azw3" || ext == "azw" || ext == "prc";
}

}  // namespace mobi
