#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

// Wire format for "Sync with nearby reader": one ESP-NOW transfer that carries
// everything worth moving between two readers in a single container.
//
//   header   magic "NSYC"(4) + version(1) + sectionCount(1) + reserved(2)
//            + sender device MAC(6) + reserved(2)                       = 16 bytes
//   table    sectionCount x { type(1) + reserved(3) + size(4) + crc32(4) } = 12 bytes each
//   tableCrc crc32 of header + table                                     = 4 bytes
//   data     every section's bytes, in table order
//
// Sections are independent and optional; a receiver applies the ones it
// understands. Pure code (no storage, no radio) so the host tests cover it.
namespace nearby_sync {

constexpr uint8_t CONTAINER_VERSION = 1;
constexpr size_t HEADER_BYTES = 16;
constexpr size_t SECTION_ENTRY_BYTES = 12;
constexpr size_t TABLE_CRC_BYTES = 4;
constexpr size_t MAX_SECTIONS = 5;
constexpr size_t MAX_TABLE_BYTES = HEADER_BYTES + MAX_SECTIONS * SECTION_ENTRY_BYTES + TABLE_CRC_BYTES;
constexpr size_t MAC_BYTES = 6;
constexpr uint32_t MAX_SECTION_BYTES = 2U * 1024U * 1024U;
// The book file itself may be much bigger than any other section.
constexpr uint32_t MAX_BOOK_FILE_BYTES = 64U * 1024U * 1024U;
// The Van Quyen save: about 1 KB, with room for what later versions append.
constexpr uint32_t MAX_VANQUYEN_BYTES = 16U * 1024U;
constexpr uint32_t MAX_CONTAINER_BYTES = 3U * MAX_SECTION_BYTES + MAX_BOOK_FILE_BYTES + 256U;

enum class SectionType : uint8_t {
  PokemonSave = 1,   // a Pokemon save bundle (PokemonSaveBundleCodec.h), byte for byte
  ReadingStats = 2,  // the sender's global reading stats, see isValidStatsPayload()
  BookPosition = 3,  // BookPositionRecord, see below
  BookFile = 4,      // the EPUB itself, only when the receiver asked for it (it had no copy)
  VanQuyenSave = 5,  // the sender's vanquyen.bin; only for a receiver that ADVERTISE_KNOWS_VANQUYEN
};

// Largest size a section of `type` may declare.
uint32_t maxSectionBytes(SectionType type);

struct Section {
  SectionType type = SectionType::ReadingStats;
  uint32_t size = 0;
  uint32_t crc32 = 0;
};

struct ContainerHeader {
  std::array<uint8_t, MAC_BYTES> senderMac{};
  uint8_t sectionCount = 0;
  std::array<Section, MAX_SECTIONS> sections{};

