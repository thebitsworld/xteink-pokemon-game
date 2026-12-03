#include "ReadAloudText.h"

#include <cstring>
#include <utility>

namespace readaloud {
namespace {

// Decodes one codepoint and advances `p`. A bad byte decodes as U+FFFD.
uint32_t nextCodepoint(const unsigned char*& p, const unsigned char* end) {
  const unsigned char c = *p;
  size_t len = 1;
  uint32_t cp = c;
  if (c >= 0xF0 && c < 0xF8) {
    len = 4;
    cp = c & 0x07;
  } else if (c >= 0xE0 && c < 0xF0) {
    len = 3;
    cp = c & 0x0F;
  } else if (c >= 0xC2 && c < 0xE0) {
    len = 2;
    cp = c & 0x1F;
  } else if (c >= 0x80) {
    ++p;
    return 0xFFFD;
  }
  if (len == 1) {
    ++p;
    return cp;
  }
  if (static_cast<size_t>(end - p) < len) {
    ++p;
    return 0xFFFD;
  }
  for (size_t i = 1; i < len; ++i) {
    if ((p[i] & 0xC0) != 0x80) {
      ++p;
      return 0xFFFD;
    }
    cp = (cp << 6) | (p[i] & 0x3F);
  }
  p += len;
  return cp;
}

uint32_t countCodepoints(std::string_view s) {
  const unsigned char* p = reinterpret_cast<const unsigned char*>(s.data());
  const unsigned char* end = p + s.size();
  uint32_t n = 0;
  while (p < end) {
    nextCodepoint(p, end);
    ++n;
  }
  return n;
}

bool startsWith(std::string_view s, const char* prefix) { return s.substr(0, std::strlen(prefix)) == prefix; }

bool endsWith(std::string_view s, const char* suffix) {
  const size_t n = std::strlen(suffix);
  return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

char lowerAscii(char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool equalsNoCase(std::string_view a, const char* b) {
  const size_t n = std::strlen(b);
  if (a.size() != n) return false;
  for (size_t i = 0; i < n; ++i) {
    if (lowerAscii(a[i]) != b[i]) return false;
  }
  return true;
}

constexpr const char* EM_SPACE = "\xE2\x80\x83";  // U+2003
constexpr const char* SOFT_HYPHEN = "\xC2\xAD";   // U+00AD

// Drops leading em-spaces (paragraph indent) and every soft hyphen (never spoken).
std::string cleanText(const std::string& text) {
  size_t i = 0;
  while (startsWith(std::string_view(text).substr(i), EM_SPACE)) i += 3;
  std::string out;
  out.reserve(text.size() - i);
  while (i < text.size()) {
    if (startsWith(std::string_view(text).substr(i), SOFT_HYPHEN)) {
      i += 2;
      continue;
    }
    out.push_back(text[i++]);
  }
  return out;
}

// Marks that can follow the end mark of a sentence: ” ’ " ' ) ] » 」
constexpr const char* const CLOSERS[] = {"\xE2\x80\x9D", "\xE2\x80\x99", "\"", "'", ")", "]",
                                         "\xC2\xBB",     "\xE3\x80\x8D"};
// Marks that can open a word: “ ‘ " ' ( [ « 「
constexpr const char* const OPENERS[] = {"\xE2\x80\x9C", "\xE2\x80\x98", "\"", "'", "(", "[",
                                         "\xC2\xAB",     "\xE3\x80\x8C"};

std::string_view stripClosers(std::string_view s) {
  for (bool again = true; again && !s.empty();) {
    again = false;
    for (const char* c : CLOSERS) {
      if (endsWith(s, c)) {
        s.remove_suffix(std::strlen(c));
        again = true;
        break;
      }
    }
  }
  return s;
}

std::string_view stripOpeners(std::string_view s) {
  for (bool again = true; again && !s.empty();) {
    again = false;
    for (const char* c : OPENERS) {
      if (startsWith(s, c)) {
        s.remove_prefix(std::strlen(c));
        again = true;
        break;
      }
    }
  }
  return s;
}

// English (the vtts list) and Vietnamese abbreviations whose last dot is not a sentence end.
// "v.v." (Vietnamese "etc.") would end a sentence only at a paragraph end, and a paragraph
// start already cuts there, so it never ends one by itself.
constexpr const char* const ABBREVIATIONS[] = {"dr.",  "mr.",  "mrs.", "ms.", "prof.", "etc.", "vs.",
                                               "e.g.", "i.e.", "st.",  "jr.", "sr.",   "tp.",  "v.v."};

bool isAbbreviation(std::string_view token) {
  token = stripOpeners(token);
  for (const char* a : ABBREVIATIONS) {
    if (equalsNoCase(token, a)) return true;
  }
  // A single capital initial such as "J." or "Q.".
  return token.size() == 2 && token[0] >= 'A' && token[0] <= 'Z' && token[1] == '.';
}

bool endsSentence(std::string_view text) {
  const std::string_view core = stripClosers(text);
  if (core.empty()) return false;
  const char last = core.back();
  if (last == '!' || last == '?' || last == ';') return true;
  if (endsWith(core, "\xE2\x80\xA6")) return true;  // U+2026
  if (last != '.') return false;
  if (endsWith(core, "...")) return true;
  return !isAbbreviation(core);
}

// Good place to cut an over-long sentence: , : or a dash.
bool endsClause(std::string_view text) {
  const std::string_view core = stripClosers(text);
  if (core.empty()) return false;
  return core.back() == ',' || core.back() == ':' || endsWith(core, "\xE2\x80\x94") || endsWith(core, "\xE2\x80\x93");
}

bool known(uint32_t v) { return v != UNKNOWN_OFFSET; }

struct Item {
  std::string text;
  uint32_t start = UNKNOWN_OFFSET;
  uint32_t end = UNKNOWN_OFFSET;
  size_t source = 0;  // index in the caller's array
  uint32_t codepoints = 0;
  bool paragraphStart = false;
  bool gluedToPrevious = false;
  bool sentenceEnd = false;
  bool clauseEnd = false;
};

}  // namespace

size_t splitUtterances(const Word* w, size_t n, bool inputEndsChapter, uint16_t maxCodepoints, uint16_t spine,
                       uint32_t& nextId, std::vector<Utterance>& out) {
  // Spoken words only. A word with no text left passes its paragraph start on.
  std::vector<Item> items;
  items.reserve(n);
  bool carryParagraph = false;
  for (size_t i = 0; i < n; ++i) {
    if (w[i].flags & SKIP) continue;
    std::string text = cleanText(w[i].text);
    const bool paragraph = (w[i].flags & PARAGRAPH_START) != 0 || carryParagraph;
    if (text.empty()) {
      carryParagraph = paragraph;
      continue;
    }
    carryParagraph = false;
    Item item;
    item.text = std::move(text);
    item.start = w[i].start;
    item.end = w[i].end;
    item.source = i;
    item.paragraphStart = paragraph;
    // Paragraphs follow each other without a gap in the source offsets, so a paragraph start is
    // never glued to the word before it.
    item.gluedToPrevious = !items.empty() && !paragraph && known(item.start) && item.start == items.back().end;
    items.push_back(std::move(item));
  }
  const size_t m = items.size();
  for (size_t i = 0; i < m; ++i) {
    const bool glueNext = i + 1 < m && items[i + 1].gluedToPrevious;
    // Hyphenation: the printed hyphen is not part of the word when the rest follows.
    if (glueNext && (w[items[i].source].flags & DISC_HYPHEN) && !items[i].text.empty() && items[i].text.back() == '-') {
      items[i].text.pop_back();
    }
    items[i].codepoints = countCodepoints(items[i].text);
    items[i].sentenceEnd = !glueNext && endsSentence(items[i].text);
    items[i].clauseEnd = endsClause(items[i].text);
  }

  size_t consumed = 0;
  auto emit = [&](size_t first, size_t last) {  // items [first, last)
    Utterance u;
    u.id = nextId++;
    u.spine = spine;
    u.start = items[first].start;
    u.end = items[last - 1].end;
    u.paragraphStart = items[first].paragraphStart;
    u.lastWord = items[last - 1].source;  // xteink-pokemon
    for (size_t k = first; k < last; ++k) {
      if (k > first && !items[k].gluedToPrevious) u.text.push_back(' ');
      u.text += items[k].text;
    }
    out.push_back(std::move(u));
    consumed = items[last - 1].source + 1;
  };

  size_t begin = 0;
  uint32_t count = 0;
  size_t i = 0;
  while (i < m) {
    if (i > begin && items[i].paragraphStart && !items[i].gluedToPrevious) {
      emit(begin, i);
      begin = i;
      count = 0;
    }
    const uint32_t add = items[i].codepoints + ((i > begin && !items[i].gluedToPrevious) ? 1 : 0);
    if (maxCodepoints != 0 && i > begin && count + add > maxCodepoints) {
      // Cut before item `cut` (begin < cut <= i): after a clause end if there is one, else as late as possible.
      size_t cut = 0;
      size_t lastBoundary = 0;
      for (size_t k = i; k > begin; --k) {
        if (items[k].gluedToPrevious) continue;
        if (lastBoundary == 0) lastBoundary = k;
        if (items[k - 1].clauseEnd) {
          cut = k;
          break;
        }
      }
      if (cut == 0) cut = lastBoundary;
      if (cut != 0) {
        emit(begin, cut);
        begin = cut;
        i = cut;
        count = 0;
        continue;
      }
      // All glued: keep the oversized word group whole.
    }
    count += add;
    if (items[i].sentenceEnd) {
      emit(begin, i + 1);
      begin = i + 1;
      count = 0;
    }
    ++i;
  }
  if (inputEndsChapter) {
    if (begin < m) emit(begin, m);
    return n;
  }
  return consumed;
}

uint32_t paragraphSkipTarget(const std::vector<Utterance>& sentences, const uint32_t from, const bool forward) {
  uint32_t current = UNKNOWN_OFFSET;   // the last paragraph start at or before `from`
  uint32_t previous = UNKNOWN_OFFSET;  // the one before it
  for (const Utterance& u : sentences) {
    if (!u.paragraphStart || !known(u.start)) continue;
    if (forward) {
      if (u.start > from) return u.start;
      continue;
    }
    if (u.start > from) break;
    previous = current;
    current = u.start;
  }
  if (forward) return UNKNOWN_OFFSET;
  return current == from ? previous : current;
}

Voice voiceForTag(std::string_view tag) {
  while (!tag.empty() && (tag.front() == ' ' || tag.front() == '\t')) tag.remove_prefix(1);
  size_t len = 0;
  while (len < tag.size() && tag[len] != '-' && tag[len] != '_' && tag[len] != ' ' && tag[len] != '\t') ++len;
  const std::string_view primary = tag.substr(0, len);
  if (equalsNoCase(primary, "vi") || equalsNoCase(primary, "vie")) return Voice::Vi;
  if (equalsNoCase(primary, "en") || equalsNoCase(primary, "eng")) return Voice::En;
  return Voice::Unknown;
}

namespace {

bool isLetter(uint32_t cp) {
  if ((cp >= 'a' && cp <= 'z') || (cp >= 'A' && cp <= 'Z')) return true;
  if (cp >= 0xC0 && cp <= 0x24F) return cp != 0xD7 && cp != 0xF7;  // Latin-1 letters, Latin Extended A/B
  if (cp >= 0x370 && cp <= 0x52F) return true;                     // Greek, Cyrillic
  if (cp >= 0x1E00 && cp <= 0x1EFF) return true;                   // Latin Extended Additional
  if (cp >= 0x3040 && cp <= 0x30FF) return true;                   // kana
  if (cp >= 0x4E00 && cp <= 0x9FFF) return true;                   // CJK
  return cp >= 0xAC00 && cp <= 0xD7A3;                             // Hangul
}

// đ Đ ơ Ơ ư Ư ă Ă and the precomposed tone letters.
bool isVietnameseSpecific(uint32_t cp) {
  switch (cp) {
    case 0x110:
    case 0x111:
    case 0x1A0:
    case 0x1A1:
    case 0x1AF:
    case 0x1B0:
    case 0x102:
    case 0x103:
      return true;
    default:
      return cp >= 0x1EA0 && cp <= 0x1EF9;
  }
}

}  // namespace

Voice detectFromText(std::string_view utf8) {
  const unsigned char* p = reinterpret_cast<const unsigned char*>(utf8.data());
  const unsigned char* end = p + utf8.size();
  size_t letters = 0;
  size_t vietnamese = 0;
  while (p < end) {
    const uint32_t cp = nextCodepoint(p, end);
    if (!isLetter(cp)) continue;
    ++letters;
    if (isVietnameseSpecific(cp)) ++vietnamese;
  }
  if (letters == 0) return Voice::Unknown;
  return vietnamese * 20 >= letters ? Voice::Vi : Voice::En;
}

}  // namespace readaloud
