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

// A book counts as finished once its progress reaches this percent.
constexpr uint8_t BOOK_DONE_PERCENT = 98;
// Recently finished books, so re-reading the ending does not count twice.
constexpr uint8_t FINISHED_RING = 16;

struct RealmInfo {
  uint32_t threshold;     // total linh khí needed to enter the realm
  uint16_t booksNeeded;   // finished books needed to break through into it
  uint8_t subStages;      // Luyện Khí has 9 layers, later realms 4 stages
};

const RealmInfo& realmInfo(uint8_t realm);
// Vietnamese names (proper nouns, not translated).
const char* realmName(uint8_t realm);
// "Tầng 3" for Luyện Khí, "Sơ kỳ".."Đại viên mãn" after it; written into `out`.
void subStageName(uint8_t realm, uint8_t subStage, char* out, size_t outSize);
const char* elementName(Element element);

struct State {
  uint32_t linhKhi = 0;          // total linh khí ever gathered
  uint32_t lifetimeMinutes = 0;  // verified reading minutes credited
  uint32_t rootLinhKhi[ELEMENT_COUNT] = {};  // linh căn: linh khí by book element
  uint32_t finishedBooks[FINISHED_RING] = {};
  uint32_t dayIndex = 0;  // day (epoch / 86400) of minutesToday; 0 = clock unknown
  uint16_t minutesToday = 0;
  uint16_t booksFinished = 0;
  uint8_t realm = 0;
  uint8_t finishedNext = 0;  // next slot of finishedBooks to overwrite
};

// Sub-stage reached inside the current realm; stops at the realm's last one
// until a breakthrough.
uint8_t subStage(const State& state);
// Linh khí from the start of the current sub-stage, and the size of one.
uint32_t subStageProgress(const State& state);
uint32_t subStageSize(uint8_t realm);

bool canBreakthrough(const State& state);
bool breakthrough(State& state);

// Percent of the normal rate a minute earns when `minutesBefore` were already
// read that day.
uint8_t dailyRatePercent(uint16_t minutesBefore);

// Credits verified reading minutes. `dayIndex` 0 (no trusted clock) skips the
// daily cap. Returns the linh khí gained.
uint32_t creditMinutes(State& state, uint16_t minutes, Element element, uint32_t dayIndex);

// Counts a book as finished the first time its progress passes
// BOOK_DONE_PERCENT. Returns true when it was counted now.
bool noteBookProgress(State& state, uint32_t bookHash, uint8_t percent);

// FNV-1a over the book's first bytes and its size; never 0. The Update/Finish
// pair hashes the head in chunks; bookHash() is the one-buffer form.
constexpr uint32_t BOOK_HASH_SEED = 2166136261U;
constexpr size_t BOOK_HASH_HEAD_BYTES = 4096;
uint32_t bookHashUpdate(uint32_t hash, const uint8_t* data, size_t size);
uint32_t bookHashFinish(uint32_t hash, uint64_t fileSize);
uint32_t bookHash(const uint8_t* head, size_t headSize, uint64_t fileSize);
Element elementForHash(uint32_t hash);

// Save file: "VQS1", u16 version, u16 payload size, payload, u32 CRC-32.
constexpr uint16_t SAVE_VERSION = 1;
constexpr size_t SAVE_PAYLOAD_BYTES = 4 + 4 + 4 * ELEMENT_COUNT + 4 * FINISHED_RING + 4 + 2 + 2 + 1 + 1;
constexpr size_t SAVE_BYTES = 4 + 2 + 2 + SAVE_PAYLOAD_BYTES + 4;
void encodeState(const State& state, uint8_t (&out)[SAVE_BYTES]);
bool decodeState(const uint8_t* data, size_t size, State& out);

uint32_t crc32(uint32_t crc, const uint8_t* data, size_t size);

}  // namespace vanquyen
