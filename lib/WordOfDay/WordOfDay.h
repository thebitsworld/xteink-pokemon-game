#pragma once

// Word of the day on the sleep screen (xteink-pokemon): which looked-up word to show today and a short plain-text
// definition from a dictionary entry. Pure logic, host-tested (test/word_of_day); the firmware side is in
// SleepActivity (the book card) and Dictionary::lookupBrief.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace word_of_day {

// Days since 1970-01-01 for a civil date (proleptic Gregorian). 0 for a date before 1970 or an invalid one.
inline uint32_t dayNumber(const int year, const int month, const int day) {
  if (year < 1970 || month < 1 || month > 12 || day < 1 || day > 31) return 0;
  const int y = month <= 2 ? year - 1 : year;
  const int era = y / 400;
  const int yoe = y - era * 400;
  const int mp = (month + 9) % 12;
  const int doy = (153 * mp + 2) / 5 + day - 1;
  const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long days = static_cast<long>(era) * 146097 + doe - 719468;
  return days > 0 ? static_cast<uint32_t>(days) : 0;
}

// The index of today's word among `count` candidates: changes from day to day (consecutive days do not walk the list
// in order), the same all day. -1 when there are none.
inline int pickIndex(const uint32_t day, const size_t count) {
  if (count == 0) return -1;
  const uint32_t mixed = (day + 1u) * 2654435761u;  // Knuth's multiplicative hash
  return static_cast<int>((mixed >> 7) % count);
}

// The words worth showing, newest first, each once (compared without ASCII case): `words` is the history newest first.
inline std::vector<std::string> uniqueWords(const std::vector<std::string>& words) {
  std::vector<std::string> out;
  auto lower = [](std::string s) {
    for (auto& c : s) {
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    return s;
  };
  std::vector<std::string> seen;
  for (const auto& w : words) {
    if (w.empty()) continue;
    const std::string key = lower(w);
    bool dup = false;
    for (const auto& s : seen) {
      if (s == key) {
        dup = true;
        break;
      }
    }
    if (dup) continue;
    seen.push_back(key);
    out.push_back(w);
  }
  return out;
}

// A dictionary entry (plain text or StarDict HTML) as one short line: tags dropped (a line break, paragraph or list
// item becomes a space), the common entities decoded, whitespace collapsed, a leading repeat of `headword` dropped, and
// cut to at most `maxBytes` bytes at a word boundary (UTF-8 safe) with "..." when cut. Empty when nothing is left.
inline std::string shortDefinition(const std::string& raw, const std::string& headword, const size_t maxBytes) {
  std::string text;
  text.reserve(raw.size() < 1024 ? raw.size() : 1024);
  const size_t limit = maxBytes * 4 + 64;  // enough plain text to cut from
  for (size_t i = 0; i < raw.size() && text.size() < limit; ++i) {
    const char c = raw[i];
    if (c == '<') {
      const size_t close = raw.find('>', i);
      if (close == std::string::npos) break;
      text += ' ';
      i = close;
      continue;
    }
    if (c == '&') {
      static const struct {
        const char* name;
        const char* value;
      } entities[] = {{"&amp;", "&"}, {"&lt;", "<"}, {"&gt;", ">"}, {"&quot;", "\""}, {"&#39;", "'"},
                      {"&apos;", "'"}, {"&nbsp;", " "}};
      bool matched = false;
      for (const auto& e : entities) {
        const size_t n = std::char_traits<char>::length(e.name);
        if (raw.compare(i, n, e.name) == 0) {
          text += e.value;
          i += n - 1;
          matched = true;
          break;
        }
      }
      if (matched) continue;
    }
    text += c;
  }

  // Collapse whitespace.
  std::string flat;
  flat.reserve(text.size());
  bool space = true;
  for (const char c : text) {
    const bool ws = c == ' ' || c == '\n' || c == '\r' || c == '\t';
    if (ws) {
      if (!space) flat += ' ';
      space = true;
    } else {
      flat += c;
      space = false;
    }
  }
  while (!flat.empty() && flat.back() == ' ') flat.pop_back();

  // Many entries start with the headword itself.
  if (!headword.empty() && flat.size() > headword.size()) {
    bool same = true;
    for (size_t i = 0; i < headword.size() && same; ++i) {
      char a = flat[i], b = headword[i];
      if (a >= 'A' && a <= 'Z') a = static_cast<char>(a + 32);
      if (b >= 'A' && b <= 'Z') b = static_cast<char>(b + 32);
      same = a == b;
    }
    const char after = flat[headword.size()];
    if (same && (after == ' ' || after == ':' || after == ',' || after == '.')) {
      size_t at = headword.size();
      while (at < flat.size() && (flat[at] == ' ' || flat[at] == ':' || flat[at] == ',' || flat[at] == '.')) ++at;
      flat.erase(0, at);
    }
  }

  if (flat.size() <= maxBytes) return flat;
  const size_t room = maxBytes > 3 ? maxBytes - 3 : 0;
  size_t cut = room;
  while (cut > 0 && (static_cast<unsigned char>(flat[cut]) & 0xC0) == 0x80) --cut;  // a whole character
  const size_t space_at = flat.rfind(' ', cut);
  if (space_at != std::string::npos && space_at > room / 2) cut = space_at;
  flat.resize(cut);
  while (!flat.empty() && (flat.back() == ' ' || flat.back() == ',' || flat.back() == ';')) flat.pop_back();
  return flat + "...";
}

}  // namespace word_of_day
