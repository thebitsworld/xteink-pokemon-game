#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenGame.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace vanquyen {

namespace {

// From the design's balance tables (tools/game_balance.py in the inkdex repo):
// recalibrated by test/vanquyen_game/VanQuyenPace so an hour a day reaches Trúc Cơ
// in about a week and Phi Thăng in about 3 months (then chuyển thế).
constexpr RealmInfo REALMS[REALM_COUNT] = {
    {0, 0, 9},        // Luyện Khí
    {4500, 1, 4},     // Trúc Cơ
    {13500, 2, 4},    // Kết Đan
    {25500, 3, 4},    // Nguyên Anh
    {41500, 5, 4},    // Hóa Thần
    {57500, 7, 4},    // Luyện Hư
    {68500, 9, 4},    // Hợp Thể
    {84000, 11, 4},   // Đại Thừa
    {96500, 13, 4},   // Độ Kiếp
    {109000, 15, 1},  // Phi Thăng
};

constexpr const char* REALM_NAMES[REALM_COUNT] = {
    "Luyện Khí", "Trúc Cơ", "Kết Đan",  "Nguyên Anh", "Hóa Thần",
    "Luyện Hư",  "Hợp Thể", "Đại Thừa", "Độ Kiếp",    "Phi Thăng",
};

// Thiên kiếp into each realm (index = target realm; 0 unused): more days as realms rise,
// never more than 30 minutes a day so the 30-minutes-a-day reader can always pass.
constexpr Trial TRIALS[REALM_COUNT] = {
    {0, 0}, {20, 2}, {25, 2}, {30, 3}, {30, 3}, {30, 3}, {30, 4}, {30, 4}, {30, 4}, {30, 5},
};

constexpr const char* STAGE_NAMES[4] = {"Sơ kỳ", "Trung kỳ", "Hậu kỳ", "Đại viên mãn"};

constexpr const char* ELEMENT_NAMES[ELEMENT_COUNT] = {"Kim", "Mộc", "Thủy", "Hỏa", "Thổ"};

constexpr uint8_t MAGIC[4] = {'V', 'Q', 'S', '1'};

uint8_t clampRealm(const uint8_t realm) { return realm > LAST_REALM ? LAST_REALM : realm; }

uint8_t addExp(Beast& beast, uint32_t exp);  // spirit beasts, below

void put16(uint8_t*& p, const uint16_t v) {
  *p++ = static_cast<uint8_t>(v);
  *p++ = static_cast<uint8_t>(v >> 8);
}

void put32(uint8_t*& p, const uint32_t v) {
  for (int i = 0; i < 4; ++i) *p++ = static_cast<uint8_t>(v >> (8 * i));
}

uint16_t get16(const uint8_t*& p) {
  const uint16_t v = static_cast<uint16_t>(p[0] | (p[1] << 8));
  p += 2;
  return v;
}

uint32_t get32(const uint8_t*& p) {
  const uint32_t v = static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
                     (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
  p += 4;
  return v;
}

}  // namespace

const RealmInfo& realmInfo(const uint8_t realm) { return REALMS[clampRealm(realm)]; }

const char* realmName(const uint8_t realm) { return REALM_NAMES[clampRealm(realm)]; }

void subStageName(const uint8_t realm, const uint8_t stage, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  if (clampRealm(realm) == 0) {
    std::snprintf(out, outSize, "Tầng %u", static_cast<unsigned>(stage) + 1U);
  } else if (realm >= LAST_REALM) {
    out[0] = '\0';
  } else {
    std::snprintf(out, outSize, "%s", STAGE_NAMES[stage < 4 ? stage : 3]);
  }
}

const char* elementName(const Element element) {
  const auto index = static_cast<uint8_t>(element);
  return index < ELEMENT_COUNT ? ELEMENT_NAMES[index] : "";
}

uint8_t lifePercent(const State& state) {
  const unsigned saved = static_cast<unsigned>(state.lives) * LIFE_SPEEDUP_PERCENT;
  return saved >= 100U - LIFE_FLOOR_PERCENT ? LIFE_FLOOR_PERCENT : static_cast<uint8_t>(100U - saved);
}

uint32_t realmThreshold(const State& state, const uint8_t realm) {
  return static_cast<uint32_t>(static_cast<uint64_t>(REALMS[clampRealm(realm)].threshold) * lifePercent(state) / 100U);
}

uint16_t quyenNeeded(const State& state, const uint8_t realm) {
  // Rounded up, so a realm that needs a quyển still needs one.
  const unsigned books = REALMS[clampRealm(realm)].booksNeeded;
  return static_cast<uint16_t>((books * lifePercent(state) + 99U) / 100U);
}

bool canChuyenThe(const State& state) { return state.realm >= LAST_REALM; }

bool chuyenThe(State& state) {
  if (!canChuyenThe(state)) return false;
  uint8_t strongest = 0;
  for (uint8_t e = 1; e < ELEMENT_COUNT; ++e) {
    if (state.rootLinhKhi[e] > state.rootLinhKhi[strongest]) strongest = e;
  }
  state.thienLinhCan = state.rootLinhKhi[strongest] > 0 ? static_cast<uint8_t>(strongest + 1) : 0;
  const uint64_t past = static_cast<uint64_t>(state.pastLinhKhi) + state.linhKhi;
  state.pastLinhKhi = past > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(past);
  state.linhKhi = 0;
  state.booksFinished = 0;
  state.realm = 0;
  state.trialDays = 0;
  state.lastTrialDay = 0;
  for (uint32_t& v : state.rootLinhKhi) v = 0;
  if (state.lives < UINT8_MAX) ++state.lives;
  // Beasts stay; contract slots follow the new realm. The bản mệnh keeps its
  // slot, the rest go to Linh Thú Viên (which may then hold more than VIEN_MAX
  // until some are released: no beast is lost).
  uint8_t slots = contractSlots(state);
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    if ((state.beasts[i].flags & BEAST_BAN_MENH) != 0) --slots;
  }
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    Beast& beast = state.beasts[i];
    if ((beast.flags & BEAST_CONTRACTED) == 0 || (beast.flags & BEAST_BAN_MENH) != 0) continue;
    if (slots > 0 && state.hoPhap == i + 1) {
      --slots;  // the hộ pháp keeps its place when a slot is left
      continue;
    }
    beast.flags &= static_cast<uint8_t>(~BEAST_CONTRACTED);
  }
  const Beast* hoPhap = hoPhapBeast(state);
  if (hoPhap == nullptr || (hoPhap->flags & BEAST_CONTRACTED) == 0) {
    state.hoPhap = 0;
    for (uint8_t i = 0; i < state.beastCount; ++i) {
      if ((state.beasts[i].flags & BEAST_BAN_MENH) != 0) state.hoPhap = static_cast<uint8_t>(i + 1);
    }
  }
  return true;
}

