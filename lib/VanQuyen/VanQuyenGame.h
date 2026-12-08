#pragma once

#include <cstddef>
#include <cstdint>

// Vạn Quyển: a cultivation game levelled by reading. Pure logic, no Arduino:
// host-tested in test/vanquyen_game. Design: docs/development/vanquyen-plan.md.
namespace vanquyen {

// The five elements (ngũ hành). A book's element comes from a hash of its
// content, so the same book has the same element on every reader.
enum class Element : uint8_t { Kim = 0, Moc, Thuy, Hoa, Tho };
constexpr uint8_t ELEMENT_COUNT = 5;

// Major realms, Luyện Khí (0) to Phi Thăng (REALM_COUNT - 1).
constexpr uint8_t REALM_COUNT = 10;
constexpr uint8_t LAST_REALM = REALM_COUNT - 1;

// 220 words a minute at 10 words per linh khí.
constexpr uint32_t LINH_KHI_PER_MINUTE = 22;

// Daily cap ("kinh mạch quá tải"): full credit for the first 2 hours of a day,
// half for hours 3-4, a fifth after that.
constexpr uint16_t FULL_RATE_MINUTES = 120;
constexpr uint16_t HALF_RATE_MINUTES = 240;

// Quyển, the books a breakthrough asks for: a finished book is one quyển, and
// so is every QUYEN_MINUTES of verified reading in one book, so a web novel of
// a thousand chapters counts as it is read. A book that already gave a quyển by
// its minutes gives none more by being finished (an average book, ~5 hours,
// is one quyển either way).
constexpr uint16_t QUYEN_MINUTES = 300;
// A book's công pháp tầng give TANG_LINH_KHI each across the whole book, so a
// long book would earn less than the short books read in the same hours: its
// second quyển by minutes and every later one give a whole công pháp's worth.

// A book counts as finished once its progress reaches this percent.
constexpr uint8_t BOOK_DONE_PERCENT = 98;
// Recently finished books, so re-reading the ending does not count twice.
constexpr uint8_t FINISHED_RING = 16;

struct RealmInfo {
  uint32_t threshold;    // total linh khí needed to enter the realm
  uint16_t booksNeeded;  // quyển needed to break through into it
  uint8_t subStages;     // Luyện Khí has 9 layers, later realms 4 stages
};

const RealmInfo& realmInfo(uint8_t realm);
// Vietnamese names (proper nouns, not translated).
const char* realmName(uint8_t realm);
// "Tầng 3" for Luyện Khí, "Sơ kỳ".."Đại viên mãn" after it; written into `out`.
void subStageName(uint8_t realm, uint8_t subStage, char* out, size_t outSize);
const char* elementName(Element element);

// Reading rhythm (phase 2a of the plan). Days are local calendar days counted
// from 1970-01-01; every rule waits while the day is unknown (0).
constexpr uint16_t READING_DAY_MINUTES = 20;  // a "reading day" has this many verified minutes
constexpr uint8_t MAX_BUA = 3;                // bùa hộ pháp held at most
constexpr uint8_t WEEKLY_DAYS = 5;            // reading days in a Monday-Sunday week for the reward
constexpr uint32_t WEEKLY_LINH_KHI = 300;     // weekly reward (flat: reading itself does not grow with realm)
constexpr uint32_t TANG_LINH_KHI = 100;       // each new tầng of a công pháp (flat)
constexpr uint8_t CONG_PHAP_SLOTS = 8;        // books whose công pháp is remembered
constexpr uint8_t CONG_PHAP_TANG = 9;
constexpr uint8_t LUNAR_BONUS_PERCENT = 150;  // rằm and mùng một
constexpr uint32_t QUYEN_LINH_KHI = TANG_LINH_KHI * CONG_PHAP_TANG;

// Thiên kiếp before a major realm: minutes a day for days in a row.
struct Trial {
  uint8_t minutesPerDay;
  uint8_t days;
};
// The trial for breaking into `intoRealm` (1..LAST_REALM).
const Trial& trialFor(uint8_t intoRealm);

struct CongPhap {
  uint32_t bookHash = 0;
  uint8_t tang = 0;      // 0..CONG_PHAP_TANG
  uint16_t minutes = 0;  // verified minutes read in this book (save v3)
};

struct State {
  uint32_t linhKhi = 0;                      // linh khí gathered in this life
  uint32_t lifetimeMinutes = 0;              // verified reading minutes credited
  uint32_t rootLinhKhi[ELEMENT_COUNT] = {};  // linh căn: linh khí by book element
  uint32_t finishedBooks[FINISHED_RING] = {};
  uint32_t dayIndex = 0;  // local day of minutesToday; 0 = clock unknown
  uint16_t minutesToday = 0;
  uint16_t booksFinished = 0;  // quyển (see QUYEN_MINUTES)
  uint8_t realm = 0;
  uint8_t finishedNext = 0;  // next slot of finishedBooks to overwrite
  // Save v2: reading rhythm.
  uint32_t lastReadingDay = 0;  // last day that became a reading day
  uint32_t lastTrialDay = 0;    // last day that counted for the thiên kiếp trial
  uint32_t coveredThrough = 0;  // missed days up to here were covered by bùa
  uint32_t week = 0;            // Monday-based week of weekDays
  uint16_t streak = 0;          // reading days in a row
  uint8_t trialDays = 0;        // trial days in a row so far
  uint8_t bua = 0;              // bùa hộ pháp held
  uint8_t weekDays = 0;         // reading days in `week`
  uint8_t congPhapNext = 0;     // next slot of congPhap to overwrite
  CongPhap congPhap[CONG_PHAP_SLOTS] = {};
  // Save v4: chuyển thế.
  uint32_t pastLinhKhi = 0;  // linh khí gathered in earlier lives
  uint8_t lives = 0;         // chuyển thế done
  uint8_t thienLinhCan = 0;  // 1 + element of the last life's strongest root; 0 = none
};

// What a credit did besides adding linh khí, for the screens to tell.
struct CreditEvents {
  bool readingDay = false;    // today just became a reading day
  bool trialDay = false;      // today just counted for the thiên kiếp trial
  bool trialReset = false;    // the trial started over (a missed day, no bùa)
  bool streakReset = false;   // the streak started over
  uint8_t buaUsed = 0;        // bùa spent on missed days
  bool weeklyReward = false;  // the weekly challenge was just met
  uint32_t bonusLinhKhi = 0;  // weekly reward included in the gain
};

// Sub-stage reached inside the current realm; stops at the realm's last one
// until a breakthrough.
uint8_t subStage(const State& state);
// Linh khí from the start of the current sub-stage, and the size of one.
uint32_t subStageProgress(const State& state);
uint32_t subStageSize(const State& state);

// Chuyển thế: after Phi Thăng the cultivator may start again from Luyện Khí.
// Each life needs LIFE_SPEEDUP_PERCENT less linh khí and quyển than the one
// before, down to LIFE_FLOOR_PERCENT; thiên kiếp trials stay the same.
constexpr uint8_t LIFE_SPEEDUP_PERCENT = 15;
constexpr uint8_t LIFE_FLOOR_PERCENT = 60;
uint8_t lifePercent(const State& state);
// Linh khí (counted in this life) and quyển needed to enter `realm`.
uint32_t realmThreshold(const State& state, uint8_t realm);
uint16_t quyenNeeded(const State& state, uint8_t realm);
bool canChuyenThe(const State& state);
// Starts the next life: realm, linh khí, quyển, linh căn and the trial start
// over; công pháp, finished books, the reading rhythm and bùa stay. The last
// life's strongest root becomes the thiên linh căn (shown, no bonus).
bool chuyenThe(State& state);
// Title after `lives` chuyển thế (Vietnamese proper noun); "" before the first.
const char* lifeTitle(uint8_t lives);

// Linh khí and finished books are enough for the next realm: the thiên kiếp
// trial runs from here.
bool trialOpen(const State& state);
// The trial is passed too: breakthrough() will succeed.
bool canBreakthrough(const State& state);
bool breakthrough(State& state);

// Percent of the normal rate a minute earns when `minutesBefore` were already
// read that day.
uint8_t dailyRatePercent(uint16_t minutesBefore);

// Week (Monday-Sunday) of a local day; day 0 = Thursday 1970-01-01.
uint32_t weekOf(uint32_t day);

// Credits verified reading minutes on local day `dayIndex` and applies the
// reading rhythm. `dayIndex` 0 (no trusted clock) skips the daily cap and the
// rhythm. `bonusPercent` scales the minutes' linh khí (rằm and mùng một).
// Returns the linh khí gained, rewards included.
uint32_t creditMinutes(State& state, uint16_t minutes, Element element, uint32_t dayIndex, uint8_t bonusPercent = 100,
                       CreditEvents* events = nullptr);

// Counts a book as finished the first time its progress passes
// BOOK_DONE_PERCENT: one quyển, unless its minutes already gave one. Returns
// true when a quyển was counted now.
bool noteBookProgress(State& state, uint32_t bookHash, uint8_t percent);

// Raises the book's công pháp toward the tầng its progress reaches (percent in
// ninths), one tầng per call so a jump to the last page is not nine at once.
// Returns the linh khí the new tầng gave (0 when none).
uint32_t noteCongPhap(State& state, uint32_t bookHash, uint8_t percent);
// Adds verified minutes read in a book; every QUYEN_MINUTES in it is one quyển,
// and from the second one on gives QUYEN_LINH_KHI. Returns the quyển counted now.
uint8_t noteBookMinutes(State& state, uint32_t bookHash, uint16_t minutes);
// The book was read before: its công pháp is remembered or it was finished.
// A book not known yet is "khai mở bí kíp" when it is opened.
bool bookKnown(const State& state, uint32_t bookHash);
// Tầng of a book's công pháp (0 when not remembered).
uint8_t congPhapTang(const State& state, uint32_t bookHash);

// FNV-1a over the book's first bytes and its size; never 0. The Update/Finish
// pair hashes the head in chunks; bookHash() is the one-buffer form.
constexpr uint32_t BOOK_HASH_SEED = 2166136261U;
constexpr size_t BOOK_HASH_HEAD_BYTES = 4096;
uint32_t bookHashUpdate(uint32_t hash, const uint8_t* data, size_t size);
uint32_t bookHashFinish(uint32_t hash, uint64_t fileSize);
uint32_t bookHash(const uint8_t* head, size_t headSize, uint64_t fileSize);
Element elementForHash(uint32_t hash);

// Save file: "VQS1", u16 version, u16 payload size, payload, u32 CRC-32.
// Versions 1 (phase 1) and 2 are still read; 2 appends the reading rhythm, 3
// the minutes read in each công pháp's book, 4 chuyển thế.
constexpr uint16_t SAVE_VERSION = 4;
constexpr size_t SAVE_PAYLOAD_V1_BYTES = 4 + 4 + 4 * ELEMENT_COUNT + 4 * FINISHED_RING + 4 + 2 + 2 + 1 + 1;
constexpr size_t SAVE_PAYLOAD_V2_BYTES = SAVE_PAYLOAD_V1_BYTES + 4 * 4 + 2 + 4 * 1 + 5 * CONG_PHAP_SLOTS;
constexpr size_t SAVE_PAYLOAD_V3_BYTES = SAVE_PAYLOAD_V2_BYTES + 2 * CONG_PHAP_SLOTS;
constexpr size_t SAVE_PAYLOAD_BYTES = SAVE_PAYLOAD_V3_BYTES + 4 + 1 + 1;
constexpr size_t SAVE_V1_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V1_BYTES + 4;
constexpr size_t SAVE_V2_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V2_BYTES + 4;
constexpr size_t SAVE_V3_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_V3_BYTES + 4;
constexpr size_t SAVE_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_BYTES + 4;
void encodeState(const State& state, uint8_t (&out)[SAVE_BYTES]);
bool decodeState(const uint8_t* data, size_t size, State& out);

uint32_t crc32(uint32_t crc, const uint8_t* data, size_t size);

}  // namespace vanquyen
