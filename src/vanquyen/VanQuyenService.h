#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#if !defined(CROSSINK_ENABLE_POKEMON)
#error "Vạn Quyển reuses the Pokemon game's verified reading tracker: build it with CROSSINK_ENABLE_POKEMON"
#endif

#include <PokemonTracker.h>
#include <VanQuyenGame.h>

#include <string>

namespace vanquyen {

enum class LoadStatus : uint8_t { Ok, Fresh, Error };

// Owns the save and turns verified reading minutes (the same rule as the
// Pokemon game: a page turned in the last five minutes) into linh khí.
// The readers reach it through reading_companions (src/ReadingCompanions.h).
class VanQuyenService {
 public:
  VanQuyenService() : tracker_(&VanQuyenService::creditFromTracker, this) {}

  void beginReadingSession(const std::string& bookPath);
  void setBookProgressPercent(uint8_t percent);
  void onSuccessfulPageTurn(uint32_t nowMs);
  void checkpointIfDue(uint32_t nowMs);
  void flushOnExit(uint32_t nowMs);
  uint32_t sessionCreditedSeconds() const { return sessionActive_ ? tracker_.creditedSeconds() : 0; }

  // Current state; Fresh = no save yet (a zero state is returned).
  LoadStatus load(State& out);
  // Breaks through to the next realm when allowed; saves on success.
  bool breakthrough(State& out);

  // Seam for tests and the tracker: credit whole verified minutes.
  bool creditMinutes(uint16_t minutes, uint8_t bookProgressPercent);

 private:
  static bool creditFromTracker(void* context, uint16_t minutes, uint8_t bookProgressPercent);
  bool ensureLoaded();
  bool save(const State& state);

  pokemon::PokemonTracker tracker_;
  State state_{};
  bool loaded_ = false;
  bool sessionActive_ = false;
  uint32_t bookHash_ = 0;
  Element element_ = Element::Kim;
  uint8_t lastPercent_ = 0;
};

VanQuyenService& deviceVanQuyenService();

}  // namespace vanquyen

#endif