const char* lifeTitle(const uint8_t lives) {
  static constexpr const char* TITLES[] = {"", "Tán Tiên", "Chân Tiên", "Huyền Tiên", "Kim Tiên"};
  constexpr uint8_t LAST = sizeof(TITLES) / sizeof(TITLES[0]) - 1;
  return TITLES[lives > LAST ? LAST : lives];
}

uint32_t subStageSize(const State& state) {
  const uint8_t r = clampRealm(state.realm);
  if (r == LAST_REALM) return 1;
  const uint32_t size = (realmThreshold(state, r + 1) - realmThreshold(state, r)) / REALMS[r].subStages;
  return size == 0 ? 1 : size;
}

uint8_t subStage(const State& state) {
  const uint8_t r = clampRealm(state.realm);
  const uint32_t start = realmThreshold(state, r);
  if (r == LAST_REALM || state.linhKhi <= start) return 0;
  const uint32_t stage = (state.linhKhi - start) / subStageSize(state);
  const uint8_t stages = REALMS[r].subStages;
  return static_cast<uint8_t>(stage >= stages ? stages - 1 : stage);
}

uint32_t subStageProgress(const State& state) {
  const uint8_t r = clampRealm(state.realm);
  if (r == LAST_REALM) return 0;
  const uint32_t start = realmThreshold(state, r) + static_cast<uint32_t>(subStage(state)) * subStageSize(state);
  return state.linhKhi > start ? state.linhKhi - start : 0;
}

const Trial& trialFor(const uint8_t intoRealm) { return TRIALS[intoRealm == 0 ? 1 : clampRealm(intoRealm)]; }

bool trialOpen(const State& state) {
  if (state.realm >= LAST_REALM) return false;
  const uint8_t next = state.realm + 1;
  return state.linhKhi >= realmThreshold(state, next) && state.booksFinished >= quyenNeeded(state, next);
}

bool canBreakthrough(const State& state) {
  return trialOpen(state) && state.trialDays >= trialFor(state.realm + 1).days;
}

bool breakthrough(State& state) {
  if (!canBreakthrough(state)) return false;
  ++state.realm;
  state.trialDays = 0;
  state.lastTrialDay = 0;
  return true;
}

uint32_t weekOf(const uint32_t day) { return (day + 3U) / 7U; }

