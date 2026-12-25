#include "NearbySyncCodec.h"

#include <algorithm>
#include <cstring>

namespace nearby_sync {
namespace {

constexpr std::array<uint8_t, 4> CONTAINER_MAGIC = {'N', 'S', 'Y', 'C'};

void writeU16(uint8_t* out, const uint16_t value) {
  out[0] = static_cast<uint8_t>(value);
  out[1] = static_cast<uint8_t>(value >> 8);
}

void writeU32(uint8_t* out, const uint32_t value) {
  for (int i = 0; i < 4; ++i) out[i] = static_cast<uint8_t>(value >> (8 * i));
}

uint16_t readU16(const uint8_t* in) { return static_cast<uint16_t>(in[0] | (in[1] << 8)); }

uint32_t readU32(const uint8_t* in) {
  return static_cast<uint32_t>(in[0]) | (static_cast<uint32_t>(in[1]) << 8) | (static_cast<uint32_t>(in[2]) << 16) |
         (static_cast<uint32_t>(in[3]) << 24);
}

bool knownSection(const uint8_t type) {
  return type >= static_cast<uint8_t>(SectionType::PokemonSave) && type <= static_cast<uint8_t>(SectionType::VanQuyenSave);
}

bool validSections(const ContainerHeader& header) {
  if (header.sectionCount == 0 || header.sectionCount > MAX_SECTIONS) return false;
  uint32_t seen = 0;
  for (size_t i = 0; i < header.sectionCount; ++i) {
    const auto type = static_cast<uint8_t>(header.sections[i].type);
    if (!knownSection(type) || (seen & (1U << type)) != 0) return false;
    if (header.sections[i].size == 0 || header.sections[i].size > maxSectionBytes(header.sections[i].type)) return false;
    seen |= 1U << type;
  }
  return true;
}

// Appends a length-prefixed (1 byte) string, truncated to `maxLength`.
uint8_t* putShortString(uint8_t* cursor, const char* text, const size_t maxLength) {
  const size_t length = strnlen(text, maxLength);
  *cursor++ = static_cast<uint8_t>(length);
  std::memcpy(cursor, text, length);
  return cursor + length;
}

template <size_t N>
bool takeShortString(const uint8_t*& cursor, const uint8_t* end, std::array<char, N>& out) {
  if (cursor >= end) return false;
  const size_t length = *cursor++;
  if (length >= N || static_cast<size_t>(end - cursor) < length) return false;
  out.fill('\0');
  std::memcpy(out.data(), cursor, length);
  cursor += length;
  return true;
}

void putDate(uint8_t* cursor, const WireDate& date) {
  writeU16(cursor, date.year);
  cursor[2] = date.month;
  cursor[3] = date.day;
}

WireDate takeDate(const uint8_t* cursor) {
  WireDate date;
  date.year = readU16(cursor);
  date.month = cursor[2];
  date.day = cursor[3];
  return date;
}

// Fixed BOOK_STATS_WIRE_BYTES layout.
void encodeBookStats(const BookStatsWire& stats, uint8_t* out) {
  writeU16(out, stats.sessionCount);
  writeU32(out + 2, stats.totalReadingSeconds);
  writeU32(out + 6, stats.totalPagesTurned);
  out[10] = stats.isCompleted ? 1 : 0;
  writeU16(out + 11, stats.avgSecondsPerForwardPage);
  writeU16(out + 13, stats.paceSampleCount);
  writeU32(out + 15, stats.estimatedTimeLeftSeconds);
  out[19] = (stats.startDateManual ? 1 : 0) | (stats.finishedDateManual ? 2 : 0);
  putDate(out + 20, stats.startDate);
  putDate(out + 24, stats.finishedDate);
  uint8_t* cursor = out + 28;
  for (const uint32_t value : stats.timeOfDaySeconds) {
    writeU32(cursor, value);
    cursor += 4;
  }
  for (const uint32_t value : stats.dayOfWeekSeconds) {
    writeU32(cursor, value);
    cursor += 4;
  }
}

void decodeBookStats(const uint8_t* in, BookStatsWire& stats) {
  stats.sessionCount = readU16(in);
  stats.totalReadingSeconds = readU32(in + 2);
  stats.totalPagesTurned = readU32(in + 6);
  stats.isCompleted = in[10] != 0;
  stats.avgSecondsPerForwardPage = readU16(in + 11);
  stats.paceSampleCount = readU16(in + 13);
  stats.estimatedTimeLeftSeconds = readU32(in + 15);
  stats.startDateManual = (in[19] & 1U) != 0;
  stats.finishedDateManual = (in[19] & 2U) != 0;
  stats.startDate = takeDate(in + 20);
  stats.finishedDate = takeDate(in + 24);
  const uint8_t* cursor = in + 28;
  for (uint32_t& value : stats.timeOfDaySeconds) {
    value = readU32(cursor);
    cursor += 4;
  }
  for (uint32_t& value : stats.dayOfWeekSeconds) {
    value = readU32(cursor);
    cursor += 4;
  }
}

bool hasAnySection(const Offer& offer) {
  return offer.has(OFFER_HAS_POKEMON | OFFER_HAS_STATS | OFFER_HAS_BOOK | OFFER_HAS_VANQUYEN);
}

bool dateBefore(const WireDate& a, const WireDate& b) {
  if (a.year != b.year) return a.year < b.year;
  if (a.month != b.month) return a.month < b.month;
  return a.day < b.day;
}

// Picks one of two optional dates: a manual date beats an automatic one;
// otherwise the earlier (wantEarlier) or later one.
void pickDate(const WireDate& localDate, const bool localManual, const WireDate& otherDate, const bool otherManual,
              const bool wantEarlier, WireDate& outDate, bool& outManual) {
  outDate = localDate;
  outManual = localManual;
  if (!otherDate.valid()) return;
  if (!localDate.valid() || (otherManual && !localManual)) {
    outDate = otherDate;
    outManual = otherManual;
    return;
  }
  if (localManual && !otherManual) return;
  if (wantEarlier ? dateBefore(otherDate, localDate) : dateBefore(localDate, otherDate)) {
    outDate = otherDate;
    outManual = otherManual;
  }
}

}  // namespace

BookStatsWire mergeBookStats(const BookStatsWire& local, const BookStatsWire& incoming) {
  BookStatsWire merged;
  merged.sessionCount = std::max(local.sessionCount, incoming.sessionCount);
  merged.totalReadingSeconds = std::max(local.totalReadingSeconds, incoming.totalReadingSeconds);
  merged.totalPagesTurned = std::max(local.totalPagesTurned, incoming.totalPagesTurned);
  merged.isCompleted = local.isCompleted || incoming.isCompleted;
  const BookStatsWire& pace = incoming.paceSampleCount > local.paceSampleCount ? incoming : local;
  merged.avgSecondsPerForwardPage = pace.avgSecondsPerForwardPage;
  merged.paceSampleCount = pace.paceSampleCount;
  merged.estimatedTimeLeftSeconds = incoming.estimatedTimeLeftSeconds;
  pickDate(local.startDate, local.startDateManual, incoming.startDate, incoming.startDateManual, true,
           merged.startDate, merged.startDateManual);
  pickDate(local.finishedDate, local.finishedDateManual, incoming.finishedDate, incoming.finishedDateManual, false,
           merged.finishedDate, merged.finishedDateManual);
  for (size_t i = 0; i < BOOK_STATS_TIME_BUCKETS; ++i) {
    merged.timeOfDaySeconds[i] = std::max(local.timeOfDaySeconds[i], incoming.timeOfDaySeconds[i]);
  }
  for (size_t i = 0; i < BOOK_STATS_WEEKDAYS; ++i) {
    merged.dayOfWeekSeconds[i] = std::max(local.dayOfWeekSeconds[i], incoming.dayOfWeekSeconds[i]);
  }
  return merged;
}

uint32_t maxSectionBytes(const SectionType type) {
  if (type == SectionType::BookFile) return MAX_BOOK_FILE_BYTES;
  return type == SectionType::VanQuyenSave ? MAX_VANQUYEN_BYTES : MAX_SECTION_BYTES;
}

uint32_t crc32Update(uint32_t crc, const uint8_t* data, const size_t size) {
  for (size_t i = 0; i < size; ++i) {
    crc ^= data[i];
    for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
  }
  return crc;
}

uint64_t ContainerHeader::totalBytes() const {
  uint64_t total = tableBytes();
  for (size_t i = 0; i < sectionCount && i < MAX_SECTIONS; ++i) total += sections[i].size;
  return total;
}

int ContainerHeader::find(const SectionType type) const {
  for (size_t i = 0; i < sectionCount && i < MAX_SECTIONS; ++i) {
    if (sections[i].type == type) return static_cast<int>(i);
  }
  return -1;
}

uint64_t ContainerHeader::sectionOffset(const size_t index) const {
  uint64_t offset = tableBytes();
  for (size_t i = 0; i < index && i < MAX_SECTIONS; ++i) offset += sections[i].size;
  return offset;
}

bool encodeContainerTable(const ContainerHeader& header, uint8_t* output, const size_t capacity, size_t& written) {
  written = 0;
  if (output == nullptr || !validSections(header) || capacity < header.tableBytes()) return false;
  std::memset(output, 0, header.tableBytes());
  std::memcpy(output, CONTAINER_MAGIC.data(), CONTAINER_MAGIC.size());
  output[4] = CONTAINER_VERSION;
  output[5] = header.sectionCount;
  std::memcpy(output + 8, header.senderMac.data(), MAC_BYTES);
  uint8_t* cursor = output + HEADER_BYTES;
  for (size_t i = 0; i < header.sectionCount; ++i) {
    cursor[0] = static_cast<uint8_t>(header.sections[i].type);
    writeU32(cursor + 4, header.sections[i].size);
    writeU32(cursor + 8, header.sections[i].crc32);
    cursor += SECTION_ENTRY_BYTES;
  }
  const size_t crcOffset = static_cast<size_t>(cursor - output);
  writeU32(cursor, crc32Of(output, crcOffset));
  written = header.tableBytes();
  return true;
}

ParseResult decodeContainerTable(const uint8_t* data, const size_t available, ContainerHeader& output) {
  output = ContainerHeader{};
  if (data == nullptr || available < HEADER_BYTES) return ParseResult::NeedMoreBytes;
  if (std::memcmp(data, CONTAINER_MAGIC.data(), CONTAINER_MAGIC.size()) != 0) return ParseResult::Invalid;
  if (data[4] != CONTAINER_VERSION) return ParseResult::UnsupportedVersion;
  const uint8_t count = data[5];
  if (count == 0 || count > MAX_SECTIONS) return ParseResult::Invalid;
  const size_t tableBytes = HEADER_BYTES + count * SECTION_ENTRY_BYTES + TABLE_CRC_BYTES;
  if (available < tableBytes) return ParseResult::NeedMoreBytes;
  const size_t crcOffset = tableBytes - TABLE_CRC_BYTES;
  if (readU32(data + crcOffset) != crc32Of(data, crcOffset)) return ParseResult::Invalid;

  ContainerHeader header;
  header.sectionCount = count;
  std::memcpy(header.senderMac.data(), data + 8, MAC_BYTES);
  const uint8_t* cursor = data + HEADER_BYTES;
  for (size_t i = 0; i < count; ++i) {
    if (!knownSection(cursor[0])) return ParseResult::Invalid;
    header.sections[i].type = static_cast<SectionType>(cursor[0]);
    header.sections[i].size = readU32(cursor + 4);
    header.sections[i].crc32 = readU32(cursor + 8);
    cursor += SECTION_ENTRY_BYTES;
  }
  if (!validSections(header)) return ParseResult::Invalid;
  output = header;
  return ParseResult::Ok;
}

bool encodeBookPosition(const BookPositionRecord& record, uint8_t* output, const size_t capacity, size_t& written) {
  written = 0;
  const size_t pathLength = strnlen(record.path.data(), MAX_BOOK_PATH_BYTES);
  const size_t titleLength = strnlen(record.title.data(), MAX_BOOK_TITLE_BYTES);
  const uint8_t progressLength = record.progressLength;
  if (pathLength == 0 || record.path[0] != '/' ||
      (progressLength != 4 && progressLength != 6 && progressLength != 10) ||
      (record.percentBasisPoints > 10000 && record.percentBasisPoints != UNKNOWN_PERCENT)) {
    return false;
  }
  const size_t length =
      2 + pathLength + 1 + titleLength + 2 + 1 + progressLength + 1 + (record.hasStats ? BOOK_STATS_WIRE_BYTES : 0);
  if (output == nullptr || capacity < length) return false;
  uint8_t* cursor = output;
  writeU16(cursor, static_cast<uint16_t>(pathLength));
  cursor += 2;
  std::memcpy(cursor, record.path.data(), pathLength);
  cursor += pathLength;
  cursor = putShortString(cursor, record.title.data(), MAX_BOOK_TITLE_BYTES);
  writeU16(cursor, record.percentBasisPoints);
  cursor += 2;
  *cursor++ = progressLength;
  std::memcpy(cursor, record.progress.data(), progressLength);
  cursor += progressLength;
  *cursor++ = record.hasStats ? 1 : 0;
  if (record.hasStats) encodeBookStats(record.stats, cursor);
  written = length;
  return true;
}

bool decodeBookPosition(const uint8_t* data, const size_t length, BookPositionRecord& output) {
  output = BookPositionRecord{};
  if (data == nullptr || length < 2) return false;
  const uint8_t* cursor = data;
  const uint8_t* end = data + length;
  BookPositionRecord record;
  const size_t pathLength = readU16(cursor);
  cursor += 2;
  if (pathLength == 0 || pathLength > MAX_BOOK_PATH_BYTES || static_cast<size_t>(end - cursor) < pathLength) {
    return false;
  }
  std::memcpy(record.path.data(), cursor, pathLength);
  cursor += pathLength;
  // A path from the wire is only ever used to look a book up, but still refuse
  // anything that is not a plain absolute path.
  if (record.path[0] != '/' || std::memchr(record.path.data(), '\0', pathLength) != nullptr) return false;
  if (!takeShortString(cursor, end, record.title) || end - cursor < 3) return false;
  record.percentBasisPoints = readU16(cursor);
  cursor += 2;
  record.progressLength = *cursor++;
  if ((record.progressLength != 4 && record.progressLength != 6 && record.progressLength != 10) ||
      (record.percentBasisPoints > 10000 && record.percentBasisPoints != UNKNOWN_PERCENT) ||
      static_cast<size_t>(end - cursor) < record.progressLength + 1U) {
    return false;
  }
  std::memcpy(record.progress.data(), cursor, record.progressLength);
  cursor += record.progressLength;
  const uint8_t hasStats = *cursor++;
  if (hasStats > 1 || static_cast<size_t>(end - cursor) != (hasStats != 0 ? BOOK_STATS_WIRE_BYTES : 0)) return false;
  record.hasStats = hasStats != 0;
  if (record.hasStats) decodeBookStats(cursor, record.stats);
  output = record;
  return true;
}

const char* baseName(const char* path) {
  if (path == nullptr) return "";
  const char* slash = std::strrchr(path, '/');
  return slash == nullptr ? path : slash + 1;
}

bool isValidStatsPayload(const uint8_t* data, const size_t size) {
  if (data == nullptr) return false;
  return (size == 13 && data[0] == 1) || (size == 17 && data[0] == 2) || (size == 159 && data[0] == 3);
}

size_t toWireStats(uint8_t* data, const size_t size) {
  if (isValidStatsPayload(data, size)) return size;
  if (data == nullptr || size != STORED_STATS_BYTES || data[0] != STORED_STATS_VERSION) return 0;
  data[0] = 3;
  return MAX_STATS_BYTES;
}

uint8_t partsReceiverLacks(const uint8_t offerFlags, const uint32_t advertised) {
  uint8_t lacks = 0;
  if ((advertised & ADVERTISE_KNOWS_VANQUYEN) == 0) lacks |= OFFER_HAS_VANQUYEN | OFFER_MOVE_VANQUYEN;
  if ((advertised & ADVERTISE_TAKES_BOOK_POSITION) == 0) lacks |= OFFER_HAS_BOOK;
  return offerFlags & lacks;
}

bool hasOfferTag(const uint8_t* data, const size_t length) {
  return data != nullptr && length >= OFFER_TAG.size() && std::memcmp(data, OFFER_TAG.data(), OFFER_TAG.size()) == 0;
}

// Layout: tag(4) totalBytes(4) chunkBytes(2) flags(1) version(1)
// [pokemon: snapshotVersion(2) storeVersions(4) species(2) level(1) party(1)
//  badges(1) caught(2) leaderName(1+n)]
// [vanquyen: saveVersion(2) realm(1) subStage(1) lives(1) lifetimeMinutes(4)]
// [book: title(1+n) percent(2) path(1+n) fileBytes(4)] senderName(1+n)
bool encodeOffer(const Offer& offer, uint8_t* output, const size_t capacity, size_t& written) {
  written = 0;
  if (output == nullptr || capacity < OFFER_MAX_BYTES || offer.senderName[0] == '\0') return false;
  if (!hasAnySection(offer)) return false;
  uint8_t* cursor = output;
  std::memcpy(cursor, OFFER_TAG.data(), OFFER_TAG.size());
  cursor += 4;
  writeU32(cursor, offer.totalBytes);
  writeU16(cursor + 4, offer.chunkBytes);
  cursor[6] = offer.flags;
  cursor[7] = CONTAINER_VERSION;
  cursor += 8;
  if (offer.has(OFFER_HAS_POKEMON)) {
    writeU16(cursor, offer.pokemon.snapshotVersion);
    std::memcpy(cursor + 2, offer.pokemon.storeVersions.data(), 4);
    writeU16(cursor + 6, offer.pokemon.leaderSpeciesId);
    cursor[8] = offer.pokemon.leaderLevel;
    cursor[9] = offer.pokemon.partyCount;
    cursor[10] = offer.pokemon.badgeCount;
    writeU16(cursor + 11, offer.pokemon.caughtCount);
    cursor += 13;
    cursor = putShortString(cursor, offer.pokemon.leaderName.data(), NAME_BYTES - 1);
  }
  if (offer.has(OFFER_HAS_VANQUYEN)) {
    writeU16(cursor, offer.vanQuyen.saveVersion);
    cursor[2] = offer.vanQuyen.realm;
    cursor[3] = offer.vanQuyen.subStage;
    cursor[4] = offer.vanQuyen.lives;
    writeU32(cursor + 5, offer.vanQuyen.lifetimeMinutes);
    cursor += VANQUYEN_SUMMARY_BYTES;
  }
  if (offer.has(OFFER_HAS_BOOK)) {
    cursor = putShortString(cursor, offer.bookTitle.data(), MAX_BOOK_TITLE_BYTES);
    writeU16(cursor, offer.bookPercentBasisPoints);
    cursor += 2;
    if (offer.bookPath[0] != '/' || offer.bookFileBytes > MAX_BOOK_FILE_BYTES) return false;
    cursor = putShortString(cursor, offer.bookPath.data(), MAX_BOOK_PATH_BYTES);
    writeU32(cursor, offer.bookFileBytes);
    cursor += 4;
  }
  cursor = putShortString(cursor, offer.senderName.data(), NAME_BYTES - 1);
  written = static_cast<size_t>(cursor - output);
  return true;
}

bool decodeOffer(const uint8_t* data, const size_t length, Offer& output) {
  output = Offer{};
  if (!hasOfferTag(data, length) || length < 12) return false;
  const uint8_t* cursor = data + 4;
  const uint8_t* end = data + length;
  Offer offer;
  offer.totalBytes = readU32(cursor);
  offer.chunkBytes = readU16(cursor + 4);
  offer.flags = cursor[6];
  if (cursor[7] != CONTAINER_VERSION || (offer.flags & ~0x3FU) != 0) return false;
  if (!hasAnySection(offer)) return false;
  if (offer.has(OFFER_MOVE_POKEMON) && !offer.has(OFFER_HAS_POKEMON)) return false;
  if (offer.has(OFFER_MOVE_VANQUYEN) && !offer.has(OFFER_HAS_VANQUYEN)) return false;
  cursor += 8;
  if (offer.has(OFFER_HAS_POKEMON)) {
    if (end - cursor < 13) return false;
    offer.pokemon.snapshotVersion = readU16(cursor);
    std::memcpy(offer.pokemon.storeVersions.data(), cursor + 2, 4);
    offer.pokemon.leaderSpeciesId = readU16(cursor + 6);
    offer.pokemon.leaderLevel = cursor[8];
    offer.pokemon.partyCount = cursor[9];
    offer.pokemon.badgeCount = cursor[10];
    offer.pokemon.caughtCount = readU16(cursor + 11);
    cursor += 13;
    if (!takeShortString(cursor, end, offer.pokemon.leaderName)) return false;
  }
  if (offer.has(OFFER_HAS_VANQUYEN)) {
    if (static_cast<size_t>(end - cursor) < VANQUYEN_SUMMARY_BYTES) return false;
    offer.vanQuyen.saveVersion = readU16(cursor);
    offer.vanQuyen.realm = cursor[2];
    offer.vanQuyen.subStage = cursor[3];
    offer.vanQuyen.lives = cursor[4];
    offer.vanQuyen.lifetimeMinutes = readU32(cursor + 5);
    cursor += VANQUYEN_SUMMARY_BYTES;
  }
  if (offer.has(OFFER_HAS_BOOK)) {
    if (!takeShortString(cursor, end, offer.bookTitle) || end - cursor < 2) return false;
    offer.bookPercentBasisPoints = readU16(cursor);
    cursor += 2;
    if (offer.bookPercentBasisPoints > 10000 && offer.bookPercentBasisPoints != UNKNOWN_PERCENT) return false;
    if (!takeShortString(cursor, end, offer.bookPath) || offer.bookPath[0] != '/' || end - cursor < 4) return false;
    offer.bookFileBytes = readU32(cursor);
    cursor += 4;
    if (offer.bookFileBytes > MAX_BOOK_FILE_BYTES) return false;
  }
  if (!takeShortString(cursor, end, offer.senderName) || cursor != end || offer.senderName[0] == '\0') return false;
  if (offer.totalBytes == 0 || offer.totalBytes > MAX_CONTAINER_BYTES) return false;
  output = offer;
  return true;
}

bool encodeResult(const Result& result, uint8_t* output, const size_t capacity, size_t& written) {
  written = 0;
  if (result.statsLength != 0 && !isValidStatsPayload(result.stats.data(), result.statsLength)) return false;
  const size_t length = 1 + MAC_BYTES + 1 + result.statsLength;
  if (output == nullptr || capacity < length) return false;
  output[0] = result.status;
  std::memcpy(output + 1, result.deviceMac.data(), MAC_BYTES);
  output[1 + MAC_BYTES] = result.statsLength;
  std::memcpy(output + 2 + MAC_BYTES, result.stats.data(), result.statsLength);
  written = length;
  return true;
}

bool decodeResult(const uint8_t* data, const size_t length, Result& output) {
  output = Result{};
  if (data == nullptr || length == 0) return false;
  output.status = data[0];
  if (length == 1) return true;
  if (length < 2 + MAC_BYTES) return false;
  std::memcpy(output.deviceMac.data(), data + 1, MAC_BYTES);
  const size_t statsLength = data[1 + MAC_BYTES];
  if (length != 2 + MAC_BYTES + statsLength) return false;
  if (statsLength != 0 && !isValidStatsPayload(data + 2 + MAC_BYTES, statsLength)) return false;
  output.statsLength = static_cast<uint8_t>(statsLength);
  std::memcpy(output.stats.data(), data + 2 + MAC_BYTES, statsLength);
  return true;
}

}  // namespace nearby_sync
