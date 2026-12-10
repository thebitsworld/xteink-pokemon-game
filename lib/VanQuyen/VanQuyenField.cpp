#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenField.h"

#include <algorithm>

#include "VanQuyenFormation.h"
#include "VanQuyenSect.h"

namespace vanquyen {

namespace {

// Ngũ hành by Element (Kim, Mộc, Thủy, Hỏa, Thổ): the element each one feeds
// (tương sinh) and the one it overcomes (tương khắc).
constexpr Element FEEDS[ELEMENT_COUNT] = {Element::Thuy, Element::Hoa, Element::Moc, Element::Tho, Element::Kim};
constexpr Element OVERCOMES[ELEMENT_COUNT] = {Element::Moc, Element::Tho, Element::Hoa, Element::Kim, Element::Thuy};

uint8_t idx(const Element e) {
  const auto i = static_cast<uint8_t>(e);
  return i < ELEMENT_COUNT ? i : 0;
}

bool validPlot(const State& state, const uint8_t plot) { return plot < fieldPlots(state); }

void clearPlot(FieldPlot& p) { p = FieldPlot{}; }

}  // namespace

FieldSeason fieldSeasonFor(const Element season, const Element plant) {
  if (season == plant) return FieldSeason::Same;
  if (FEEDS[idx(season)] == plant) return FieldSeason::Feeds;
  if (OVERCOMES[idx(season)] == plant) return FieldSeason::Overcomes;
  return FieldSeason::Plain;
}

Element fieldBadSeason(const Element plant) {
  for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
    if (OVERCOMES[e] == plant) return static_cast<Element>(e);
  }
  return Element::Kim;
}

Element fieldGoodSeason(const Element plant) {
  for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
    if (FEEDS[e] == plant) return static_cast<Element>(e);
  }
  return Element::Kim;
}

bool fieldBadDay(const uint32_t day, const Element plant) {
  if (day == 0) return false;
  // A fixed mix of the day and the element (murmur3's finaliser), so the screen can tell it in the
  // morning and each element has its own bad days.
  uint32_t h = day ^ (static_cast<uint32_t>(idx(plant)) + 1U) * 0x9E3779B9U;
  h ^= h >> 16;
  h *= 0x85EBCA6BU;
  h ^= h >> 13;
  h *= 0xC2B2AE35U;
  h ^= h >> 16;
  return h % FIELD_BAD_DAY_EVERY == 0;
}

uint8_t fieldPlots(const State& state) {
  if (state.lives > 0) return FIELD_PLOTS;
  uint8_t n = 0;
  for (const uint8_t realm : FIELD_PLOT_REALM) {
    if (state.realm >= realm) ++n;
  }
  return n;
}

bool plotPlanted(const State& state, const uint8_t plot) {
  return plot < FIELD_PLOTS && state.field[plot].element != 0;
}

Element plotElement(const State& state, const uint8_t plot) {
  return plotPlanted(state, plot) ? static_cast<Element>((state.field[plot].element - 1) % ELEMENT_COUNT)
                                  : Element::Kim;
}

bool plotRipe(const State& state, const uint8_t plot) {
  return plotPlanted(state, plot) && state.field[plot].growth >= FIELD_GROW_UNITS;
}

bool plotWilted(const State& state, const uint8_t plot) {
  return plotPlanted(state, plot) && (state.field[plot].flags & FIELD_WILTED) != 0;
}

bool plotGuarded(const State& state, const uint8_t plot) {
  // Hộ Sơn Trận covers every plot; Huyền Quy the first.
  if (formationActive(state, Formation::HoSon) >= HO_SON_FIELD_LEVEL) return true;
  return plot == 0 && hasJob(state, HUYEN_QUY);
}

bool plotBadToday(const State& state, const uint8_t plot) {
  if (!plotPlanted(state, plot) || state.fieldDay == 0 || state.fieldSeason == 0) return false;
  const Element plant = plotElement(state, plot);
  const auto season = static_cast<Element>((state.fieldSeason - 1) % ELEMENT_COUNT);
  return fieldSeasonFor(season, plant) == FieldSeason::Overcomes && fieldBadDay(state.fieldDay, plant);
}

bool plotAtRisk(const State& state, const uint8_t plot) {
  return plotBadToday(state, plot) && !plotWilted(state, plot) && !plotGuarded(state, plot) &&
         state.fieldGuard[idx(plotElement(state, plot))] < FIELD_GUARD_MINUTES;
}

