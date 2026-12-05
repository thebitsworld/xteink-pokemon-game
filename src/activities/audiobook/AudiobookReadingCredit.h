#pragma once

// Listening to an audiobook counts as reading time in the reading stats (xteink-pokemon, CROSSINK_AUDIOBOOK): the
// seconds actually played - never paused time - go to the daily counters (DailyReadingStats::Session, as the readers
// feed them) and, per listening session, to the global totals, time-of-day buckets and the reading history behind the
// streak (commitReadingSession into GlobalReadingStats), when "Track reading stats" is on. It gives the Pokemon game
// nothing (the owner's choice: playing a book unattended would level the party).
//
// Main loop only. The session calls start() when sound begins, stop() when it pauses or ends, tick() every pass.

#if CROSSINK_AUDIOBOOK

#include <cstdint>

#include "activities/reader/DailyReadingStats.h"
#include "activities/reader/ReadingSessionStats.h"

class AudiobookReadingCredit {
 public:
  void start();
  void stop();
  void tick();

  bool running() const { return running_; }

 private:
  static constexpr uint32_t ACCEPT_EVERY_MS = 60 * 1000;

  void acceptInterval();
  void restartInterval();
  void commitSession();

  bool running_ = false;
  unsigned long intervalStartMs_ = 0;
  DailyReadingStats::Session daily_;
  ReadingSessionDates dates_;
  uint32_t sessionSeconds_ = 0;  // accepted and not yet committed to the global stats
};

#endif  // CROSSINK_AUDIOBOOK
