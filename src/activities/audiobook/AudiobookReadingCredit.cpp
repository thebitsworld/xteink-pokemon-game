#include "AudiobookReadingCredit.h"

#if CROSSINK_AUDIOBOOK

#include <Arduino.h>
#include <Logging.h>

#include <algorithm>

#include "CrossPointSettings.h"
#include "FeatureToggles.h"
#include "activities/reader/BookReadingStats.h"
#include "activities/reader/GlobalReadingStats.h"
#include "activities/reader/ReadingStatsUtils.h"
#if defined(CROSSINK_ENABLE_POKEMON)
#include "pokemon/PokemonService.h"
#endif

void AudiobookReadingCredit::begin() {
#if defined(CROSSINK_ENABLE_POKEMON)
  // Opens the save (no tracker credit follows: no page turns here; the minutes go through creditMinutes()).
  if (features::pokemonGame()) pokemon::devicePokemonService().beginReadingSession();
#endif
}

void AudiobookReadingCredit::restartInterval() {
  ReadingStatsDateTime local;
  getCurrentLocalDailyReadingDateTime(local);  // stays invalid without a set clock: then only totals and Pokemon
  daily_.start(local, SETTINGS.clockUtcOffsetQ);
  dates_.start(local, SETTINGS.clockUtcOffsetQ);
}

void AudiobookReadingCredit::start() {
  if (running_) return;
  running_ = true;
  intervalStartMs_ = millis();
  restartInterval();
}

void AudiobookReadingCredit::acceptInterval(const uint8_t bookPercent) {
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
  pokemonSeconds_ += seconds;
  creditPokemon(bookPercent, POKEMON_CHECKPOINT_SECONDS);
}

void AudiobookReadingCredit::creditPokemon(const uint8_t bookPercent, const uint32_t minimumSeconds) {
#if defined(CROSSINK_ENABLE_POKEMON)
  if (!features::pokemonGame()) {
    pokemonSeconds_ = 0;
    return;
  }
  if (pokemonSeconds_ < minimumSeconds || pokemonSeconds_ < 60) return;
  const uint16_t minutes = static_cast<uint16_t>(std::min<uint32_t>(pokemonSeconds_ / 60, 0xFFFF));
  if (pokemon::devicePokemonService().creditMinutes(minutes, bookPercent > 100 ? 100 : bookPercent)) {
    pokemonSeconds_ -= static_cast<uint32_t>(minutes) * 60;
    LOG_INF("ABK", "Pokemon credited %u listening minute(s)", static_cast<unsigned>(minutes));
  }
#else
  (void)bookPercent;
  (void)minimumSeconds;
  pokemonSeconds_ = 0;
#endif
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

void AudiobookReadingCredit::tick(const uint8_t bookPercent) {
  if (running_ && millis() - intervalStartMs_ >= ACCEPT_EVERY_MS) acceptInterval(bookPercent);
}

void AudiobookReadingCredit::stop(const uint8_t bookPercent) {
  if (!running_) return;
  acceptInterval(bookPercent);
  running_ = false;
  commitSession();
  creditPokemon(bookPercent, 60);
}

void AudiobookReadingCredit::end(const uint8_t bookPercent) {
  stop(bookPercent);
#if defined(CROSSINK_ENABLE_POKEMON)
  if (features::pokemonGame()) pokemon::devicePokemonService().flushOnExit(millis());
#endif
}

#endif  // CROSSINK_AUDIOBOOK
