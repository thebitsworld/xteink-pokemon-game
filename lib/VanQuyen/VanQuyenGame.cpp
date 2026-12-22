#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenGame.h"

#include "VanQuyenField.h"
#include "VanQuyenFormation.h"
#include "VanQuyenDisciple.h"
#include "VanQuyenTower.h"
#include "VanQuyenSect.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace vanquyen {

namespace {

// From the design's balance tables (tools/game_balance.py in the inkdex repo):
// recalibrated by test/vanquyen_game/VanQuyenPace so an hour a day reaches Trúc Cơ
// in about a week and Phi Thăng in about 3 months (then chuyển thế), the reader
// making and taking Tụ Khí Đan and equipping the best pháp bảo (phase 4).
constexpr RealmInfo REALMS[REALM_COUNT] = {
    {0, 0, 9},        // Luyện Khí
    {5000, 1, 4},     // Trúc Cơ
    {16500, 2, 4},    // Kết Đan
    {30500, 3, 4},    // Nguyên Anh
    {50000, 5, 4},    // Hóa Thần
    {66500, 7, 4},    // Luyện Hư
    {81000, 9, 4},    // Hợp Thể
    {100000, 11, 4},  // Đại Thừa
    {115000, 13, 4},  // Độ Kiếp
    {131000, 15, 1},  // Phi Thăng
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
  state.tamMaDone = 0;
  if (state.lives < UINT8_MAX) ++state.lives;
  // Beasts stay; contract slots follow the new realm. The hộ pháp keeps its
  // slot (Luyện Khí has one), the rest go to Linh Thú Viên (which may then
  // hold more than VIEN_MAX until some are released: no beast is lost).
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    Beast& beast = state.beasts[i];
    if ((beast.flags & BEAST_CONTRACTED) == 0 || state.hoPhap == i + 1) continue;
    beast.flags &= static_cast<uint8_t>(~BEAST_CONTRACTED);
  }
  // Pháp bảo past the new realm's slots go back to the bag (never lost: a
  // full item keeps its slot until there is room).
  for (uint8_t slot = phapBaoSlots(state); slot < PHAP_BAO_SLOTS; ++slot) unequipPhapBao(state, slot);
  const Beast* hoPhap = hoPhapBeast(state);
  if (hoPhap == nullptr || (hoPhap->flags & BEAST_CONTRACTED) == 0) state.hoPhap = 0;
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

bool tamMaDue(const State& state) {
  if (!canBreakthrough(state)) return false;
  const uint8_t next = static_cast<uint8_t>(state.realm + 1);
  return next % TAM_MA_EVERY == 0 && state.tamMaDone != next;
}

uint8_t tamMaPercent(const State& state) {
  const uint8_t dao = state.daoTam < DAO_TAM_MAX ? state.daoTam : DAO_TAM_MAX;
  return static_cast<uint8_t>(TAM_MA_BASE_PERCENT - dao * TAM_MA_DAO_TAM_STEP / DAO_TAM_MAX -
                              THANH_TAM_PERCENT[formationActive(state, Formation::ThanhTam)]);
}

void addDaoTam(State& state, const int change) {
  const int v = static_cast<int>(state.daoTam) + change;
  state.daoTam = static_cast<uint8_t>(v < 0 ? 0 : v > DAO_TAM_MAX ? DAO_TAM_MAX : v);
}

bool breakthrough(State& state) {
  if (!canBreakthrough(state) || tamMaDue(state)) return false;
  ++state.realm;
  state.tamMaDone = 0;
  promote(state);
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
      // Đạo tâm: the days the streak broke on (bùa-covered days cost nothing).
      const uint32_t missed = today - std::max(state.lastReadingDay, state.coveredThrough) - 1;
      uint32_t lost = std::min<uint32_t>(DAO_TAM_MISSED_MAX, missed * DAO_TAM_MISSED_DAY);
      // Thanh Tâm Trận keeps half of it.
      if (formationActive(state, Formation::ThanhTam) >= THANH_TAM_DAO_LEVEL) lost /= 2;
      addDaoTam(state, -static_cast<int>(lost));
    }
    addDaoTam(state, DAO_TAM_READING_DAY);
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
                       const uint8_t bonusPercent, CreditEvents* eventsOut, uint16_t* sessionMinutes) {
  CreditEvents events{};
  if (eventsOut != nullptr) *eventsOut = events;
  if (minutes == 0) return 0;
  if (dayIndex != 0 && dayIndex != state.dayIndex) {
    state.dayIndex = dayIndex;
    state.minutesToday = 0;
  }
  // Linh điền: a new day settles the weather of the day before.
  settleField(state, dayIndex);

  // Sum in percent-units so partial minutes at the reduced rates are not lost.
  // A Hộ Mạch Đan taken today lifts the daily cap.
  const bool fullRate = dayIndex == 0 || state.hoMachDay == dayIndex;
  // Đốn ngộ: the session's minutes past DON_NGO_MINUTES earn DON_NGO_PERCENT.
  const uint32_t sessionBefore = sessionMinutes != nullptr ? *sessionMinutes : 0;
  uint32_t percentUnits = 0;
  uint32_t donNgoUnits = 0;
  for (uint16_t i = 0; i < minutes; ++i) {
    const uint16_t before = static_cast<uint16_t>(state.minutesToday + i);
    const uint32_t units = fullRate ? 100U : dailyRatePercent(before);
    percentUnits += units;
    if (sessionMinutes != nullptr && sessionBefore + i >= DON_NGO_MINUTES) {
      donNgoUnits += units * (DON_NGO_PERCENT - 100U) / 100U;
    }
  }
  // Tiết khí: a book of the season's element earns more (on top of rằm and the lễ).
  const uint32_t season =
      state.today.known && state.today.season == element ? SEASON_BONUS_PERCENT : 100U;
  const uint32_t plain = LINH_KHI_PER_MINUTE * percentUnits * bonusPercent / 10000U * season / 100U;
  events.donNgoLinhKhi = LINH_KHI_PER_MINUTE * donNgoUnits * bonusPercent / 10000U * season / 100U;
  const uint32_t base = plain + events.donNgoLinhKhi;
  if (sessionMinutes != nullptr) {
    const uint32_t after = std::min<uint32_t>(0xFFFFU, sessionBefore + minutes);
    *sessionMinutes = static_cast<uint16_t>(after);
    if (sessionBefore < DON_NGO_MINUTES && after >= DON_NGO_MINUTES) {
      events.donNgo = true;
      if (dayIndex == 0 || state.donNgoDay != dayIndex) {
        addDaoTam(state, DAO_TAM_DON_NGO);
        if (dayIndex != 0) state.donNgoDay = dayIndex;
      }
    }
  }
  // Pháp bảo of the book's element add their percent.
  events.phapBaoLinhKhi = base * equippedBonusPercent(state, element) / 100U;
  // Băng Giao in a contract slot: linh tuyền.
  if (hasJob(state, BANG_GIAO)) events.linhTuyenLinhKhi = base * LINH_TUYEN_PERCENT / 100U;
  // Tụ Linh Trận in the động phủ.
  events.tuLinhLinhKhi = base * TU_LINH_PERCENT[formationActive(state, Formation::TuLinh)] / 100U;
  const uint32_t earned = base + events.phapBaoLinhKhi + events.linhTuyenLinhKhi + events.tuLinhLinhKhi;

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
  // Tông môn: this week's board, then the reading quests.
  refreshQuests(state, dayIndex);
  noteQuest(state, QuestKind::Read, minutes, index);

  rollEggs(state, minutes, events);
  rollHerbs(state, minutes, element, events);
  creditDisciples(state, minutes, percentUnits, element, events);
  growField(state, minutes, element);
  rollEncounters(state, minutes, element, events);
  heal(state, minutes);
  incubate(state, minutes, element, events);
  state.theLuc =
      static_cast<uint8_t>(std::min<uint32_t>(theLucMax(state), static_cast<uint32_t>(state.theLuc) + minutes));

  // After the gain: it can open the trial, and that day's minutes then count.
  if (dayIndex != 0) applyRhythm(state, dayIndex, events);
  if (events.readingDay) {
    // Cơ duyên: one waits (the bigger one on every 7th day of the streak, a
    // giao tiết, Tết, Nguyên tiêu, Giỗ Tổ and Trung thu).
    const Festival f = state.today.known ? state.today.festival : Festival::None;
    const bool bigDay = (state.today.known && state.today.termDay) || f == Festival::Tet ||
                        f == Festival::NguyenTieu || f == Festival::GioTo || f == Festival::TrungThu;
    const uint8_t kind = bigDay || state.streak % CO_DUYEN_BIG_EVERY == 0 ? CO_DUYEN_BIG : CO_DUYEN_SMALL;
    // Vu Lan: reading that day steadies the đạo tâm.
    if (f == Festival::VuLan) addDaoTam(state, VU_LAN_DAO_TAM);
    if (kind > state.coDuyen) state.coDuyen = kind;
    events.coDuyen = true;
    // Đệ tử: someone asks to join when there is room.
    events.discipleCandidate = rollCandidate(state);
    // Huyền Quy keeps the cave: one herb of the book's element.
    const auto e = static_cast<uint8_t>(element);
    if (hasJob(state, HUYEN_QUY) && e < ELEMENT_COUNT && state.herbs[e] < HERB_MAX) {
      ++state.herbs[e];
      if (events.herbsFound < 0xFF) ++events.herbsFound;
    }
  }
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
  if (after >= forgeMinutes(state) && (entry.flags & CONG_PHAP_FORGED) == 0) {
    entry.flags |= CONG_PHAP_FORGED;
    forgePhapBao(state, hash);
  }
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
  forgePhapBao(state, hash);  // the lò luyện's second pháp bảo of the book
  const CongPhap* c = findCongPhap(state, hash);
  if (c != nullptr && c->minutes >= QUYEN_MINUTES) return false;  // its minutes already gave quyển
  addQuyen(state);
  return true;
}

