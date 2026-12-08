#include "AudiobookReadingCredit.h"

#if CROSSINK_AUDIOBOOK

#include <Arduino.h>
#include <Logging.h>

#include "CrossPointSettings.h"
#include "activities/reader/BookReadingStats.h"
#include "activities/reader/GlobalReadingStats.h"
#include "activities/reader/ReadingStatsUtils.h"

void AudiobookReadingCredit::restartInterval() {
  ReadingStatsDateTime local;
  getCurrentLocalDailyReadingDateTime(local);  // stays invalid without a set clock: then only the totals
  daily_.start(local, SETTINGS.clockUtcOffsetQ);
  dates_.start(local, SETTINGS.clockUtcOffsetQ);
}

void AudiobookReadingCredit::start() {
  if (running_) return;
  running_ = true;
  intervalStartMs_ = millis();
  restartInterval();
}

void AudiobookReadingCredit::acceptInterval() {
  const unsigned long now = millis();
  const uint32_t seconds = static_cast<uint32_t>((now - intervalStartMs_) / 1000);
  if (seconds == 0) return;
  intervalStartMs_ += seconds * 1000UL;  // the part of a second carries over
  ReadingStatsDateTime end;
  getCurrentLocalDailyReadingDateTime(end);
  if (SETTINGS.shouldTrackReadingStats()) {
    dates_.accept(end, SETTINGS.clockUtcOffsetQ, seconds);
    if (!daily_.accept(end, SETTINGS.clockUtcOffsetQ, seconds, sessionSeconds_ + seconds)) {
      LOG_ERR("ABK", "Cannot record listening time in the daily counters");
    }
    sessionSeconds_ += seconds;
  }
  daily_.start(end, SETTINGS.clockUtcOffsetQ);
  dates_.start(end, SETTINGS.clockUtcOffsetQ);
}

void AudiobookReadingCredit::commitSession() {
  if (sessionSeconds_ > 0 && SETTINGS.shouldTrackReadingStats()) {
    GlobalReadingStats global = GlobalReadingStats::load();
    BookReadingStats book;  // an audiobook has no per-book stats file; only the global side is kept
    commitReadingSession(book, global, sessionSeconds_, &dates_);
    if (!global.save()) LOG_ERR("ABK", "Cannot save the reading stats");
    if (!DailyReadingStats::flush()) LOG_ERR("ABK", "Cannot save the daily counters");
    LOG_INF("ABK", "Listening session: %u s", static_cast<unsigned>(sessionSeconds_));
  }
  sessionSeconds_ = 0;
  dates_.reset();
  daily_.reset();
}

void AudiobookReadingCredit::tick() {
  if (running_ && millis() - intervalStartMs_ >= ACCEPT_EVERY_MS) acceptInterval();
}

void AudiobookReadingCredit::stop() {
  if (!running_) return;
  acceptInterval();
  running_ = false;
  commitSession();
}

#endif  // CROSSINK_AUDIOBOOK