namespace {

// Bùa hộ pháp cover the days missed between `last` and `today` (a chain such as
// the streak or the trial). Days already covered for another chain cost
// nothing again. False when there are not enough bùa: none are spent then.
bool coverMissedDays(State& state, const uint32_t last, const uint32_t today, uint8_t& spent) {
  if (last == 0 || today <= last + 1) return true;
  const uint32_t from = std::max(last, state.coveredThrough);
  if (today <= from + 1) return true;
  const uint32_t missed = today - from - 1;
  if (missed > state.bua) return false;
  state.bua = static_cast<uint8_t>(state.bua - missed);
  spent = static_cast<uint8_t>(spent + missed);
  state.coveredThrough = today - 1;
  return true;
}

// Reading day, weekly challenge and thiên kiếp, once today's minutes are known.
void applyRhythm(State& state, const uint32_t today, CreditEvents& events) {
  if (state.minutesToday >= READING_DAY_MINUTES && state.lastReadingDay != today) {
    if (!coverMissedDays(state, state.lastReadingDay, today, events.buaUsed)) {
      state.streak = 0;
      events.streakReset = true;
    }
    if (state.streak < 0xFFFFU) ++state.streak;
    state.lastReadingDay = today;
    events.readingDay = true;

    const uint32_t week = weekOf(today);
    if (week != state.week) {
      state.week = week;
      state.weekDays = 0;
    }
    if (state.weekDays < 7) ++state.weekDays;
    if (state.weekDays == WEEKLY_DAYS) {
      if (state.bua < MAX_BUA) ++state.bua;
      const uint32_t reward = WEEKLY_LINH_KHI;
      state.linhKhi += reward;
      events.weeklyReward = true;
      events.bonusLinhKhi += reward;
    }
  }

  if (trialOpen(state) && state.lastTrialDay != today &&
      state.minutesToday >= trialFor(state.realm + 1).minutesPerDay) {
    if (state.trialDays > 0 && !coverMissedDays(state, state.lastTrialDay, today, events.buaUsed)) {
      state.trialDays = 0;
      events.trialReset = true;
    }
    if (state.trialDays < 0xFF) ++state.trialDays;
    state.lastTrialDay = today;
    events.trialDay = true;
  }
}

}  // namespace

uint8_t dailyRatePercent(const uint16_t minutesBefore) {
  if (minutesBefore < FULL_RATE_MINUTES) return 100;
  if (minutesBefore < HALF_RATE_MINUTES) return 50;
  return 20;
}

uint32_t creditMinutes(State& state, const uint16_t minutes, const Element element, const uint32_t dayIndex,
                       const uint8_t bonusPercent, CreditEvents* eventsOut) {
  CreditEvents events{};
  if (eventsOut != nullptr) *eventsOut = events;
  if (minutes == 0) return 0;
  if (dayIndex != 0 && dayIndex != state.dayIndex) {
    state.dayIndex = dayIndex;
    state.minutesToday = 0;
  }

  // Sum in percent-units so partial minutes at the reduced rates are not lost.
  uint32_t percentUnits = 0;
  for (uint16_t i = 0; i < minutes; ++i) {
    const uint16_t before = static_cast<uint16_t>(state.minutesToday + i);
    percentUnits += dayIndex == 0 ? 100U : dailyRatePercent(before);
  }
  const uint32_t earned = LINH_KHI_PER_MINUTE * percentUnits * bonusPercent / 10000U;

  // The hộ pháp draws its share first (twice as much from a book of its element);
  // a beast at its level cap draws nothing.
  uint32_t drawn = 0;
  if (state.hoPhap != 0 && state.hoPhap <= state.beastCount) {
    Beast& hoPhap = state.beasts[state.hoPhap - 1];
    if (hoPhap.level < levelCap(static_cast<Grade>(hoPhap.grade))) {
      const uint32_t percent = speciesElement(hoPhap.species) == element ? HO_PHAP_PERCENT * 2U : HO_PHAP_PERCENT;
      drawn = earned * percent / 100U;
      events.hoPhapLevels = addExp(hoPhap, drawn);
      events.hoPhapLinhKhi = drawn;
    }
  }
  const uint32_t gained = earned - drawn;

  if (dayIndex != 0) {
    const uint32_t today = static_cast<uint32_t>(state.minutesToday) + minutes;
    state.minutesToday = static_cast<uint16_t>(today > 0xFFFFU ? 0xFFFFU : today);
  }
  state.lifetimeMinutes += minutes;
  state.linhKhi += gained;
  const auto index = static_cast<uint8_t>(element);
  if (index < ELEMENT_COUNT) state.rootLinhKhi[index] += gained;

  rollEggs(state, minutes, events);
  incubate(state, minutes, element, events);

  // After the gain: it can open the trial, and that day's minutes then count.
  if (dayIndex != 0) applyRhythm(state, dayIndex, events);
  if (eventsOut != nullptr) *eventsOut = events;
  return gained + events.bonusLinhKhi;
}