// --- Spirit beasts (phase 3) ---

namespace {

constexpr const char* GRADE_NAMES[GRADE_COUNT] = {"Phàm", "Linh", "Yêu", "Thánh", "Thần"};
struct SpeciesInfo {
  const char* name;
  const char* slug;
  Element element;
};
// The art prompts: inkdex docs/prompts-thu.md.
constexpr SpeciesInfo SPECIES[SPECIES_COUNT] = {
    {"Kim Thử", "kim-thu", Element::Kim},
    {"Phong Lang", "phong-lang", Element::Moc},
    {"Băng Giao", "bang-giao", Element::Thuy},
    {"Xích Diễm Điểu", "xich-diem-dieu", Element::Hoa},
    {"Huyền Quy", "huyen-quy", Element::Tho},
    {"Bạch Hổ", "bach-ho", Element::Kim},
    {"Thanh Long", "thanh-long", Element::Moc},
    {"Huyền Vũ", "huyen-vu", Element::Thuy},
    {"Phượng Hoàng", "phuong-hoang", Element::Hoa},
    {"Kỳ Lân", "ky-lan", Element::Tho},
    {"Kim Đao Đường Lang", "kim-dao-duong-lang", Element::Kim},
    {"Thiết Bối Hùng", "thiet-boi-hung", Element::Kim},
    {"Kim Sí Ưng", "kim-si-ung", Element::Kim},
    {"Ngân Giác Ngưu", "ngan-giac-nguu", Element::Kim},
    {"Thanh Mãng", "thanh-mang", Element::Moc},
    {"Đằng Yêu Chu", "dang-yeu-chu", Element::Moc},
    {"Lâm Trư", "lam-tru", Element::Moc},
    {"Độc Phong", "doc-phong", Element::Moc},
    {"Hắc Thủy Ngạc", "hac-thuy-ngac", Element::Thuy},
    {"Hàn Băng Thiềm", "han-bang-thiem", Element::Thuy},
    {"Thủy Mẫu Yêu", "thuy-mau-yeu", Element::Thuy},
    {"Băng Tê Ngưu", "bang-te-nguu", Element::Thuy},
    {"Hỏa Diện Hầu", "hoa-dien-hau", Element::Hoa},
    {"Liệt Diễm Sư", "liet-diem-su", Element::Hoa},
    {"Hỏa Nha", "hoa-nha", Element::Hoa},
    {"Dung Nham Tích", "dung-nham-tich", Element::Hoa},
    {"Sa Trùng", "sa-trung", Element::Tho},
    {"Thổ Long", "tho-long", Element::Tho},
    {"Bàn Sơn Tượng", "ban-son-tuong", Element::Tho},
    {"Động Huyệt Bức", "dong-huyet-buc", Element::Tho},
};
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

// The new beast goes to a contract slot when one is free, else Linh Thú Viên.
bool newBeast(State& state, const uint8_t species, const Grade grade, const uint8_t flags) {
  if (!roomForBeast(state) || species >= SPECIES_COUNT) return false;
  Beast beast{};
  beast.species = species;
  beast.grade = gradeIndex(grade);
  beast.level = 1;
  beast.flags = flags;
  if (contractedCount(state) < contractSlots(state)) beast.flags |= BEAST_CONTRACTED;
  state.beasts[state.beastCount++] = beast;
  if (state.hoPhap == 0 && (beast.flags & BEAST_CONTRACTED) != 0) state.hoPhap = state.beastCount;
  return true;
}

// An egg hatches the linh thú of its element, or its thú quý at
// RARE_HATCH_PERCENT for the grade. The roll is made only when there is room.
bool hatchInto(State& state, const Grade grade, const Element element) {
  if (!roomForBeast(state)) return false;
  const bool rare = nextRandom(state) % 100U < RARE_HATCH_PERCENT[gradeIndex(grade)];
  const auto species = static_cast<uint8_t>(static_cast<uint8_t>(element) % ELEMENT_COUNT + (rare ? RARE_FIRST : 0));
  return newBeast(state, species, grade, BEAST_NEW);
}

}  // namespace

const char* gradeName(const Grade grade) { return GRADE_NAMES[gradeIndex(grade)]; }

bool isRareSpecies(const uint8_t species) { return species >= RARE_FIRST && species < YEU_THU_FIRST; }

const char* speciesName(const uint8_t species) { return species < SPECIES_COUNT ? SPECIES[species].name : ""; }

