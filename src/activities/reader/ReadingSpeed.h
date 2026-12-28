#pragma once

#include <cstdint>

// Words per minute of an EPUB: the words and the time of the pages read, added up. Only pages the reader turned
// forward themself after reading them count (EpubReaderActivity::pageTurn).
struct ReadingSpeed {
  static constexpr uint32_t MIN_PAGE_WORDS = 15;  // headings and pages of pictures say nothing about the pace
  static constexpr uint32_t MAX_WPM = 1500;      // faster is leafing through
  static constexpr uint16_t MIN_PAGES = 3;
  static constexpr uint32_t MIN_WORDS = 60;

  uint32_t words = 0;
  uint32_t seconds = 0;
  uint16_t pages = 0;

  void record(const uint32_t pageWords, const uint32_t pageSeconds) {
    if (pageWords < MIN_PAGE_WORDS || pageSeconds == 0) return;
    if (uint64_t{pageWords} * 60 > uint64_t{pageSeconds} * MAX_WPM) return;
    add({pageWords, pageSeconds, 1});
  }

  void add(const ReadingSpeed& other) {
    if (other.words > UINT32_MAX - words || other.seconds > UINT32_MAX - seconds) return;
    words += other.words;
    seconds += other.seconds;
    pages = other.pages > UINT16_MAX - pages ? UINT16_MAX : static_cast<uint16_t>(pages + other.pages);
  }

  // 0 while too little has been read to tell.
  uint32_t wordsPerMinute() const {
    if (pages < MIN_PAGES || words < MIN_WORDS || seconds == 0) return 0;
    const uint64_t rounded = (uint64_t{words} * 60 + seconds / 2) / seconds;
    return rounded == 0 ? 1 : rounded > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(rounded);
  }
};

// Counts the words of a laid-out page. The layout cuts a word at a change of style and at a hyphen it put in to wrap
// the line, so this counts where words start, not the pieces.
class ReadingSpeedWordCounter {
  uint32_t words_ = 0;
  bool inWord_ = false;
  bool wrapped_ = false;  // the last piece ended with a hyphen of the layout

 public:
  void beginLine() {
    if (!wrapped_) inWord_ = false;
  }
  void addPiece(const bool spaceBefore, const bool hasLetters, const bool insertedHyphen) {
    if (spaceBefore) inWord_ = false;
    if (!hasLetters) return;
    if (!inWord_) ++words_;
    inWord_ = true;
    wrapped_ = insertedHyphen;
  }
  uint32_t words() const { return words_; }
};

// Scripts written without spaces between words (Chinese, Japanese, Thai, Lao, Khmer, Burmese): not measured.
constexpr bool readingSpeedUnspacedScript(const uint32_t cp) {
  return (cp >= 0x0E00 && cp <= 0x0EFF) || (cp >= 0x1000 && cp <= 0x109F) || (cp >= 0x1780 && cp <= 0x17FF) ||
         (cp >= 0x3040 && cp <= 0x312F) || (cp >= 0x31A0 && cp <= 0x31FF) || (cp >= 0x3400 && cp <= 0x9FFF) ||
         (cp >= 0xF900 && cp <= 0xFAFF) || (cp >= 0xFF66 && cp <= 0xFF9F) || (cp >= 0x20000 && cp <= 0x323AF);
}

// The book's totals on the card: version, words, seconds, pages (little-endian), then the sum of those bytes.
namespace reading_speed_file {
constexpr const char* NAME = "/reading_speed.bin";
constexpr uint8_t VERSION = 1;
constexpr int SIZE = 12;

constexpr uint8_t checksum(const uint8_t (&data)[SIZE]) {
  uint8_t sum = 0x5A;
  for (int i = 0; i < SIZE - 1; ++i) sum = static_cast<uint8_t>(sum + data[i]);
  return sum;
}

constexpr void encode(const ReadingSpeed& speed, uint8_t (&data)[SIZE]) {
  data[0] = VERSION;
  for (int i = 0; i < 4; ++i) {
    data[1 + i] = static_cast<uint8_t>(speed.words >> (8 * i));
    data[5 + i] = static_cast<uint8_t>(speed.seconds >> (8 * i));
  }
  data[9] = static_cast<uint8_t>(speed.pages);
  data[10] = static_cast<uint8_t>(speed.pages >> 8);
  data[11] = checksum(data);
}

constexpr bool decode(const uint8_t (&data)[SIZE], ReadingSpeed& speed) {
  if (data[0] != VERSION || data[11] != checksum(data)) return false;
  speed = {};
  for (int i = 0; i < 4; ++i) {
    speed.words |= static_cast<uint32_t>(data[1 + i]) << (8 * i);
    speed.seconds |= static_cast<uint32_t>(data[5 + i]) << (8 * i);
  }
  speed.pages = static_cast<uint16_t>(data[9] | (data[10] << 8));
  return true;
}
}  // namespace reading_speed_file
