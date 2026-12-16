#pragma once

#include <cstddef>
#include <string_view>

// xteink-pokemon (PLAN 183): one line of a quote file, "quote — author". Kept free of the SD card so the host tests
// can check it.
namespace quotes {

// Longest line kept, in characters (UTF-8 code points); a longer one is skipped as not a quote.
inline constexpr size_t MAX_LINE_CHARS = 500;

enum class LineKind : unsigned char { Quote, Ignored, Bad };

inline size_t utf8Length(const std::string_view s) {
  size_t n = 0;
  for (const char c : s) n += (static_cast<unsigned char>(c) & 0xC0) != 0x80;
  return n;
}

inline std::string_view trimmed(std::string_view s) {
  const auto space = [](const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!s.empty() && space(s.front())) s.remove_prefix(1);
  while (!s.empty() && space(s.back())) s.remove_suffix(1);
  return s;
}

// Drops one pair of quote marks around the text (straight, curly or guillemets): the screen adds its own.
inline std::string_view unquoted(std::string_view s) {
  static constexpr std::string_view OPEN[] = {"\"", "\xE2\x80\x9C", "\xC2\xAB", "\xE2\x80\x9E"};
  static constexpr std::string_view CLOSE[] = {"\"", "\xE2\x80\x9D", "\xC2\xBB", "\xE2\x80\x9C"};
  for (size_t i = 0; i < sizeof(OPEN) / sizeof(OPEN[0]); ++i) {
    if (s.size() > OPEN[i].size() + CLOSE[i].size() && s.substr(0, OPEN[i].size()) == OPEN[i] &&
        s.substr(s.size() - CLOSE[i].size()) == CLOSE[i]) {
      return trimmed(s.substr(OPEN[i].size(), s.size() - OPEN[i].size() - CLOSE[i].size()));
    }
  }
  return s;
}

// A blank line or one starting with '#' is Ignored (not counted); a line without " — " (an em or en dash with spaces
// around it) before a name, or longer than MAX_LINE_CHARS, is Bad. The last dash splits text from author.
inline LineKind parseLine(std::string_view line, std::string_view& text, std::string_view& author) {
  if (line.substr(0, 3) == "\xEF\xBB\xBF") line.remove_prefix(3);  // a byte order mark
  line = trimmed(line);
  if (line.empty() || line.front() == '#') return LineKind::Ignored;
  if (utf8Length(line) > MAX_LINE_CHARS) return LineKind::Bad;
  static constexpr std::string_view DASHES[] = {" \xE2\x80\x94 ", " \xE2\x80\x93 "};
  size_t at = std::string_view::npos;
  size_t dashLen = 0;
  for (const auto dash : DASHES) {
    const size_t found = line.rfind(dash);
    if (found != std::string_view::npos && (at == std::string_view::npos || found > at)) {
      at = found;
      dashLen = dash.size();
    }
  }
  if (at == std::string_view::npos) return LineKind::Bad;
  text = unquoted(trimmed(line.substr(0, at)));
  author = trimmed(line.substr(at + dashLen));
  return text.empty() || author.empty() ? LineKind::Bad : LineKind::Quote;
}

// The note's limit (PLAN 183): 200 characters; the cut keeps whole UTF-8 sequences.
inline constexpr size_t NOTE_MAX_CHARS = 200;
inline size_t noteCutBytes(const std::string_view s, const size_t maxChars = NOTE_MAX_CHARS) {
  size_t chars = 0;
  for (size_t i = 0; i < s.size(); ++i) {
    if ((static_cast<unsigned char>(s[i]) & 0xC0) != 0x80) {
      if (chars == maxChars) return i;
      ++chars;
    }
  }
  return s.size();
}

}  // namespace quotes