Element speciesElement(const uint8_t species) {
  return species < SPECIES_COUNT ? SPECIES[species].element : Element::Kim;
}

const char* speciesSlug(const uint8_t species) { return SPECIES[species < SPECIES_COUNT ? species : 0].slug; }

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
  if ((beast.flags & BEAST_CONTRACTED) == 0 || vienCount(state) >= VIEN_MAX) {
    return false;
  }
  beast.flags &= static_cast<uint8_t>(~BEAST_CONTRACTED);
  if (state.hoPhap == index + 1) state.hoPhap = 0;
  return true;
}

bool releaseBeast(State& state, const uint8_t index) {
  if (!validIndex(state, index)) return false;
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
  out.coDuyen = state.coDuyen != CO_DUYEN_NONE;
  bool bagged = false;
  for (const uint8_t n : state.eggBag) bagged = bagged || n > 0;
  bool freeSlot = false;
  for (uint8_t i = 0; i < incubatorSlots(state); ++i) freeSlot = freeSlot || state.incubators[i].grade == 0;
  out.eggWaits = bagged && freeSlot;
  out.newPhapBao = state.newPhapBao;
  out.encounters = encounterCount(state);
  out.sectNews = state.sectRank > 0 && state.sectNews != 0;
  for (uint8_t plot = 0; plot < FIELD_PLOTS; ++plot) {
    out.field = out.field || plotRipe(state, plot) || plotWilted(state, plot) || plotAtRisk(state, plot);
  }
  out.tower = towerBlock(state) == TowerBlock::None;
  out.candidate = candidateWaits(state);
  out.discipleGifts = state.discipleNews.returns > 0;
  return out;
}

// --- Wounds, yêu thú and the Phường thị (phase 4b) ---

namespace {

uint8_t healed(const uint8_t wound, const uint32_t amount) {
  return amount >= wound ? 0 : static_cast<uint8_t>(wound - amount);
}

}  // namespace

namespace {
// The percent of the maximum HP `minutes` of reading heal.
uint32_t healedPercent(const State& state, const uint32_t minutes) {
  // Thanh Lộc in a contract slot heals faster.
  uint32_t m = minutes * (hasJob(state, PHUONG_HOANG) ? PHUONG_HOANG_HEAL_PERCENT : HEAL_PERCENT_PER_MINUTE);
  if (biTichActive(state, Element::Thuy, 2)) m = m * BI_TICH_HEAL_PERCENT / 100U;  // Thủy, tầng 2
  return m;
}
}  // namespace

uint32_t minutesToHeal(const State& state, const uint8_t wound) {
  uint32_t minutes = 0;
  while (minutes < 100 && healedPercent(state, minutes) < wound) ++minutes;
  return minutes;
}

void heal(State& state, const uint16_t minutes) {
  const uint32_t m = healedPercent(state, minutes);
  state.wound = healed(state.wound, m);
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    Beast& b = state.beasts[i];
    b.wound = healed(b.wound, m);
    if (b.wound == 0) b.flags &= static_cast<uint8_t>(~BEAST_FAINTED);
  }
}

void rollEncounters(State& state, const uint16_t minutes, const Element element, CreditEvents& events) {
  uint32_t total = static_cast<uint32_t>(state.encounterRollMinutes) + minutes;
  while (total >= ENCOUNTER_ROLL_MINUTES) {
    total -= ENCOUNTER_ROLL_MINUTES;
    if (nextRandom(state) % 100U >= ENCOUNTER_CHANCE_PERCENT) continue;
    const uint8_t count = encounterCount(state);
    if (count >= ENCOUNTER_MAX) continue;  // the queue is full: this one passes by
    // Tiết khí: some yêu thú come from the season, not the book.
    Element from = element;
    if (state.today.known && nextRandom(state) % 100U < SEASON_ENCOUNTER_PERCENT) from = state.today.season;
    const uint8_t species = static_cast<uint8_t>(YEU_THU_FIRST + static_cast<uint8_t>(from) * YEU_THU_PER_ELEMENT +
                                                 nextRandom(state) % YEU_THU_PER_ELEMENT);
    const uint8_t* weights = EGG_GRADE_WEIGHTS[clampRealm(state.realm)];
    uint32_t pick = nextRandom(state) % 100U;
    uint8_t grade = 0;
    while (grade < GRADE_COUNT - 1 && pick >= weights[grade]) pick -= weights[grade++];
    state.encounters[count] = Encounter{static_cast<uint8_t>(species + 1), grade};
    if (events.encounters < 0xFF) ++events.encounters;
  }
  state.encounterRollMinutes = static_cast<uint16_t>(total);
}

uint8_t encounterCount(const State& state) {
  uint8_t n = 0;
  while (n < ENCOUNTER_MAX && state.encounters[n].species != 0) ++n;
  return n;
}

void removeEncounter(State& state, const uint8_t slot) {
  if (slot >= ENCOUNTER_MAX) return;
  for (uint8_t i = slot; i + 1 < ENCOUNTER_MAX; ++i) state.encounters[i] = state.encounters[i + 1];
  state.encounters[ENCOUNTER_MAX - 1] = Encounter{};
}

bool beastCanFight(const Beast& beast) {
  return (beast.flags & BEAST_CONTRACTED) != 0 && (beast.flags & BEAST_FAINTED) == 0 && beast.wound < 100;
}

bool cultivatorCanFight(const State& state) { return state.wound < 100; }

uint8_t giveBeastExp(Beast& beast, const uint32_t exp) { return addExp(beast, exp); }

bool addBeast(State& state, const uint8_t species, const Grade grade) { return newBeast(state, species, grade, 0); }

uint32_t gameRandom(State& state) { return nextRandom(state); }

Grade gradeForRoll(const uint8_t realm, uint32_t roll) {
  const uint8_t* weights = EGG_GRADE_WEIGHTS[clampRealm(realm)];
  roll %= 100U;
  uint8_t grade = 0;
  while (grade < GRADE_COUNT - 1 && roll >= weights[grade]) roll -= weights[grade++];
  return static_cast<Grade>(grade);
}

bool hasJob(const State& state, const uint8_t species) {
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    const Beast& b = state.beasts[i];
    if (b.species == species && (b.flags & BEAST_CONTRACTED) != 0) return true;
  }
  return false;
}

uint8_t theLucMax(const State& state) {
  return static_cast<uint8_t>(THE_LUC_MAX + (hasJob(state, KY_LAN) ? THE_LUC_KY_LAN : 0) +
                              (biTichActive(state, Element::Tho, 2) ? THE_LUC_BI_TICH : 0));
}

uint16_t forgeMinutes(const State& state) { return hasJob(state, BACH_HO) ? BACH_HO_FORGE_MINUTES : FORGE_MINUTES; }

bool addRolledEgg(State& state, Grade* gradeOut) {
  const uint8_t* weights = EGG_GRADE_WEIGHTS[clampRealm(state.realm)];
  uint32_t pick = nextRandom(state) % 100U;
  uint8_t grade = 0;
  while (grade < GRADE_COUNT - 1 && pick >= weights[grade]) pick -= weights[grade++];
  if (gradeOut != nullptr) *gradeOut = static_cast<Grade>(grade);
  if (state.eggBag[grade] >= EGG_BAG_MAX) return false;
  ++state.eggBag[grade];
  if (state.newEggs < 0xFF) ++state.newEggs;
  return true;
}