namespace {

const CongPhap* findCongPhap(const State& state, const uint32_t hash) {
  for (const CongPhap& c : state.congPhap) {
    if (hash != 0 && c.bookHash == hash) return &c;
  }
  return nullptr;
}

// The book's công pháp, taking the oldest slot when it is not remembered.
CongPhap& congPhapFor(State& state, const uint32_t hash) {
  for (CongPhap& c : state.congPhap) {
    if (c.bookHash == hash) return c;
  }
  CongPhap& entry = state.congPhap[state.congPhapNext % CONG_PHAP_SLOTS];
  entry = CongPhap{hash, 0, 0};
  state.congPhapNext = static_cast<uint8_t>((state.congPhapNext + 1) % CONG_PHAP_SLOTS);
  return entry;
}

void addQuyen(State& state) {
  if (state.booksFinished < 0xFFFFU) ++state.booksFinished;
}

}  // namespace

uint32_t noteCongPhap(State& state, const uint32_t hash, const uint8_t percent) {
  if (hash == 0) return 0;
  const uint8_t target =
      static_cast<uint8_t>(std::min<uint32_t>(CONG_PHAP_TANG, static_cast<uint32_t>(percent) * CONG_PHAP_TANG / 100U));
  CongPhap* entry = &congPhapFor(state, hash);
  if (target <= entry->tang) return 0;
  ++entry->tang;
  const uint32_t reward = TANG_LINH_KHI;
  state.linhKhi += reward;
  return reward;
}

uint8_t congPhapTang(const State& state, const uint32_t hash) {
  const CongPhap* c = findCongPhap(state, hash);
  return c != nullptr ? c->tang : 0;
}

bool bookKnown(const State& state, const uint32_t hash) {
  if (hash == 0) return false;
  if (findCongPhap(state, hash) != nullptr) return true;
  for (const uint32_t seen : state.finishedBooks) {
    if (seen == hash) return true;
  }
  return false;
}

uint8_t noteBookMinutes(State& state, const uint32_t hash, const uint16_t minutes) {
  if (hash == 0 || minutes == 0) return 0;
  CongPhap& entry = congPhapFor(state, hash);
  const uint32_t before = entry.minutes;
  const uint32_t after = std::min<uint32_t>(0xFFFFU, before + minutes);
  entry.minutes = static_cast<uint16_t>(after);
  const uint32_t from = before / QUYEN_MINUTES;
  const uint32_t to = after / QUYEN_MINUTES;
  for (uint32_t q = from + 1; q <= to; ++q) {
    addQuyen(state);
    if (q >= 2) state.linhKhi += QUYEN_LINH_KHI;
  }
  return static_cast<uint8_t>(to - from);
}

bool noteBookProgress(State& state, const uint32_t hash, const uint8_t percent) {
  if (hash == 0 || percent < BOOK_DONE_PERCENT) return false;
  for (const uint32_t seen : state.finishedBooks) {
    if (seen == hash) return false;
  }
  state.finishedBooks[state.finishedNext % FINISHED_RING] = hash;
  state.finishedNext = static_cast<uint8_t>((state.finishedNext + 1) % FINISHED_RING);
  const CongPhap* c = findCongPhap(state, hash);
  if (c != nullptr && c->minutes >= QUYEN_MINUTES) return false;  // its minutes already gave quyển
  addQuyen(state);
  return true;
}

// --- Spirit beasts (phase 3) ---

namespace {

constexpr const char* GRADE_NAMES[GRADE_COUNT] = {"Phàm", "Linh", "Yêu", "Thánh", "Thần"};
// One species per element, in Element order.
constexpr const char* SPECIES_NAMES[SPECIES_COUNT] = {"Kim Thử", "Phong Lang", "Băng Giao", "Xích Diễm Điểu",
                                                      "Huyền Quy"};
// The design's words to hatch at 220 words a minute.
constexpr uint16_t HATCH_MINUTES[GRADE_COUNT] = {25, 90, 300, 900, 2280};
// About a fifth of what the hatching minutes earn, so hatching stays the better use.
constexpr uint32_t REFINE_LINH_KHI[GRADE_COUNT] = {100, 300, 1000, 3000, 8000};
constexpr uint8_t LEVEL_CAPS[GRADE_COUNT] = {10, 20, 30, 40, 50};
constexpr uint8_t RELEASE_YEU_DAN[GRADE_COUNT] = {0, 1, 2, 4, 8};
constexpr uint8_t CONTRACT_SLOTS[REALM_COUNT] = {1, 2, 3, 4, 5, 5, 5, 5, 5, 5};
// Percent chance of each egg grade by realm: higher grades open as realms rise.
constexpr uint8_t EGG_GRADE_WEIGHTS[REALM_COUNT][GRADE_COUNT] = {
    {75, 25, 0, 0, 0},    // Luyện Khí
    {40, 40, 20, 0, 0},   // Trúc Cơ
    {40, 40, 20, 0, 0},   // Kết Đan
    {25, 40, 25, 10, 0},  // Nguyên Anh
    {15, 35, 30, 15, 5},  // Hóa Thần and on
    {15, 35, 30, 15, 5}, {15, 35, 30, 15, 5}, {15, 35, 30, 15, 5}, {15, 35, 30, 15, 5}, {15, 35, 30, 15, 5},
};

uint8_t gradeIndex(const Grade grade) {
  const auto g = static_cast<uint8_t>(grade);
  return g < GRADE_COUNT ? g : GRADE_COUNT - 1;
}

uint32_t nextRandom(State& state) {
  uint32_t x = state.rng != 0 ? state.rng : 0x9E3779B9U;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  state.rng = x;
  return x;
}

bool validIndex(const State& state, const uint8_t index) { return index < state.beastCount; }

// Exp into the beast; returns levels gained. Exp past the cap is dropped.
uint8_t addExp(Beast& beast, const uint32_t exp) {
  const uint8_t cap = levelCap(static_cast<Grade>(beast.grade));
  uint8_t levels = 0;
  beast.exp += exp;
  while (beast.level < cap && beast.exp >= expForLevel(beast.level)) {
    beast.exp -= expForLevel(beast.level);
    ++beast.level;
    ++levels;
  }
  if (beast.level >= cap) beast.exp = 0;
  return levels;
}

bool hatchInto(State& state, const Grade grade, const Element element) {
  if (!roomForBeast(state)) return false;
  Beast beast{};
  beast.species = static_cast<uint8_t>(element) % SPECIES_COUNT;
  beast.grade = gradeIndex(grade);
  beast.level = 1;
  beast.flags = BEAST_NEW;
  if (contractedCount(state) < contractSlots(state)) beast.flags |= BEAST_CONTRACTED;
  if (state.beastCount == 0) beast.flags |= BEAST_BAN_MENH | BEAST_CONTRACTED;
  state.beasts[state.beastCount++] = beast;
  if (state.hoPhap == 0 && (beast.flags & BEAST_CONTRACTED) != 0) state.hoPhap = state.beastCount;
  return true;
}

}  // namespace

