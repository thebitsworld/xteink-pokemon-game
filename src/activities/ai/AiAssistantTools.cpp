#include "AiAssistantTools.h"

#if CROSSINK_AI_VOICE

#include <Epub.h>
#include <Epub/htmlEntities.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "AiAssistantActivity.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "activities/reader/EpubReaderUtils.h"

#if CROSSINK_DESK
#include <DeskWeather.h>
#include <HalClock.h>
#include <Lunar.h>

#include "activities/desk/DeskWeatherService.h"
#endif

namespace aitools {
namespace {

// The text starts at most this far before the reading position (at a line start), and is given in parts this long.
constexpr size_t kTextBefore = 600;
constexpr size_t kPartBytes = 2400;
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

// XHTML to plain text: tags dropped (block ends become line breaks), <head>/<script>/<style> skipped, entities
// decoded, runs of white space folded.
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

// Moves `at` forward to the start of a UTF-8 character.
size_t utf8Start(const std::string& s, size_t at) {
  while (at < s.size() && (static_cast<unsigned char>(s[at]) & 0xC0) == 0x80) ++at;
  return at;
}

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// Calls fn(title, author, path) for every book in the library index; fn returns false to stop.
template <typename Fn>
bool forEachBook(Fn fn) {
  library::LibraryIndexFile index;
  if (!index.open(library::libraryIndexPath())) return false;
  library::ClixRecord record;
  std::string title, author;
  for (uint16_t i = 0; i < index.bookCount(); ++i) {
    if (!index.readRecord(i, record) || !index.readDisplayText(record, title, author)) continue;
    if (!fn(title, author, record, index)) break;
  }
  return true;
}

// The chapter at `spine` as plain text into book->chapterText (and its title into book->chapter).
bool readChapter(const Epub& epub, const int spine, AiBookContext* book, std::string* why) {
  size_t size = 0;
  uint8_t* html = epub.readItemContentsToBytes(epub.getSpineItem(spine).href, &size);
  if (html == nullptr || size > kMaxChapterBytes) {
    std::free(html);
    *why = "The chapter's text could not be read.";
    return false;
  }
  book->chapterText = htmlText(reinterpret_cast<const char*>(html), size);
  std::free(html);
  book->spine = spine;
  const int tocIndex = epub.getTocIndexForSpineIndex(spine);
  if (tocIndex >= 0) book->chapter = epub.getTocItem(tocIndex).title;
  return true;
}

}  // namespace

bool loadLastBook(AiBookContext* out, std::string* why) {
  const std::string path = APP_STATE.openEpubPath;
  if (path.empty() || !FsHelpers::hasEpubExtension(path) || !Storage.exists(path.c_str())) {
    *why = "No book has been read yet (only EPUB books can be read by the assistant).";
    return false;
  }
  Epub epub(path, "/.crosspoint");
  if (!epub.load(false, true)) {
    *why = "The last book could not be opened.";
    return false;
  }
  out->title = epub.getTitle();
  out->author = epub.getAuthor();
  out->path = path;
  EpubReaderUtils::Progress progress;
  const bool haveProgress = EpubReaderUtils::loadProgress(epub, progress, "AIBK");
  const int spine = haveProgress ? std::clamp(progress.spineIndex, 0, std::max(0, epub.getSpineItemsCount() - 1)) : 0;
  out->page = haveProgress ? progress.pageNumber + 1 : 1;
  if (!readChapter(epub, spine, out, why)) return false;
  // Where in the chapter the reader is, as a share of its pages; the text starts at the line before it.
  const float at = haveProgress && progress.hasPageCount && progress.pageCount > 0
                       ? std::clamp(static_cast<float>(progress.pageNumber) / progress.pageCount, 0.0f, 1.0f)
                       : 0.0f;
  const std::string& text = out->chapterText;
  size_t from = static_cast<size_t>(at * text.size());
  const size_t floor = from > kTextBefore ? from - kTextBefore : 0;
  while (from > floor && text[from - 1] != '\n') --from;
  out->readTo = utf8Start(text, from);
  out->fromLastBook = true;
  nextPart(out);
  return true;
}

bool nextPart(AiBookContext* book) {
  if (book->readTo >= book->chapterText.size()) {  // the chapter is done: the next one
    Epub epub(book->path, "/.crosspoint");
    std::string why;
    if (!epub.load(false, true) || book->spine + 1 >= epub.getSpineItemsCount() ||
        !readChapter(epub, book->spine + 1, book, &why)) {
      book->pageText.clear();
      return false;
    }
    book->readTo = 0;
  }
  const std::string& text = book->chapterText;
  const size_t from = book->readTo;
  size_t to = std::min(text.size(), from + kPartBytes);
  // End on a line or a sentence when one is near.
  if (to < text.size()) {
    for (size_t i = to; i > from + kPartBytes / 2; --i) {
      const char c = text[i - 1];
      if (c == '\n' || ((c == '.' || c == '!' || c == '?') && text[i] == ' ')) {
        to = i;
        break;
      }
    }
  }
  to = utf8Start(text, to);
  book->pageText = text.substr(from, to - from);
  book->readTo = to;
  return true;
}

std::string listBooks(const std::string& query) {
  const std::string q = lower(query);
  std::string list;
  int shown = 0, total = 0;
  const bool ok = forEachBook([&](const std::string& title, const std::string& author, const library::ClixRecord&,
                                  library::LibraryIndexFile&) {
    if (!q.empty() && lower(title).find(q) == std::string::npos && lower(author).find(q) == std::string::npos) {
      return true;
    }
    ++total;
    if (shown < 40) {
      list += "- " + title + (author.empty() ? "" : " (" + author + ")") + "\n";
      ++shown;
    }
    return true;
  });
  if (!ok) return "The library has not been indexed yet: open the Library tab once.";
  if (total == 0) return q.empty() ? "The library is empty." : "No book matches \"" + query + "\".";
  char head[64];
  std::snprintf(head, sizeof(head), "%d book(s)%s:\n", total, total > shown ? ", the first 40" : "");
  return head + list;
}

bool findBook(const std::string& title, std::string* path, std::string* shownTitle) {
  const std::string q = lower(title);
  if (q.empty()) return false;
  size_t best = SIZE_MAX;
  forEachBook([&](const std::string& t, const std::string&, const library::ClixRecord& record,
                  library::LibraryIndexFile& index) {
    const std::string lt = lower(t);
    if (lt.find(q) == std::string::npos) return true;
    // The closest match: the shortest title that contains the words asked for.
    if (lt.size() < best) {
      std::string p;
      if (index.readPath(record, p)) {
        best = lt.size();
        *path = p;
        *shownTitle = t;
      }
    }
    return lt.size() != q.size();  // an exact title ends the search
  });
  return best != SIZE_MAX;
}

std::string weather(bool* error) {
#if CROSSINK_DESK
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  uint32_t now = 0;
  if (halClock.getDateTime(y, mo, d, h, mi)) {
    const int32_t days = desk::julianDay(d, mo, y) - 2440588;  // 1970-01-01
    if (days >= 0) now = static_cast<uint32_t>(days) * 86400u + h * 3600u + mi * 60u;
  }
  deskweather::Config cfg;
  deskweather::loadConfig(cfg);
  desk::WeatherReport w;
  const bool cached = deskweather::loadCache(w) && w.valid && now >= w.fetchedAt && now - w.fetchedAt < 3600;
  if (!cached) {
    const deskweather::Result r = deskweather::refresh(cfg, w, now, true);
    if (r != deskweather::Result::Ok || !w.valid) {
      *error = true;
      return std::string("The weather could not be fetched: ") + deskweather::resultText(r);
    }
  }
  char text[760];
  // Where it is for: the city set for Desk, or the place found from the connection's IP address.
  const char* place = cfg.place.name[0] ? cfg.place.name : (cfg.city[0] ? cfg.city : "an unknown place");
  int n = std::snprintf(text, sizeof(text),
                        "Place: %s (%s). Weather now: %s, %d C (today %d to %d C).", place,
                        cfg.city[0] ? "the city set in Settings > System > Desk"
                                    : "found from the internet connection's IP address, may be approximate; a city "
                                      "can be set in Settings > System > Desk",
                        desk::skyLabel(w.sky), w.tempC, w.tempMin, w.tempMax);
  if (w.aqi >= 0 && n < static_cast<int>(sizeof(text))) {
    n += std::snprintf(text + n, sizeof(text) - n, " Air quality: US AQI %d, PM2.5 %d.", w.aqi, w.pm25);
  }
  if (n < static_cast<int>(sizeof(text))) n += std::snprintf(text + n, sizeof(text) - n, " Next hours:");
  for (int i = 1; i < desk::kForecastHours && n < static_cast<int>(sizeof(text)); i += 2) {
    n += std::snprintf(text + n, sizeof(text) - n, " %02d:00 %s %d C;", (w.firstHour + i) % 24,
                       desk::skyLabel(w.hourly[i]), w.hourlyTemp[i]);
  }
  return text;
#else
  *error = true;
  return "This reader has no weather service.";
#endif
}

std::string localTime(bool* error) {
#if CROSSINK_DESK
  uint16_t y = 0;
  uint8_t mo = 0, d = 0, h = 0, mi = 0;
  if (!halClock.getDateTime(y, mo, d, h, mi) || y < 2024) {
    *error = true;
    return "The reader's clock is not set.";
  }
  // The UTC offset in quarter hours, biased by 48 (as HalClock::formatTime reads it).
  const int offset = (std::min<int>(SETTINGS.clockUtcOffsetQ, 104) - 48) * 15;
  int64_t days = desk::julianDay(d, mo, y);
  int minutes = h * 60 + mi + offset;
  while (minutes < 0) {
    minutes += 1440;
    --days;
  }
  while (minutes >= 1440) {
    minutes -= 1440;
    ++days;
  }
  // Back from the Julian day number to a calendar date (Fliegel and Van Flandern).
  int64_t l = days + 68569;
  const int64_t n = 4 * l / 146097;
  l -= (146097 * n + 3) / 4;
  const int64_t i = 4000 * (l + 1) / 1461001;
  l = l - 1461 * i / 4 + 31;
  const int64_t j = 80 * l / 2447;
  const int day = static_cast<int>(l - 2447 * j / 80);
  l = j / 11;
  const int month = static_cast<int>(j + 2 - 12 * l);
  const int year = static_cast<int>(100 * (n - 49) + i + l);
  static const char* const kWeekdays[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
  char text[160];
  std::snprintf(text, sizeof(text), "Local time on the reader: %s %04d-%02d-%02d %02d:%02d (UTC%c%d:%02d).",
                kWeekdays[days % 7], year, month, day, minutes / 60, minutes % 60, offset < 0 ? '-' : '+',
                std::abs(offset) / 60, std::abs(offset) % 60);
  return text;
#else
  *error = true;
  return "This reader cannot tell the time.";
#endif
}

}  // namespace aitools

#endif  // CROSSINK_AI_VOICE