bool buyYeuDan(State& state) {
  if (state.linhThach < SHOP_YEU_DAN_PRICE || state.yeuDan >= 0xFFFFU) return false;
  state.linhThach -= SHOP_YEU_DAN_PRICE;
  ++state.yeuDan;
  return true;
}

bool canBuyLoDan(const State& state, const uint8_t lo) {
  return lo < LO_DAN_COUNT && lo > state.loDan && state.realm >= LO_DAN_REALM[lo] &&
         state.linhThach >= LO_DAN_PRICE[lo];
}

bool buyLoDan(State& state, const uint8_t lo) {
  if (!canBuyLoDan(state, lo)) return false;
  state.linhThach -= LO_DAN_PRICE[lo];
  state.loDan = lo;
  return true;
}

bool buyEgg(State& state) {
  if (state.linhThach < SHOP_EGG_PRICE || state.eggBag[0] >= EGG_BAG_MAX) return false;
  state.linhThach -= SHOP_EGG_PRICE;
  ++state.eggBag[0];
  if (state.newEggs < 0xFF) ++state.newEggs;
  return true;
}

// --- Đan dược (phase 4) ---

namespace {

constexpr const char* HERB_NAMES[ELEMENT_COUNT] = {"Kim Tinh Thảo", "Thanh Mộc Chi", "Băng Tâm Liên", "Xích Viêm Quả",
                                                   "Hoàng Thổ Sâm"};
constexpr const char* PILL_NAMES[PILL_COUNT] = {"Tụ Khí Đan", "Linh Thú Đan", "Hộ Mạch Đan", "Bồi Nguyên Đan",
                                                "Tẩy Tủy Đan"};
constexpr Recipe RECIPES[PILL_COUNT] = {
    {3, false, false, 0},  // Tụ Khí: 3 herbs of one element
    {3, false, false, 1},  // Linh Thú: 3 herbs of the beast's element + 1 yêu đan
    {1, true, false, 0},   // Hộ Mạch: 1 herb of each element
    {5, false, true, 2},   // Bồi Nguyên: 5 herbs of any element + 2 yêu đan
    {2, true, false, 3},   // Tẩy Tủy: 2 herbs of each element + 3 yêu đan
};

uint8_t pillIndex(const Pill pill) {
  const auto p = static_cast<uint8_t>(pill);
  return p < PILL_COUNT ? p : 0;
}

uint8_t elementIndex(const Element element) {
  const auto e = static_cast<uint8_t>(element);
  return e < ELEMENT_COUNT ? e : 0;
}

// The herbs a recipe takes, by element: Bồi Nguyên's come from the largest stocks.
bool herbsFor(const State& state, const Pill pill, const Element element, uint8_t (&take)[ELEMENT_COUNT]) {
  const Recipe& r = RECIPES[pillIndex(pill)];
  for (uint8_t& n : take) n = 0;
  if (r.each) {
    for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) take[e] = r.herbs;
  } else if (r.anyElement) {
    uint8_t left[ELEMENT_COUNT];
    for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) left[e] = state.herbs[e];
    for (uint8_t i = 0; i < r.herbs; ++i) {
      uint8_t best = 0;
      for (uint8_t e = 1; e < ELEMENT_COUNT; ++e) {
        if (left[e] > left[best]) best = e;
      }
      if (left[best] == 0) return false;
      --left[best];
      ++take[best];
    }
  } else {
    take[elementIndex(element)] = r.herbs;
  }
  for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
    if (state.herbs[e] < take[e]) return false;
  }
  return true;
}

uint8_t& pillSlot(State& state, const Pill pill, const Element element) {
  return pill == Pill::LinhThu ? state.linhThuDan[elementIndex(element)] : state.pills[pillIndex(pill)];
}

}  // namespace

const char* herbName(const Element element) { return HERB_NAMES[elementIndex(element)]; }

const char* pillName(const Pill pill) { return PILL_NAMES[pillIndex(pill)]; }

const Recipe& recipeFor(const Pill pill) { return RECIPES[pillIndex(pill)]; }

void rollHerbs(State& state, const uint16_t minutes, const Element element, CreditEvents& events) {
  uint32_t total = static_cast<uint32_t>(state.herbRollMinutes) + minutes;
  const uint8_t e = elementIndex(element);
  while (total >= HERB_ROLL_MINUTES) {
    total -= HERB_ROLL_MINUTES;
    const bool hit = state.herbMisses >= HERB_MISSES_BEFORE_GUARANTEE || nextRandom(state) % 100U < HERB_CHANCE_PERCENT;
    if (!hit) {
      if (state.herbMisses < 0xFF) ++state.herbMisses;
      continue;
    }
    if (state.herbs[e] >= HERB_MAX) continue;  // a full store skips the herb, keeps the miss counter
    ++state.herbs[e];
    state.herbMisses = 0;
    if (events.herbsFound < 0xFF) ++events.herbsFound;
  }
  state.herbRollMinutes = static_cast<uint16_t>(total);
}

uint8_t pillSuccessPercent(const State& state) { return pillSuccessPercent(state, state.loDan); }

uint8_t pillSuccessPercent(const State& state, const uint8_t lo) {
  uint8_t percent = LO_DAN_SUCCESS_PERCENT[lo < LO_DAN_COUNT ? lo : 0];
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    const Beast& b = state.beasts[i];
    if (b.species == XICH_DIEM_DIEU && (b.flags & BEAST_CONTRACTED) != 0) {
      percent = static_cast<uint8_t>(percent + DAN_HOA_BONUS_PERCENT);
      break;
    }
  }
  // Mộc bí tịch, tầng 2 and 3.
  for (uint8_t tang = 2; tang <= BI_TICH_TANG; ++tang) {
    if (biTichActive(state, Element::Moc, tang)) percent = static_cast<uint8_t>(percent + BI_TICH_PILL_PERCENT);
  }
  // Ông Táo, the kitchen god's day.
  if (state.today.known && state.today.festival == Festival::OngTao) {
    percent = static_cast<uint8_t>(percent + ONG_TAO_PILL_PERCENT);
  }
  return percent < PILL_SUCCESS_MAX_PERCENT ? percent : PILL_SUCCESS_MAX_PERCENT;
}

bool canCraft(const State& state, const Pill pill, const Element element) {
  const Recipe& r = RECIPES[pillIndex(pill)];
  uint8_t take[ELEMENT_COUNT];
  if (state.yeuDan < r.yeuDan || !herbsFor(state, pill, element, take)) return false;
  const uint8_t held = pill == Pill::LinhThu ? state.linhThuDan[elementIndex(element)] : state.pills[pillIndex(pill)];
  return held < PILL_MAX;
}

