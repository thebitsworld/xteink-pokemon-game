#pragma once

// Listening to an audiobook counts as reading (xteink-pokemon, CROSSINK_AUDIOBOOK): the seconds actually played -
// never paused time - go to the same places a book's reading time goes. The daily counters
// (DailyReadingStats::Session, as the readers feed them), the global totals, time-of-day buckets and the reading
// history behind the streak (commitReadingSession into GlobalReadingStats, when "Track reading stats" is on), and the
// Pokemon game's reading minutes (PokemonService::creditMinutes, when the game is on).
//
// Main loop only. The player calls start() when sound begins, stop() when it pauses or ends, tick() every pass.

#if CROSSINK_AUDIOBOOK

#include <cstdint>

#include "activities/reader/DailyReadingStats.h"
#include "activities/reader/ReadingSessionStats.h"

class AudiobookReadingCredit {
 public:
  // The player opened: makes the Pokemon save ready.
  void begin();
  void start();
  void stop(uint8_t bookPercent);
  void tick(uint8_t bookPercent);
  // The player closes: stops and credits what is left.
  void end(uint8_t bookPercent);

  bool running() const { return running_; }

 private:
  static constexpr uint32_t ACCEPT_EVERY_MS = 60 * 1000;
  static constexpr uint32_t POKEMON_CHECKPOINT_SECONDS = 5 * 60;

  void acceptInterval(uint8_t bookPercent);
  void restartInterval();
  void commitSession();
  void creditPokemon(uint8_t bookPercent, uint32_t minimumSeconds);

  bool running_ = false;
  unsigned long intervalStartMs_ = 0;
  DailyReadingStats::Session daily_;
  ReadingSessionDates dates_;
  uint32_t sessionSeconds_ = 0;  // accepted and not yet committed to the global stats
  uint32_t pokemonSeconds_ = 0;  // played and not yet credited to the game
};

#endif  // CROSSINK_AUDIOBOOK
