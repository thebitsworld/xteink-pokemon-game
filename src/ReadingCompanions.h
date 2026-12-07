#pragma once

#include <cstdint>
#include <string>

#include "FeatureToggles.h"
#if defined(CROSSINK_ENABLE_POKEMON)
#include "pokemon/PokemonService.h"
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
#include "vanquyen/VanQuyenService.h"
#endif

// The reading games (Pokemon, Vạn Quyển) as one set of hooks for the readers.
// Each game gets the calls only while its switch is on; both can be on, and
// each commits its own credit (one failing does not stop the other).
namespace reading_companions {

inline void beginSession(const std::string& bookPath, const std::string& bookTitle) {
#if defined(CROSSINK_ENABLE_POKEMON)
  // Returns false when there's no starter yet (party empty) or the save isn't
  // ready - both routine, not worth logging; PokemonService itself already
  // logs the one real failure case (store I/O error).
  if (features::pokemonGame()) pokemon::devicePokemonService().beginReadingSession();
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  if (features::vanQuyen()) vanquyen::deviceVanQuyenService().beginReadingSession(bookPath, bookTitle);
#endif
  (void)bookPath;
  (void)bookTitle;
}

// A page the reader turned by hand (never auto page turn) has rendered.
inline void pageTurned(const uint8_t bookProgressPercent, const uint32_t nowMs) {
#if defined(CROSSINK_ENABLE_POKEMON)
  if (features::pokemonGame()) {
    auto& service = pokemon::devicePokemonService();
    service.setBookProgressPercent(bookProgressPercent);
    service.onSuccessfulPageTurn(nowMs);
  }
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  if (features::vanQuyen()) {
    auto& service = vanquyen::deviceVanQuyenService();
    service.setBookProgressPercent(bookProgressPercent);
    service.onSuccessfulPageTurn(nowMs);
  }
#endif
  (void)bookProgressPercent;
  (void)nowMs;
}

inline void checkpointIfDue(const uint32_t nowMs) {
#if defined(CROSSINK_ENABLE_POKEMON)
  if (features::pokemonGame()) pokemon::devicePokemonService().checkpointIfDue(nowMs);
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  if (features::vanQuyen()) vanquyen::deviceVanQuyenService().checkpointIfDue(nowMs);
#endif
  (void)nowMs;
}

inline void flushOnExit(const uint32_t nowMs) {
#if defined(CROSSINK_ENABLE_POKEMON)
  if (features::pokemonGame()) pokemon::devicePokemonService().flushOnExit(nowMs);
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  if (features::vanQuyen()) vanquyen::deviceVanQuyenService().flushOnExit(nowMs);
#endif
  (void)nowMs;
}

// True when some reading game takes credit, i.e. the readers need their hooks.
inline bool anyActive() { return features::pokemonGame() || features::vanQuyen(); }

}  // namespace reading_companions
