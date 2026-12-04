#include "Telex.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace telex {
namespace {

// Vowel bases and their six tones (none, sắc, huyền, hỏi, ngã, nặng), lower then upper case.
enum Base : uint8_t { A, A_BREVE, A_HAT, E, E_HAT, I, O, O_HAT, O_HORN, U, U_HORN, Y, BASE_COUNT };

const char* const kLower[BASE_COUNT][6] = {
    {"a", "á", "à", "ả", "ã", "ạ"}, {"ă", "ắ", "ằ", "ẳ", "ẵ", "ặ"}, {"â", "ấ", "ầ", "ẩ", "ẫ", "ậ"},
    {"e", "é", "è", "ẻ", "ẽ", "ẹ"}, {"ê", "ế", "ề", "ể", "ễ", "ệ"}, {"i", "í", "ì", "ỉ", "ĩ", "ị"},
    {"o", "ó", "ò", "ỏ", "õ", "ọ"}, {"ô", "ố", "ồ", "ổ", "ỗ", "ộ"}, {"ơ", "ớ", "ờ", "ở", "ỡ", "ợ"},
    {"u", "ú", "ù", "ủ", "ũ", "ụ"}, {"ư", "ứ", "ừ", "ử", "ữ", "ự"}, {"y", "ý", "ỳ", "ỷ", "ỹ", "ỵ"}};
const char* const kUpper[BASE_COUNT][6] = {
    {"A", "Á", "À", "Ả", "Ã", "Ạ"}, {"Ă", "Ắ", "Ằ", "Ẳ", "Ẵ", "Ặ"}, {"Â", "Ấ", "Ầ", "Ẩ", "Ẫ", "Ậ"},
    {"E", "É", "È", "Ẻ", "Ẽ", "Ẹ"}, {"Ê", "Ế", "Ề", "Ể", "Ễ", "Ệ"}, {"I", "Í", "Ì", "Ỉ", "Ĩ", "Ị"},
    {"O", "Ó", "Ò", "Ỏ", "Õ", "Ọ"}, {"Ô", "Ố", "Ồ", "Ổ", "Ỗ", "Ộ"}, {"Ơ", "Ớ", "Ờ", "Ở", "Ỡ", "Ợ"},
    {"U", "Ú", "Ù", "Ủ", "Ũ", "Ụ"}, {"Ư", "Ứ", "Ừ", "Ử", "Ữ", "Ự"}, {"Y", "Ý", "Ỳ", "Ỷ", "Ỹ", "Ỵ"}};

struct Unit {
  bool vowel = false;
  bool upper = false;
  uint8_t base = 0;  // vowel: Base
  uint8_t tone = 0;  // vowel: 0..5
  char consonant = 0;  // consonant: lower-case ASCII letter, or 'D' for đ
};

size_t utf8Len(const unsigned char c) {
  if (c < 0x80) return 1;
  if ((c & 0xE0) == 0xC0) return 2;
  if ((c & 0xF0) == 0xE0) return 3;
  if ((c & 0xF8) == 0xF0) return 4;
  return 1;
}

// One glyph of a word, or false when it is not a letter Telex knows (the word starts after it).
bool parseGlyph(const char* p, const size_t len, Unit& out) {
  if (len == 1) {
    const char c = *p;
    const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c;
    if (lower < 'a' || lower > 'z') return false;
    out = Unit{};
    out.upper = c != lower;
    switch (lower) {
      case 'a': out.vowel = true, out.base = A; return true;
      case 'e': out.vowel = true, out.base = E; return true;
      case 'i': out.vowel = true, out.base = I; return true;
      case 'o': out.vowel = true, out.base = O; return true;
      case 'u': out.vowel = true, out.base = U; return true;
      case 'y': out.vowel = true, out.base = Y; return true;
      default: out.consonant = lower; return true;
    }
  }
  if (len == 2 && ((std::memcmp(p, "đ", 2) == 0) || std::memcmp(p, "Đ", 2) == 0)) {
    out = Unit{};
    out.consonant = 'D';
    out.upper = std::memcmp(p, "Đ", 2) == 0;
    return true;
  }
  for (uint8_t b = 0; b < BASE_COUNT; ++b) {
    for (uint8_t t = 0; t < 6; ++t) {
      for (int u = 0; u < 2; ++u) {
        const char* g = u ? kUpper[b][t] : kLower[b][t];
        if (std::strlen(g) == len && std::memcmp(g, p, len) == 0) {
          out = Unit{};
          out.vowel = true, out.upper = u != 0, out.base = b, out.tone = t;
          return true;
        }
      }
    }
  }
  return false;
}

void appendUnit(std::string& s, const Unit& u) {
  if (u.vowel) {
    s += u.upper ? kUpper[u.base][u.tone] : kLower[u.base][u.tone];
  } else if (u.consonant == 'D') {
    s += u.upper ? "Đ" : "đ";
  } else {
    s += static_cast<char>(u.upper ? u.consonant - 'a' + 'A' : u.consonant);
  }
}

Unit letterUnit(const char key) {
  Unit u;
  parseGlyph(&key, 1, u);
  return u;
}

bool marked(const uint8_t b) { return b == A_BREVE || b == A_HAT || b == E_HAT || b == O_HAT || b == O_HORN || b == U_HORN; }

// Index of the unit that carries the word's tone, or -1 when it has no vowel.
int tonePosition(const std::vector<Unit>& w) {
  // The u of qu and the i of gi (before another vowel) belong to the consonant.
  size_t start = 0;
  if (w.size() >= 3 && !w[0].vowel && w[1].vowel && w[2].vowel &&
      ((w[0].consonant == 'q' && w[1].base == U) || (w[0].consonant == 'g' && w[1].base == I)))
    start = 2;
  // The last run of vowels.
  int end = -1;
  for (int i = static_cast<int>(w.size()) - 1; i >= static_cast<int>(start); --i) {
    if (w[i].vowel) {
      end = i;
      break;
    }
  }
  if (end < 0) return -1;
  int begin = end;
  while (begin - 1 >= static_cast<int>(start) && w[begin - 1].vowel) --begin;
  const int n = end - begin + 1;
  const bool finalConsonant = end + 1 < static_cast<int>(w.size());
  int hornO = -1, lastMarked = -1;
  for (int i = begin; i <= end; ++i) {
    if (w[i].base == O_HORN) hornO = i;
    if (marked(w[i].base)) lastMarked = i;
  }
  if (hornO >= 0) return hornO;
  if (lastMarked >= 0) return lastMarked;
  if (n == 1) return begin;
  if (n == 2) return finalConsonant ? end : begin;
  return begin + 1;
}

int currentTone(const std::vector<Unit>& w) {
  for (const Unit& u : w)
    if (u.vowel && u.tone) return u.tone;
  return 0;
}

void setTone(std::vector<Unit>& w, const int tone) {
  for (Unit& u : w)
    if (u.vowel) u.tone = 0;
  const int p = tonePosition(w);
  if (p >= 0) w[p].tone = static_cast<uint8_t>(tone);
}

int toneForKey(const char k) {
  switch (k) {
    case 's': return 1;
    case 'f': return 2;
    case 'r': return 3;
    case 'x': return 4;
    case 'j': return 5;
    case 'z': return 0;
    default: return -1;
  }
}

// The word's vowels from the last run (index range), for the w / aa / ee / oo edits.
bool lastVowelRun(const std::vector<Unit>& w, int& begin, int& end) {
  end = -1;
  for (int i = static_cast<int>(w.size()) - 1; i >= 0; --i) {
    if (w[i].vowel) {
      end = i;
      break;
    }
  }
  if (end < 0) return false;
  begin = end;
  while (begin > 0 && w[begin - 1].vowel) --begin;
  return true;
}

// Applies the key to the word; returns false to have the key inserted as a plain letter.
bool edit(std::vector<Unit>& w, const char key) {
  const char k = (key >= 'A' && key <= 'Z') ? static_cast<char>(key - 'A' + 'a') : key;
  const bool keyUpper = k != key;
  const int tone = currentTone(w);
  int vb = 0, ve = -1;
  const bool hasVowel = lastVowelRun(w, vb, ve);

  const int toneKey = toneForKey(k);
  if (toneKey >= 0 && hasVowel) {
    if (toneKey == 0) {
      if (!tone) return false;
      setTone(w, 0);
      return true;
    }
    if (tone == toneKey) {  // undo: drop the tone, keep the letter
      setTone(w, 0);
      w.push_back(letterUnit(key));
      return true;
    }
    setTone(w, toneKey);
    return true;
  }

  if (k == 'd' && !w.empty() && !w.back().vowel) {
    Unit& last = w.back();
    if (last.consonant == 'd') {
      last.consonant = 'D';
      return true;
    }
    if (last.consonant == 'D') {  // undo
      last.consonant = 'd';
      w.push_back(letterUnit(key));
      return true;
    }
  }

  if ((k == 'a' || k == 'e' || k == 'o') && hasVowel) {
    const uint8_t plain = k == 'a' ? A : k == 'e' ? E : O;
    const uint8_t hat = k == 'a' ? A_HAT : k == 'e' ? E_HAT : O_HAT;
    for (int i = ve; i >= vb; --i) {
      if (w[i].base == plain) {
        w[i].base = hat;
        if (tone) setTone(w, tone);
        return true;
      }
      if (w[i].base == hat) {  // undo
        w[i].base = plain;
        w.push_back(letterUnit(key));
        if (tone) setTone(w, tone);
        return true;
      }
    }
    return false;
  }

  if (k == 'w') {
    if (hasVowel) {
      // uo -> ươ first, then the last o / a / u in the run.
      for (int i = vb; i < ve; ++i) {
        if (w[i].base == U && w[i + 1].base == O) {
          w[i].base = U_HORN, w[i + 1].base = O_HORN;
          if (tone) setTone(w, tone);
          return true;
        }
      }
      for (int i = ve; i >= vb; --i) {
        const uint8_t b = w[i].base;
        if (b == O || b == A || b == U) {
          w[i].base = b == O ? O_HORN : b == A ? A_BREVE : U_HORN;
          if (tone) setTone(w, tone);
          return true;
        }
      }
      // ww: a lone ư (w on its own) goes back to the letter w.
      if (vb == ve && ve == static_cast<int>(w.size()) - 1 && w[ve].base == U_HORN) {
        w.pop_back();
        w.push_back(letterUnit(key));
        if (tone) setTone(w, tone);
        return true;
      }
      for (int i = ve; i >= vb; --i) {  // undo
        const uint8_t b = w[i].base;
        if (b == O_HORN || b == A_BREVE || b == U_HORN) {
          for (int j = vb; j <= ve; ++j) {
            if (w[j].base == O_HORN) w[j].base = O;
            else if (w[j].base == A_BREVE) w[j].base = A;
            else if (w[j].base == U_HORN) w[j].base = U;
          }
          w.push_back(letterUnit(key));
          if (tone) setTone(w, tone);
          return true;
        }
      }
    }
    // w on its own is ư.
    Unit u;
    u.vowel = true, u.base = U_HORN, u.upper = keyUpper;
    w.push_back(u);
    if (tone) setTone(w, tone);
    return true;
  }

  // A plain letter: append it and move the tone if the word's shape changed.
  w.push_back(letterUnit(key));
  if (tone) setTone(w, tone);
  return true;
}

}  // namespace