CraftResult craftPill(State& state, const Pill pill, const Element element) {
  if (!canCraft(state, pill, element)) return CraftResult::NotAllowed;
  uint8_t take[ELEMENT_COUNT];
  herbsFor(state, pill, element, take);
  const bool made = nextRandom(state) % 100U < pillSuccessPercent(state);
  for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
    // A failure gives back the smaller half of each herb.
    state.herbs[e] = static_cast<uint8_t>(state.herbs[e] - (made ? take[e] : take[e] - take[e] / 2));
  }
  if (!made) return CraftResult::Failed;
  state.yeuDan = static_cast<uint16_t>(state.yeuDan - RECIPES[pillIndex(pill)].yeuDan);
  ++pillSlot(state, pill, element);
  noteQuest(state, QuestKind::Craft);
  return CraftResult::Made;
}

uint8_t pillCount(const State& state, const Pill pill) {
  if (pill != Pill::LinhThu) return state.pills[pillIndex(pill)];
  unsigned n = 0;
  for (const uint8_t v : state.linhThuDan) n += v;
  return static_cast<uint8_t>(n > 0xFF ? 0xFF : n);
}

uint8_t tuKhiLeftToday(const State& state, const uint32_t today) {
  const uint8_t used = state.pillDay == today ? state.tuKhiToday : 0;
  return used >= TU_KHI_PER_DAY ? 0 : static_cast<uint8_t>(TU_KHI_PER_DAY - used);
}

bool useTuKhi(State& state, const uint32_t today) {
  uint8_t& held = state.pills[pillIndex(Pill::TuKhi)];
  if (held == 0 || tuKhiLeftToday(state, today) == 0) return false;
  if (state.pillDay != today) {
    state.pillDay = today;
    state.tuKhiToday = 0;
  }
  ++state.tuKhiToday;
  --held;
  state.linhKhi += TU_KHI_LINH_KHI;
  return true;
}

bool useHoMach(State& state, const uint32_t today) {
  uint8_t& held = state.pills[pillIndex(Pill::HoMach)];
  if (held == 0 || today == 0 || state.hoMachDay == today) return false;
  --held;
  state.hoMachDay = today;
  return true;
}

bool useBoiNguyen(State& state) {
  uint8_t& held = state.pills[pillIndex(Pill::BoiNguyen)];
  if (held == 0 || state.bua >= MAX_BUA) return false;
  --held;
  ++state.bua;
  return true;
}

bool useTayTuy(State& state) {
  uint8_t& held = state.pills[pillIndex(Pill::TayTuy)];
  if (held == 0) return false;
  uint8_t strongest = 0;
  uint8_t weakest = 0;
  for (uint8_t e = 1; e < ELEMENT_COUNT; ++e) {
    if (state.rootLinhKhi[e] > state.rootLinhKhi[strongest]) strongest = e;
    if (state.rootLinhKhi[e] < state.rootLinhKhi[weakest]) weakest = e;
  }
  const uint32_t moved = state.rootLinhKhi[strongest] * TAY_TUY_PERCENT / 100U;
  if (strongest == weakest || moved == 0) return false;
  --held;
  state.rootLinhKhi[strongest] -= moved;
  state.rootLinhKhi[weakest] += moved;
  return true;
}

bool useLinhThuDan(State& state, const uint8_t index) {
  if (!validIndex(state, index)) return false;
  Beast& beast = state.beasts[index];
  uint8_t& held = state.linhThuDan[elementIndex(speciesElement(beast.species))];
  if (held == 0 || beast.level >= levelCap(static_cast<Grade>(beast.grade))) return false;
  --held;
  ++beast.level;
  if (beast.level >= levelCap(static_cast<Grade>(beast.grade))) beast.exp = 0;
  return true;
}

// --- Pháp bảo (phase 4) ---

namespace {

constexpr const char* PHAP_BAO_PREFIX[ELEMENT_COUNT] = {"Canh Kim", "Thanh Mộc", "Huyền Thủy", "Liệt Hỏa", "Hậu Thổ"};
constexpr const char* PHAP_BAO_KIND_NAMES[PHAP_BAO_KINDS] = {"Kiếm", "Ấn", "Thuẫn", "Giáp", "Ngoa", "Châu"};
constexpr const char* PHAP_BAO_GRADE_NAMES[PHAP_BAO_GRADES] = {"Hạ phẩm", "Trung phẩm", "Thượng phẩm", "Cực phẩm"};
constexpr uint8_t PHAP_BAO_BONUS[PHAP_BAO_GRADES] = {4, 6, 9, 12};
// Combat percent per grade step; three Cực phẩm in their best stat reach the
// design's +30%.
constexpr uint8_t PHAP_BAO_COMBAT[PHAP_BAO_GRADES] = {4, 6, 8, 10};
constexpr uint8_t PHAP_BAO_SLOTS_BY_REALM[REALM_COUNT] = {1, 1, 2, 2, 3, 3, 3, 3, 3, 3};
// Percent chance of each grade by realm.
constexpr uint8_t PHAP_BAO_GRADE_WEIGHTS[REALM_COUNT][PHAP_BAO_GRADES] = {
    {80, 20, 0, 0},                                                          // Luyện Khí
    {60, 35, 5, 0},                                                          // Trúc Cơ
    {50, 35, 15, 0},                                                         // Kết Đan
    {35, 40, 20, 5},                                                         // Nguyên Anh
    {25, 40, 25, 10}, {25, 40, 25, 10}, {25, 40, 25, 10}, {25, 40, 25, 10},  // Hóa Thần on
    {25, 40, 25, 10}, {25, 40, 25, 10},
};

uint8_t clampItem(const uint8_t item) { return item < PHAP_BAO_ITEMS ? item : 0; }

}  // namespace

uint8_t phapBaoType(const Element element, const PhapBaoKind kind) {
  return static_cast<uint8_t>(elementIndex(element) * PHAP_BAO_KINDS + static_cast<uint8_t>(kind) % PHAP_BAO_KINDS);
}

uint8_t phapBaoItem(const uint8_t type, const uint8_t grade) {
  return static_cast<uint8_t>((type % PHAP_BAO_TYPES) * PHAP_BAO_GRADES + grade % PHAP_BAO_GRADES);
}

Element phapBaoElement(const uint8_t item) {
  return static_cast<Element>(clampItem(item) / PHAP_BAO_GRADES / PHAP_BAO_KINDS);
}

PhapBaoKind phapBaoKind(const uint8_t item) {
  return static_cast<PhapBaoKind>(clampItem(item) / PHAP_BAO_GRADES % PHAP_BAO_KINDS);
}

uint8_t phapBaoGrade(const uint8_t item) { return clampItem(item) % PHAP_BAO_GRADES; }

void phapBaoName(const uint8_t item, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  std::snprintf(out, outSize, "%s %s", PHAP_BAO_PREFIX[elementIndex(phapBaoElement(item))],
                PHAP_BAO_KIND_NAMES[static_cast<uint8_t>(phapBaoKind(item))]);
}

const char* phapBaoGradeName(const uint8_t grade) { return PHAP_BAO_GRADE_NAMES[grade % PHAP_BAO_GRADES]; }

PhapBaoKind kindForHash(const uint32_t hash) {
  return static_cast<PhapBaoKind>((hash / ELEMENT_COUNT) % PHAP_BAO_KINDS);
}

uint8_t phapBaoBonusPercent(const uint8_t grade) { return PHAP_BAO_BONUS[grade % PHAP_BAO_GRADES]; }

