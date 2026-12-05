#include "ai_book_text.h"

#if CROSSINK_AI

#include <Epub.h>
#include <Epub/htmlEntities.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace aibook {
namespace {

// A chapter file larger than this is not read whole.
constexpr size_t kMaxChapterBytes = 2 * 1024 * 1024;

bool startsWithTag(const char* p, const char* end, const char* name) {
  const size_t n = std::strlen(name);
  if (static_cast<size_t>(end - p) < n) return false;
  for (size_t i = 0; i < n; ++i) {
    if (std::tolower(static_cast<unsigned char>(p[i])) != name[i]) return false;
  }
  const char after = p + n < end ? p[n] : '>';
  return after == '>' || after == ' ' || after == '/' || after == '\t' || after == '\n' || after == '\r';
}

}  // namespace

std::string htmlText(const char* html, const size_t len) {
  std::string out;
  out.reserve(len / 2);
  const char* p = html;
  const char* end = html + len;
  bool space = false;
  auto put = [&](const char* s, size_t n) {
    if (space && !out.empty() && out.back() != '\n') out += ' ';
    space = false;
    out.append(s, n);
  };
  while (p < end) {
    if (*p == '<') {
      const char* q = p + 1;
      const bool closing = q < end && *q == '/';
      if (closing) ++q;
      for (const char* skip : {"head", "script", "style"}) {
        if (!closing && startsWithTag(q, end, skip)) {
          char close[16];
          std::snprintf(close, sizeof(close), "</%s", skip);
          const char* stop = std::search(q, end, close, close + std::strlen(close),
                                         [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; });
          q = stop;
          break;
        }
      }
      const char* gt = std::find(q, end, '>');
      bool block = false;
      for (const char* tag : {"p", "br", "div", "li", "h1", "h2", "h3", "h4", "h5", "h6", "tr", "blockquote"}) {
        if (startsWithTag(q, end, tag)) block = true;
      }
      if (block && !out.empty() && out.back() != '\n') out += '\n';
      if (block) space = false;
      p = gt < end ? gt + 1 : end;
      continue;
    }
    if (*p == '&') {
      const char* semi = std::find(p, std::min(end, p + 12), ';');
      if (semi < end && *semi == ';') {
        const size_t n = static_cast<size_t>(semi - p + 1);
        if (p[1] == '#') {
          const bool hex = n > 3 && (p[2] == 'x' || p[2] == 'X');
          const unsigned long cp = std::strtoul(p + (hex ? 3 : 2), nullptr, hex ? 16 : 10);
          char u[4];
          size_t un = 0;
          if (cp < 0x80) {
            u[un++] = static_cast<char>(cp);
          } else if (cp < 0x800) {
            u[un++] = static_cast<char>(0xC0 | (cp >> 6));
            u[un++] = static_cast<char>(0x80 | (cp & 0x3F));
          } else if (cp < 0x10000) {
            u[un++] = static_cast<char>(0xE0 | (cp >> 12));
            u[un++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            u[un++] = static_cast<char>(0x80 | (cp & 0x3F));
          }
          if (un > 0 && cp != 0xA0) {
            put(u, un);
          } else {
            space = true;
          }
          p = semi + 1;
          continue;
        }
        if (const char* v = lookupHtmlEntity(p, n)) {
          if (std::strcmp(v, "\xC2\xA0") == 0) {
            space = true;
          } else {
            put(v, std::strlen(v));
          }
          p = semi + 1;
          continue;
        }
      }
    }
    if (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') {
      space = true;
      ++p;
      continue;
    }
    put(p, 1);
    ++p;
  }
  return out;
}

bool spineText(const Epub& epub, const int spine, std::string* out) {
  if (spine < 0 || spine >= epub.getSpineItemsCount()) return false;
  size_t size = 0;
  uint8_t* html = epub.readItemContentsToBytes(epub.getSpineItem(spine).href, &size);
  if (html == nullptr || size > kMaxChapterBytes) {
    std::free(html);
    return false;
  }
  *out = htmlText(reinterpret_cast<const char*>(html), size);
  std::free(html);
  return true;
}

}  // namespace aibook

#endif  // CROSSINK_AI