uint8_t plotDaysLeft(const State& state, const uint8_t plot, const uint32_t today) {
  if (!plotWilted(state, plot) || today == 0) return 0;
  const uint32_t end = state.field[plot].wiltDay + FIELD_DEATH_DAYS;
  return today >= end ? 0 : static_cast<uint8_t>(end - today);
}

uint8_t plotYield(const State& state, const uint8_t plot) {
  if (!plotRipe(state, plot)) return 0;
  uint8_t n = FIELD_HARVEST;
  if (state.today.known && state.today.season == plotElement(state, plot)) n += FIELD_SAME_SEASON_EXTRA;
  if (plotWilted(state, plot)) n = static_cast<uint8_t>(std::max(1, n / 2));
  return n;
}

bool settleField(State& state, const uint32_t today) {
  if (today == 0) return false;
  bool changed = false;
  if (state.fieldDay != today) {
    // The day before: its bad weather wilts every plant not kept that day.
    if (state.fieldDay != 0 && state.fieldSeason != 0) {
      for (uint8_t plot = 0; plot < FIELD_PLOTS; ++plot) {
        if (!plotAtRisk(state, plot)) continue;
        FieldPlot& p = state.field[plot];
        p.flags |= FIELD_WILTED;
        p.wiltDay = state.fieldDay;
        p.cure = 0;
      }
    }
    state.fieldDay = today;
    state.fieldSeason = state.today.known ? static_cast<uint8_t>(idx(state.today.season) + 1) : 0;
    for (uint8_t& m : state.fieldGuard) m = 0;
    changed = true;
  }
  for (FieldPlot& p : state.field) {
    if (p.element != 0 && (p.flags & FIELD_WILTED) != 0 && today >= p.wiltDay + FIELD_DEATH_DAYS) {
      clearPlot(p);
      changed = true;
    }
  }
  return changed;
}

void growField(State& state, const uint16_t minutes, const Element element) {
  if (minutes == 0) return;
  const uint8_t e = idx(element);
  state.fieldGuard[e] =
      static_cast<uint8_t>(std::min<uint32_t>(FIELD_GUARD_MINUTES, static_cast<uint32_t>(state.fieldGuard[e]) + minutes));
  for (uint8_t plot = 0; plot < FIELD_PLOTS; ++plot) {
    FieldPlot& p = state.field[plot];
    if (p.element == 0) continue;
    const Element plant = plotElement(state, plot);
    if ((p.flags & FIELD_WILTED) != 0 && plant == element) {
      const uint32_t cure = static_cast<uint32_t>(p.cure) + minutes;
      if (cure >= FIELD_CURE_MINUTES) {
        p.flags &= static_cast<uint8_t>(~FIELD_WILTED);
        p.cure = 0;
        p.wiltDay = 0;
      } else {
        p.cure = static_cast<uint8_t>(cure);
      }
    }
    if (p.growth >= FIELD_GROW_UNITS) continue;
    // Two units a minute; a book of the plant's element or a season that feeds it adds half, both together double.
    const bool same = plant == element;
    const bool fed = state.today.known && fieldSeasonFor(state.today.season, plant) == FieldSeason::Feeds;
    const uint32_t rate = same && fed ? 4U : same || fed ? 3U : 2U;
    p.growth = static_cast<uint16_t>(
        std::min<uint32_t>(FIELD_GROW_UNITS, static_cast<uint32_t>(p.growth) + rate * minutes));
  }
}

bool plantField(State& state, const uint8_t plot, const Element element) {
  const uint8_t e = idx(element);
  if (!validPlot(state, plot) || plotPlanted(state, plot) || state.herbs[e] == 0) return false;
  --state.herbs[e];
  FieldPlot& p = state.field[plot];
  clearPlot(p);
  p.element = static_cast<uint8_t>(e + 1);
  return true;
}

bool uprootField(State& state, const uint8_t plot) {
  if (!plotPlanted(state, plot)) return false;
  clearPlot(state.field[plot]);
  return true;
}

bool harvestField(State& state, const uint8_t plot, FieldHarvest& out) {
  out = FieldHarvest{};
  if (!plotRipe(state, plot)) return false;
  const uint8_t e = idx(plotElement(state, plot));
  out.wilted = plotWilted(state, plot);
  const uint8_t n = plotYield(state, plot);
  out.herbs = static_cast<uint8_t>(std::min<uint32_t>(n, HERB_MAX - state.herbs[e]));
  state.herbs[e] = static_cast<uint8_t>(state.herbs[e] + out.herbs);
  out.questItem = rollQuestItem(state, QuestItemKind::LinhMoc, HERB_TILE_DROP_PERCENT);
  clearPlot(state.field[plot]);
  return true;
}

}  // namespace vanquyen

#endif
