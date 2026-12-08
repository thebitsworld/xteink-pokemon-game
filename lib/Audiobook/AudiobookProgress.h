#pragma once

// The audiobook player's pure helpers (xteink-pokemon): the saved positions file, the speeds and sleep timer
// choices, and the labels the screens show. No I/O here; host tests in test/audiobook.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace audiobook {

// One book's saved place. A book is one folder under /audiobooks; each .mp3 in it is a chapter, in natural order.
struct BookProgress {
  std::string folder;         // the folder's name (not the path)
  uint16_t chapter = 0;       // 0-based
  uint16_t chapterCount = 0;  // when saved
  uint32_t positionMs = 0;    // in the chapter
  uint64_t positionByte = 0;  // the MP3 frame at positionMs in the chapter's file; 0 = unknown (seek by time)
  uint32_t chapterMs = 0;     // the chapter's length when saved; 0 = unknown
  uint8_t speedIndex = 1;     // into SPEEDS
  bool finished = false;      // the last chapter played to its end
};

// The file holding every book's place: "AB1" on the first line, then one tab-separated line per book.
inline constexpr const char* PROGRESS_FILE = "/.crosspoint/audiobooks.txt";

std::vector<BookProgress> parseProgress(const std::string& text);
std::string formatProgress(const std::vector<BookProgress>& books);
// Replaces the entry with the same folder, or adds it.
void upsertProgress(std::vector<BookProgress>& books, const BookProgress& book);
const BookProgress* findProgress(const std::vector<BookProgress>& books, const std::string& folder);

// Percent of the book heard, from the chapter and the place in it (chapters taken as equally long). 0..100.
int bookPercent(const BookProgress& book);

// "4:05", "1:02:09"
void formatClock(uint32_t ms, char* out, size_t size);

// .mp3, any case, not a macOS "._" sidecar.
bool isMp3Name(const char* name);
// The file name without ".mp3": the chapter's name on the screen.
std::string chapterTitle(const std::string& fileName);

inline constexpr float SPEEDS[] = {0.8f, 1.0f, 1.2f, 1.5f, 1.75f, 2.0f};
inline constexpr uint8_t SPEED_COUNT = sizeof(SPEEDS) / sizeof(SPEEDS[0]);
inline constexpr uint8_t NORMAL_SPEED_INDEX = 1;
inline float speedAt(const uint8_t index) {
  return index < SPEED_COUNT ? SPEEDS[index] : SPEEDS[NORMAL_SPEED_INDEX];
}
// "1.0x", "1.75x"
void formatSpeed(uint8_t index, char* out, size_t size);

enum class SleepTimer : uint8_t { Off, Min15, Min30, Min60, EndOfChapter };
inline constexpr uint8_t SLEEP_TIMER_COUNT = 5;
// Minutes for the timed choices, 0 for Off and EndOfChapter.
uint32_t sleepTimerMinutes(SleepTimer timer);

}  // namespace audiobook