const char* gradeName(const Grade grade) { return GRADE_NAMES[gradeIndex(grade)]; }

const char* speciesName(const uint8_t species) { return species < SPECIES_COUNT ? SPECIES_NAMES[species] : ""; }

Element speciesElement(const uint8_t species) { return static_cast<Element>(species % ELEMENT_COUNT); }

const char* speciesSlug(const uint8_t species) {
  static constexpr const char* SLUGS[SPECIES_COUNT] = {"kim-thu", "phong-lang", "bang-giao", "xich-diem-dieu",
                                                       "huyen-quy"};
  return species < SPECIES_COUNT ? SLUGS[species] : SLUGS[0];
}

const char* gradeSlug(const Grade grade) {
  static constexpr const char* SLUGS[GRADE_COUNT] = {"pham", "linh", "yeu", "thanh", "than"};
  return SLUGS[gradeIndex(grade)];
}

uint16_t hatchMinutes(const Grade grade) { return HATCH_MINUTES[gradeIndex(grade)]; }

uint32_t refineLinhKhi(const Grade grade) { return REFINE_LINH_KHI[gradeIndex(grade)]; }

uint8_t levelCap(const Grade grade) { return LEVEL_CAPS[gradeIndex(grade)]; }

uint32_t expForLevel(const uint8_t level) { return BEAST_EXP_PER_LEVEL * (level == 0 ? 1U : level); }

uint8_t beastForm(const uint8_t level) { return level <= 10 ? 0 : level <= 25 ? 1 : 2; }

uint16_t releaseYeuDan(const Beast& beast) {
  const Grade grade = static_cast<Grade>(beast.grade);
  return static_cast<uint16_t>(RELEASE_YEU_DAN[gradeIndex(grade)] + (beast.level >= levelCap(grade) ? 1 : 0));
}

uint32_t releaseLinhKhi(const Beast& beast) { return RELEASE_LINH_KHI_PER_LEVEL * beast.level; }

uint8_t contractSlots(const State& state) { return CONTRACT_SLOTS[clampRealm(state.realm)]; }

uint8_t incubatorSlots(const State& state) { return state.realm >= 2 ? INCUBATOR_SLOTS : 1; }

uint8_t contractedCount(const State& state) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    if ((state.beasts[i].flags & BEAST_CONTRACTED) != 0) ++n;
  }
  return n;
}

uint8_t vienCount(const State& state) { return static_cast<uint8_t>(state.beastCount - contractedCount(state)); }

bool roomForBeast(const State& state) {
  if (state.beastCount >= BEAST_MAX) return false;
  return contractedCount(state) < contractSlots(state) || vienCount(state) < VIEN_MAX;
}

bool beastsAsleep(const State& state, const uint32_t today) {
  return state.beastCount > 0 && today != 0 && state.lastReadingDay != 0 &&
         today >= state.lastReadingDay + HIBERNATE_DAYS;
}

const Beast* hoPhapBeast(const State& state) {
  if (state.hoPhap == 0 || state.hoPhap > state.beastCount) return nullptr;
  return &state.beasts[state.hoPhap - 1];
}