  size_t tableBytes() const { return HEADER_BYTES + sectionCount * SECTION_ENTRY_BYTES + TABLE_CRC_BYTES; }
  uint64_t totalBytes() const;
  // Index of the section of `type`, or -1.
  int find(SectionType type) const;
  // Byte offset of section `index`'s data from the start of the container.
  uint64_t sectionOffset(size_t index) const;
};

uint32_t crc32Update(uint32_t crc, const uint8_t* data, size_t size);
constexpr uint32_t CRC_INITIAL = 0xFFFFFFFFU;
inline uint32_t crc32Of(const uint8_t* data, const size_t size) {
  return crc32Update(CRC_INITIAL, data, size) ^ CRC_INITIAL;
}

bool encodeContainerTable(const ContainerHeader& header, uint8_t* output, size_t capacity, size_t& written);

enum class ParseResult : uint8_t { Ok, NeedMoreBytes, Invalid, UnsupportedVersion };
ParseResult decodeContainerTable(const uint8_t* data, size_t available, ContainerHeader& output);

// ---- Book position section ------------------------------------------------
//
// pathLength(2) path  titleLength(1) title  percentBasisPoints(2)
// progressLength(1) progress  flags(1) [BookStatsWire, BOOK_STATS_WIRE_BYTES]
//
// `progress` is the EPUB's position as progress_record::encodeLegacy() writes it
// (spine, page, page count and - in the 10-byte form - the visible-text offset
// the reader uses to land on the same text under a different layout, e.g. an
// X3 position opened on an X4 Pro). Never the 20-byte slot record of today's
// progress.bin: receivers up to v2.19.x refuse it, and its sequence number
// means nothing on another reader.
//
// flags: bit 0 the stats follow (all there was up to v2.19.x), bit 1 the text
// offset leaves out drawn image descriptions. Senders up to v2.19.x count them.
// No receiver without bit 1 is ever sent a book (ADVERTISE_TAKES_BOOK_POSITION
// is newer than v2.19.x).

constexpr size_t MAX_BOOK_PATH_BYTES = 255;
constexpr size_t MAX_BOOK_TITLE_BYTES = 64;
constexpr size_t MAX_PROGRESS_BYTES = 10;
constexpr uint16_t UNKNOWN_PERCENT = 0xFFFF;

// The book's own reading stats (the reader's BookReadingStats, field for
// field), so the book's Reading Stats screen on the receiver is not empty.
constexpr size_t BOOK_STATS_TIME_BUCKETS = 4;
constexpr size_t BOOK_STATS_WEEKDAYS = 7;
constexpr size_t BOOK_STATS_WIRE_BYTES = 2 + 4 + 4 + 1 + 2 + 2 + 4 + 1 + 4 + 4 + 4 * BOOK_STATS_TIME_BUCKETS +
                                         4 * BOOK_STATS_WEEKDAYS;

struct WireDate {
  uint16_t year = 0;  // 0 = no date
  uint8_t month = 0;
  uint8_t day = 0;

  bool valid() const { return year != 0 && month != 0 && day != 0; }
  bool operator==(const WireDate&) const = default;
};

struct BookStatsWire {
  uint16_t sessionCount = 0;
  uint32_t totalReadingSeconds = 0;
  uint32_t totalPagesTurned = 0;
  bool isCompleted = false;
  uint16_t avgSecondsPerForwardPage = 0;
  uint16_t paceSampleCount = 0;
  uint32_t estimatedTimeLeftSeconds = 0;
  bool startDateManual = false;
  bool finishedDateManual = false;
  WireDate startDate{};
  WireDate finishedDate{};
  std::array<uint32_t, BOOK_STATS_TIME_BUCKETS> timeOfDaySeconds{};
  std::array<uint32_t, BOOK_STATS_WEEKDAYS> dayOfWeekSeconds{};

  bool operator==(const BookStatsWire&) const = default;
};

// What the receiver's own stats for the book become. Every counter (sessions,
// time, pages, time of day, weekdays) stays the receiver's own: it uploads them
// under its own counter ID, and the sync server would count the sender's
// reading a second time. Syncing again changes nothing. Completion is kept if either
// side has it; the start date is the earlier one, the finished date the later
// one (a manual date wins over an automatic one); pace comes from whichever
// side has more samples; the time-left estimate follows the sender, whose
// position the receiver just took.
BookStatsWire mergeBookStats(const BookStatsWire& local, const BookStatsWire& incoming);

constexpr size_t MAX_BOOK_RECORD_BYTES =
    2 + MAX_BOOK_PATH_BYTES + 1 + MAX_BOOK_TITLE_BYTES + 2 + 1 + MAX_PROGRESS_BYTES + 1 + BOOK_STATS_WIRE_BYTES;

struct BookPositionRecord {
  std::array<char, MAX_BOOK_PATH_BYTES + 1> path{};
  std::array<char, MAX_BOOK_TITLE_BYTES + 1> title{};
  uint16_t percentBasisPoints = UNKNOWN_PERCENT;  // 0..10000
  uint8_t progressLength = 0;                     // 4, 6 or 10
  std::array<uint8_t, MAX_PROGRESS_BYTES> progress{};
  bool offsetSkipsImageText = false;  // progress_record::Fields::offsetCountsImageText, turned round
  bool hasStats = false;              // the book's own reading stats follow
  BookStatsWire stats{};

