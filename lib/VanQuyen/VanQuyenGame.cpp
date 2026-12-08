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
    {15000, 2, 4},    // Kết Đan
    {30000, 3, 4},    // Nguyên Anh
    {50000, 5, 4},    // Hóa Thần
    {69000, 7, 4},    // Luyện Hư
    {85000, 9, 4},    // Hợp Thể
    {104000, 11, 4},  // Đại Thừa
    {120000, 13, 4},  // Độ Kiếp
    {135000, 15, 1},  // Phi Thăng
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
  const uint32_t gained = LINH_KHI_PER_MINUTE * percentUnits * bonusPercent / 10000U;

  if (dayIndex != 0) {
    const uint32_t today = static_cast<uint32_t>(state.minutesToday) + minutes;
    state.minutesToday = static_cast<uint16_t>(today > 0xFFFFU ? 0xFFFFU : today);
  }
  state.lifetimeMinutes += minutes;
  state.linhKhi += gained;
  const auto index = static_cast<uint8_t>(element);
  if (index < ELEMENT_COUNT) state.rootLinhKhi[index] += gained;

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
  if (s.realm > LAST_REALM || s.finishedNext >= FINISHED_RING || s.congPhapNext >= CONG_PHAP_SLOTS || s.bua > MAX_BUA ||
      s.thienLinhCan > ELEMENT_COUNT) {
    return false;
  }
  out = s;
  return true;
}

}  // namespace vanquyen

#endif