void rollEggs(State& state, const uint16_t minutes, CreditEvents& events) {
  uint32_t total = static_cast<uint32_t>(state.eggRollMinutes) + minutes;
  while (total >= EGG_ROLL_MINUTES) {
    total -= EGG_ROLL_MINUTES;
    const bool hit = state.eggMisses >= EGG_MISSES_BEFORE_GUARANTEE || nextRandom(state) % 100U < EGG_CHANCE_PERCENT;
    if (!hit) {
      if (state.eggMisses < 0xFF) ++state.eggMisses;
      continue;
    }
    const uint8_t* weights = EGG_GRADE_WEIGHTS[clampRealm(state.realm)];
    uint32_t pick = nextRandom(state) % 100U;
    uint8_t grade = 0;
    while (grade < GRADE_COUNT - 1 && pick >= weights[grade]) pick -= weights[grade++];
    if (state.eggBag[grade] >= EGG_BAG_MAX) {
      // A full grade skips the egg but keeps the miss counter: the next roll is no worse.
      if (events.eggsSkipped < 0xFF) ++events.eggsSkipped;
      continue;
    }
    ++state.eggBag[grade];
    if (state.newEggs < 0xFF) ++state.newEggs;
    state.eggMisses = 0;
    if (events.eggsFound < 0xFF) ++events.eggsFound;
  }
  state.eggRollMinutes = static_cast<uint16_t>(total);
}

void incubate(State& state, const uint16_t minutes, const Element element, CreditEvents& events) {
  for (Incubator& slot : state.incubators) {
    if (slot.grade == 0) continue;
    const Grade grade = static_cast<Grade>(slot.grade - 1);
    const uint32_t due = hatchMinutes(grade);
    slot.minutes = static_cast<uint16_t>(std::min<uint32_t>(due, static_cast<uint32_t>(slot.minutes) + minutes));
    if (slot.minutes < due) continue;
    if (!hatchInto(state, grade, element)) continue;  // waits for room
    slot = Incubator{};
    if (events.hatched < 0xFF) ++events.hatched;
  }
}

bool placeEgg(State& state, const Grade grade) {
  const uint8_t g = gradeIndex(grade);
  if (state.eggBag[g] == 0) return false;
  for (uint8_t i = 0; i < incubatorSlots(state); ++i) {
    if (state.incubators[i].grade != 0) continue;
    state.incubators[i] = Incubator{static_cast<uint8_t>(g + 1), 0};
    --state.eggBag[g];
    return true;
  }
  return false;
}

bool takeEggBack(State& state, const uint8_t slot) {
  if (slot >= INCUBATOR_SLOTS || state.incubators[slot].grade == 0) return false;
  const uint8_t g = static_cast<uint8_t>(state.incubators[slot].grade - 1);
  if (state.eggBag[g] >= EGG_BAG_MAX) return false;
  ++state.eggBag[g];
  state.incubators[slot] = Incubator{};
  return true;
}

bool fuseEggs(State& state, const Grade grade) {
  const uint8_t g = gradeIndex(grade);
  if (g + 1 >= GRADE_COUNT || state.eggBag[g] < EGG_FUSE_COUNT || state.eggBag[g + 1] >= EGG_BAG_MAX) return false;
  state.eggBag[g] = static_cast<uint8_t>(state.eggBag[g] - EGG_FUSE_COUNT);
  ++state.eggBag[g + 1];
  return true;
}

bool refineEgg(State& state, const Grade grade) {
  const uint8_t g = gradeIndex(grade);
  if (state.eggBag[g] == 0) return false;
  --state.eggBag[g];
  state.linhKhi += REFINE_LINH_KHI[g];
  return true;
}

bool setHoPhap(State& state, const uint8_t index) {
  if (!validIndex(state, index) || (state.beasts[index].flags & BEAST_CONTRACTED) == 0) return false;
  state.hoPhap = static_cast<uint8_t>(index + 1);
  return true;
}

bool contractBeast(State& state, const uint8_t index) {
  if (!validIndex(state, index) || (state.beasts[index].flags & BEAST_CONTRACTED) != 0 ||
      contractedCount(state) >= contractSlots(state)) {
    return false;
  }
  state.beasts[index].flags |= BEAST_CONTRACTED;
  if (state.hoPhap == 0) state.hoPhap = static_cast<uint8_t>(index + 1);
  return true;
}

bool sendToVien(State& state, const uint8_t index) {
  if (!validIndex(state, index)) return false;
  Beast& beast = state.beasts[index];
  if ((beast.flags & BEAST_CONTRACTED) == 0 || (beast.flags & BEAST_BAN_MENH) != 0 || vienCount(state) >= VIEN_MAX) {
    return false;
  }
  beast.flags &= static_cast<uint8_t>(~BEAST_CONTRACTED);
  if (state.hoPhap == index + 1) state.hoPhap = 0;
  return true;
}