  bool operator==(const BookPositionRecord&) const = default;
};

bool encodeBookPosition(const BookPositionRecord& record, uint8_t* output, size_t capacity, size_t& written);
bool decodeBookPosition(const uint8_t* data, size_t length, BookPositionRecord& output);

// Base name of a '/'-separated path (the part after the last '/').
const char* baseName(const char* path);

// ---- Reading stats section -------------------------------------------------

// What travels: the global stats layout v1 (13 bytes), v2 (17 bytes) or v3
// (159 bytes). Receivers up to v2.19.x take nothing newer, and a sender of that
// age drops a whole Result it cannot read, so this may not grow.
constexpr size_t MAX_STATS_BYTES = 159;
bool isValidStatsPayload(const uint8_t* data, size_t size);

// What the reader stores today (GlobalReadingStats): v4 = v3 + a 16-byte
// counter ID that only the sync server uses.
constexpr uint8_t STORED_STATS_VERSION = 4;
constexpr size_t STORED_STATS_BYTES = 175;
// Turns stored stats into the payload that travels, in place. Returns its size,
// 0 for a layout this code does not know.
size_t toWireStats(uint8_t* data, size_t size);

// ---- Offer -------------------------------------------------------------------
//
// Sent before any data so the receiver can see what is coming and accept or
// decline. Every Discover/Advertise/Offer payload starts with OFFER_TAG so this
// never pairs with the book transfer, stats sync or position sync screens.

constexpr std::array<uint8_t, 4> OFFER_TAG = {'N', 'S', 'Y', 'N'};
bool hasOfferTag(const uint8_t* data, size_t length);

constexpr uint8_t OFFER_MOVE_POKEMON = 1U << 0;
constexpr uint8_t OFFER_HAS_POKEMON = 1U << 1;
constexpr uint8_t OFFER_HAS_STATS = 1U << 2;
constexpr uint8_t OFFER_HAS_BOOK = 1U << 3;

constexpr uint8_t OFFER_HAS_VANQUYEN = 1U << 4;
constexpr uint8_t OFFER_MOVE_VANQUYEN = 1U << 5;

// What a receiver understands, as bits in the sequence field of its Advertise
// packet. Firmware before the Van Quyen save sends 0 there and never looks at
// it; it drops an offer with an unknown flag without a word, so a sender must
// leave out what the receiver does not claim here.
constexpr uint32_t ADVERTISE_KNOWS_VANQUYEN = 1U << 0;
// Stores a received book position through its progress slots. Firmware up to
// v2.19.x overwrites progress.bin instead: the slot in progress.bin.bak still
// wins there, so the reader can be set back a page, and the book's stats lose
// their counter ID.
constexpr uint32_t ADVERTISE_TAKES_BOOK_POSITION = 1U << 1;
// The bits of `offerFlags` that a receiver with these Advertise bits must not be sent.
uint8_t partsReceiverLacks(uint8_t offerFlags, uint32_t advertised);

constexpr size_t NAME_BYTES = 33;

struct PokemonOfferSummary {
  // Raw SaveFormatVersions (snapshot u16, battle, ivEv, moveset, hallOfFame) -
  // kept as plain numbers so this codec does not depend on lib/Pokemon.
  uint16_t snapshotVersion = 0;
  std::array<uint8_t, 4> storeVersions{};
  uint16_t leaderSpeciesId = 0;
  uint8_t leaderLevel = 0;
  uint8_t partyCount = 0;
  uint8_t badgeCount = 0;
  uint16_t caughtCount = 0;
  std::array<char, NAME_BYTES> leaderName{};

  bool operator==(const PokemonOfferSummary&) const = default;
};

struct VanQuyenOfferSummary {
  uint16_t saveVersion = 0;
  uint8_t realm = 0;
  uint8_t subStage = 0;
  uint8_t lives = 0;  // chuyen the done
  uint32_t lifetimeMinutes = 0;