bool type(std::string& text, size_t& cursor, const char key, const size_t maxLength) {
  const bool letter = (key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z');
  if (!letter) return false;
  if (cursor > text.size()) cursor = text.size();

  // Walk back over the word before the cursor, glyph by glyph.
  std::vector<size_t> starts;
  size_t p = 0;
  while (p < cursor) {
    starts.push_back(p);
    p += utf8Len(static_cast<unsigned char>(text[p]));
  }
  size_t wordStart = cursor;
  std::vector<Unit> word;
  for (size_t i = starts.size(); i-- > 0;) {
    const size_t gs = starts[i];
    const size_t ge = i + 1 < starts.size() ? starts[i + 1] : cursor;
    Unit u;
    if (!parseGlyph(text.data() + gs, ge - gs, u)) break;
    word.insert(word.begin(), u);
    wordStart = gs;
  }

  if (!edit(word, key)) {
    word.push_back(letterUnit(key));
  }
  std::string rebuilt;
  for (const Unit& u : word) appendUnit(rebuilt, u);
  const size_t oldLen = cursor - wordStart;
  if (maxLength != 0 && text.size() - oldLen + rebuilt.size() > maxLength) return true;
  text.replace(wordStart, oldLen, rebuilt);
  cursor = wordStart + rebuilt.size();
  return true;
}

}  // namespace telex