bool releaseBeast(State& state, const uint8_t index) {
  if (!validIndex(state, index) || (state.beasts[index].flags & BEAST_BAN_MENH) != 0) return false;
  const Beast beast = state.beasts[index];
  state.linhKhi += releaseLinhKhi(beast);
  state.yeuDan = static_cast<uint16_t>(std::min<uint32_t>(0xFFFFU, state.yeuDan + releaseYeuDan(beast)));
  for (uint8_t i = index; i + 1 < state.beastCount; ++i) state.beasts[i] = state.beasts[i + 1];
  --state.beastCount;
  state.beasts[state.beastCount] = Beast{};
  if (state.hoPhap == index + 1) {
    state.hoPhap = 0;
  } else if (state.hoPhap > index + 1) {
    --state.hoPhap;
  }
  return true;
}

void clearNewBeasts(State& state) {
  for (uint8_t i = 0; i < state.beastCount; ++i) state.beasts[i].flags &= static_cast<uint8_t>(~BEAST_NEW);
}

void clearNewEggs(State& state) { state.newEggs = 0; }

Attention attention(const State& state) {
  Attention out;
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    if ((state.beasts[i].flags & BEAST_NEW) != 0 && out.hatched < 0xFF) ++out.hatched;
  }
  out.newEggs = state.newEggs;
  bool bagged = false;
  for (const uint8_t n : state.eggBag) bagged = bagged || n > 0;
  bool freeSlot = false;
  for (uint8_t i = 0; i < incubatorSlots(state); ++i) freeSlot = freeSlot || state.incubators[i].grade == 0;
  out.eggWaits = bagged && freeSlot;
  return out;
}

uint32_t bookHashUpdate(uint32_t h, const uint8_t* data, const size_t size) {
  for (size_t i = 0; data != nullptr && i < size; ++i) {
    h ^= data[i];
    h *= 16777619U;
  }
  return h;
}

uint32_t bookHashFinish(uint32_t h, const uint64_t fileSize) {
  for (int i = 0; i < 8; ++i) {
    h ^= static_cast<uint8_t>(fileSize >> (8 * i));
    h *= 16777619U;
  }
  return h == 0 ? 1 : h;
}

uint32_t bookHash(const uint8_t* head, const size_t headSize, const uint64_t fileSize) {
  return bookHashFinish(bookHashUpdate(BOOK_HASH_SEED, head, headSize), fileSize);
}

Element elementForHash(const uint32_t hash) { return static_cast<Element>(hash % ELEMENT_COUNT); }

uint32_t crc32(uint32_t crc, const uint8_t* data, const size_t size) {
  static constexpr uint32_t TABLE[16] = {
      0x00000000, 0x1DB71064, 0x3B6E20C8, 0x26D930AC, 0x76DC4190, 0x6B6B51F4, 0x4DB26158, 0x5005713C,
      0xEDB88320, 0xF00F9344, 0xD6D6A3E8, 0xCB61B38C, 0x9B64C2B0, 0x86D3D2D4, 0xA00AE278, 0xBDBDF21C,
  };
  crc = ~crc;
  for (size_t i = 0; i < size; ++i) {
    crc = TABLE[(crc ^ data[i]) & 0x0F] ^ (crc >> 4);
    crc = TABLE[(crc ^ (data[i] >> 4)) & 0x0F] ^ (crc >> 4);
  }
  return ~crc;
}

void encodeState(const State& state, uint8_t (&out)[SAVE_BYTES]) {
  uint8_t* p = out;
  std::memcpy(p, MAGIC, 4);
  p += 4;
  put16(p, SAVE_VERSION);
  put16(p, static_cast<uint16_t>(SAVE_PAYLOAD_BYTES));
  put32(p, state.linhKhi);
  put32(p, state.lifetimeMinutes);
  for (const uint32_t v : state.rootLinhKhi) put32(p, v);
  for (const uint32_t v : state.finishedBooks) put32(p, v);
  put32(p, state.dayIndex);
  put16(p, state.minutesToday);
  put16(p, state.booksFinished);
  *p++ = state.realm;
  *p++ = state.finishedNext;
  // Version 2.
  put32(p, state.lastReadingDay);
  put32(p, state.lastTrialDay);
  put32(p, state.coveredThrough);
  put32(p, state.week);
  put16(p, state.streak);
  *p++ = state.trialDays;
  *p++ = state.bua;
  *p++ = state.weekDays;
  *p++ = state.congPhapNext;
  for (const CongPhap& c : state.congPhap) {
    put32(p, c.bookHash);
    *p++ = c.tang;
  }
  // Version 3.
  for (const CongPhap& c : state.congPhap) put16(p, c.minutes);
  // Version 4.
  put32(p, state.pastLinhKhi);
  *p++ = state.lives;
  *p++ = state.thienLinhCan;
  // Version 5.
  put32(p, state.rng);
  put16(p, state.eggRollMinutes);
  *p++ = state.eggMisses;
  for (const uint8_t n : state.eggBag) *p++ = n;
  for (const Incubator& slot : state.incubators) {
    *p++ = slot.grade;
    put16(p, slot.minutes);
  }
  *p++ = state.hoPhap;
  put16(p, state.yeuDan);
  *p++ = state.beastCount;
  for (const Beast& b : state.beasts) {
    *p++ = b.species;
    *p++ = b.grade;
    *p++ = b.level;
    *p++ = b.flags;
    put32(p, b.exp);
  }
  // Version 6.
  *p++ = state.newEggs;
  const uint32_t crc = crc32(0, out, static_cast<size_t>(p - out));
  put32(p, crc);
}

