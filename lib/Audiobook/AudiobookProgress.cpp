#include "AudiobookProgress.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace audiobook {
namespace {
constexpr const char* HEADER = "AB1";
constexpr int FIELDS = 8;

uint64_t parseUnsigned(const std::string& s) { return std::strtoull(s.c_str(), nullptr, 10); }
}  // namespace

std::vector<BookProgress> parseProgress(const std::string& text) {
  std::vector<BookProgress> books;
  size_t start = 0;
  bool first = true;
  while (start < text.size()) {
    size_t end = text.find('\n', start);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(start, end - start);
    start = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (first) {
      first = false;
      if (line != HEADER) return books;  // an unknown format: start afresh
      continue;
    }
    std::vector<std::string> fields;
    size_t from = 0;
    while (true) {
      const size_t tab = line.find('\t', from);
      fields.push_back(line.substr(from, tab == std::string::npos ? std::string::npos : tab - from));
      if (tab == std::string::npos) break;
      from = tab + 1;
    }
    if (static_cast<int>(fields.size()) < FIELDS || fields[0].empty()) continue;
    BookProgress b;
    b.folder = fields[0];
    b.chapter = static_cast<uint16_t>(parseUnsigned(fields[1]));
    b.chapterCount = static_cast<uint16_t>(parseUnsigned(fields[2]));
    b.positionMs = static_cast<uint32_t>(parseUnsigned(fields[3]));
    b.positionByte = parseUnsigned(fields[4]);
    b.chapterMs = static_cast<uint32_t>(parseUnsigned(fields[5]));
    const uint64_t speed = parseUnsigned(fields[6]);
    b.speedIndex = speed < SPEED_COUNT ? static_cast<uint8_t>(speed) : NORMAL_SPEED_INDEX;
    b.finished = fields[7] == "1";
    upsertProgress(books, b);
  }
  return books;
}

std::string formatProgress(const std::vector<BookProgress>& books) {
  std::string out = HEADER;
  out += '\n';
  char numbers[96];
  for (const auto& b : books) {
    if (b.folder.empty() || b.folder.find_first_of("\t\n\r") != std::string::npos) continue;
    out += b.folder;
    std::snprintf(numbers, sizeof(numbers), "\t%u\t%u\t%lu\t%llu\t%lu\t%u\t%d\n", static_cast<unsigned>(b.chapter),
                  static_cast<unsigned>(b.chapterCount), static_cast<unsigned long>(b.positionMs),
                  static_cast<unsigned long long>(b.positionByte), static_cast<unsigned long>(b.chapterMs),
                  static_cast<unsigned>(b.speedIndex), b.finished ? 1 : 0);
    out += numbers;
  }
  return out;
}

void upsertProgress(std::vector<BookProgress>& books, const BookProgress& book) {
  for (auto& b : books) {
    if (b.folder == book.folder) {
      b = book;
      return;
    }
  }
  books.push_back(book);
}

const BookProgress* findProgress(const std::vector<BookProgress>& books, const std::string& folder) {
  for (const auto& b : books) {
    if (b.folder == folder) return &b;
  }
  return nullptr;
}

int bookPercent(const BookProgress& book) {
  if (book.finished) return 100;
  if (book.chapterCount == 0) return 0;
  double inChapter = 0;
  if (book.chapterMs > 0) {
    inChapter = static_cast<double>(book.positionMs) / static_cast<double>(book.chapterMs);
    if (inChapter > 1) inChapter = 1;
  }
  const double done = (static_cast<double>(book.chapter) + inChapter) / static_cast<double>(book.chapterCount);
  int percent = static_cast<int>(done * 100.0);
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  return percent;
}

void formatClock(const uint32_t ms, char* out, const size_t size) {
  const uint32_t total = ms / 1000;
  const uint32_t h = total / 3600, m = (total / 60) % 60, s = total % 60;
  if (h > 0) {
    std::snprintf(out, size, "%lu:%02lu:%02lu", static_cast<unsigned long>(h), static_cast<unsigned long>(m),
                  static_cast<unsigned long>(s));
  } else {
    std::snprintf(out, size, "%lu:%02lu", static_cast<unsigned long>(m), static_cast<unsigned long>(s));
  }
}

bool isMp3Name(const char* name) {
  if (!name || name[0] == '.') return false;
  const size_t n = std::strlen(name);
  if (n < 5) return false;
  const char* ext = name + n - 4;
  return ext[0] == '.' && (ext[1] == 'm' || ext[1] == 'M') && (ext[2] == 'p' || ext[2] == 'P') && ext[3] == '3';
}

std::string chapterTitle(const std::string& fileName) {
  return isMp3Name(fileName.c_str()) ? fileName.substr(0, fileName.size() - 4) : fileName;
}

void formatSpeed(const uint8_t index, char* out, const size_t size) {
  const float speed = speedAt(index);
  const int hundredths = static_cast<int>(speed * 100.0f + 0.5f);
  if (hundredths % 10 == 0) {
    std::snprintf(out, size, "%d.%dx", hundredths / 100, (hundredths / 10) % 10);
  } else {
    std::snprintf(out, size, "%d.%02dx", hundredths / 100, hundredths % 100);
  }
}

uint32_t sleepTimerMinutes(const SleepTimer timer) {
  switch (timer) {
    case SleepTimer::Min15:
      return 15;
    case SleepTimer::Min30:
      return 30;
    case SleepTimer::Min60:
      return 60;
    default:
      return 0;
  }
}

}  // namespace audiobook