  bool operator==(const VanQuyenOfferSummary&) const = default;
};
constexpr size_t VANQUYEN_SUMMARY_BYTES = 2 + 1 + 1 + 1 + 4;

struct Offer {
  uint32_t totalBytes = 0;
  uint16_t chunkBytes = 0;
  uint8_t flags = 0;
  PokemonOfferSummary pokemon{};
  VanQuyenOfferSummary vanQuyen{};
  std::array<char, MAX_BOOK_TITLE_BYTES + 1> bookTitle{};
  uint16_t bookPercentBasisPoints = UNKNOWN_PERCENT;
  // The sender's path to the book, so the receiver can tell whether it already
  // has it, and the file's size (0 = the sender cannot send the file itself).
  std::array<char, MAX_BOOK_PATH_BYTES + 1> bookPath{};
  uint32_t bookFileBytes = 0;
  std::array<char, NAME_BYTES> senderName{};

  bool has(const uint8_t flag) const { return (flags & flag) != 0; }
  bool operator==(const Offer&) const = default;
};

constexpr size_t OFFER_MAX_BYTES = 4 + 4 + 2 + 1 + 1 + 2 + 4 + 2 + 1 + 1 + 1 + 2 + 1 + (NAME_BYTES - 1) +
                                   VANQUYEN_SUMMARY_BYTES + 1 + MAX_BOOK_TITLE_BYTES + 2 + 1 + MAX_BOOK_PATH_BYTES + 4 + 1 + (NAME_BYTES - 1);

bool encodeOffer(const Offer& offer, uint8_t* output, size_t capacity, size_t& written);
// Container size once a BookFile section of `bookFileBytes` is added to an
// offer's container (one more table entry plus the file).
inline uint64_t totalWithBookFile(const Offer& offer) {
  return static_cast<uint64_t>(offer.totalBytes) + SECTION_ENTRY_BYTES + offer.bookFileBytes;
}

// The receiver's Accept: chunkBytes(2) + flags(1). ACCEPT_WANTS_BOOK_FILE asks
// the sender to add the book file because this reader has no copy of it.
constexpr uint8_t ACCEPT_WANTS_BOOK_FILE = 1U << 0;
// Game saves of the offer the receiver leaves out because that game is switched
// off (or missing) there, so the sender does not report them as sent. Senders up
// to v2.19.x look at the bit above only, and receivers of that age never set these.
constexpr uint8_t ACCEPT_LEAVES_POKEMON = 1U << 1;
constexpr uint8_t ACCEPT_LEAVES_VANQUYEN = 1U << 2;
// Beside ACCEPT_LEAVES_VANQUYEN: not switched off, but holding an earlier game
// that waits for newer firmware.
constexpr uint8_t ACCEPT_VANQUYEN_NEEDS_UPDATE = 1U << 3;
bool decodeOffer(const uint8_t* data, size_t length, Offer& output);

// ---- Result ------------------------------------------------------------------
//
// The receiver's final answer: status(1) + its device MAC(6) + statsLength(1)
// + its own global stats (as in the stats section), so one sync updates the stats of BOTH readers.

constexpr uint8_t RESULT_OK = 0;
constexpr uint8_t RESULT_FAILED = 1;
constexpr size_t RESULT_MAX_BYTES = 1 + MAC_BYTES + 1 + MAX_STATS_BYTES;

struct Result {
  uint8_t status = RESULT_FAILED;
  std::array<uint8_t, MAC_BYTES> deviceMac{};
  uint8_t statsLength = 0;
  std::array<uint8_t, MAX_STATS_BYTES> stats{};
};

bool encodeResult(const Result& result, uint8_t* output, size_t capacity, size_t& written);
// Also accepts the bare 1-byte status a failure path may send.
bool decodeResult(const uint8_t* data, size_t length, Result& output);

}  // namespace nearby_sync