uint8_t equippedBonusPercent(const State& state, const Element element) {
  uint8_t percent = 0;
  for (uint8_t slot = 0; slot < PHAP_BAO_SLOTS; ++slot) {
    const uint8_t e = state.equipped[slot];
    if (e == 0 || phapBaoElement(static_cast<uint8_t>(e - 1)) != element) continue;
    percent = static_cast<uint8_t>(percent + phapBaoBonusPercent(phapBaoGrade(static_cast<uint8_t>(e - 1))));
  }
  return percent;
}

CombatBonus phapBaoCombat(const uint8_t item) {
  const uint8_t v = PHAP_BAO_COMBAT[phapBaoGrade(item)];
  const auto half = static_cast<uint8_t>(v / 2);
  switch (phapBaoKind(item)) {
    case PhapBaoKind::Kiem:
      return {0, v, 0, 0};
    case PhapBaoKind::An:
      return {0, half, 0, half};
    case PhapBaoKind::Thuan:
      return {0, 0, v, 0};
    case PhapBaoKind::Giap:
      return {v, 0, half, 0};
    case PhapBaoKind::Ngoa:
      return {0, 0, 0, v};
    case PhapBaoKind::Chau:
      return {half, half, half, 0};
  }
  return {0, 0, 0, 0};
}

uint8_t phapBaoSlots(const State& state) { return PHAP_BAO_SLOTS_BY_REALM[clampRealm(state.realm)]; }

bool forgePhapBao(State& state, const uint32_t bookHash) {
  if (bookHash == 0) return false;
  const uint8_t type = phapBaoType(elementForHash(bookHash), kindForHash(bookHash));
  const uint8_t* weights = PHAP_BAO_GRADE_WEIGHTS[clampRealm(state.realm)];
  uint32_t pick = nextRandom(state) % 100U;
  uint8_t grade = 0;
  while (grade < PHAP_BAO_GRADES - 1 && pick >= weights[grade]) pick -= weights[grade++];
  const uint8_t item = phapBaoItem(type, grade);
  if (state.phapBao[item] >= PHAP_BAO_MAX) return false;
  ++state.phapBao[item];
  state.phapBaoSeen |= 1UL << type;
  if (state.newPhapBao < 0xFF) ++state.newPhapBao;
  state.lastForged = static_cast<uint8_t>(item + 1);
  return true;
}

bool addPhapBao(State& state, const uint8_t type, const uint8_t grade) {
  if (type >= PHAP_BAO_TYPES || grade >= PHAP_BAO_GRADES) return false;
  const uint8_t item = phapBaoItem(type, grade);
  if (state.phapBao[item] >= PHAP_BAO_MAX) return false;
  ++state.phapBao[item];
  state.phapBaoSeen |= 1UL << type;
  if (state.newPhapBao < 0xFF) ++state.newPhapBao;
  state.lastForged = static_cast<uint8_t>(item + 1);
  return true;
}

bool claimCoDuyen(State& state, CoDuyenReward& out) {
  out = CoDuyenReward{};
  if (state.coDuyen == CO_DUYEN_NONE) return false;
  out.big = state.coDuyen == CO_DUYEN_BIG;
  state.coDuyen = CO_DUYEN_NONE;
  const uint8_t times = out.big ? 2 : 1;
  const uint32_t pick = nextRandom(state) % 100U;
  if (pick < 50) {
    out.kind = CoDuyenKind::Herbs;
    out.element = static_cast<Element>(nextRandom(state) % ELEMENT_COUNT);
    uint8_t& held = state.herbs[static_cast<uint8_t>(out.element)];
    const uint8_t n = static_cast<uint8_t>(std::min<uint32_t>(2U * times, HERB_MAX - held));
    held = static_cast<uint8_t>(held + n);
    out.count = n;
  } else if (pick < 70) {
    out.kind = CoDuyenKind::Egg;
    Grade grade = Grade::Pham;
    const bool placed = addRolledEgg(state, &grade);
    uint8_t g = static_cast<uint8_t>(grade);
    if (placed && out.big && g + 1 < GRADE_COUNT && state.eggBag[g + 1] < EGG_BAG_MAX) {
      // The big one: a grade higher.
      --state.eggBag[g];
      ++state.eggBag[++g];
    }
    out.grade = g;
    out.count = placed ? 1 : 0;
  } else if (pick < 85) {
    out.kind = CoDuyenKind::PhapBao;
    const uint8_t type = static_cast<uint8_t>(nextRandom(state) % PHAP_BAO_TYPES);
    out.grade = out.big ? 1 : 0;
    out.item = phapBaoItem(type, out.grade);
    out.count = addPhapBao(state, type, out.grade) ? 1 : 0;
  } else {
    out.kind = CoDuyenKind::LinhThach;
    out.linhThach = addLinhThach(state, (30U + 10U * state.realm) * times);
  }
  return true;
}

uint8_t phapBaoSeenCount(const State& state) {
  uint8_t n = 0;
  for (uint8_t t = 0; t < PHAP_BAO_TYPES; ++t) n = static_cast<uint8_t>(n + ((state.phapBaoSeen >> t) & 1U));
  return n;
}

bool equipPhapBao(State& state, const uint8_t item) {
  if (item >= PHAP_BAO_ITEMS || state.phapBao[item] == 0) return false;
  for (uint8_t slot = 0; slot < phapBaoSlots(state); ++slot) {
    if (state.equipped[slot] != 0) continue;
    state.equipped[slot] = static_cast<uint8_t>(item + 1);
    --state.phapBao[item];
    return true;
  }
  return false;
}

bool unequipPhapBao(State& state, const uint8_t slot) {
  if (slot >= PHAP_BAO_SLOTS || state.equipped[slot] == 0) return false;
  const uint8_t item = static_cast<uint8_t>(state.equipped[slot] - 1);
  if (state.phapBao[item] >= PHAP_BAO_MAX) return false;
  ++state.phapBao[item];
  state.equipped[slot] = 0;
  return true;
}

bool fusePhapBao(State& state, const uint8_t item) {
  if (item >= PHAP_BAO_ITEMS || phapBaoGrade(item) + 1 >= PHAP_BAO_GRADES ||
      state.phapBao[item] < PHAP_BAO_FUSE_COUNT || state.phapBao[item + 1] >= PHAP_BAO_MAX) {
    return false;
  }
  state.phapBao[item] = static_cast<uint8_t>(state.phapBao[item] - PHAP_BAO_FUSE_COUNT);
  ++state.phapBao[item + 1];
  return true;
}

void clearNewPhapBao(State& state) { state.newPhapBao = 0; }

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

Element seasonElement(const double sunLongitude) {
  struct Lap {
    double degrees;
    Element element;  // the season it opens
  };
  static constexpr Lap LAPS[4] = {{315.0, Element::Moc}, {45.0, Element::Hoa}, {135.0, Element::Kim}, {225.0, Element::Thuy}};
  double l = sunLongitude - 360.0 * static_cast<int>(sunLongitude / 360.0);
  if (l < 0) l += 360.0;
  // Degrees since each Lập: the latest one passed opens the season, unless the
  // next one is less than 18 deg away (tứ quý, Thổ).
  for (const Lap& lap : LAPS) {
    double before = lap.degrees - l;
    if (before < 0) before += 360.0;
    if (before > 0 && before <= SEASON_THO_DEGREES) return Element::Tho;
  }
  Element season = Element::Thuy;
  double best = 361.0;
  for (const Lap& lap : LAPS) {
    double since = l - lap.degrees;
    if (since < 0) since += 360.0;
    if (since < best) {
      best = since;
      season = lap.element;
    }
  }
  return season;
}

