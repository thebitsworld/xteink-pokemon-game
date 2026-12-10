#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenFormation.h"

namespace vanquyen {

namespace {

uint8_t idx(const Formation f) {
  const auto i = static_cast<uint8_t>(f);
  return i < FORMATION_COUNT ? i : 0;
}

}  // namespace

uint8_t formationLevel(const State& state, const Formation f) {
  const uint8_t level = state.formations[idx(f)];
  return level > FORMATION_LEVELS ? FORMATION_LEVELS : level;
}

uint8_t formationActive(const State& state, const Formation f) {
  const uint8_t bought = formationLevel(state, f);
  uint8_t level = 0;
  while (level < bought && state.realm >= FORMATION_REALM[idx(f)][level]) ++level;
  return level;
}

uint32_t formationNextPrice(const State& state, const Formation f) {
  const uint8_t level = formationLevel(state, f);
  return level < FORMATION_LEVELS ? FORMATION_PRICE[idx(f)][level] : 0;
}

uint8_t formationNextRealm(const State& state, const Formation f) {
  const uint8_t level = formationLevel(state, f);
  return level < FORMATION_LEVELS ? FORMATION_REALM[idx(f)][level] : 0xFF;
}

bool canBuyFormation(const State& state, const Formation f) {
  const uint8_t level = formationLevel(state, f);
  return level < FORMATION_LEVELS && state.realm >= FORMATION_REALM[idx(f)][level] &&
         state.linhThach >= FORMATION_PRICE[idx(f)][level];
}

bool buyFormation(State& state, const Formation f) {
  if (!canBuyFormation(state, f)) return false;
  state.linhThach -= formationNextPrice(state, f);
  ++state.formations[idx(f)];
  return true;
}

uint8_t formationUpkeepPercent(const State& state) {
  uint8_t levels = 0;
  for (uint8_t i = 0; i < FORMATION_COUNT; ++i) {
    levels = static_cast<uint8_t>(levels + formationActive(state, static_cast<Formation>(i)));
  }
  return static_cast<uint8_t>(levels * FORMATION_UPKEEP_PERCENT);
}

uint32_t addLinhThach(State& state, const uint32_t amount) {
  const uint32_t kept = amount - amount * formationUpkeepPercent(state) / 100U;
  const uint64_t total = static_cast<uint64_t>(state.linhThach) + kept;
  state.linhThach = total > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(total);
  return kept;
}

}  // namespace vanquyen

#endif
