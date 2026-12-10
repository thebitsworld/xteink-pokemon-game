#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstdint>

#include "VanQuyenGame.h"

// Linh điền (docs/development/vanquyen-linh-dien.md): thảo dược planted in
// the động phủ grow with verified reading minutes. The season (tiết khí, from
// State::today) feeds a plant, matches it or overcomes it: in a season that
// overcomes it, a third of the days bring bad weather, and a plant whose
// element was not read for FIELD_GUARD_MINUTES that day wilts. Only days the
// game sees (a reading credit or the game opened) have weather.
namespace vanquyen {

constexpr uint8_t FIELD_FIRST_REALM = 1;                             // Trúc Cơ: one plot
constexpr uint8_t FIELD_PLOT_REALM[FIELD_PLOTS] = {1, 3, 5};         // Trúc Cơ, Nguyên Anh, Luyện Hư
constexpr uint16_t FIELD_GROW_MINUTES = 480;                         // at the plain rate
constexpr uint16_t FIELD_GROW_UNITS = FIELD_GROW_MINUTES * 2;        // FieldPlot::growth when ripe
constexpr uint8_t FIELD_HARVEST = 3;                                 // herbs a ripe plant gives
constexpr uint8_t FIELD_SAME_SEASON_EXTRA = 1;                       // harvested in its own season
constexpr uint8_t FIELD_GUARD_MINUTES = 15;                          // of the plant's element on a bad day
constexpr uint8_t FIELD_CURE_MINUTES = 30;                           // of the plant's element: a wilted plant recovers
constexpr uint8_t FIELD_DEATH_DAYS = 15;                             // wilted this long: the plant dies
constexpr uint8_t FIELD_BAD_DAY_EVERY = 3;                           // one day in three of an overcoming season

// How the season stands to a plant (ngũ hành).
enum class FieldSeason : uint8_t { Plain, Feeds, Same, Overcomes };
FieldSeason fieldSeasonFor(Element season, Element plant);
// The element that overcomes `plant` (its bad season) and the one that feeds it.
Element fieldBadSeason(Element plant);
Element fieldGoodSeason(Element plant);
// A bad-weather day for a plant of `plant` (when its season overcomes it); the same for screen and game.
bool fieldBadDay(uint32_t day, Element plant);

// Plots open now: by realm, all of them after the first Phi Thăng.
uint8_t fieldPlots(const State& state);
bool plotPlanted(const State& state, uint8_t plot);
Element plotElement(const State& state, uint8_t plot);
bool plotRipe(const State& state, uint8_t plot);
bool plotWilted(const State& state, uint8_t plot);
// Huyền Quy (thủ phủ) keeps the first plot from the weather, Hộ Sơn Trận (level 2) every plot.
bool plotGuarded(const State& state, uint8_t plot);
// Today (State::fieldDay) is a bad day for the plot's plant and it is not kept yet.
bool plotAtRisk(const State& state, uint8_t plot);
// Today is a bad day for the plot's plant (kept or not).
bool plotBadToday(const State& state, uint8_t plot);
// Days left before a wilted plant dies on `today` (0 when not wilted or the day is unknown).
uint8_t plotDaysLeft(const State& state, uint8_t plot, uint32_t today);
// Herbs a harvest gives now (0 when not ripe).
uint8_t plotYield(const State& state, uint8_t plot);

// A new day seen (`today`, the local day; 0 does nothing): the day before
// settles its weather, then a plant wilted for FIELD_DEATH_DAYS dies. True when
// the state changed. creditMinutes calls it; so does the game screen on opening.
bool settleField(State& state, uint32_t today);
// Verified minutes of a book of `element`: the plants grow, the day's guard
// and a wilted plant's cure count (called by creditMinutes after settleField).
void growField(State& state, uint16_t minutes, Element element);

// Player actions; false (state unchanged) when not allowed.
bool plantField(State& state, uint8_t plot, Element element);  // costs one herb of `element`
bool uprootField(State& state, uint8_t plot);
struct FieldHarvest {
  uint8_t herbs = 0;      // put in the store (a full store keeps fewer)
  uint8_t questItem = 0;  // 1 + quest item (a linh mộc), 0 = none
  bool wilted = false;
};
bool harvestField(State& state, uint8_t plot, FieldHarvest& out);

}  // namespace vanquyen

#endif