Festival festivalOf(const int lunarDay, const int lunarMonth, const bool leap) {
  if (leap) return Festival::None;
  if (lunarMonth == 1 && lunarDay >= 1 && lunarDay <= 3) return Festival::Tet;
  if (lunarMonth == 1 && lunarDay == 15) return Festival::NguyenTieu;
  if (lunarMonth == 3 && lunarDay == 10) return Festival::GioTo;
  if (lunarMonth == 5 && lunarDay == 5) return Festival::DoanNgo;
  if (lunarMonth == 7 && lunarDay == 15) return Festival::VuLan;
  if (lunarMonth == 8 && lunarDay == 15) return Festival::TrungThu;
  if (lunarMonth == 12 && lunarDay == 23) return Festival::OngTao;
  return Festival::None;
}

uint8_t lunarDatePercent(const int lunarDay, const int lunarMonth, const bool leap) {
  const Festival f = festivalOf(lunarDay, lunarMonth, leap);
  if (f == Festival::NguyenTieu || f == Festival::TrungThu) return FESTIVAL_DOUBLE_PERCENT;
  if (f == Festival::Tet || lunarDay == 1 || lunarDay == 15) return LUNAR_BONUS_PERCENT;
  return 100;
}

uint32_t congPhapRootNeed(const uint8_t tang) {
  return tang >= 7 ? CONG_PHAP_ROOT_HIGH : tang >= 4 ? CONG_PHAP_ROOT_MID : 0;
}

bool congPhapMoveReady(const State& state, const uint32_t bookHash, const uint8_t tang) {
  return state.rootLinhKhi[static_cast<uint8_t>(elementForHash(bookHash))] >= congPhapRootNeed(tang);
}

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
  // Version 7.
  put16(p, state.herbRollMinutes);
  *p++ = state.herbMisses;
  for (const uint8_t n : state.herbs) *p++ = n;
  for (const uint8_t n : state.pills) *p++ = n;
  for (const uint8_t n : state.linhThuDan) *p++ = n;
  put32(p, state.pillDay);
  *p++ = state.tuKhiToday;
  put32(p, state.hoMachDay);
  for (const uint8_t n : state.phapBao) *p++ = n;
  for (const uint8_t n : state.equipped) *p++ = n;
  put32(p, state.phapBaoSeen);
  *p++ = state.newPhapBao;
  *p++ = state.lastForged;
  for (const CongPhap& c : state.congPhap) *p++ = c.flags;
  // Version 8.
  *p++ = state.wound;
  for (const Beast& b : state.beasts) *p++ = b.wound;
  for (const Encounter& e : state.encounters) {
    *p++ = e.species;
    *p++ = e.grade;
  }
  put16(p, state.encounterRollMinutes);
  put32(p, state.linhThach);
  put16(p, state.battlesWon);
  // Version 9.
  *p++ = state.theLuc;
  *p++ = state.biCanh;
  put32(p, state.biCanhSeed);
  *p++ = state.biCanhPos;
  for (const uint8_t v : state.biCanhVisited) *p++ = v;
  put16(p, state.biCanhWins);
  *p++ = state.coDuyen;
  // Version 10.
  *p++ = state.loDan;
  // Version 11.
  *p++ = state.daoTam;
  put32(p, state.donNgoDay);
  *p++ = state.tamMaDone;
  // Version 12.
  *p++ = state.sectRank;
  put32(p, state.congHien);
  put32(p, state.congHienTotal);
  put32(p, state.questWeek);
  for (const Quest& q : state.quests) {
    *p++ = q.kind;
    *p++ = q.arg;
    *p++ = q.tier;
    *p++ = q.flags;
    put16(p, q.target);
    put16(p, q.progress);
  }
  for (const uint8_t n : state.questItems) *p++ = n;
  *p++ = state.donatedWeek;
  *p++ = state.sectNews;
  // Version 13.
  put16(p, state.biTich);
  // Version 14.
  for (const FieldPlot& f : state.field) {
    *p++ = f.element;
    *p++ = f.flags;
    put16(p, f.growth);
    *p++ = f.cure;
    put32(p, f.wiltDay);
  }
  put32(p, state.fieldDay);
  *p++ = state.fieldSeason;
  for (const uint8_t m : state.fieldGuard) *p++ = m;
  // Version 15.
  for (const uint8_t level : state.formations) *p++ = level;
  // Version 16.
  *p++ = state.towerBest;
  // Version 17.
  for (const Disciple& d : state.disciples) {
    *p++ = d.name;
    *p++ = d.element;
    *p++ = d.realm;
    *p++ = d.errand;
    put32(p, d.linhKhi);
    put16(p, d.errandMinutes);
  }
  *p++ = state.candidate;
  *p++ = state.candidateElement;
  put32(p, state.guideDay);
  put16(p, state.graduated);
  *p++ = state.discipleNews.returns;
  *p++ = state.discipleNews.herbs;
  *p++ = state.discipleNews.yeuDan;
  put16(p, state.discipleNews.linhThach);
  *p++ = state.discipleNews.items;
  *p++ = state.discipleNews.graduateName;
  *p++ = state.discipleNews.graduateItem;
  const uint32_t crc = crc32(0, out, static_cast<size_t>(p - out));
  put32(p, crc);
}

