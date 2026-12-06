#pragma once
#include "ReadingStatsUtils.h"
#include "StatsCounterId.h"

// Separate, device-local cumulative counters. No historical totals are backfilled.
namespace DailyReadingStats {
struct Counter {
  uint32_t seconds = 0;
  uint32_t uploaded = 0;
};
// Legacy directory; storage resolves it to daily_reading_<reader>.
constexpr const char* DIRECTORY = "/.crosspoint/daily_reading";
bool read(uint32_t day, Counter& counter);
bool write(uint32_t day, const Counter& counter);
bool record(uint32_t day, uint32_t seconds, bool allowCheckpoint = true);
bool checkpointIfDue();
bool flush();
bool counterId(StatsCounterId& id);
// Streams cumulative daily totals; acknowledges only successful callbacks. No file stays open during upload.
bool uploadPending(bool (*upload)(void*, uint32_t day, uint32_t seconds), void* context);
// Call after successful sync. Keeps current/previous/future months and any unsynced or uncertain data.
bool pruneSyncedMonths(const ReadingStatsDate& today);
// Seconds for one day, including accepted seconds not yet checkpointed to SD.
bool secondsFor(uint32_t day, uint32_t& seconds);

// Today plus a 7-calendar-day average. Days without reading count as zero.
struct Summary {
  bool hasToday = false;
  bool hasSevenDayAverage = false;
  uint32_t todaySeconds = 0;
  uint32_t sevenDayAverageSeconds = 0;
};
Summary summarize(uint32_t today);

// xteink-pokemon (PLAN 33): the last `count` days ending with `lastDay` (out[0] the oldest, out[count - 1] lastDay),
// seconds read on each, from the monthly files (one read per month) and the time not yet checkpointed. Days before
// the first day index read as zero. False when a month cannot be read (its days stay zero).
constexpr uint8_t RECENT_DAYS = 30;
bool secondsForDays(uint32_t lastDay, uint8_t count, uint32_t* out);

// Totals over such a run of days, for the 30-day chart.
struct RecentSummary {
  uint32_t totalSeconds = 0;
  uint32_t bestSeconds = 0;
  uint8_t daysRead = 0;  // days with at least a minute
  uint32_t averageSeconds = 0;  // over all `count` days, days without reading as zero
};
RecentSummary summarizeDays(const uint32_t* seconds, uint8_t count);
// The chart's top line in minutes: the best day rounded up to 15, 30, 60, then whole hours (at least 15).
uint32_t chartScaleMinutes(uint32_t bestSeconds);

// Clock capture is paired with the existing page timer, including its pauses.
// At most nine one-second dates can precede the existing 10-second session floor.
class Session {
  struct Day {
    uint32_t day = 0;
    uint32_t seconds = 0;
  };
  Day pending[10]{};
  uint8_t pendingCount = 0;
  ReadingStatsDateTime startTime{};
  uint8_t offset = 255;

 public:
  void reset() { pendingCount = 0; }
  void start(const ReadingStatsDateTime& local, uint8_t utcOffset) {
    startTime = local;
    offset = utcOffset;
  }
  bool accept(const ReadingStatsDateTime& end, uint8_t utcOffset, uint32_t seconds, uint32_t sessionSeconds,
              bool allowCheckpoint = true);
};
}  // namespace DailyReadingStats
