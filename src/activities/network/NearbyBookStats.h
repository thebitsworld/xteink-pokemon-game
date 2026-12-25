#pragma once

#include <NearbySyncCodec.h>

#include <algorithm>

#include "activities/reader/BookReadingStats.h"

// The per-book stats of "Sync with Nearby Reader", between BookReadingStats and what travels.
namespace nearby_book_stats {

static_assert(nearby_sync::BOOK_STATS_TIME_BUCKETS == READING_TIME_BUCKET_COUNT, "book stats wire layout");
static_assert(nearby_sync::BOOK_STATS_WEEKDAYS == READING_DAY_OF_WEEK_COUNT, "book stats wire layout");

inline nearby_sync::WireDate toWire(const ReadingStatsDate& date) {
  return date.isValid() ? nearby_sync::WireDate{date.year, date.month, date.day} : nearby_sync::WireDate{};
}

inline ReadingStatsDate fromWire(const nearby_sync::WireDate& date) {
  ReadingStatsDate out;
  if (date.valid()) {
    out.year = date.year;
    out.month = date.month;
    out.day = date.day;
  }
  return out;
}

inline nearby_sync::BookStatsWire toWire(const BookReadingStats& stats) {
  nearby_sync::BookStatsWire wire;
  wire.sessionCount = stats.sessionCount;
  wire.totalReadingSeconds = stats.totalReadingSeconds;
  wire.totalPagesTurned = stats.totalPagesTurned;
  wire.isCompleted = stats.isCompleted;
  wire.avgSecondsPerForwardPage = stats.avgSecondsPerForwardPage;
  wire.paceSampleCount = stats.paceSampleCount;
  wire.estimatedTimeLeftSeconds = stats.estimatedTimeLeftSeconds;
  wire.startDateManual = stats.startDateManual;
  wire.finishedDateManual = stats.finishedDateManual;
  wire.startDate = toWire(stats.startDate);
  wire.finishedDate = toWire(stats.finishedDate);
  std::copy(stats.timeOfDaySeconds.begin(), stats.timeOfDaySeconds.end(), wire.timeOfDaySeconds.begin());
  std::copy(stats.dayOfWeekSeconds.begin(), stats.dayOfWeekSeconds.end(), wire.dayOfWeekSeconds.begin());
  return wire;
}

// Takes over what a received book brings: completion, dates, pace and the time-left estimate. Sessions, time, pages,
// their buckets and the counter ID are not touched, as the sync server gets them as this reader's own reading. Returns
// false when nothing changed.
inline bool receive(BookReadingStats& stats, const nearby_sync::BookStatsWire& incoming) {
  const nearby_sync::BookStatsWire local = toWire(stats);
  const nearby_sync::BookStatsWire merged = nearby_sync::mergeBookStats(local, incoming);
  if (merged == local) return false;
  if (merged.avgSecondsPerForwardPage != local.avgSecondsPerForwardPage ||
      merged.paceSampleCount != local.paceSampleCount) {
    stats.paceFractionMillis = 0;  // does not travel
  }
  stats.isCompleted = merged.isCompleted;
  stats.avgSecondsPerForwardPage = merged.avgSecondsPerForwardPage;
  stats.paceSampleCount = merged.paceSampleCount;
  stats.estimatedTimeLeftSeconds = merged.estimatedTimeLeftSeconds;
  stats.startDateManual = merged.startDateManual;
  stats.finishedDateManual = merged.finishedDateManual;
  stats.startDate = fromWire(merged.startDate);
  stats.finishedDate = fromWire(merged.finishedDate);
  return true;
}

}  // namespace nearby_book_stats