uint16_t savedVersion(const uint8_t* data, const size_t size) {
  if (data == nullptr || size < 6 || std::memcmp(data, MAGIC, 4) != 0) return 0;
  const uint8_t* p = data + 4;
  return get16(p);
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
  } else if (version == 6 && payload == SAVE_PAYLOAD_V6_BYTES) {
    total = SAVE_V6_BYTES;
  } else if (version == 7 && payload == SAVE_PAYLOAD_V7_BYTES) {
    total = SAVE_V7_BYTES;
  } else if (version == 8 && payload == SAVE_PAYLOAD_V8_BYTES) {
    total = SAVE_V8_BYTES;
  } else if (version == 9 && payload == SAVE_PAYLOAD_V9_BYTES) {
    total = SAVE_V9_BYTES;
  } else if (version == 10 && payload == SAVE_PAYLOAD_V10_BYTES) {
    total = SAVE_V10_BYTES;
  } else if (version == 11 && payload == SAVE_PAYLOAD_V11_BYTES) {
    total = SAVE_V11_BYTES;
  } else if (version == 12 && payload == SAVE_PAYLOAD_V12_BYTES) {
    total = SAVE_V12_BYTES;
  } else if (version == 13 && payload == SAVE_PAYLOAD_V13_BYTES) {
    total = SAVE_V13_BYTES;
  } else if (version == 14 && payload == SAVE_PAYLOAD_V14_BYTES) {
    total = SAVE_V14_BYTES;
  } else if (version == 15 && payload == SAVE_PAYLOAD_V15_BYTES) {
    total = SAVE_V15_BYTES;
  } else if (version == 16 && payload == SAVE_PAYLOAD_V16_BYTES) {
    total = SAVE_V16_BYTES;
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
      b.flags = static_cast<uint8_t>(*p++ & ~BEAST_OLD_BAN_MENH);  // no bản mệnh any more
      b.exp = get32(p);
    }
  }
  if (version >= 6) s.newEggs = *p++;
  if (version >= 7) {
    s.herbRollMinutes = get16(p);
    s.herbMisses = *p++;
    for (uint8_t& n : s.herbs) n = *p++;
    for (uint8_t& n : s.pills) n = *p++;
    for (uint8_t& n : s.linhThuDan) n = *p++;
    s.pillDay = get32(p);
    s.tuKhiToday = *p++;
    s.hoMachDay = get32(p);
    for (uint8_t& n : s.phapBao) n = *p++;
    for (uint8_t& n : s.equipped) n = *p++;
    s.phapBaoSeen = get32(p);
    s.newPhapBao = *p++;
    s.lastForged = *p++;
    for (CongPhap& c : s.congPhap) c.flags = *p++;
    if (version >= 8) {
      s.wound = *p++;
      for (Beast& b : s.beasts) b.wound = *p++;
      for (Encounter& e : s.encounters) {
        e.species = *p++;
        e.grade = *p++;
      }
      s.encounterRollMinutes = get16(p);
      s.linhThach = get32(p);
      s.battlesWon = get16(p);
    }
    if (version >= 9) {
      s.theLuc = *p++;
      s.biCanh = *p++;
      s.biCanhSeed = get32(p);
      s.biCanhPos = *p++;
      for (uint8_t& v : s.biCanhVisited) v = *p++;
      s.biCanhWins = get16(p);
      s.coDuyen = *p++;
    } else {
      s.theLuc = THE_LUC_MAX;  // the bí cảnh opens with a full thể lực
    }
  } else {
    // Books read 90 minutes before v7 already had their chance: forge again only for new reading.
    for (CongPhap& c : s.congPhap) {
      if (c.minutes >= FORGE_MINUTES) c.flags |= CONG_PHAP_FORGED;
    }
  }
  // The lò đan: older saves crafted at 80%, so they keep the Thanh Đồng Lò rather than drop to 60%.
  s.loDan = version >= 10 ? *p++ : LO_DAN_OLD_SAVES;
  if (s.loDan >= LO_DAN_COUNT) return false;
  if (version >= 11) {
    s.daoTam = *p++;
    s.donNgoDay = get32(p);
    s.tamMaDone = *p++;
  }
  if (s.daoTam > DAO_TAM_MAX || s.tamMaDone > LAST_REALM) return false;
  if (version >= 12) {
    s.sectRank = *p++;
    s.congHien = get32(p);
    s.congHienTotal = get32(p);
    s.questWeek = get32(p);
    for (Quest& q : s.quests) {
      q.kind = *p++;
      q.arg = *p++;
      q.tier = *p++;
      q.flags = *p++;
      q.target = get16(p);
      q.progress = get16(p);
      if (q.kind > QUEST_KIND_LAST || q.tier >= SECT_RANK_COUNT) return false;
    }
    for (uint8_t& n : s.questItems) {
      n = *p++;
      if (n > QUEST_ITEM_MAX) return false;
    }
    s.donatedWeek = *p++;
    s.sectNews = *p++;
    if (s.sectRank >= SECT_RANK_COUNT) return false;
  }
  if (version >= 13) {
    s.biTich = get16(p);
    if (s.biTich >= (1U << BI_TICH_COUNT)) return false;
  }
  if (version >= 14) {
    for (FieldPlot& f : s.field) {
      f.element = *p++;
      f.flags = *p++;
      f.growth = get16(p);
      f.cure = *p++;
      f.wiltDay = get32(p);
      if (f.element > ELEMENT_COUNT || (f.flags & ~FIELD_WILTED) != 0 || f.growth > FIELD_GROW_UNITS ||
          f.cure >= FIELD_CURE_MINUTES) {
        return false;
      }
    }
    s.fieldDay = get32(p);
    s.fieldSeason = *p++;
    for (uint8_t& m : s.fieldGuard) {
      m = *p++;
      if (m > FIELD_GUARD_MINUTES) return false;
    }
    if (s.fieldSeason > ELEMENT_COUNT) return false;
  }
  if (version >= 15) {
    for (uint8_t& level : s.formations) {
      level = *p++;
      if (level > 3) return false;  // FORMATION_LEVELS
    }
  }
  if (version >= 16) {
    s.towerBest = *p++;
    if (s.towerBest > 99) return false;  // TOWER_FLOORS
  }
  if (version >= 17) {
    for (Disciple& d : s.disciples) {
      d.name = *p++;
      d.element = *p++;
      d.realm = *p++;
      d.errand = *p++;
      d.linhKhi = get32(p);
      d.errandMinutes = get16(p);
      if (d.name >= 0x80 || d.element > ELEMENT_COUNT || d.realm > 2 || d.errand >= ERRAND_COUNT) return false;
    }
    s.candidate = *p++;
    s.candidateElement = *p++;
    s.guideDay = get32(p);
    s.graduated = get16(p);
    DiscipleNews& n = s.discipleNews;
    n.returns = *p++;
    n.herbs = *p++;
    n.yeuDan = *p++;
    n.linhThach = get16(p);
    n.items = *p++;
    n.graduateName = *p++;
    n.graduateItem = *p++;
    if (s.candidate > 0x80 || s.candidateElement >= ELEMENT_COUNT || n.graduateName > 0x80 ||
        n.graduateItem > PHAP_BAO_ITEMS) {
      return false;
    }
  }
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
  for (const uint8_t n : s.herbs) {
    if (n > HERB_MAX) return false;
  }
  for (const uint8_t n : s.pills) {
    if (n > PILL_MAX) return false;
  }
  for (const uint8_t n : s.linhThuDan) {
    if (n > PILL_MAX) return false;
  }
  for (const uint8_t n : s.phapBao) {
    if (n > PHAP_BAO_MAX) return false;
  }
  for (const uint8_t n : s.equipped) {
    if (n > PHAP_BAO_ITEMS) return false;
  }
  if (s.lastForged > PHAP_BAO_ITEMS || s.wound > 100) return false;
  if (s.biCanh > ELEMENT_COUNT || s.biCanhPos >= 8 * BI_CANH_VISITED_BYTES || s.coDuyen > CO_DUYEN_BIG ||
      s.theLuc > THE_LUC_MAX + THE_LUC_KY_LAN + THE_LUC_BI_TICH) {
    return false;
  }
  for (const Encounter& e : s.encounters) {
    if (e.species > SPECIES_COUNT || e.grade >= GRADE_COUNT) return false;
  }
  for (uint8_t i = 0; i < s.beastCount; ++i) {
    const Beast& b = s.beasts[i];
    if (b.species >= SPECIES_COUNT || b.grade >= GRADE_COUNT || b.level == 0 || b.wound > 100 ||
        b.level > levelCap(static_cast<Grade>(b.grade))) {
      return false;
    }
  }
  out = s;
  return true;
}

}  // namespace vanquyen

#endif
