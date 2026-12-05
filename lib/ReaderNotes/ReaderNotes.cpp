#include "ReaderNotes.h"

#include <cstdio>
#include <cstring>

namespace readernotes {
namespace {

constexpr std::string_view kNoteSep = "\n\nNote: ";
constexpr std::string_view kNotePrefix = "Note: ";
constexpr size_t kMaxFileNameBytes = 80;

bool isSpace(const char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

std::string_view trim(std::string_view s) {
  while (!s.empty() && isSpace(s.front())) s.remove_prefix(1);
  while (!s.empty() && isSpace(s.back())) s.remove_suffix(1);
  return s;
}

char lowerAscii(const char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; }

bool startsWithNoCase(std::string_view s, std::string_view prefix) {
  if (s.size() < prefix.size()) return false;
  for (size_t i = 0; i < prefix.size(); ++i)
    if (lowerAscii(s[i]) != lowerAscii(prefix[i])) return false;
  return true;
}

size_t findNoCase(std::string_view s, std::string_view needle, size_t from = 0) {
  if (needle.empty()) return from;
  for (size_t i = from; i + needle.size() <= s.size(); ++i)
    if (startsWithNoCase(s.substr(i), needle)) return i;
  return std::string_view::npos;
}

// Cut at most `max` bytes without splitting a UTF-8 sequence.
size_t utf8Cut(std::string_view s, size_t max) {
  if (s.size() <= max) return s.size();
  size_t at = max;
  while (at > 0 && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) --at;
  return at;
}

bool isDigit(const char c) { return c >= '0' && c <= '9'; }

// The first run of digits at or after `from`; -1 when none.
int readNumber(std::string_view s, size_t& at) {
  while (at < s.size() && !isDigit(s[at])) ++at;
  if (at >= s.size()) return -1;
  long value = 0;
  while (at < s.size() && isDigit(s[at])) {
    if (value < 100000000) value = value * 10 + (s[at] - '0');
    ++at;
  }
  return static_cast<int>(value);
}

// Days since 1970-01-01 of a civil date (Howard Hinnant's days_from_civil).
int64_t daysFromCivil(int y, const unsigned m, const unsigned d) {
  y -= m <= 2;
  const int era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return static_cast<int64_t>(era) * 146097 + static_cast<int64_t>(doe) - 719468;
}

void civilFromDays(int64_t z, int& y, unsigned& m, unsigned& d) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(z - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  d = doy - (153 * mp + 2) / 5 + 1;
  m = mp < 10 ? mp + 3 : mp - 9;
  y = static_cast<int>(yoe) + static_cast<int>(era) * 400 + (m <= 2);
}

int monthFromName(std::string_view word) {
  static constexpr const char* kMonths[] = {"jan", "feb", "mar", "apr", "may", "jun",
                                            "jul", "aug", "sep", "oct", "nov", "dec"};
  if (word.size() < 3) return 0;
  for (int i = 0; i < 12; ++i)
    if (startsWithNoCase(word, kMonths[i])) return i + 1;
  return 0;
}

bool isAlpha(const char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

}  // namespace

// ---- Markdown ----

std::string markdownFileName(std::string_view title) {
  std::string name;
  name.reserve(title.size());
  for (const char c : trim(title)) {
    const auto u = static_cast<unsigned char>(c);
    if (u < 0x20 || std::strchr("\\/:*?\"<>|", c) != nullptr) {
      name += '_';
    } else {
      name += c;
    }
  }
  name.resize(utf8Cut(name, kMaxFileNameBytes));
  // FAT drops trailing dots and spaces; a name of only those is no name.
  while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
  while (!name.empty() && (name.front() == '.' || name.front() == ' ')) name.erase(0, 1);
  if (name.empty()) name = "Untitled";
  return name + ".md";
}

std::string markdownHeader(std::string_view title, std::string_view author) {
  std::string out = "# ";
  out.append(trim(title).empty() ? std::string_view("Untitled") : trim(title));
  out += "\n\n";
  if (!trim(author).empty()) {
    out += '*';
    out.append(trim(author));
    out += "*\n\n";
  }
  return out;
}

std::string markdownSection(std::string_view heading) {
  std::string out = "## ";
  out.append(heading);
  out += "\n\n";
  return out;
}

void splitNote(std::string_view text, std::string_view& quote, std::string_view& note) {
  if (text.substr(0, kNotePrefix.size()) == kNotePrefix) {
    quote = {};
    note = trim(text.substr(kNotePrefix.size()));
    return;
  }
  const size_t at = text.find(kNoteSep);
  if (at == std::string_view::npos) {
    quote = trim(text);
    note = {};
    return;
  }
  quote = trim(text.substr(0, at));
  note = trim(text.substr(at + kNoteSep.size()));
}

std::string formatLocalDate(const uint32_t unixTime, const int utcOffsetMinutes) {
  if (unixTime == 0) return {};
  const int64_t local = static_cast<int64_t>(unixTime) + static_cast<int64_t>(utcOffsetMinutes) * 60;
  int64_t days = local / 86400;
  int64_t secs = local % 86400;
  if (secs < 0) {
    secs += 86400;
    --days;
  }
  int y;
  unsigned m, d;
  civilFromDays(days, y, m, d);
  char buf[24];
  snprintf(buf, sizeof(buf), "%04d-%02u-%02u %02d:%02d", y, m, d, static_cast<int>(secs / 3600),
           static_cast<int>(secs % 3600 / 60));
  return buf;
}

std::string markdownHighlight(const Highlight& h, std::string_view noteWord, std::string_view pageWord) {
  std::string out = "### ";
  bool any = false;
  const auto add = [&](std::string_view part) {
    if (part.empty()) return;
    if (any) out += " - ";
    out.append(part);
    any = true;
  };
  add(trim(h.chapter));
  if (h.page > 0) {
    std::string page(pageWord);
    page += ' ';
    page += std::to_string(h.page);
    add(page);
  }
  add(formatLocalDate(h.unixTime, h.utcOffsetMinutes));
  if (!any) out += "-";
  out += "\n\n";

  std::string_view quote, note;
  splitNote(h.text, quote, note);
  if (!quote.empty()) {
    // Every line quoted; an empty line stays a quoted blank so the paragraphs stay one quote.
    size_t start = 0;
    while (start <= quote.size()) {
      size_t end = quote.find('\n', start);
      if (end == std::string_view::npos) end = quote.size();
      std::string_view line = quote.substr(start, end - start);
      if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
      out += line.empty() ? ">" : "> ";
      out.append(line);
      out += '\n';
      start = end + 1;
    }
    out += '\n';
  }
  if (!note.empty()) {
    out += "**";
    out.append(noteWord);
    out += ":** ";
    out.append(note);
    out += "\n\n";
  }
  return out;
}

std::string markdownBookmark(const Bookmark& b) {
  std::string out = "- ";
  const std::string_view chapter = trim(b.chapter);
  out.append(chapter.empty() ? std::string_view("-") : chapter);
  if (b.percent >= 0) {
    out += " (";
    out += std::to_string(b.percent);
    out += "%)";
  }
  const std::string_view snippet = trim(b.snippet);
  if (!snippet.empty()) {
    out += ": ";
    for (const char c : snippet) out += (c == '\n' || c == '\r') ? ' ' : c;
  }
  out += '\n';
  return out;
}

// ---- Kindle ----

void splitTitleAuthor(std::string_view line, std::string& title, std::string& author) {
  if (line.size() >= 3 && static_cast<unsigned char>(line[0]) == 0xEF && static_cast<unsigned char>(line[1]) == 0xBB &&
      static_cast<unsigned char>(line[2]) == 0xBF)
    line.remove_prefix(3);
  line = trim(line);
  author.clear();
  if (!line.empty() && line.back() == ')') {
    // The opening bracket of the last group (authors may hold brackets of their own).
    int depth = 0;
    for (size_t i = line.size(); i-- > 0;) {
      if (line[i] == ')') ++depth;
      if (line[i] == '(' && --depth == 0) {
        if (i > 0) {
          author.assign(trim(line.substr(i + 1, line.size() - i - 2)));
          line = trim(line.substr(0, i));
        }
        break;
      }
    }
  }
  title.assign(line);
}

uint32_t parseKindleAddedOn(std::string_view text) {
  // Numbers in order: day, year, hour, minute[, second] (US "December 5, 2026 2:03:04 PM" and UK
  // "5 December 2026 14:03:04" alike); the month is the English month word.
  int month = 0;
  bool pm = false, am = false;
  for (size_t i = 0; i < text.size();) {
    if (!isAlpha(text[i])) {
      ++i;
      continue;
    }
    size_t j = i;
    while (j < text.size() && isAlpha(text[j])) ++j;
    const std::string_view word = text.substr(i, j - i);
    if (month == 0) month = monthFromName(word);
    if (word.size() == 2 && startsWithNoCase(word, "pm")) pm = true;
    if (word.size() == 2 && startsWithNoCase(word, "am")) am = true;
    i = j;
  }
  int numbers[5] = {-1, -1, -1, -1, -1};
  size_t at = 0;
  for (int& n : numbers) {
    n = readNumber(text, at);
    if (n < 0) break;
  }
  int day = numbers[0], year = numbers[1];
  if (day >= 1000 && year >= 1 && year <= 31) std::swap(day, year);  // "2026 ... 5": year first
  if (month == 0 || day < 1 || day > 31 || year < 1970 || year > 2105) return 0;
  int hour = numbers[2] < 0 ? 0 : numbers[2];
  const int minute = numbers[3] < 0 ? 0 : numbers[3];
  const int second = numbers[4] < 0 ? 0 : numbers[4];
  if (pm && hour < 12) hour += 12;
  if (am && hour == 12) hour = 0;
  if (hour > 23 || minute > 59 || second > 59) return 0;
  const int64_t days = daysFromCivil(year, static_cast<unsigned>(month), static_cast<unsigned>(day));
  const int64_t secs = days * 86400 + hour * 3600 + minute * 60 + second;
  if (secs <= 0 || secs > static_cast<int64_t>(UINT32_MAX)) return 0;
  return static_cast<uint32_t>(secs);
}

bool parseKindleMeta(std::string_view line, KindleEntry& entry) {
  line = trim(line);
  if (line.size() < 2 || line[0] != '-') return false;
  entry.kind = KindleKind::Unknown;
  entry.page = entry.locStart = entry.locEnd = -1;
  entry.localTime = 0;
  // The kind is named in the part before the first '|'.
  const size_t bar = line.find('|');
  const std::string_view head = line.substr(0, bar);
  if (findNoCase(head, "highlight") != std::string_view::npos) {
    entry.kind = KindleKind::Highlight;
  } else if (findNoCase(head, "bookmark") != std::string_view::npos) {
    entry.kind = KindleKind::Bookmark;
  } else if (findNoCase(head, "note") != std::string_view::npos) {
    entry.kind = KindleKind::Note;
  }
  size_t at = findNoCase(line, "page ");
  if (at != std::string_view::npos) {
    at += 5;
    if (at < line.size() && isDigit(line[at])) entry.page = readNumber(line, at);
  }
  for (const std::string_view word : {std::string_view("location "), std::string_view("loc. ")}) {
    at = findNoCase(line, word);
    if (at == std::string_view::npos) continue;
    at += word.size();
    if (at >= line.size() || !isDigit(line[at])) continue;
    entry.locStart = readNumber(line, at);
    entry.locEnd = entry.locStart;
    if (at + 1 < line.size() && line[at] == '-' && isDigit(line[at + 1])) entry.locEnd = readNumber(line, at);
    break;
  }
  at = findNoCase(line, "added on ");
  if (at != std::string_view::npos) entry.localTime = parseKindleAddedOn(line.substr(at + 9));
  return true;
}

bool KindleParser::take(KindleEntry& out) {
  const bool ok = !current.title.empty();
  if (ok) {
    while (!current.text.empty() && isSpace(current.text.back())) current.text.pop_back();
    out = std::move(current);
  }
  current = KindleEntry{};
  state = State::Title;
  sawText = false;
  return ok;
}

bool KindleParser::feedLine(std::string_view line, KindleEntry& out) {
  if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
  if (line.size() >= 10 && line.find_first_not_of('=') == std::string_view::npos) return take(out);
  switch (state) {
    case State::Title:
      if (trim(line).empty()) return false;
      splitTitleAuthor(line, current.title, current.author);
      state = State::Meta;
      return false;
    case State::Meta:
      if (!parseKindleMeta(line, current)) {
        // No meta line: what follows the title is already the text.
        state = State::Text;
        break;
      }
      state = State::Text;
      return false;
    case State::Text:
      break;
  }
  // The blank line between the meta line and the text is not part of it.
  if (!sawText && trim(line).empty()) return false;
  if (sawText) {
    if (current.text.size() < maxText) current.text += '\n';
  }
  sawText = true;
  if (current.text.size() < maxText) {
    const size_t room = maxText - current.text.size();
    current.text.append(line.substr(0, utf8Cut(line, room)));
  }
  return false;
}

bool KindleParser::finish(KindleEntry& out) {
  if (state == State::Title) return false;
  return take(out);
}

namespace {
bool noteBelongsTo(const KindleEntry& note, const KindleEntry& highlight) {
  if (note.title != highlight.title || note.author != highlight.author) return false;
  if (note.locStart >= 0 && highlight.locStart >= 0) {
    const int end = highlight.locEnd >= highlight.locStart ? highlight.locEnd : highlight.locStart;
    return note.locStart >= highlight.locStart && note.locStart <= end;
  }
  return note.page >= 0 && note.page == highlight.page;
}

KindleEntry mergeNote(KindleEntry&& highlight, const KindleEntry& note) {
  highlight.text += kNoteSep;
  highlight.text += note.text;
  if (highlight.localTime < note.localTime) highlight.localTime = note.localTime;
  if (note.offset < highlight.offset) highlight.offset = note.offset;
  return std::move(highlight);
}
}  // namespace

bool KindleNoteMerger::push(KindleEntry&& entry, KindleEntry& out) {
  if (!holding) {
    held = std::move(entry);
    holding = true;
    return false;
  }
  const bool heldIsNote = held.kind == KindleKind::Note && entry.kind == KindleKind::Highlight;
  const bool entryIsNote = held.kind == KindleKind::Highlight && entry.kind == KindleKind::Note;
  if (entryIsNote && noteBelongsTo(entry, held) && !entry.text.empty()) {
    out = mergeNote(std::move(held), entry);
    holding = false;
    return true;
  }
  if (heldIsNote && noteBelongsTo(held, entry) && !held.text.empty()) {
    out = mergeNote(std::move(entry), held);
    holding = false;
    return true;
  }
  out = std::move(held);
  held = std::move(entry);
  return true;
}

bool KindleNoteMerger::flush(KindleEntry& out) {
  if (!holding) return false;
  out = std::move(held);
  holding = false;
  return true;
}

std::string foldForMatch(std::string_view text) {
  std::string out;
  out.reserve(text.size());
  bool gap = false;
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    const bool word = u >= 0x80 || (c >= '0' && c <= '9') || isAlpha(c);
    if (!word) {
      gap = true;
      continue;
    }
    if (gap && !out.empty()) out += ' ';
    gap = false;
    out += lowerAscii(c);
  }
  return out;
}

bool kindleBookMatches(std::string_view clipTitle, std::string_view clipAuthor, std::string_view bookTitle,
                       std::string_view bookAuthor) {
  const std::string ct = foldForMatch(clipTitle);
  const std::string bt = foldForMatch(bookTitle);
  if (ct.empty() || bt.empty()) return false;
  bool titleOk = ct == bt;
  if (!titleOk) {
    // A subtitle on one side only: "Dune" vs "Dune: Deluxe Edition".
    const std::string_view shorter = ct.size() < bt.size() ? ct : bt;
    const std::string_view longer = ct.size() < bt.size() ? bt : ct;
    const std::string_view rawLonger = ct.size() < bt.size() ? bookTitle : clipTitle;
    titleOk = shorter.size() >= 4 && longer.substr(0, shorter.size()) == shorter &&
              longer.size() > shorter.size() && longer[shorter.size()] == ' ' &&
              (rawLonger.find(':') != std::string_view::npos || rawLonger.find(" - ") != std::string_view::npos ||
               rawLonger.find('(') != std::string_view::npos);
  }
  if (!titleOk) return false;
  const std::string ca = foldForMatch(clipAuthor);
  const std::string ba = foldForMatch(bookAuthor);
  if (ca.empty() || ba.empty()) return true;
  if (ca.find(ba) != std::string::npos || ba.find(ca) != std::string::npos) return true;
  // "Last, First" against "First Last": every word of the shorter name in the longer.
  const std::string& few = ca.size() < ba.size() ? ca : ba;
  const std::string& many = ca.size() < ba.size() ? ba : ca;
  size_t start = 0;
  while (start < few.size()) {
    size_t end = few.find(' ', start);
    if (end == std::string::npos) end = few.size();
    const std::string word = " " + few.substr(start, end - start) + " ";
    if ((" " + many + " ").find(word) == std::string::npos) return false;
    start = end + 1;
  }
  return true;
}

uint32_t passageKey(std::string_view text, const size_t prefixBytes) {
  text = trim(text);
  uint32_t hash = 2166136261u;
  size_t used = 0;
  for (const char c : text) {
    if (used >= prefixBytes) break;
    if (c == '\r') continue;
    hash = (hash ^ static_cast<unsigned char>(c)) * 16777619u;
    ++used;
  }
  return hash;
}

}  // namespace readernotes