bool decodeState(const uint8_t* data, const size_t size, State& out) {
  if (data == nullptr || size < SAVE_V1_BYTES || std::memcmp(data, MAGIC, 4) != 0) return false;
  const uint8_t* p = data + 4;
  const uint16_t version = get16(p);
  const uint16_t payload = get16(p);
  size_t total = 0;
  if (version == 1 && payload == SAVE_PAYLOAD_V1_BYTES) {
    total = SAVE_V1_BYTES;
  } else if (version == 2 && payload == SAVE_PAYLOAD_V2_BYTES) {
    total = SAVE_V2_BYTES;
  } else if (version == 3 && payload == SAVE_PAYLOAD_V3_BYTES) {
    total = SAVE_V3_BYTES;
  } else if (version == 4 && payload == SAVE_PAYLOAD_V4_BYTES) {
    total = SAVE_V4_BYTES;
  } else if (version == 5 && payload == SAVE_PAYLOAD_V5_BYTES) {
    total = SAVE_V5_BYTES;
  } else if (version == SAVE_VERSION && payload == SAVE_PAYLOAD_BYTES) {
    total = SAVE_BYTES;
  } else {
    return false;
  }
  if (size < total) return false;
  const uint8_t* q = data + total - 4;
  if (crc32(0, data, total - 4) != get32(q)) return false;

  State s{};
  s.linhKhi = get32(p);
  s.lifetimeMinutes = get32(p);
  for (uint32_t& v : s.rootLinhKhi) v = get32(p);
  for (uint32_t& v : s.finishedBooks) v = get32(p);
  s.dayIndex = get32(p);
  s.minutesToday = get16(p);
  s.booksFinished = get16(p);
  s.realm = *p++;
  s.finishedNext = *p++;
  if (version >= 2) {
    s.lastReadingDay = get32(p);
    s.lastTrialDay = get32(p);
    s.coveredThrough = get32(p);
    s.week = get32(p);
    s.streak = get16(p);
    s.trialDays = *p++;
    s.bua = *p++;
    s.weekDays = *p++;
    s.congPhapNext = *p++;
    for (CongPhap& c : s.congPhap) {
      c.bookHash = get32(p);
      c.tang = *p++;
    }
  }
  if (version >= 3) {
    for (CongPhap& c : s.congPhap) c.minutes = get16(p);
  }
  if (version >= 4) {
    s.pastLinhKhi = get32(p);
    s.lives = *p++;
    s.thienLinhCan = *p++;
  }
  if (version >= 5) {
    s.rng = get32(p);
    s.eggRollMinutes = get16(p);
    s.eggMisses = *p++;
    for (uint8_t& n : s.eggBag) n = *p++;
    for (Incubator& slot : s.incubators) {
      slot.grade = *p++;
      slot.minutes = get16(p);
    }
    s.hoPhap = *p++;
    s.yeuDan = get16(p);
    s.beastCount = *p++;
    for (Beast& b : s.beasts) {
      b.species = *p++;
      b.grade = *p++;
      b.level = *p++;
      b.flags = *p++;
      b.exp = get32(p);
    }
  }
  if (version >= 6) s.newEggs = *p++;
  if (s.realm > LAST_REALM || s.finishedNext >= FINISHED_RING || s.congPhapNext >= CONG_PHAP_SLOTS || s.bua > MAX_BUA ||
      s.thienLinhCan > ELEMENT_COUNT || s.beastCount > BEAST_MAX || s.hoPhap > s.beastCount) {
    return false;
  }
  for (const uint8_t n : s.eggBag) {
    if (n > EGG_BAG_MAX) return false;
  }
  for (const Incubator& slot : s.incubators) {
    if (slot.grade > GRADE_COUNT) return false;
  }
  for (uint8_t i = 0; i < s.beastCount; ++i) {
    const Beast& b = s.beasts[i];
    if (b.species >= SPECIES_COUNT || b.grade >= GRADE_COUNT || b.level == 0 ||
        b.level > levelCap(static_cast<Grade>(b.grade))) {
      return false;
    }
  }
  out = s;
  return true;
}

}  // namespace vanquyen

#endif
