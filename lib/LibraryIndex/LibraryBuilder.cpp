#include "LibraryBuilder.h"

#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
#include <esp_attr.h>
#endif

#include <Arduino.h>
#include <BufferedFile.h>
#include <Epub.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdio>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

#include "../../src/util/BookCacheUtils.h"
#if defined(CROSSINK_MOBI)
#include <MobiFile.h>
#endif
#include "LibraryFileTypes.h"
#include "LibraryIndexFile.h"
#include "LibraryMetadataCache.h"
#include "LibraryScanPolicy.h"
#include "LibrarySort.h"
#include "LibraryText.h"

// xteink-pokemon: a build's first error is also kept for the scan log (library_scan), since the X3 / X4 have no serial
// console to read LOG_ERR from. The first, not the last: a failure deep in the walk is followed by summaries such as
// "staging failed" that say nothing about it.
namespace library {
char lastBuildErrorText[160] = "";
}  // namespace library
#define LOG_LIBIDX_ERR(...)                                                                         \
  do {                                                                                              \
    LOG_ERR("LIBIDX", __VA_ARGS__);                                                                 \
    if (::library::lastBuildErrorText[0] == '\0')                                                   \
      snprintf(::library::lastBuildErrorText, sizeof(::library::lastBuildErrorText), __VA_ARGS__);  \
  } while (0)

namespace library {
namespace {

constexpr char INDEX_PATH[] = "/.crosspoint/library.idx";
constexpr char NEW_PATH[] = "/.crosspoint/library.new";
constexpr char BACKUP_PATH[] = "/.crosspoint/library.bak";
constexpr char STAGE_PATH[] = "/.crosspoint/library.stage";
// Build-only scratch. Each holds 16 bytes or less per book and is streamed, so
// nothing proportional to the library stays in RAM between phases.
constexpr char PRIOR_PATH[] = "/.crosspoint/library.prior";      // previous books by path hash
constexpr char RENAME_PATH[] = "/.crosspoint/library.rename";    // unmatched previous books by size
constexpr char ORDER_PATH[] = "/.crosspoint/library.order";      // title position -> stage index
constexpr char AUTHORS_PATH[] = "/.crosspoint/library.authors";  // author-key order for the spelling vote
constexpr char CANON_PATH[] = "/.crosspoint/library.canon";      // title position -> canonical author's stage index
constexpr char RUN_PATH[] = "/.crosspoint/library.runs";         // spilled sort runs
constexpr char CACHE_DIR[] = "/.crosspoint";
constexpr size_t LIBRARY_IO_BUFFER_SIZE = 4096;
// Sequential scratch streams need only a sector of buffering each.
constexpr size_t SCRATCH_IO_BUFFER_SIZE = 512;

// Matches lib/FileIndex's buffer so a name this walk accepts is one the file
// browser could also show.
constexpr size_t NAME_BUF_SIZE = 512;

// One staged entry: the record as far as the filename can fill it, followed by
// the display name. Fixed stride keeps the second pass a seek rather than a scan.
constexpr size_t STAGE_NAME_BYTES = 255;
constexpr size_t STAGE_AUTHOR_BYTES = 128;
constexpr size_t STAGE_METADATA_BYTES = 128;
// A folder path is stored behind one length byte in the folder section.
constexpr size_t FOLDER_PATH_BYTES = 255;
struct StagedEntry {
  ClixRecord record;
  uint32_t creationTime;
  uint32_t seriesPosition;
  uint64_t pathHash;
  char name[STAGE_NAME_BYTES];
  // Cleaned source spelling from this book. The spelling actually shown
  // is chosen later, across every book by the same person.
  uint8_t authorLen;
  char author[STAGE_AUTHOR_BYTES];
  // The title the book gives itself, kept SEPARATE from `name`. Writing it into
  // the name slot reconstructs the wrong path in readPath() and hashes a dirent
  // name on one side of reconciliation against a stored title on the other.
  uint8_t titleLen;
  char title[STAGE_NAME_BYTES];
  uint8_t seriesLen;
  char series[STAGE_METADATA_BYTES];
  uint8_t genreLen;
  char genre[STAGE_METADATA_BYTES];
};
constexpr size_t STAGE_STRIDE = sizeof(StagedEntry);

// xteink-pokemon: the staged books packed for the PSRAM copy the organize passes read (StageMirror below): the fixed
// fields, then each text with only its used bytes. A staged entry is zero-filled before it is written, so unpacking
// into a zeroed entry gives back the same bytes as the file.
constexpr size_t STAGE_FIXED_BYTES = offsetof(StagedEntry, name);
size_t packedStagedBytes(const StagedEntry& e) {
  return STAGE_FIXED_BYTES + e.record.nameLen + 1u + e.authorLen + 1u + e.titleLen + 1u + e.seriesLen + 1u +
         e.genreLen;
}
void packStaged(const StagedEntry& e, uint8_t* out) {
  memcpy(out, &e, STAGE_FIXED_BYTES);
  out += STAGE_FIXED_BYTES;
  memcpy(out, e.name, e.record.nameLen);
  out += e.record.nameLen;
  const auto text = [&out](const uint8_t len, const char* bytes) {
    *out++ = len;
    memcpy(out, bytes, len);
    out += len;
  };
  text(e.authorLen, e.author);
  text(e.titleLen, e.title);
  text(e.seriesLen, e.series);
  text(e.genreLen, e.genre);
}
void unpackStaged(const uint8_t* in, StagedEntry& e) {
  memset(&e, 0, sizeof(e));
  memcpy(&e, in, STAGE_FIXED_BYTES);
  in += STAGE_FIXED_BYTES;
  memcpy(e.name, in, e.record.nameLen);
  in += e.record.nameLen;
  const auto text = [&in](uint8_t& len, char* bytes) {
    len = *in++;
    memcpy(bytes, in, len);
    in += len;
  };
  text(e.authorLen, e.author);
  text(e.titleLen, e.title);
  text(e.seriesLen, e.series);
  text(e.genreLen, e.genre);
}

// Flip the sign half of IEEE-754 so u32 order matches signed numeric order.
// The all-ones value is reserved for missing or malformed metadata.
uint32_t parseSeriesPosition(const std::string& text) {
  static_assert(std::numeric_limits<float>::is_iec559, "series positions require IEEE-754 floats");
  if (text.empty()) return CLIX_UNKNOWN_SERIES_POSITION;
  char* end = nullptr;
  const float value = std::strtof(text.c_str(), &end);
  const bool parsed = end != text.c_str();
  while (std::isspace(static_cast<unsigned char>(*end))) ++end;
  if (!parsed || *end != '\0' || !std::isfinite(value)) return CLIX_UNKNOWN_SERIES_POSITION;
  uint32_t bits = 0;
  static_assert(sizeof(bits) == sizeof(value), "series position needs a 32-bit float");
  const float normalized = value == 0 ? 0 : value;  // -0 and +0 have the same order.
  memcpy(&bits, &normalized, sizeof(bits));
  return bits & 0x80000000u ? ~bits : bits ^ 0x80000000u;
}

// Sort array element. Holding a 12-byte key segment rather than the whole fold
// keeps this at 14 bytes per book. Equal-prefix runs are refined from the
// staged source in later passes without growing the resident array.
constexpr uint8_t MAX_AUTHOR_SPELLINGS = 16;
struct SpellingSlot {
  char text[STAGE_AUTHOR_BYTES];
  uint16_t source;  // stage index of a book carrying this spelling
  uint16_t count;
  uint8_t len;
};
static_assert(sizeof(SpellingSlot) <= 136, "spelling vote scratch grew unexpectedly");

// Hooks for the one foreground build. Builds never overlap, so file scope
// avoids threading the callbacks through every phase helper.
struct BuildControl {
  const BuildCallbacks* callbacks = nullptr;
  BuildProgress progress;
  BuildProgress reported;
  uint32_t lastPollMs = 0;
  uint32_t lastProgressMs = 0;
  bool cancelled = false;
};
BuildControl buildControl;

bool buildCancelled() { return buildControl.cancelled; }

void reportProgress() {
  const BuildCallbacks* callbacks = buildControl.callbacks;
  if (!callbacks || !callbacks->progress) return;
  callbacks->progress(callbacks->context, buildControl.progress);
  buildControl.reported = buildControl.progress;
  // Measured after the callback, so a slow e-ink refresh does not eat the interval.
  buildControl.lastProgressMs = millis();
}

void pollBuildControl() {
  const BuildCallbacks* callbacks = buildControl.callbacks;
  if (!callbacks || buildControl.cancelled) return;
  if (callbacks->cancelRequested && millis() - buildControl.lastPollMs >= LIBRARY_CANCEL_POLL_MS) {
    const bool cancel = callbacks->cancelRequested(callbacks->context);
    buildControl.lastPollMs = millis();
    if (cancel) {
      LOG_INF("LIBIDX", "build cancelled; keeping the previous index");
      buildControl.cancelled = true;
      return;
    }
  }
  // Each report repaints the panel, so skip it when nothing visible changed.
  const bool changed = buildControl.progress.phase != buildControl.reported.phase ||
                       buildControl.progress.books != buildControl.reported.books;
  if (changed && millis() - buildControl.lastProgressMs >= LIBRARY_PROGRESS_INTERVAL_MS) reportProgress();
}

void setBuildPhase(const BuildPhase phase) {
  if (buildControl.progress.phase == phase) return;
  buildControl.progress.phase = phase;
  reportProgress();
}

// xteink-pokemon: before another try of a failed read of the previous index (LibraryIndexFile::RetryWait). Rare, so a
// cancel is asked for at once.
bool waitToRetryRead(const unsigned attempt) {
  buildControl.lastPollMs = millis() - LIBRARY_CANCEL_POLL_MS;
  pollBuildControl();
  if (buildCancelled()) return false;
  delay(50 * attempt);
  return true;
}

// What went wrong with that read, for the scan log. `card` is SdFat's last error since the mount (code and data byte).
const char* readFaultText(const LibraryIndexFile& index, char* out, const size_t size) {
  const LibraryIndexFile::ReadFault& f = index.readFault();
  unsigned card = 0;
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
  card = Storage.lastCardError();
#endif
  const char* what = f.got == LibraryIndexFile::NO_SEEK ? "no seek"
                     : f.got < 0                        ? "read error"
                     : f.got < f.want                   ? "short read"
                                                        : "bad bytes";
  snprintf(out, size, "%s at %u, got %d of %u, retries %u, card %04x, free %u", what, static_cast<unsigned>(f.offset),
           static_cast<int>(f.got), static_cast<unsigned>(f.want), static_cast<unsigned>(f.retries), card,
           static_cast<unsigned>(ESP.getFreeHeap()));
  return out;
}

// A build that got past failed reads says so in the scan log too.
void noteReadRetries(const LibraryIndexFile& index) {
  if (index.readFault().retries == 0) return;
  char text[112];
  LOG_LIBIDX_ERR("previous index read again: %s", readFaultText(index, text, sizeof(text)));
}

// Let FreeRTOS run the idle task during every long phase, including builds
// without a UI callback and the sort/emit work after the directory walk. The
// counter keeps the delay out of tight per-byte operations while bounding CPU
// work between yields. Cancellation and progress ride on the same calls.
void serviceBuilder(uint32_t& workUnits) {
  if ((++workUnits & 0x1Fu) == 0) delay(1);
  pollBuildControl();
}

// Non-capturing adapters so the bounded sorter can share the build's yield and
// cancellation without depending on this file.
uint32_t sortServiceUnits = 0;
void serviceSort() { serviceBuilder(sortServiceUnits); }

SortConfig sortConfig(const size_t keyBytes = SORT_SEGMENT_BYTES, const SortSegmentLoader load = nullptr,
                      void* const loadContext = nullptr) {
  SortConfig config;
  config.runPath = RUN_PATH;
  config.keyBytes = keyBytes;
  config.load = load;
  config.loadContext = loadContext;
  config.service = &serviceSort;
  config.stopped = &buildCancelled;
  return config;
}

void putBigEndian(char* out, const uint64_t value, const size_t bytes) {
  for (size_t i = 0; i < bytes; i++) out[i] = static_cast<char>(value >> (8 * (bytes - 1 - i)));
}

// Fill one key segment from `key` starting at `offset`. An empty value is all
// 0xFF, which sorts after every folded byte, so missing values come last.
void writeKeySegment(const std::string& key, const size_t offset, char* segment) {
  if (key.empty()) {
    memset(segment, 0xFF, SORT_SEGMENT_BYTES);
    return;
  }
  memset(segment, 0, SORT_SEGMENT_BYTES);
  if (offset < key.size()) memcpy(segment, key.data() + offset, std::min(key.size() - offset, SORT_SEGMENT_BYTES));
}

// xteink-pokemon: `keepStage` keeps the stage and the folder stage for a stopped scan to go on from (resumeFile).
void removeBuildScratch(const char* folderStagePath, const bool keepStage = false) {
  for (const char* path : {PRIOR_PATH, RENAME_PATH, ORDER_PATH, AUTHORS_PATH, CANON_PATH, RUN_PATH}) {
    Storage.remove(path);
  }
  if (keepStage) return;
  Storage.remove(STAGE_PATH);
  Storage.remove(folderStagePath);
}

// A sequential u16-per-title-position scratch stream, read back by later passes.
class OrderReader {
 public:
  bool open(const char* path) {
    close();
    if (!Storage.openFileForRead("LIBIDX", path, file)) return false;
    reader.emplace(file, SCRATCH_IO_BUFFER_SIZE);
    return true;
  }
  bool next(uint16_t& out) {
    if (reader && reader->read(&out, sizeof(out)) == sizeof(out)) return true;
    LOG_LIBIDX_ERR("order stream ended early");
    return false;
  }
  void close() {
    reader.reset();
    if (file) file.close();
  }
  ~OrderReader() { close(); }

 private:
  HalFile file;
  std::optional<serialization::BufferedFileReader> reader;
};

// Writes each sorted entry's ordinal or source to a scratch stream.
struct StreamWriter {
  HalFile file;
  std::optional<serialization::BufferedFileWriter> out;
  bool open(const char* path) {
    if (!Storage.openFileForWrite("LIBIDX", path, file)) return false;
    out.emplace(file, SCRATCH_IO_BUFFER_SIZE);
    return true;
  }
  bool close() {
    const bool flushed = out && out->flush();
    out.reset();
    const bool closed = file && file.close();
    return flushed && closed;
  }
  static bool writeSource(void* context, const SortEntry& entry) {
    static_cast<StreamWriter*>(context)->out->write(&entry.source, sizeof(entry.source));
    return true;
  }
  static bool writeEntry(void* context, const SortEntry& entry) {
    static_cast<StreamWriter*>(context)->out->write(&entry, sizeof(entry));
    return true;
  }
};

bool recoverInterruptedInstall() {
  if (!Storage.exists(BACKUP_PATH)) return true;
  if (!Storage.exists(INDEX_PATH)) {
    if (Storage.rename(BACKUP_PATH, INDEX_PATH)) {
      LOG_INF("LIBIDX", "restored previous index after interrupted install");
      return true;
    }
    LOG_LIBIDX_ERR("cannot restore %s; rebuild deferred", BACKUP_PATH);
    return false;
  }

  // Both names exist when power was lost after the new index became live but
  // before backup cleanup. Validate them one at a time (SdFat has one reader)
  // before deciding which copy is stale.
  LibraryIndexFile candidate;
  // An older live index is still valid during a format upgrade. Keep it over
  // a stale backup so interrupted cleanup cannot roll back arrival history.
  if (candidate.openForReconciliation(INDEX_PATH)) {
    candidate.close();
    if (Storage.remove(BACKUP_PATH)) return true;
    LOG_LIBIDX_ERR("cannot remove stale backup; rebuild deferred");
    return false;
  }
  if (candidate.ioFailed()) {
    LOG_LIBIDX_ERR("cannot read live index during recovery");
    return false;
  }
  candidate.close();

  if (candidate.openForReconciliation(BACKUP_PATH)) {
    candidate.close();
    if (!Storage.remove(INDEX_PATH) || !Storage.rename(BACKUP_PATH, INDEX_PATH)) {
      LOG_LIBIDX_ERR("validated backup could not replace an invalid live index");
      return false;
    }
    LOG_INF("LIBIDX", "restored previous index after interrupted install");
    return true;
  }
  if (candidate.ioFailed()) {
    LOG_LIBIDX_ERR("cannot read backup index during recovery");
    return false;
  }
  candidate.close();

  // Neither file validates. The live path will be preserved until a complete
  // new index is ready; the unusable backup only blocks transactional install.
  if (!Storage.remove(BACKUP_PATH)) {
    LOG_LIBIDX_ERR("invalid stale backup cannot be removed; rebuild deferred");
    return false;
  }
  return true;
}

bool installNewIndex() {
  const bool hadPrevious = Storage.exists(INDEX_PATH);

  // A backup beside a live index is left by a successful install interrupted
  // before cleanup. It is stale now; remove it before reserving that name for
  // the current previous index.
  if (Storage.exists(BACKUP_PATH) && !Storage.remove(BACKUP_PATH)) {
    LOG_LIBIDX_ERR("cannot remove stale backup; keeping the live index");
    Storage.remove(NEW_PATH);
    return false;
  }

  if (hadPrevious && !Storage.rename(INDEX_PATH, BACKUP_PATH)) {
    LOG_LIBIDX_ERR("cannot stage previous index for replacement");
    Storage.remove(NEW_PATH);
    return false;
  }

  if (!Storage.rename(NEW_PATH, INDEX_PATH)) {
    LOG_LIBIDX_ERR("rename %s -> %s failed", NEW_PATH, INDEX_PATH);
    if (hadPrevious && !Storage.rename(BACKUP_PATH, INDEX_PATH)) {
      // recoverInterruptedInstall() retries this on the next rebuild. Do not
      // remove the backup: it is the only complete index left.
      LOG_LIBIDX_ERR("previous index rollback failed; backup retained at %s", BACKUP_PATH);
    }
    Storage.remove(NEW_PATH);
    return false;
  }

  if (hadPrevious && !Storage.remove(BACKUP_PATH)) {
    // The new live index is already complete. A stale backup is harmless and is
    // removed before the next replacement attempt.
    LOG_LIBIDX_ERR("new index installed but stale backup cleanup failed");
  }
  return true;
}

bool isBookName(const std::string& name) { return fileTypeFor(name) != 0; }

// macOS AppleDouble sidecars and hidden entries. The file browser already hides
// these (FileBrowserActivity isMacOSMetadataEntry); the shelf must agree, or a
// card written on a Mac shows every book twice.
bool isHiddenOrSidecar(const char* name) { return name[0] == '.'; }

bool isSystemDirectory(const char* name) {
  // FAT names are case-insensitive. Match whole directory names, never book
  // basenames or prefixes such as XTCacheArchive. No temporary strings needed.
  for (const char* system : {"XTCache", "System Volume Information"}) {
    const char* candidate = name;
    while (*candidate && *system &&
           std::tolower(static_cast<unsigned char>(*candidate)) == std::tolower(static_cast<unsigned char>(*system))) {
      ++candidate;
      ++system;
    }
    if (!*candidate && !*system) return true;
  }
  return false;
}

std::string stemOf(const std::string& name) {
  const size_t dot = name.find_last_of('.');
  return (dot == std::string::npos || dot == 0) ? name : name.substr(0, dot);
}

// A Kindle book's name also taken by its EPUB, or by a Kindle file converted before it (.azw3, .azw, .mobi, .prc).
bool hasPreferredTwin(const std::string& folder, const std::string& name) {
  static constexpr const char* PREFERRED[] = {".epub", ".azw3", ".azw", ".mobi", ".prc"};
  const std::string stem = stemOf(name);
  for (const char* extension : PREFERRED) {
    if (FsHelpers::checkFileExtension(name, extension)) return false;  // nothing ranks above it any more
    if (Storage.exists(joinLibraryPath(folder, stem + extension).c_str())) return true;
  }
  return false;
}

// The previous index's books, sorted on the card by one key, for matching this
// scan's books against them. RAM holds only every block's first key (at most
// 6 KiB), one block, and a claimed-entry bitset (at most 4 KiB), so a lookup is
// one block read instead of a resident entry per previous book.
class PriorTable {
 public:
  static constexpr uint32_t MAX_FENCE = 512;

  bool beginWrite(const char* tablePath, const uint16_t entries) {
    close();
    path = tablePath;
    count = entries;
    blockEntries = 64;
    while ((static_cast<uint32_t>(count) + blockEntries - 1) / blockEntries > MAX_FENCE) blockEntries *= 2;
    const uint32_t blocks = (static_cast<uint32_t>(count) + blockEntries - 1) / blockEntries;
    if (!fence.allocate(blocks) || !claims.allocate((count + 7u) / 8u) || !block.allocate(blockEntries)) {
      LOG_LIBIDX_ERR("prior table alloc failed (%u books)", static_cast<unsigned>(count));
      return false;
    }
    if (!out.open(path)) return false;
    written = 0;
    return true;
  }
  static bool onSorted(void* context, const SortEntry& entry) {
    auto* table = static_cast<PriorTable*>(context);
    if (table->written >= table->count) return false;
    if (table->written % table->blockEntries == 0)
      memcpy(table->fence[table->written / table->blockEntries].key, entry.key, SORT_SEGMENT_BYTES);
    table->written++;
    return StreamWriter::writeEntry(&table->out, entry);
  }
  bool endWrite() {
    if (!out.close() || written != count) {
      LOG_LIBIDX_ERR("prior table write failed (%u of %u)", static_cast<unsigned>(written),
              static_cast<unsigned>(count));
      return false;
    }
    loadedBlock = UINT32_MAX;
    return Storage.openFileForRead("LIBIDX", path, file);
  }
  // First unclaimed entry with exactly `key`. False for "none" and for I/O
  // failure; failed() tells them apart.
  bool find(const char* key, uint32_t& position, uint16_t& ordinal) {
    if (count == 0 || ioFailed) return false;
    uint32_t lo = 0;
    uint32_t hi = (static_cast<uint32_t>(count) + blockEntries - 1) / blockEntries;
    while (lo < hi) {
      const uint32_t mid = (lo + hi) / 2;
      if (memcmp(fence[mid].key, key, SORT_SEGMENT_BYTES) < 0)
        lo = mid + 1;
      else
        hi = mid;
    }
    // Equal keys can begin in the block before the first block that starts at
    // or after the key.
    for (uint32_t at = (lo == 0 ? 0 : lo - 1) * blockEntries; at < count; at++) {
      SortEntry entry{};
      if (!entryAt(at, entry)) return false;
      const int cmp = memcmp(entry.key, key, SORT_SEGMENT_BYTES);
      if (cmp < 0) continue;
      if (cmp > 0) return false;
      if (!claimed(at)) {
        position = at;
        ordinal = entry.ordinal;
        return true;
      }
    }
    return false;
  }
  bool entryAt(const uint32_t position, SortEntry& out) {
    const uint32_t wanted = position / blockEntries;
    if (wanted != loadedBlock) {
      const uint32_t first = wanted * blockEntries;
      const uint32_t entries = std::min<uint32_t>(blockEntries, count - first);
      const size_t bytes = entries * sizeof(SortEntry);
      if (!file.seekSet(static_cast<size_t>(first) * sizeof(SortEntry)) ||
          file.read(block.get(), bytes) != static_cast<int>(bytes)) {
        LOG_LIBIDX_ERR("prior table read failed at %u", static_cast<unsigned>(first));
        ioFailed = true;
        return false;
      }
      loadedBlock = wanted;
    }
    out = block[position % blockEntries];
    return true;
  }
  void claim(const uint32_t position) {
    if (claimed(position)) return;
    claims[position / 8] |= static_cast<uint8_t>(1u << (position % 8));
    claimedEntries++;
  }
  bool claimed(const uint32_t position) const { return (claims[position / 8] & (1u << (position % 8))) != 0; }
  // xteink-pokemon: the claimed set, kept with a stopped scan (resumeFile) and put back when it goes on.
  uint32_t claimBytes() const { return (static_cast<uint32_t>(count) + 7u) / 8u; }
  const uint8_t* claimBits() const { return claims.get(); }
  void restoreClaims(const uint8_t* bits) {
    claimedEntries = 0;
    for (uint32_t position = 0; position < count; position++) {
      if ((bits[position / 8] & (1u << (position % 8))) != 0) claim(position);
    }
  }
  uint16_t size() const { return count; }
  uint16_t claimedCount() const { return claimedEntries; }
  bool failed() const { return ioFailed; }
  void close() {
    out.close();
    if (file) file.close();
    fence.reset();
    claims.reset();
    block.reset();
    count = 0;
    claimedEntries = 0;
    ioFailed = false;
  }
  ~PriorTable() { close(); }

 private:
  struct FenceKey {
    char key[SORT_SEGMENT_BYTES];
  };
  const char* path = nullptr;
  StreamWriter out;
  HalFile file;
  BookArray<FenceKey> fence;
  BookArray<uint8_t> claims;
  BookArray<SortEntry> block;
  uint32_t loadedBlock = UINT32_MAX;
  uint32_t written = 0;
  uint16_t count = 0;
  uint16_t blockEntries = 64;
  uint16_t claimedEntries = 0;
  bool ioFailed = false;
};

uint32_t fnv1a32(const char* data, const size_t len) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < len; i++) {
    hash ^= static_cast<unsigned char>(data[i]);
    hash *= 16777619u;
  }
  return hash;
}

// Sentinel written into a staged record whose book matched no previous path. A
// second pass decides whether it is a rename or genuinely new.
constexpr uint16_t FIRST_SEEN_UNRESOLVED = 0xFFFF;
// The arrival counter only grows. Rather than wrap into the sentinel, books
// past it share the last value and order by creation time and title.
constexpr uint16_t FIRST_SEEN_LAST = 0xFFFE;

uint16_t takeFirstSeen(uint16_t& next) {
  if (next < FIRST_SEEN_LAST) return next++;
  if (next == FIRST_SEEN_LAST) {
    LOG_INF("LIBIDX", "arrival counter exhausted; new books share the last arrival number");
    next = FIRST_SEEN_LAST + 1;
  }
  return FIRST_SEEN_LAST;
}

// xteink-pokemon: one folder level of a stopped walk. The deepest level's position is the directory entry the walk
// had not taken yet; an outer level's is the entry after the subfolder it was in (childPending), walked first.
struct WalkFrame {
  uint32_t position = 0;
  uint16_t folderId = 0;
  uint16_t dedupBase = 0;
  uint8_t folderEmitted = 0;
  uint8_t childPending = 0;
};

// State threaded through the recursive walk. Passed by reference rather than
// captured, so the walk stays a plain function and its stack frame stays small.
struct WalkState {
  HalFile stage;
  serialization::BufferedFileWriter* stageOut = nullptr;
  uint32_t stagePackedBytes = 0;  // the PSRAM copy's size (packedStagedBytes of every staged book)
  char* nameBuf = nullptr;
  StagedEntry* stagedEntry = nullptr;
  uint16_t books = 0;
  uint16_t folderId = 0;
  uint32_t folderBytes = 0;
  uint16_t nextFirstSeen = 0;
  uint16_t duplicatesDropped = 0;
  uint16_t unreadableSkipped = 0;
  uint64_t* dedupKeys = nullptr;
  uint16_t activeDedupCount = 0;
  bool dedupDegraded = false;
  bool failed = false;
  bool creationTimesUnchanged = true;
  bool readMetadata = false;
  LibraryIndexFile* previous = nullptr;
  // Parses kept across cancelled or failed builds; null when metadata is off.
  LibraryMetadataCache* metadataCache = nullptr;
  BuildStats* stats = nullptr;
  uint16_t enriched = 0;
  HalFile folders;  // folder section, staged separately then copied in
  // Books the previous index knew, by path hash. Null or empty on a first
  // build, in which case every book is new and gets a fresh firstSeen at once.
  PriorTable* prior = nullptr;
  uint16_t reused = 0;
  uint16_t unresolved = 0;  // matched no path; renamed or new, decided after the walk
  uint32_t serviceUnits = 0;
  // xteink-pokemon: where a cancelled walk stood, one frame per folder level from the root (saved by resumeFile), and
  // where a resumed walk takes up again.
  bool stopping = false;  // the walk stopped for a cancel (not an error): its frames are recorded on the way out
  uint8_t stopDepth = 0;
  uint16_t stopDedupCount = 0;
  bool resuming = false;
  uint8_t resumeDepth = 0;
  uint16_t pauseAt = 0;           // books at which the walk steps out for an index of the books so far (0: never)
  bool pausedForPublish = false;  // the walk stopped for that, not for a cancel
  WalkFrame frames[LIBRARY_MAX_DEPTH + 1];
  std::string framePaths[LIBRARY_MAX_DEPTH + 1];
};

// Bound to shownTitle when a book told us nothing. A `std::string()` temporary
// in that ternary would copy the title on every book that DID tell us something,
// because the two branches have different value categories.
const std::string kNoTitle;

// Returns false for "no previous entry" and on failure; failure also sets st.failed.
bool findPrior(WalkState& st, const uint64_t pathHash, uint32_t& position, uint16_t& ordinal) {
  serviceBuilder(st.serviceUnits);
  if (!st.prior || st.prior->size() == 0) return false;
  char key[SORT_SEGMENT_BYTES] = {};
  putBigEndian(key, pathHash, sizeof(pathHash));
  if (st.prior->find(key, position, ordinal)) return true;
  if (st.prior->failed()) st.failed = true;
  return false;
}

// Nothing about a book's surroundings names its author: no directory-as-author
// inference lives here, only the filename-as-title fallback.
[[gnu::noinline]] bool stageRecord(WalkState& st, const std::string& name, const uint32_t fileSize,
                                   const uint16_t folderId, const std::string& fullPath, const uint32_t creationTime,
                                   const uint32_t modificationTime) {
  StagedEntry& entry = *st.stagedEntry;
  memset(&entry, 0, sizeof(entry));
  entry.seriesPosition = CLIX_UNKNOWN_SERIES_POSITION;
  // The filename is a fallback for the title and nothing else: no parsing, and
  // never an author. No other reader parses filenames, and a name pulled out
  // of one by pattern is a guess wearing a fact's clothes.
  std::string title = stemOf(name);
  std::string author;
  std::string series;
  std::string seriesIndex;
  std::string genre;
  bool titleFromBook = false;
  bool authorFromBook = false;

  entry.pathHash = clixPathHash(fullPath.data(), fullPath.size());
  entry.creationTime = creationTime;
  uint32_t priorPosition = 0;
  uint16_t priorOrdinal = 0;
  const bool priorFound = findPrior(st, entry.pathHash, priorPosition, priorOrdinal);
  if (st.failed) return false;

  const bool kindleBook = FsHelpers::isKindleBook(name);
  const bool extractionExpected = st.readMetadata && (FsHelpers::hasEpubExtension(name) || kindleBook);
  const uint8_t expectedStatus = extractionExpected ? CLIX_METADATA_EXTRACTED : CLIX_METADATA_NOT_ATTEMPTED;
  bool reuseMetadata = false;
  ClixRecord priorRecord{};
  if (priorFound) {
    if (st.previous->header().formatVersion >= 5) {
      uint32_t priorCreationTime = 0;
      if (!st.previous->readCreationTime(priorOrdinal, priorCreationTime)) {
        st.failed = true;
        return false;
      }
      if (priorCreationTime != creationTime) st.creationTimesUnchanged = false;
    }
    if (!st.previous->readRecord(priorOrdinal, priorRecord)) {
      st.failed = true;
      return false;
    }
    reuseMetadata = priorRecord.fileSize == fileSize && modificationTime != 0 &&
                    priorRecord.modificationTime == modificationTime && st.previous->header().formatVersion >= 3 &&
                    st.previous->header().metadataEnabled == st.readMetadata &&
                    priorRecord.metadataStatus == expectedStatus &&
                    (!extractionExpected || st.previous->header().formatVersion >= 7);
  }
  // A fold update invalidates derived sort keys, not the stored book metadata.
  const bool reuseSortKeys = reuseMetadata && st.previous->header().foldVersion == CLIX_FOLD_VERSION;

  if (reuseMetadata) {
    if (!st.previous->readSourceAuthor(priorRecord, author)) {
      st.failed = true;
      return false;
    }
    if (!st.previous->readSeries(priorRecord, series) || !st.previous->readGenre(priorRecord, genre)) {
      st.failed = true;
      return false;
    }
    if (st.previous->header().formatVersion >= 6 &&
        !st.previous->readSeriesPosition(priorRecord, entry.seriesPosition)) {
      st.failed = true;
      return false;
    }
    const bool hasBookTitle = st.previous->readTitle(priorRecord, title);
    if (!hasBookTitle && st.previous->ioFailed()) {
      st.failed = true;
      return false;
    }
    entry.record = priorRecord;
    authorFromBook = !author.empty();
    if (hasBookTitle) {
      titleFromBook = true;
    } else {
      title = stemOf(name);
    }
    st.stats->metadataReused++;
  }

  // An EPUB that changed or is new gets a short OPF metadata read. The reader
  // cache does not contain series or genre, so only our own index can reuse
  // those fields without parsing the book again.
  CachedBookMetadata cached;
  const bool cacheHit = !reuseMetadata && extractionExpected && st.metadataCache &&
                        st.metadataCache->lookup(entry.pathHash, fileSize, modificationTime, cached);
  if (cacheHit) {
    // A hit was parsed from these exact bytes, after any stale reader cache
    // for them had already been cleared, so neither step repeats.
    st.stats->metadataCached++;
    entry.record.metadataStatus = CLIX_METADATA_EXTRACTED;
    entry.seriesPosition = cached.seriesPosition;
    if (!cached.title.empty()) {
      title = std::move(cached.title);
      titleFromBook = true;
    }
    author = std::move(cached.author);
    series = std::move(cached.series);
    genre = std::move(cached.genre);
    authorFromBook = !author.empty();
  }
  // xteink-pokemon: past the build's read limit a new book keeps its file name for now (status NOT_ATTEMPTED, which
  // the next metadata build does not reuse).
  const BuildCallbacks* limits = buildControl.callbacks;
  const bool deferRead = !reuseMetadata && extractionExpected && !cacheHit && !priorFound && limits &&
                         limits->metadataParseLimit != 0 && st.stats->parsed >= limits->metadataParseLimit;
  if (deferRead) st.stats->metadataDeferred++;
#if defined(CROSSINK_MOBI)
  // A Kindle book has no reader cache yet (opening it converts it into an EPUB): its own header names it.
  if (!reuseMetadata && extractionExpected && !cacheHit && !deferRead && kindleBook) {
    st.stats->parsed++;
    std::string bookTitle;
    if (mobifile::readInfo(fullPath, bookTitle, author)) {
      entry.record.metadataStatus = CLIX_METADATA_EXTRACTED;
      if (!bookTitle.empty()) {
        title = std::move(bookTitle);
        titleFromBook = true;
      }
      authorFromBook = !author.empty();
    } else {
      entry.record.metadataStatus = CLIX_METADATA_FAILED;
    }
  } else
#endif
  if (!reuseMetadata && extractionExpected && !cacheHit && !deferRead) {
    st.stats->parsed++;
    Epub epub(fullPath, CACHE_DIR);
    std::string bookTitle;
    // A missing timestamp cannot prove that a path-keyed EPUB cache still
    // belongs to this file, even when its byte length happens to match.
    const bool sourceChanged = modificationTime == 0 ||
                               (priorFound && (priorRecord.fileSize != fileSize || priorRecord.modificationTime == 0 ||
                                               priorRecord.modificationTime != modificationTime));
    if (sourceChanged && !clearBookCachePreservingUserState(fullPath, true)) {
      LOG_LIBIDX_ERR("Cannot invalidate stale EPUB cache while preserving reading state: %s", fullPath.c_str());
      st.failed = true;
      return false;
    }
    if (epub.loadMetadata(bookTitle, author, !sourceChanged, &series, &genre, &seriesIndex)) {
      entry.record.metadataStatus = CLIX_METADATA_EXTRACTED;
      entry.seriesPosition = parseSeriesPosition(seriesIndex);
      // Failures are not cached: they may come from low memory or a card
      // glitch, and the next scan should simply try again.
      if (st.metadataCache) {
        cached.title = bookTitle;
        cached.author = author;
        cached.series = series;
        cached.genre = genre;
        cached.seriesPosition = entry.seriesPosition;
        st.metadataCache->store(entry.pathHash, fileSize, modificationTime, cached);
      }
      if (!bookTitle.empty()) {
        title = std::move(bookTitle);
        titleFromBook = true;
      }
      authorFromBook = !author.empty();
    } else {
      entry.record.metadataStatus = CLIX_METADATA_FAILED;
    }
    if (!titleFromBook && !authorFromBook) LOG_DBG("LIBIDX", "no metadata for %s", fullPath.c_str());
  }
  // Exporters write "Unknown" into dc:creator often enough that treating it as
  // a person would put a fictional author at the top of the shelf. fold() already
  // lowercases and trims, so recognising it is the one comparison this needs.
  if (!author.empty() && fold(author) == "unknown") {
    author.clear();
    authorFromBook = false;
  }

  if (titleFromBook || authorFromBook) st.enriched++;

  // An absent author is a fact, not a gap to fill: the row joins the Unknown
  // group rather than borrowing a name from its surroundings.
  const std::string folded = reuseSortKeys ? std::string() : fold(title);
  const std::string displayAuthor = cleanPersonName(author);

  entry.record.fileSize = fileSize;
  entry.record.modificationTime = modificationTime;

  // Reuse the arrival order this book already had. Without this every rebuild
  // renumbers the whole library in disk-walk order, and "Recently added" silently
  // becomes "whatever order the card enumerates in".
  if (priorFound) {
    st.prior->claim(priorPosition);
    entry.record.firstSeen = priorRecord.firstSeen;
    st.reused++;
  } else if (!st.prior || st.prior->size() == 0) {
    // Nothing to have been renamed from, so the book is new.
    entry.record.firstSeen = takeFirstSeen(st.nextFirstSeen);
    st.stats->added++;
  } else {
    // Might be a rename rather than a new book; resolved after the walk, when
    // the set of genuinely unmatched previous entries is known.
    entry.record.firstSeen = FIRST_SEEN_UNRESOLVED;
    st.unresolved++;
  }
  entry.record.folderId = folderId;
  // In range: walk() skips names longer than STAGE_NAME_BYTES before staging.
  // readPath() rebuilds the file path from this slot, so a clamp here would
  // stage a row that renders but cannot open.
  entry.record.nameLen = static_cast<uint8_t>(name.size());
  // Only stored when the book actually told us something; otherwise the row falls
  // back to the filename and nothing is duplicated.
  const std::string& shownTitle = titleFromBook ? title : kNoTitle;
  entry.titleLen = static_cast<uint8_t>(utf8SafeTruncateBuffer(
      shownTitle.data(), static_cast<int>(std::min<size_t>(shownTitle.size(), STAGE_NAME_BYTES))));
  if (entry.titleLen > 0) memcpy(entry.title, shownTitle.data(), entry.titleLen);
  if (!reuseSortKeys) {
    const size_t foldBytes = std::min(folded.size(), CLIX_FOLD_BYTES);
    entry.record.foldLen = static_cast<uint8_t>(utf8SafeTruncateBuffer(folded.data(), static_cast<int>(foldBytes)));
    memset(entry.record.fold, 0, sizeof(entry.record.fold));
    memset(entry.record.authorKey, 0, sizeof(entry.record.authorKey));
    memcpy(entry.record.fold, folded.data(), entry.record.foldLen);
    entry.record.authorKeyLen = 0;
    // The source spelling may already have been clipped by a prior index.
    // A UTF-8 cut can leave up to three unused bytes, so decline to merge
    // near-capacity spellings rather than guess from an incomplete author.
    const std::string key = displayAuthor.size() < STAGE_AUTHOR_BYTES - 3 ? authorKey(displayAuthor) : std::string();
    if (!key.empty()) {
      // Keep the 128-byte record stride and fixed-size sort run. A non-FF
      // marker separates every fingerprint from the missing-author sentinel.
      static_assert(CLIX_AUTHOR_KEY_BYTES >= 1 + sizeof(uint64_t));
      entry.record.authorKey[0] = 1;
      putBigEndian(entry.record.authorKey + 1, clixPathHash(key.data(), key.size()), sizeof(uint64_t));
      entry.record.authorKeyLen = 1 + sizeof(uint64_t);
    }
  }
  memcpy(entry.name, name.data(), entry.record.nameLen);

  entry.authorLen = static_cast<uint8_t>(utf8SafeTruncateBuffer(
      displayAuthor.data(), static_cast<int>(std::min(displayAuthor.size(), STAGE_AUTHOR_BYTES))));
  memcpy(entry.author, displayAuthor.data(), entry.authorLen);
  entry.seriesLen = static_cast<uint8_t>(
      utf8SafeTruncateBuffer(series.data(), static_cast<int>(std::min(series.size(), STAGE_METADATA_BYTES))));
  if (entry.seriesLen > 0) memcpy(entry.series, series.data(), entry.seriesLen);
  if (entry.seriesLen == 0) entry.seriesPosition = CLIX_UNKNOWN_SERIES_POSITION;
  entry.genreLen = static_cast<uint8_t>(
      utf8SafeTruncateBuffer(genre.data(), static_cast<int>(std::min(genre.size(), STAGE_METADATA_BYTES))));
  if (entry.genreLen > 0) memcpy(entry.genre, genre.data(), entry.genreLen);

  st.stageOut->write(&entry, STAGE_STRIDE);
  st.stagePackedBytes += static_cast<uint32_t>(packedStagedBytes(entry));
  st.books++;
  buildControl.progress.books = st.books;
  return true;
}

struct DedupFrame {
  WalkState& state;
  uint16_t base;
  ~DedupFrame() { state.activeDedupCount = base; }
};

// xteink-pokemon: `opened` is the folder's handle when the caller has one (the entry its parent's openNextFile()
// returned). Opening a folder by path makes FAT read every folder on the way from their first entry, and the parent
// was once closed and reopened by path around each subfolder: work that grew with the square of the subfolders
// (CrossPoint #4603). The parent now stays open while a subfolder is walked; at most LIBRARY_MAX_DEPTH + 1 folders
// are open at once.
void walk(WalkState& st, const std::string& path, const int depth, HalFile opened = HalFile()) {
  if (st.failed || depth > LIBRARY_MAX_DEPTH || isLibraryResourceDirectory(path)) return;

  // xteink-pokemon: a resumed walk enters the folders it stood in, in order, and goes on where each one was left.
  const bool resumeHere = st.resuming && depth <= st.resumeDepth;
  const WalkFrame resumeFrame = resumeHere ? st.frames[depth] : WalkFrame{};
  const uint16_t dedupBase = resumeHere ? resumeFrame.dedupBase : st.activeDedupCount;
  const DedupFrame dedupFrame{st, dedupBase};

  HalFile dir = opened ? std::move(opened) : Storage.open(path.c_str());
  if (!dir || !dir.isDirectory()) {
    LOG_LIBIDX_ERR("cannot open library directory %s", path.c_str());
    if (dir) dir.close();
    st.failed = true;
    return;
  }
  dir.rewindDirectory();

  // Identities already staged from THIS directory. A damaged FAT can enumerate
  // the same entry twice; the second one would be a phantom book the user cannot
  // open.
  //
  // Hashes because the names do not fit. Two thousand books in one flat folder
  // is about 360 KB of std::string against a device that has under 200 KB free,
  // and std::vector grows by throwing, so the failure is abort() and a reboot
  // loop on every rebuild rather than a degraded scan. The one fixed buffer is
  // allocated fallibly by buildLibraryIndex(), reused for each directory, and
  // never grows.
  //
  // Keyed on (name hash, size) packed into 64 bits, not the hash alone. Two
  // different books colliding in 32 bits AND sharing a byte-exact size is
  // implausible where a bare hash collision is merely unlikely, and the cost of
  // being wrong is a real book silently missing from the shelf — the failure
  // hardest to notice and hardest to explain.
  bool folderEmitted = resumeFrame.folderEmitted != 0;
  uint16_t myFolderId = resumeFrame.folderId;

  // Records this level of a walk stopped by a cancel (resumeFile saves it).
  const auto noteStop = [&](const uint32_t position, const bool childPending) {
    if (!st.stopping) return;
    st.frames[depth] = WalkFrame{position, myFolderId, dedupBase, static_cast<uint8_t>(folderEmitted ? 1 : 0),
                                 static_cast<uint8_t>(childPending ? 1 : 0)};
    st.framePaths[depth] = path;
    if (!childPending) {
      st.stopDepth = static_cast<uint8_t>(depth);
      st.stopDedupCount = st.activeDedupCount;
    }
  };

  if (resumeHere) {
    if (depth < st.resumeDepth) {
      // It was inside a subfolder: that one first, then the entries after it.
      walk(st, st.framePaths[depth + 1], depth + 1);
      if (st.failed) {
        dir.close();
        noteStop(resumeFrame.position, true);
        return;
      }
    } else {
      st.resuming = false;  // the place the walk stopped: from here on, a plain walk
    }
    if (!dir.seekSet(resumeFrame.position)) {
      dir.close();
      LOG_LIBIDX_ERR("cannot resume directory %s at %u", path.c_str(), static_cast<unsigned>(resumeFrame.position));
      st.failed = true;
      return;
    }
  }

  while (true) {
    const uint32_t entryPosition = static_cast<uint32_t>(dir.position());
    HalFile entry = dir.openNextFile();
    if (!entry) break;
    serviceBuilder(st.serviceUnits);
    if (!st.failed && buildCancelled()) {
      st.failed = true;
      st.stopping = true;
      noteStop(entryPosition, false);
    }
    if (st.failed) {
      entry.close();
      break;
    }
    st.nameBuf[0] = '\0';
    entry.getName(st.nameBuf, NAME_BUF_SIZE);
    const bool isDir = entry.isDirectory();
    const uint32_t size = isDir ? 0 : static_cast<uint32_t>(entry.fileSize());
    const uint32_t creationTime = isDir ? 0 : entry.creationTime();
    const uint32_t modificationTime = isDir ? 0 : entry.modificationTime();
    if (!isDir) entry.close();

    if (st.nameBuf[0] == '\0' || isHiddenOrSidecar(st.nameBuf) || (isDir && isSystemDirectory(st.nameBuf))) {
      if (entry) entry.close();
      continue;
    }
    const std::string name(st.nameBuf);

    if (isDir) {
      const size_t resumePosition = dir.position();
      walk(st, joinLibraryPath(path, name), depth + 1, std::move(entry));
      if (st.failed) {
        dir.close();
        noteStop(static_cast<uint32_t>(resumePosition), true);
        return;
      }
      continue;
    }
    if (!isBookName(name) || isLibraryResourceFile(joinLibraryPath(path, name))) continue;
    // xteink-pokemon: one entry per Kindle book name: none beside its EPUB (converted, or the EPUB came with it),
    // and of x.azw3 / x.mobi... only the one that opening converts (src/util/KindleBooks.cpp's order).
    if (FsHelpers::isKindleBook(name) && hasPreferredTwin(path, name)) continue;

    // A zero-length book is a dangling directory entry: the name enumerates but
    // the contents do not exist. Counted rather than silently dropped.
    if (size == 0) {
      st.unreadableSkipped++;
      continue;
    }
    // The index stores the name and the folder path behind one length byte
    // each, and readPath() reconstructs "<folder>/<name>" from those bytes. An
    // entry that does not fit is skipped and counted, never clamped: a clamped
    // name still renders on the shelf but reconstructs to a path that cannot
    // open, and a byte-level cut is not even valid UTF-8. The limit is real —
    // FAT allows 255 UTF-16 units, so a long Cyrillic or CJK filename can run
    // to ~765 UTF-8 bytes.
    if (name.size() > STAGE_NAME_BYTES || path.size() > FOLDER_PATH_BYTES) {
      st.unreadableSkipped++;
      continue;
    }
    const uint64_t key = (static_cast<uint64_t>(fnv1a32(name.data(), name.size())) << 32) | size;
    if (st.dedupKeys != nullptr) {
      uint64_t* const end = st.dedupKeys + st.activeDedupCount;
      uint64_t* const slot = std::lower_bound(st.dedupKeys + dedupBase, end, key);
      if (slot != end && *slot == key) {
        st.duplicatesDropped++;
        continue;
      }
      if (st.activeDedupCount < LIBRARY_MAX_DEDUP_KEYS) {
        memmove(slot + 1, slot, static_cast<size_t>(end - slot) * sizeof(*slot));
        *slot = key;
        st.activeDedupCount++;
      } else if (!st.dedupDegraded) {
        LOG_INF("LIBIDX", "duplicate detection capped at %u entries in %s",
                static_cast<unsigned>(LIBRARY_MAX_DEDUP_KEYS), path.c_str());
        st.dedupDegraded = true;
      }
    }
    if (st.books >= libraryBookLimit()) {
      LOG_LIBIDX_ERR("library exceeds the %u-book index limit; keeping the previous index",
              static_cast<unsigned>(libraryBookLimit()));
      st.stats->failure = BuildFailure::TooManyBooks;
      st.failed = true;
      break;
    }
    if (!folderEmitted) {
      // Folders are emitted lazily, so only directories that actually hold a
      // book get an id and the ids stay dense.
      myFolderId = st.folderId;
      // In range: entries whose folder path exceeds FOLDER_PATH_BYTES were
      // skipped above, so no book reaches this line with an overlong path.
      const uint8_t pathLen = static_cast<uint8_t>(path.size());
      if (st.folders.write(&pathLen, 1) != 1 ||
          st.folders.write(reinterpret_cast<const uint8_t*>(path.data()), pathLen) != pathLen) {
        LOG_LIBIDX_ERR("folder stage write failed: %s", path.c_str());
        st.failed = true;
        break;
      }
      st.folderBytes += 1u + pathLen;
      st.folderId++;
      folderEmitted = true;
    }
    if (!stageRecord(st, name, size, myFolderId, joinLibraryPath(path, name), creationTime, modificationTime)) break;
    // xteink-pokemon: a milestone for an index of the books found so far: step out of the walk the way a cancel does
    // (the frames say where), rebuildLibraryIndex() installs it and walks on from here.
    if (st.pauseAt != 0 && st.books >= st.pauseAt) {
      st.failed = true;
      st.stopping = true;
      st.pausedForPublish = true;
      noteStop(static_cast<uint32_t>(dir.position()), false);
      break;
    }
  }
  // openNextFile() returning falsy is ambiguous between "reached the end of
  // the directory" and an SdFat allocation/iteration error partway through.
  // Left unchecked, a card glitch mid-listing looks identical to a folder
  // that was fully scanned: books after the failure point silently never
  // reach the index, with nothing to force a retry on the next rebuild.
  if (!st.failed && FsHelpers::directoryIterationFailed(dir)) {
    LOG_LIBIDX_ERR("directory listing failed before EOF: %s", path.c_str());
    st.failed = true;
  }
  dir.close();
}

// Shared by the offset and write passes so the name-blob layout has one source of
// truth.
uint32_t blobBytesFor(const StagedEntry& entry, const uint8_t canonicalAuthorLen) {
  return sizeof(entry.pathHash) + entry.record.nameLen + 1u + canonicalAuthorLen + 1u + entry.titleLen + 1u +
         entry.authorLen + 1u + entry.seriesLen + 1u + entry.genreLen + sizeof(entry.seriesPosition);
}

uint64_t stageOffset(const uint16_t index) { return static_cast<uint64_t>(index) * STAGE_STRIDE; }

// xteink-pokemon: on readers with PSRAM, a packed copy of the stage, loaded once after the walk (one sequential read)
// and read by every organize pass instead of the card. Those passes read each book about ten times in title order,
// i.e. at random places in a 10 MB file: with 10,000 books on the X4 Pro and Plus that took 150-170 s. Without the
// room (or PSRAM) the passes read the file as before.
struct StageMirror {
  HeapByteBuffer data;
  BookArray<uint32_t> offsets;
  uint16_t count = 0;
  bool ready = false;
} stageMirror;
bool stageMirrorForced = false;  // host tests: use the copy without PSRAM

void releaseStageMirror() {
  stageMirror.ready = false;
  stageMirror.count = 0;
  stageMirror.data.reset();
  stageMirror.offsets.reset();
}

void loadStageMirror(const uint16_t n, const uint32_t bytes, uint32_t& serviceUnits) {
  releaseStageMirror();
  if (n == 0 || (!psramHeapAvailable() && !stageMirrorForced)) return;
  [[maybe_unused]] const uint32_t startMs = millis();
  stageMirror.data = makeAlignedByteBufferNoThrow(bytes, stageMirrorForced ? MemoryPool::None : MemoryPool::Psram);
  auto scratch = makeUniqueNoThrow<StagedEntry>();
  HalFile file;
  if (!stageMirror.data || !stageMirror.offsets.allocate(n) || !scratch ||
      !Storage.openFileForRead("LIBIDX", STAGE_PATH, file)) {
    LOG_INF("LIBIDX", "stage copy: no room for %u bytes, reading the card", static_cast<unsigned>(bytes));
    releaseStageMirror();
    return;
  }
  uint32_t at = 0;
  bool ok = true;
  for (uint16_t i = 0; i < n; i++) {
    serviceBuilder(serviceUnits);
    if (buildCancelled() || file.read(reinterpret_cast<uint8_t*>(scratch.get()), STAGE_STRIDE) !=
                                static_cast<int>(STAGE_STRIDE)) {
      ok = false;
      break;
    }
    const size_t packed = packedStagedBytes(*scratch);
    if (at + packed > bytes) {
      ok = false;
      break;
    }
    stageMirror.offsets[i] = at;
    packStaged(*scratch, stageMirror.data.get() + at);
    at += static_cast<uint32_t>(packed);
  }
  file.close();
  if (!ok) {
    LOG_INF("LIBIDX", "stage copy: read failed, reading the card");
    releaseStageMirror();
    return;
  }
  stageMirror.count = n;
  stageMirror.ready = true;
  LOG_INF("LIBIDX", "stage copy: %u books, %u bytes in %ums", static_cast<unsigned>(n), static_cast<unsigned>(at),
          static_cast<unsigned>(millis() - startMs));
}

// Random access to staged books. Every read seeks first, so the sort key
// loaders and the passes that drive them share the single handle real
// hardware allows per file.
class StageReader {
 public:
  bool open() {
    if (Storage.openFileForRead("LIBIDX", STAGE_PATH, file)) return true;
    failed = true;
    return false;
  }
  // A short read leaves the previous book's bytes in the buffer, and a
  // duplicate row is internally consistent enough to pass validation, so any
  // failure latches and fails the emit.
  bool read(const uint64_t offset, void* data, const size_t len) {
    if (buildCancelled()) failed = true;
    if (failed) return false;
    if (stageMirror.ready) {
      const uint64_t index = offset / STAGE_STRIDE;
      const size_t within = static_cast<size_t>(offset % STAGE_STRIDE);
      if (index < stageMirror.count && within + len <= STAGE_STRIDE) {
        if (!unpacked) unpacked = makeUniqueNoThrow<StagedEntry>();
        if (unpacked) {
          if (unpackedIndex != static_cast<int32_t>(index)) {
            unpackStaged(stageMirror.data.get() + stageMirror.offsets[index], *unpacked);
            unpackedIndex = static_cast<int32_t>(index);
          }
          memcpy(data, reinterpret_cast<const uint8_t*>(unpacked.get()) + within, len);
          return true;
        }
      }
    }
    if (!file.seekSet(offset) || file.read(data, len) != static_cast<int>(len)) {
      LOG_LIBIDX_ERR("record stage read failed at %u", static_cast<unsigned>(offset));
      failed = true;
      return false;
    }
    return true;
  }
  bool entry(const uint16_t index, StagedEntry& out) { return read(stageOffset(index), &out, STAGE_STRIDE); }
  bool record(const uint16_t index, ClixRecord& out) {
    return read(stageOffset(index) + offsetof(StagedEntry, record), &out, sizeof(out));
  }
  // Length-prefixed staged text of at most `capacity` bytes.
  bool text(const uint16_t index, const size_t lengthOffset, const size_t textOffset, const size_t capacity,
            std::string& out) {
    uint8_t len = 0;
    if (!read(stageOffset(index) + lengthOffset, &len, sizeof(len))) return false;
    if (len > capacity) {
      LOG_LIBIDX_ERR("invalid staged text length: %u", static_cast<unsigned>(len));
      failed = true;
      return false;
    }
    out.resize(len);
    return len == 0 || read(stageOffset(index) + textOffset, &out[0], len);
  }
  bool author(const uint16_t index, std::string& out) {
    return text(index, offsetof(StagedEntry, authorLen), offsetof(StagedEntry, author), STAGE_AUTHOR_BYTES, out);
  }
  bool isFailed() const { return failed; }
  ~StageReader() {
    if (file) file.close();
  }

 private:
  HalFile file;
  bool failed = false;
  std::unique_ptr<StagedEntry> unpacked;  // the last book read from the PSRAM copy
  int32_t unpackedIndex = -1;
};

// Context for the key loaders. The strings are reserved once and reused for
// every book instead of allocating per comparison.
struct KeyLoader {
  StageReader* stage = nullptr;
  std::string text;
  std::string key;
  size_t lengthOffset = 0;
  size_t textOffset = 0;
  bool seriesOrder = false;
};

bool loadTitleSegment(void* context, const uint16_t source, const size_t offset, char* segment, size_t& valueBytes) {
  auto& loader = *static_cast<KeyLoader*>(context);
  const uint64_t record = stageOffset(source) + offsetof(StagedEntry, record);
  uint8_t foldLen = 0;
  if (!loader.stage->read(record + offsetof(ClixRecord, foldLen), &foldLen, sizeof(foldLen))) return false;
  valueBytes = foldLen;
  return loader.stage->read(record + offsetof(ClixRecord, fold) + offset, segment, SORT_SEGMENT_BYTES);
}

// The shelf is ordered by surname of the canonical spelling, so `source` is
// the stage index of the book whose author spelling won the vote.
bool loadSurnameSegment(void* context, const uint16_t source, const size_t offset, char* segment, size_t& valueBytes) {
  auto& loader = *static_cast<KeyLoader*>(context);
  if (!loader.stage->author(source, loader.text)) return false;
  loader.key = loader.text.empty() ? std::string() : surnameKey(loader.text);
  writeKeySegment(loader.key, offset, segment);
  valueBytes = loader.key.size();
  return true;
}

bool loadFirstNameSegment(void* context, const uint16_t source, const size_t offset, char* segment,
                          size_t& valueBytes) {
  auto& loader = *static_cast<KeyLoader*>(context);
  if (!loader.stage->author(source, loader.text)) return false;
  foldInto(loader.text, loader.key);
  writeKeySegment(loader.key, offset, segment);
  valueBytes = loader.key.size();
  return true;
}

// Series and genre: the folded name, and for series a NUL then the big-endian
// position, so books sort by name, then number, then title order.
bool loadMetadataSegment(void* context, const uint16_t source, const size_t offset, char* segment, size_t& valueBytes) {
  auto& loader = *static_cast<KeyLoader*>(context);
  if (!loader.stage->text(source, loader.lengthOffset, loader.textOffset, STAGE_METADATA_BYTES, loader.text))
    return false;
  foldInto(loader.text, loader.key);
  if (!loader.key.empty() && loader.seriesOrder) {
    uint32_t position = CLIX_UNKNOWN_SERIES_POSITION;
    if (!loader.stage->read(stageOffset(source) + offsetof(StagedEntry, seriesPosition), &position, sizeof(position)))
      return false;
    const char suffix[] = {0, static_cast<char>(position >> 24), static_cast<char>(position >> 16),
                           static_cast<char>(position >> 8), static_cast<char>(position)};
    loader.key.append(suffix, sizeof(suffix));
  }
  writeKeySegment(loader.key, offset, segment);
  valueBytes = loader.key.size();
  return true;
}

// Sorted entries written straight into the index as u16 ordinals.
struct IndexSink {
  serialization::BufferedFileWriter* out;
  bool* ioFailed;
  static bool putOrdinal(void* context, const SortEntry& entry) {
    auto& sink = *static_cast<IndexSink*>(context);
    if (buildCancelled()) *sink.ioFailed = true;
    if (*sink.ioFailed) return false;
    sink.out->write(&entry.ordinal, sizeof(entry.ordinal));
    return true;
  }
};

// --- one spelling per person ----------------------------------------------
//
// The author KEY already merges "Xun, Lu", "Lu Xun_" and
// "Lu Xun [Xun, Lu]" into one identity, because its tokens are
// sorted. The displayed STRING is still whatever each filename happened to
// carry, so one person appears under several spellings in the same list.
//
// Fix: within each key group show the spelling that occurs most often, ties
// broken by the shortest and then alphabetically. It never invents or reorders
// a name — it picks one of the strings that actually exist — which is what
// keeps "Lu Xun" and "Natsume Soseki" safe from a forename/surname rule
// that would confidently get them backwards.
//
// Books are sorted by author fingerprint into a scratch file so each person's
// books are contiguous. A group is read once to verify full identities and
// count spellings and once more to record the winner. The result is CANON_PATH: for each title position, the
// stage index of the book whose spelling that row displays and sorts by.
bool writeCanonicalAuthors(StageReader& stage, const uint16_t n, BuildStats& stats, uint32_t& serviceUnits) {
  {
    ExternalSorter sorter;
    OrderReader titles;
    StreamWriter authors;
    if (!sorter.begin(sortConfig(), n) || !titles.open(ORDER_PATH) || !authors.open(AUTHORS_PATH)) return false;
    for (uint16_t t = 0; t < n; t++) {
      serviceBuilder(serviceUnits);
      uint16_t s = 0;
      ClixRecord r{};
      if (!titles.next(s) || !stage.record(s, r)) return false;
      SortEntry entry{};
      if (r.authorKeyLen == 0) {
        // 0xFF outranks every folded byte, so unknown authors land at the end.
        memset(entry.key, 0xFF, sizeof(entry.key));
      } else {
        memcpy(entry.key, r.authorKey, std::min<size_t>(r.authorKeyLen, sizeof(entry.key)));
      }
      entry.ordinal = t;
      entry.source = s;
      if (!sorter.add(entry)) return false;
    }
    if (!sorter.finish(&StreamWriter::writeEntry, &authors) || !authors.close()) return false;
  }

  auto spellings = makeUniqueNoThrow<SpellingSlot[]>(MAX_AUTHOR_SPELLINGS);
  if (!spellings) {
    LOG_LIBIDX_ERR("author spelling scratch alloc failed; spelling harmonisation skipped");
    stats.ranksDegraded = true;
  }
  ExternalSorter canon;
  HalFile authorsFile;
  if (!canon.begin(sortConfig(), n) || !Storage.openFileForRead("LIBIDX", AUTHORS_PATH, authorsFile)) return false;
  bool ok = true;
  {
    serialization::BufferedFileReader authors(authorsFile, SCRATCH_IO_BUFFER_SIZE);
    const auto next = [&authors](SortEntry& out) { return authors.read(&out, sizeof(out)) == sizeof(out); };
    std::string spelling;
    spelling.reserve(STAGE_AUTHOR_BYTES);
    uint32_t runStart = 0;
    while (ok && runStart < n) {
      SortEntry first{};
      if (!authors.seek(runStart * sizeof(SortEntry)) || !next(first)) {
        ok = false;
        break;
      }
      uint32_t runEnd = runStart + 1;
      for (SortEntry entry{}; runEnd < n; runEnd++) {
        serviceBuilder(serviceUnits);
        if (!next(entry)) {
          ok = false;
          break;
        }
        if (memcmp(entry.key, first.key, sizeof(first.key)) != 0) break;
      }
      // A run of one has nothing to reconcile, and the unknown-author run (key
      // all 0xFF) must not be collapsed onto one arbitrary empty string.
      bool vote = ok && spellings && runEnd - runStart > 1 && static_cast<uint8_t>(first.key[0]) != 0xFF;
      uint16_t best = first.source;
      if (vote) {
        // Bounded by DISTINCT spellings rather than by run length: one person
        // has two or three spellings on a real card, however many books they
        // wrote. Beyond sixteen the vote decides among the first sixteen.
        uint8_t spellingCount = 0;
        std::string identity;
        ok = authors.seek(runStart * sizeof(SortEntry));
        for (uint32_t a = runStart; ok && a < runEnd; a++) {
          serviceBuilder(serviceUnits);
          SortEntry entry{};
          ok = next(entry) && stage.author(entry.source, spelling);
          if (!ok) break;
          // A fingerprint is only a candidate group. Verify every complete
          // normalized source name, including when the spelling table is full.
          const std::string candidate = spelling.size() < STAGE_AUTHOR_BYTES - 3 ? authorKey(spelling) : std::string();
          if (candidate.empty() || (a != runStart && candidate != identity)) {
            // A collision or incomplete identity: retain each source spelling.
            vote = false;
            break;
          }
          if (a == runStart) identity = candidate;
          bool merged = false;
          for (uint8_t i = 0; i < spellingCount; i++) {
            SpellingSlot& slot = spellings[i];
            if (slot.len == spelling.size() && memcmp(slot.text, spelling.data(), spelling.size()) == 0) {
              slot.count++;
              merged = true;
              break;
            }
            // "Nguyễn Du" and "Nguyễn Dữ": one key, two people.
            if (authorAccentsDiffer(std::string_view(slot.text, slot.len), spelling)) vote = false;
          }
          if (!vote) break;
          if (!merged && spellingCount < MAX_AUTHOR_SPELLINGS) {
            SpellingSlot& slot = spellings[spellingCount++];
            memcpy(slot.text, spelling.data(), spelling.size());
            slot.source = entry.source;
            slot.count = 1;
            slot.len = static_cast<uint8_t>(spelling.size());
          }
        }
        int bestScore = -1;
        size_t bestLen = 0;
        const char* bestText = nullptr;
        for (uint8_t i = 0; ok && vote && i < spellingCount; i++) {
          const SpellingSlot& slot = spellings[i];
          const bool better = slot.count > bestScore || (slot.count == bestScore && slot.len < bestLen) ||
                              (slot.count == bestScore && slot.len == bestLen &&
                               (bestText == nullptr || memcmp(slot.text, bestText, slot.len) < 0));
          if (better) {
            bestScore = slot.count;
            bestLen = slot.len;
            bestText = slot.text;
            best = slot.source;
          }
        }
      }
      ok = ok && authors.seek(runStart * sizeof(SortEntry));
      for (uint32_t a = runStart; ok && a < runEnd; a++) {
        serviceBuilder(serviceUnits);
        SortEntry entry{};
        if (!next(entry)) {
          ok = false;
          break;
        }
        SortEntry mapping{};
        putBigEndian(mapping.key, entry.ordinal, sizeof(entry.ordinal));
        mapping.ordinal = entry.ordinal;
        mapping.source = vote ? best : entry.source;
        ok = canon.add(mapping);
      }
      runStart = runEnd;
    }
  }
  authorsFile.close();
  if (!ok) {
    LOG_LIBIDX_ERR("author spelling pass failed");
    return false;
  }
  StreamWriter canonOut;
  return canonOut.open(CANON_PATH) && canon.finish(&StreamWriter::writeSource, &canonOut) && canonOut.close();
}

bool emitIndex(const char* folderStagePath, WalkState& st, BuildStats& stats) {
  const uint16_t n = st.books;
  uint32_t serviceUnits = 0;

  ClixHeader header{};
  memcpy(header.magic, CLIX_MAGIC, sizeof(CLIX_MAGIC));
  header.formatVersion = CLIX_FORMAT_VERSION;
  header.foldVersion = CLIX_FOLD_VERSION;
  header.bookCount = n;
  header.folderCount = st.folderId;
  header.nextFirstSeen = st.nextFirstSeen > FIRST_SEEN_LAST ? FIRST_SEEN_LAST : st.nextFirstSeen;
  header.metadataEnabled = st.readMetadata;
  // Placeholder only. Degradations are known after the sorts have run.
  header.flags = 0;
  // The blob is the LAST section, so its size affects only selfSize — every
  // section offset is already fixed by the counts. Lay out with a placeholder
  // and correct selfSize once the blob has actually been written, since the
  // author spelling each record ends up carrying is not known until the
  // one-spelling-per-person pass has run.
  layoutSections(header, st.folderBytes, 0);

  StageReader stage;
  if (!stage.open()) return false;

  // The spelling vote runs before the output opens: the records need each
  // canonical author's length for their blob offsets.
  if (!writeCanonicalAuthors(stage, n, stats, serviceUnits)) return false;

  HalFile out;
  if (!Storage.openFileForWrite("LIBIDX", NEW_PATH, out)) return false;
  serialization::BufferedFileWriter outBuffer(out, LIBRARY_IO_BUFFER_SIZE);

  // Returns false rather than spinning. A full card makes write() return 0, and
  // a naive loop never advances past it — the device would simply hang mid-rebuild
  // with no message, which is worse than any error.
  bool ioFailed = false;
  // Every final-index write goes through here. A short write on a full card
  // leaves a file that still passes the header check when the header describes
  // what was intended rather than what landed.
  const auto put = [&outBuffer, &ioFailed](const void* data, const size_t len) {
    if (buildCancelled()) ioFailed = true;
    if (ioFailed) return;
    outBuffer.write(data, len);
  };
  const auto padTo = [&outBuffer, &ioFailed, &serviceUnits](const uint32_t target) {
    if (ioFailed) return;
    static const uint8_t zeros[64] = {0};
    while (outBuffer.position() < target) {
      serviceBuilder(serviceUnits);
      const uint32_t gap = target - static_cast<uint32_t>(outBuffer.position());
      const size_t want = std::min<uint32_t>(gap, sizeof(zeros));
      outBuffer.write(zeros, want);
    }
  };
  const auto fail = [&outBuffer, &out]([[maybe_unused]] const char* phase) {
    LOG_LIBIDX_ERR("emit failed while %s", phase);
    outBuffer.flush();
    out.close();
    Storage.remove(NEW_PATH);
    return false;
  };

  // Header placeholder; rewritten below once the sorts have run.
  put(&header, sizeof(header));
  padTo(header.folderStart);

  {
    HalFile folders;
    if (Storage.openFileForRead("LIBIDX", folderStagePath, folders)) {
      uint8_t buf[256];
      uint32_t copied = 0;
      // read() returns int: a -1 error must fail the emit, not wrap into a
      // huge unsigned length.
      int got = 0;
      while ((got = folders.read(buf, sizeof(buf))) > 0) {
        serviceBuilder(serviceUnits);
        put(buf, static_cast<size_t>(got));
        copied += static_cast<uint32_t>(got);
      }
      if (got < 0) ioFailed = true;
      folders.close();
      if (copied != st.folderBytes) {
        LOG_LIBIDX_ERR("folder stage truncated: read %u of %u bytes", static_cast<unsigned>(copied),
                static_cast<unsigned>(st.folderBytes));
        ioFailed = true;
      }
    } else {
      // Ignoring this would publish an all-zero folder section: selfSize still
      // matches, so the index validates, and readPath() then fails for every
      // book with nothing left to trigger a self-repair.
      LOG_LIBIDX_ERR("folder stage unreadable: %s", folderStagePath);
      ioFailed = true;
    }
  }
  padTo(header.recordStart);
  if (ioFailed) return fail("copying the folder stage");

  // One pair of staging buffers on the heap, reused by the record and name
  // passes, rather than 2 KB of locals on a 4 KB task stack. On the heap the
  // allocation is checked; on the stack an overflow is a silent corruption.
  auto staged = makeUniqueNoThrow<StagedEntry[]>(2);
  if (!staged) return fail("allocating staging buffers");
  StagedEntry& entry = staged[0];
  StagedEntry& canonical = staged[1];

  // Records, in title order. Name offsets follow the same order as the blob.
  {
    OrderReader titles;
    OrderReader canon;
    if (!titles.open(ORDER_PATH) || !canon.open(CANON_PATH)) return fail("opening the title order");
    uint32_t nameCursor = 0;
    for (uint16_t t = 0; t < n && !ioFailed; t++) {
      serviceBuilder(serviceUnits);
      uint16_t s = 0;
      uint16_t sc = 0;
      uint8_t canonicalAuthorLen = 0;
      if (!titles.next(s) || !canon.next(sc) || !stage.entry(s, entry) ||
          !stage.read(stageOffset(sc) + offsetof(StagedEntry, authorLen), &canonicalAuthorLen,
                      sizeof(canonicalAuthorLen))) {
        ioFailed = true;
        break;
      }
      entry.record.nameOff = nameCursor;
      nameCursor += blobBytesFor(entry, canonicalAuthorLen);
      put(&entry.record, sizeof(ClixRecord));
    }
  }
  padTo(header.permStart);
  if (ioFailed) return fail("writing records");

  // One permutation: a sorted entry per title position, keyed by makeKey, its
  // ordinals written straight into the index as the merge produces them.
  KeyLoader loader;
  loader.stage = &stage;
  loader.text.reserve(STAGE_NAME_BYTES);
  loader.key.reserve(STAGE_METADATA_BYTES * 2);
  IndexSink sink{&outBuffer, &ioFailed};
  const auto permutation = [&](const SortConfig& config, const bool needCanonical, auto&& makeKey) {
    ExternalSorter sorter;
    OrderReader titles;
    OrderReader canon;
    if (!sorter.begin(config, n) || !titles.open(ORDER_PATH) || (needCanonical && !canon.open(CANON_PATH)))
      return false;
    for (uint16_t t = 0; t < n; t++) {
      serviceBuilder(serviceUnits);
      uint16_t s = 0;
      uint16_t sc = 0;
      SortEntry key{};
      if (!titles.next(s) || (needCanonical && !canon.next(sc)) || !makeKey(t, s, sc, key)) return false;
      key.ordinal = t;
      if (!sorter.add(key)) return false;
    }
    titles.close();
    canon.close();
    return sorter.finish(&IndexSink::putOrdinal, &sink) && !ioFailed;
  };

  // --- surname order ---------------------------------------------------------
  //
  // The vote had to run in authorKey order, because that is what puts one
  // author's books in a single run. But authorKey sorts a name's WORDS — the
  // property that lets "Victor Hugo" and "Hugo Victor" be recognised as one
  // person — so ordering by it files Herman Melville under B.
  //
  // Now that every book carries its canonical display name, the shelf is ordered
  // by surname, as a library would. Keying off the canonical name rather than the
  // raw one is what keeps a group whole: all of a group's books resolve to the
  // same string, so they cannot split across two places.
  if (!permutation(sortConfig(STAGE_AUTHOR_BYTES, &loadSurnameSegment, &loader), true,
                   [&](uint16_t, uint16_t, const uint16_t sc, SortEntry& key) {
                     key.source = sc;
                     size_t valueBytes = 0;
                     return loadSurnameSegment(&loader, sc, 0, key.key, valueBytes);
                   }))
    return fail("sorting by surname");
  // Both author orders use the canonical display name.
  if (!permutation(sortConfig(STAGE_AUTHOR_BYTES, &loadFirstNameSegment, &loader), true,
                   [&](uint16_t, uint16_t, const uint16_t sc, SortEntry& key) {
                     key.source = sc;
                     size_t valueBytes = 0;
                     return loadFirstNameSegment(&loader, sc, 0, key.key, valueBytes);
                   }))
    return fail("sorting by first name");

  // --- arrival order -------------------------------------------------------
  //
  // Primary key is the file's creation time. firstSeen breaks ties and orders
  // books without a timestamp. It comes from the PREVIOUS index, so it is no longer a
  // dense sequence in walk order — a rebuild reuses each book's original number
  // and only hands out new ones for books it has never seen. The arrival order
  // has to be SORTED rather than assumed, or "Recent" silently degrades into
  // "the order the card enumerates in" — exactly the bug reconciliation exists
  // to prevent. Title position completes the key, so it never needs refining.
  if (!permutation(sortConfig(), false, [&](const uint16_t t, const uint16_t s, uint16_t, SortEntry& key) {
        uint32_t creationTime = 0;
        uint16_t firstSeen = 0;
        if (!stage.read(stageOffset(s) + offsetof(StagedEntry, creationTime), &creationTime, sizeof(creationTime)) ||
            !stage.read(stageOffset(s) + offsetof(StagedEntry, record) + offsetof(ClixRecord, firstSeen), &firstSeen,
                        sizeof(firstSeen)))
          return false;
        putBigEndian(key.key, creationTime, sizeof(creationTime));
        putBigEndian(key.key + 4, firstSeen, sizeof(firstSeen));
        putBigEndian(key.key + 6, t, sizeof(t));
        key.source = s;
        return true;
      }))
    return fail("sorting by arrival");

  // Metadata orders. Only the 12-byte key prefix stays resident; full strings
  // come from staging only when prefixes tie.
  const auto metadataOrder = [&](const size_t lengthOffset, const size_t textOffset, const bool seriesOrder) {
    loader.lengthOffset = lengthOffset;
    loader.textOffset = textOffset;
    loader.seriesOrder = seriesOrder;
    return permutation(sortConfig(STAGE_METADATA_BYTES * 4u + (seriesOrder ? 5u : 0u), &loadMetadataSegment, &loader),
                       false, [&](uint16_t, const uint16_t s, uint16_t, SortEntry& key) {
                         key.source = s;
                         size_t valueBytes = 0;
                         return loadMetadataSegment(&loader, s, 0, key.key, valueBytes);
                       });
  };
  if (!metadataOrder(offsetof(StagedEntry, seriesLen), offsetof(StagedEntry, series), true))
    return fail("sorting by series");
  if (!metadataOrder(offsetof(StagedEntry, genreLen), offsetof(StagedEntry, genre), false))
    return fail("sorting by genre");

  // One timestamp per title-ordered record; no change to the 128-byte record.
  {
    OrderReader titles;
    if (!titles.open(ORDER_PATH)) return fail("opening the title order");
    for (uint16_t t = 0; t < n && !ioFailed; t++) {
      serviceBuilder(serviceUnits);
      uint16_t s = 0;
      uint32_t creationTime = 0;
      if (!titles.next(s) ||
          !stage.read(stageOffset(s) + offsetof(StagedEntry, creationTime), &creationTime, sizeof(creationTime))) {
        ioFailed = true;
        break;
      }
      put(&creationTime, sizeof(creationTime));
    }
  }
  padTo(header.nameStart);
  if (ioFailed) return fail("writing creation times");

  // The blob holds the path hash, basename, chosen author spelling, title, and
  // source author spelling used by later rebuilds. Keeping them adjacent means
  // no second offset has to live in the record.
  uint32_t blobWritten = 0;
  {
    OrderReader titles;
    OrderReader canon;
    if (!titles.open(ORDER_PATH) || !canon.open(CANON_PATH)) return fail("opening the title order");
    for (uint16_t t = 0; t < n && !ioFailed; t++) {
      serviceBuilder(serviceUnits);
      uint16_t s = 0;
      uint16_t sc = 0;
      if (!titles.next(s) || !canon.next(sc) || !stage.entry(s, entry) || !stage.entry(sc, canonical)) {
        ioFailed = true;
        break;
      }
      put(&entry.pathHash, sizeof(entry.pathHash));
      put(entry.name, entry.record.nameLen);
      put(&canonical.authorLen, 1);
      if (canonical.authorLen > 0) put(canonical.author, canonical.authorLen);
      put(&entry.titleLen, 1);
      if (entry.titleLen > 0) put(entry.title, entry.titleLen);
      put(&entry.authorLen, 1);
      if (entry.authorLen > 0) put(entry.author, entry.authorLen);
      put(&entry.seriesLen, 1);
      if (entry.seriesLen > 0) put(entry.series, entry.seriesLen);
      put(&entry.genreLen, 1);
      if (entry.genreLen > 0) put(entry.genre, entry.genreLen);
      put(&entry.seriesPosition, sizeof(entry.seriesPosition));
      blobWritten += blobBytesFor(entry, canonical.authorLen);
    }
  }
  if (ioFailed || stage.isFailed()) return fail("writing names");
  header.nameLen = blobWritten;
  header.selfSize = header.nameStart + blobWritten;

  // Captured HERE, at the end of the data, and not after the header rewrite
  // below: that rewrite seeks back to 0, so asking afterwards reports 64 — the
  // header's own length — and every rebuild looks truncated.
  const uint32_t written = static_cast<uint32_t>(outBuffer.position());
  if (!outBuffer.flush()) ioFailed = true;

  // Arrival order no longer has a fallback to degrade into; the flag stays
  // defined so older indexes still validate.
  stats.arrivalDegraded = false;
  header.flags =
      (stats.ranksDegraded ? CLIX_FLAG_RANKS_DEGRADED : 0) | (stats.dedupDegraded ? CLIX_FLAG_DEDUP_DEGRADED : 0);

  if (!out.seekSet(0)) {
    ioFailed = true;
  } else if (out.write(reinterpret_cast<const uint8_t*>(&header), sizeof(header)) != sizeof(header))
    ioFailed = true;
  // The file is only as long as it claims if every write landed. A full card
  // fails them silently, and the result passes the header check while carrying
  // zeros — an index that looks valid and is not.
  const bool sizeMatches = written == header.selfSize;
  const bool closed = out.close();

  if (ioFailed || !sizeMatches || !closed) {
    LOG_LIBIDX_ERR("emit incomplete (I/O %s, close %s, size %u vs %u) — keeping the old index",
            ioFailed ? "failed" : "ok", closed ? "ok" : "failed", static_cast<unsigned>(written),
            static_cast<unsigned>(header.selfSize));
    // Leave the previous index alone. A shelf that is a rebuild out of date is
    // worth incomparably more than none at all, and a full card is exactly when
    // the reader can least afford to lose it.
    if (closed) Storage.remove(NEW_PATH);
    return false;
  }

  // Rename last. The previous index moves to a recoverable backup until the new
  // file owns the live path; a failed rename rolls it back instead of deleting
  // the only usable shelf.
  const BuildCallbacks* callbacks = buildControl.callbacks;
  if (callbacks && callbacks->install) return callbacks->install(callbacks->context);
  return installNewIndex();
}

// Write the previous index's books, sorted by complete-path hash, so the walk
// can recognise the same books without holding them in RAM.
bool buildPriorByPath(LibraryIndexFile& previous, PriorTable& table) {
  const uint16_t count = previous.bookCount();
  uint32_t serviceUnits = 0;
  ExternalSorter sorter;
  if (!table.beginWrite(PRIOR_PATH, count) || !sorter.begin(sortConfig(), count)) return false;
  for (uint16_t i = 0; i < count; i++) {
    serviceBuilder(serviceUnits);
    if (buildCancelled()) return false;
    ClixRecord r{};
    uint64_t pathHash = 0;
    const bool recordRead = previous.readRecord(i, r);
    if (!recordRead || !previous.readPathHash(r, pathHash)) {
      if (buildCancelled()) return false;
      char text[112];
      LOG_LIBIDX_ERR("prior index read failed at record %u, %s: %s", static_cast<unsigned>(i),
                     recordRead ? "path hash" : "record", readFaultText(previous, text, sizeof(text)));
      return false;
    }
    SortEntry entry{};
    putBigEndian(entry.key, pathHash, sizeof(pathHash));
    entry.ordinal = i;
    if (!sorter.add(entry)) return false;
  }
  return sorter.finish(&PriorTable::onSorted, &table) && table.endWrite();
}

// --- second pass: renames, then genuinely new books ----------------------
//
// A book that matched no previous path is either renamed or new. Match it
// against the leftover previous entries by SIZE alone: across a real library,
// two different books sharing a byte-exact size is implausible, and being wrong
// only costs one book its place in "Recently added" and one re-read. A content
// hash would settle it properly but would read ~12 KB per book on every single
// verification, to decide a case that arises when someone renames a file.
//
// Leftovers are sorted by (size, previous ordinal) and staged books are visited
// in walk order, so each takes the lowest-numbered unclaimed previous book of
// its size. The resolved firstSeen is patched into the staged record in place;
// only unresolved books are touched.
bool resolveUnmatchedBooks(WalkState& st, LibraryIndexFile& previous, PriorTable& byPath, BuildStats& stats) {
  uint32_t serviceUnits = 0;
  PriorTable bySize;
  const uint16_t leftovers = byPath.size() - byPath.claimedCount();
  if (leftovers > 0) {
    ExternalSorter sorter;
    if (!bySize.beginWrite(RENAME_PATH, leftovers) || !sorter.begin(sortConfig(), leftovers)) return false;
    for (uint32_t position = 0; position < byPath.size(); position++) {
      serviceBuilder(serviceUnits);
      if (byPath.claimed(position)) continue;
      SortEntry entry{};
      ClixRecord r{};
      if (!byPath.entryAt(position, entry) || !previous.readRecord(entry.ordinal, r)) return false;
      SortEntry bySizeEntry{};
      putBigEndian(bySizeEntry.key, r.fileSize, sizeof(r.fileSize));
      bySizeEntry.ordinal = entry.ordinal;
      if (!sorter.add(bySizeEntry)) return false;
    }
    if (!sorter.finish(&PriorTable::onSorted, &bySize) || !bySize.endWrite()) return false;
  }

  // A stage that cannot be patched fails the BUILD, it does not degrade. The
  // fallback would be a wrong firstSeen read back as prior truth by the next
  // rebuild, which would then propagate it forever. The previous index survives.
  HalFile stage = Storage.open(STAGE_PATH, O_RDWR);
  if (!stage) {
    LOG_LIBIDX_ERR("firstSeen reconciliation: cannot reopen the stage");
    return false;
  }
  bool ok = true;
  uint16_t renamed = 0;
  for (uint16_t i = 0; ok && i < st.books; i++) {
    serviceBuilder(serviceUnits);
    const uint64_t recordAt = stageOffset(i) + offsetof(StagedEntry, record);
    ClixRecord r{};
    if (buildCancelled() || !stage.seekSet(recordAt) ||
        stage.read(reinterpret_cast<uint8_t*>(&r), sizeof(r)) != static_cast<int>(sizeof(r))) {
      LOG_LIBIDX_ERR("firstSeen reconciliation: short read at record %u", static_cast<unsigned>(i));
      ok = false;
      break;
    }
    if (r.firstSeen != FIRST_SEEN_UNRESOLVED) continue;
    uint16_t firstSeen = 0;
    char key[SORT_SEGMENT_BYTES] = {};
    putBigEndian(key, r.fileSize, sizeof(r.fileSize));
    uint32_t position = 0;
    uint16_t ordinal = 0;
    ClixRecord prior{};
    if (leftovers > 0 && bySize.find(key, position, ordinal) && previous.readRecord(ordinal, prior)) {
      bySize.claim(position);
      firstSeen = prior.firstSeen;
      renamed++;
    } else if (bySize.failed() || previous.ioFailed()) {
      ok = false;
      break;
    } else {
      firstSeen = takeFirstSeen(st.nextFirstSeen);
      stats.added++;
    }
    const uint64_t firstSeenAt = recordAt + offsetof(ClixRecord, firstSeen);
    if (!stage.seekSet(firstSeenAt) || stage.write(&firstSeen, sizeof(firstSeen)) != sizeof(firstSeen)) {
      LOG_LIBIDX_ERR("firstSeen reconciliation: patch failed at record %u", static_cast<unsigned>(i));
      ok = false;
    }
  }
  if (!stage.close() || !ok) {
    LOG_LIBIDX_ERR("firstSeen reconciliation failed");
    return false;
  }
  stats.renamed = renamed;
  stats.removed = byPath.size() - byPath.claimedCount() - renamed;
  return true;
}

// --- title order -----------------------------------------------------------
//
// The staged fold prefixes are sorted with their walk ordinals; equal 12-byte
// prefixes are refined from the staged fold. The result is ORDER_PATH, the
// stage index of each book in title order, which every later pass streams.
bool writeTitleOrder(const uint16_t n) {
  StageReader stage;
  KeyLoader loader;
  loader.stage = &stage;
  ExternalSorter sorter;
  if (!stage.open() || !sorter.begin(sortConfig(CLIX_FOLD_BYTES, &loadTitleSegment, &loader), n)) return false;
  uint32_t serviceUnits = 0;
  for (uint16_t s = 0; s < n; s++) {
    serviceBuilder(serviceUnits);
    ClixRecord r{};
    if (!stage.record(s, r)) return false;
    SortEntry entry{};
    memcpy(entry.key, r.fold, std::min<size_t>(r.foldLen, sizeof(entry.key)));
    entry.ordinal = s;
    entry.source = s;
    if (!sorter.add(entry)) return false;
  }
  StreamWriter order;
  return order.open(ORDER_PATH) && sorter.finish(&StreamWriter::writeSource, &order) && order.close();
}

// --- resuming a stopped scan -------------------------------------------------
//
// xteink-pokemon: the X3 / X4 cancel a scan when a book opens (it needs the RAM), and every reader stops one for sleep
// or USB Drive. The stage (and the folder stage) are kept on the card with this file beside them, so the next scan
// goes on where this one stood instead of walking 10,000 books again: in the walk (the folder levels it stood in, the
// duplicate keys of those folders, which previous books were matched) or, once the walk and the firstSeen patching
// are done, at the sorting. Anything that may have changed the card in between drops it (resumeStale).

constexpr char RESUME_PATH[] = "/.crosspoint/library.resume";
// Present while the installed index lists only the books a scan had found so far (publishPartialIndex). A scan cut
// short without a resume file (a reset, a crash, the battery) must not take that index as the card's previous one:
// it would show only those books until the whole card is walked, and a boot would keep it.
constexpr char PARTIAL_MARK_PATH[] = "/.crosspoint/library.partial";
constexpr char RESUME_MAGIC[4] = {'L', 'R', 'S', '1'};
constexpr uint8_t RESUME_WALK = 1;    // stopped in the walk (or after it, before the firstSeen patching)
constexpr uint8_t RESUME_STAGED = 2;  // the stage is final: only the sorting and the index are left

struct ResumeHeader {
  char magic[4];
  uint16_t headerBytes;  // sizeof(ResumeHeader): a build with another layout starts over
  uint8_t kind;
  uint8_t readMetadata;
  uint8_t walkDone;
  uint8_t previousOpen;
  uint8_t depth;  // the deepest frame (frames 0..depth follow)
  uint8_t dedupDegraded;
  uint8_t creationTimesUnchanged;
  uint8_t foldVersion;  // the staged records carry keys of this fold (0 in files from before it was kept)
  uint8_t pad[2];
  uint16_t priorBookCount;
  uint16_t priorNextFirstSeen;
  uint32_t priorFileSize;
  uint32_t stageBytes;
  uint32_t folderBytes;
  uint32_t stagePackedBytes;
  uint16_t books;
  uint16_t folderId;
  uint16_t nextFirstSeen;
  uint16_t duplicatesDropped;
  uint16_t unreadableSkipped;
  uint16_t enriched;
  uint16_t reused;
  uint16_t unresolved;
  uint16_t dedupCount;
  uint16_t rootLen;
  uint32_t claimBytes;
  // An index of the books found so far that this scan installed (the previous index is "none" to it).
  uint8_t partialOpen;
  uint8_t partialPad;
  uint16_t partialBookCount;
  uint16_t partialNextFirstSeen;
  uint16_t partialPad2;
  uint32_t partialFileSize;
  BuildStats stats;
};

// Set by invalidateLibraryIndex() for anything but the scan's own bookkeeping; read and cleared when a build starts.
std::atomic<bool> resumeStale{false};

bool keepsStoppedScan(const char* reason) {
  if (!reason) return false;
  for (const char* prefix : {"build_", "boot", "edit_", "metadata_", "names_first_done", "library_recent_sort",
                             "library_meta_mismatch"}) {
    if (strncmp(reason, prefix, strlen(prefix)) == 0) return true;
  }
  return false;
}

uint32_t fileSizeOf(const char* path) {
  HalFile f = Storage.open(path);
  if (!f) return UINT32_MAX;
  const uint32_t size = static_cast<uint32_t>(f.fileSize());
  f.close();
  return size;
}

void dropResumeFile() {
  if (Storage.exists(RESUME_PATH)) Storage.remove(RESUME_PATH);
}

// The previous index a stopped scan was matched against; another one there means starting over.
struct PriorIdentity {
  bool open = false;
  uint16_t bookCount = 0;
  uint16_t nextFirstSeen = 0;
  uint32_t fileSize = 0;
};

// Writes the resume file for a stopped build; false leaves none (the next scan starts over).
bool saveResumeFile(const uint8_t kind, const bool walkDone, const char* rootPath, const WalkState& st,
                    const PriorIdentity& previous, const PriorIdentity& partial, const PriorTable* prior,
                    const BuildStats& stats, const char* folderStagePath) {
  if (resumeStale.load(std::memory_order_relaxed)) return false;  // the card changed during this scan
  ResumeHeader h{};
  memcpy(h.magic, RESUME_MAGIC, sizeof(h.magic));
  h.headerBytes = sizeof(ResumeHeader);
  h.foldVersion = CLIX_FOLD_VERSION;
  h.kind = kind;
  h.readMetadata = st.readMetadata ? 1 : 0;
  h.walkDone = walkDone ? 1 : 0;
  h.previousOpen = previous.open ? 1 : 0;
  h.depth = kind == RESUME_WALK && !walkDone ? st.stopDepth : 0;
  h.dedupDegraded = st.dedupDegraded ? 1 : 0;
  h.creationTimesUnchanged = st.creationTimesUnchanged ? 1 : 0;
  h.priorBookCount = previous.bookCount;
  h.priorNextFirstSeen = previous.nextFirstSeen;
  h.priorFileSize = previous.fileSize;
  h.stageBytes = static_cast<uint32_t>(st.books) * STAGE_STRIDE;
  h.folderBytes = st.folderBytes;
  h.stagePackedBytes = st.stagePackedBytes;
  h.books = st.books;
  h.folderId = st.folderId;
  h.nextFirstSeen = st.nextFirstSeen;
  h.duplicatesDropped = st.duplicatesDropped;
  h.unreadableSkipped = st.unreadableSkipped;
  h.enriched = st.enriched;
  h.reused = st.reused;
  h.unresolved = st.unresolved;
  const bool walkFrames = kind == RESUME_WALK && !walkDone;
  h.dedupCount = walkFrames && st.dedupKeys ? st.stopDedupCount : 0;
  h.rootLen = static_cast<uint16_t>(strlen(rootPath));
  h.claimBytes = kind == RESUME_WALK && prior ? prior->claimBytes() : 0;
  h.partialOpen = partial.open ? 1 : 0;
  h.partialBookCount = partial.bookCount;
  h.partialNextFirstSeen = partial.nextFirstSeen;
  h.partialFileSize = partial.fileSize;
  h.stats = stats;
  h.stats.failure = BuildFailure::None;

  if (fileSizeOf(STAGE_PATH) != h.stageBytes || fileSizeOf(folderStagePath) != h.folderBytes) return false;
  HalFile f;
  if (!Storage.openFileForWrite("LIBIDX", RESUME_PATH, f)) return false;
  bool ok = f.write(&h, sizeof(h)) == sizeof(h) && f.write(rootPath, h.rootLen) == h.rootLen;
  for (uint8_t d = 0; ok && walkFrames && d <= h.depth; d++) {
    const uint16_t len = static_cast<uint16_t>(st.framePaths[d].size());
    ok = f.write(&st.frames[d], sizeof(WalkFrame)) == sizeof(WalkFrame) && f.write(&len, sizeof(len)) == sizeof(len) &&
         f.write(st.framePaths[d].data(), len) == len;
  }
  const size_t dedupBytes = static_cast<size_t>(h.dedupCount) * sizeof(uint64_t);
  if (ok && dedupBytes > 0) ok = f.write(st.dedupKeys, dedupBytes) == dedupBytes;
  if (ok && h.claimBytes > 0) ok = f.write(prior->claimBits(), h.claimBytes) == h.claimBytes;
  ok = f.close() && ok;
  if (!ok) {
    Storage.remove(RESUME_PATH);
    return false;
  }
  LOG_INF("LIBIDX", "scan stopped at %u books (%s): kept to go on from there", static_cast<unsigned>(st.books),
          kind == RESUME_STAGED ? "sorting" : walkDone ? "walk done" : "walk");
  return true;
}

// What loadResumeFile() read; the walk frames, the duplicate keys and the claims go straight into the build's state.
struct ResumePoint {
  ResumeHeader h{};
};
static_assert(sizeof(ResumeHeader) <= 128, "the resume header sits on the scan task's stack");

// Reads and checks the resume file against this build. The claims are read only when `prior` is given.
bool loadResumeFile(ResumePoint& point, const char* rootPath, const bool readMetadata, const PriorIdentity& previous,
                    const char* folderStagePath, WalkState& st, PriorTable* prior) {
  HalFile f;
  if (!Storage.exists(RESUME_PATH) || !Storage.openFileForRead("LIBIDX", RESUME_PATH, f)) return false;
  ResumeHeader& h = point.h;
  bool ok = f.read(reinterpret_cast<uint8_t*>(&h), sizeof(h)) == static_cast<int>(sizeof(h)) &&
            memcmp(h.magic, RESUME_MAGIC, sizeof(h.magic)) == 0 && h.headerBytes == sizeof(ResumeHeader) &&
            h.foldVersion == CLIX_FOLD_VERSION &&
            (h.kind == RESUME_WALK || h.kind == RESUME_STAGED) && h.readMetadata == (readMetadata ? 1 : 0) &&
            h.previousOpen == (previous.open ? 1 : 0) && h.depth <= LIBRARY_MAX_DEPTH &&
            h.rootLen == strlen(rootPath) && h.priorBookCount == previous.bookCount &&
            h.priorNextFirstSeen == previous.nextFirstSeen && h.priorFileSize == previous.fileSize;
  if (ok && h.rootLen > 0) {
    std::string root(h.rootLen, '\0');
    ok = f.read(reinterpret_cast<uint8_t*>(&root[0]), h.rootLen) == h.rootLen && root == rootPath;
  }
  ok = ok && h.stageBytes == static_cast<uint32_t>(h.books) * STAGE_STRIDE && fileSizeOf(STAGE_PATH) == h.stageBytes &&
       fileSizeOf(folderStagePath) == h.folderBytes;
  const bool walkFrames = h.kind == RESUME_WALK && !h.walkDone;
  for (uint8_t d = 0; ok && walkFrames && d <= h.depth; d++) {
    uint16_t len = 0;
    ok = f.read(reinterpret_cast<uint8_t*>(&st.frames[d]), sizeof(WalkFrame)) == static_cast<int>(sizeof(WalkFrame)) &&
         f.read(reinterpret_cast<uint8_t*>(&len), sizeof(len)) == static_cast<int>(sizeof(len)) && len < 1024;
    if (ok) {
      st.framePaths[d].assign(len, '\0');
      ok = len == 0 || f.read(reinterpret_cast<uint8_t*>(&st.framePaths[d][0]), len) == len;
    }
  }
  if (ok && h.dedupCount > 0) {
    if (h.dedupCount > LIBRARY_MAX_DEDUP_KEYS) {
      ok = false;
    } else if (st.dedupKeys) {
      const int bytes = static_cast<int>(h.dedupCount * sizeof(uint64_t));
      ok = f.read(reinterpret_cast<uint8_t*>(st.dedupKeys), bytes) == bytes;
    } else {
      ok = f.seekCur(static_cast<int64_t>(h.dedupCount) * sizeof(uint64_t));
    }
  }
  if (ok && prior && h.kind == RESUME_WALK) {
    ok = h.claimBytes == prior->claimBytes();
    if (ok && h.claimBytes > 0) {
      auto bits = makeUniqueNoThrow<uint8_t[]>(h.claimBytes);
      ok = bits && f.read(bits.get(), h.claimBytes) == static_cast<int>(h.claimBytes);
      if (ok) prior->restoreClaims(bits.get());
    }
  }
  f.close();
  if (!ok) return false;

  st.folderBytes = h.folderBytes;
  st.stagePackedBytes = h.stagePackedBytes;
  st.books = h.books;
  st.folderId = h.folderId;
  st.nextFirstSeen = h.nextFirstSeen;
  st.duplicatesDropped = h.duplicatesDropped;
  st.unreadableSkipped = h.unreadableSkipped;
  st.enriched = h.enriched;
  st.reused = h.reused;
  st.unresolved = h.unresolved;
  st.dedupDegraded = st.dedupDegraded || h.dedupDegraded != 0;
  st.creationTimesUnchanged = h.creationTimesUnchanged != 0;
  st.activeDedupCount = st.dedupKeys ? h.dedupCount : 0;
  st.resuming = walkFrames;
  st.resumeDepth = h.depth;
  return true;
}

// xteink-pokemon: the index of the books staged so far, installed while the walk goes on (BuildCallbacks::
// partialIndexes; only without a previous index, so no firstSeen is left to reconcile). Its failures are not the
// build's: the walk goes on, the first error stays the build's own.
void publishPartialIndex(WalkState& st, const char* folderStagePath, BuildStats& stats, PriorIdentity& partial) {
  [[maybe_unused]] const uint32_t t0 = millis();
  char errorBefore[sizeof(lastBuildErrorText)];
  memcpy(errorBefore, lastBuildErrorText, sizeof(errorBefore));
  BuildStats own{};
  bool ok = false;
  {
    uint32_t mirrorUnits = 0;
    loadStageMirror(st.books, st.stagePackedBytes, mirrorUnits);
    struct StageMirrorRelease {
      ~StageMirrorRelease() { releaseStageMirror(); }
    } stageMirrorRelease;
    const BuildPhase phase = buildControl.progress.phase;
    ok = writeTitleOrder(st.books) && emitIndex(folderStagePath, st, own);
    buildControl.progress.phase = phase;
  }
  for (const char* path : {ORDER_PATH, AUTHORS_PATH, CANON_PATH, RUN_PATH, NEW_PATH}) Storage.remove(path);
  memcpy(lastBuildErrorText, errorBefore, sizeof(errorBefore));
  if (ok) {
    LibraryIndexFile index;
    if (index.open(INDEX_PATH)) {
      partial.open = true;
      partial.bookCount = index.bookCount();
      partial.nextFirstSeen = index.header().nextFirstSeen;
      partial.fileSize = fileSizeOf(INDEX_PATH);
    }
    stats.partialIndexes++;
    HalFile mark;
    if (!Storage.exists(PARTIAL_MARK_PATH) && Storage.openFileForWrite("LIBIDX", PARTIAL_MARK_PATH, mark)) mark.close();
  }
  LOG_INF("LIBIDX", "index of the first %u books %s in %ums", static_cast<unsigned>(st.books),
          ok ? "installed" : "not installed", static_cast<unsigned>(millis() - t0));
}

}  // namespace

const char* libraryIndexPath() { return INDEX_PATH; }

static bool rebuildLibraryIndex(const char* rootPath, BuildStats& stats, const bool readMetadata,
                                const bool mayResume) {
  const uint32_t startMs = millis();
  stats = BuildStats{};

  Storage.mkdir(CACHE_DIR);
  if (!recoverInterruptedInstall()) return false;
  const std::string folderStagePath = std::string(STAGE_PATH) + ".f";
  // xteink-pokemon: a stopped scan's stage stays until this build has decided whether to go on from it.
  bool keepStage = mayResume && Storage.exists(RESUME_PATH);
  if (!keepStage) dropResumeFile();
  removeBuildScratch(folderStagePath.c_str(), keepStage);
  // Every exit below, success or failure, leaves no build scratch behind, except a stopped scan's stage.
  const ScopedCleanup scratchCleanup{[&folderStagePath, &keepStage] {
    removeBuildScratch(folderStagePath.c_str(), keepStage);
    if (!keepStage) dropResumeFile();
  }};

  auto nameBuf = makeUniqueNoThrow<char[]>(NAME_BUF_SIZE);
  if (!nameBuf) {
    LOG_LIBIDX_ERR("name buffer alloc failed (%u bytes)", static_cast<unsigned>(NAME_BUF_SIZE));
    return false;
  }

  // The staging record exceeds the task's 256-byte stack budget. Allocate one
  // fallibly for the build and reuse it; static storage would pin scarce DRAM.
  auto stagedEntry = makeUniqueNoThrow<StagedEntry>();
  if (!stagedEntry) {
    LOG_LIBIDX_ERR("staging record alloc failed (%u bytes)", static_cast<unsigned>(sizeof(StagedEntry)));
    return false;
  }

  auto dedupKeys = makeUniqueNoThrow<uint64_t[]>(LIBRARY_MAX_DEDUP_KEYS);
  if (!dedupKeys) {
    // Duplicate detection is defensive against damaged FAT directory entries.
    // Losing that defence may expose duplicate rows, but it must not make the
    // whole library unavailable when 8 KiB cannot be allocated on a C3.
    LOG_LIBIDX_ERR("dedup key buffer alloc failed; continuing without duplicate detection");
  }

  // Load what the previous index knew, so the walk can recognise the same books.
  // An obsolete format starts fresh; I/O, record, and allocation failures stop
  // the rebuild so the previous index remains untouched.
  PriorTable priorByPath;
  uint16_t priorCount = 0;
  uint16_t nextFirstSeen = 0;
  LibraryIndexFile previous;
  if (Storage.exists(INDEX_PATH)) {
    if (previous.openForReconciliation(INDEX_PATH, &waitToRetryRead)) {
      nextFirstSeen = previous.header().nextFirstSeen;
      priorCount = previous.bookCount();
    } else if (previous.ioFailed()) {
      LOG_LIBIDX_ERR("cannot read previous index; rebuild deferred");
      return false;
    }
  }
  PriorIdentity priorIdentity;
  if (previous.isOpen()) {
    priorIdentity.open = true;
    priorIdentity.bookCount = previous.bookCount();
    priorIdentity.nextFirstSeen = previous.header().nextFirstSeen;
    priorIdentity.fileSize = fileSizeOf(INDEX_PATH);
  }
  // xteink-pokemon: what a stopped scan left, read ahead: an index of the books found so far that it installed is not
  // a previous index to it (it started without one, and every book in it is in the stage).
  ResumeHeader peek{};
  if (keepStage) {
    HalFile probe;
    if (Storage.openFileForRead("LIBIDX", RESUME_PATH, probe)) {
      if (probe.read(reinterpret_cast<uint8_t*>(&peek), sizeof(peek)) != static_cast<int>(sizeof(peek))) peek.kind = 0;
      probe.close();
    }
  }
  PriorIdentity partialIdentity;
  const bool resumesOverIt = keepStage && peek.kind != 0 && peek.partialOpen && priorIdentity.open &&
                             peek.partialBookCount == priorIdentity.bookCount &&
                             peek.partialNextFirstSeen == priorIdentity.nextFirstSeen &&
                             peek.partialFileSize == priorIdentity.fileSize;
  // Without a resume file to go on from, an index of a cut-short scan's first books is no previous index either.
  if (resumesOverIt || (priorIdentity.open && Storage.exists(PARTIAL_MARK_PATH))) {
    if (!resumesOverIt) LOG_INF("LIBIDX", "the index lists a cut-short scan's first books: walking the card anew");
    partialIdentity = priorIdentity;
    priorIdentity = PriorIdentity{};
    previous.close();
    nextFirstSeen = 0;
    priorCount = 0;
  }

  WalkState st;
  st.nameBuf = nameBuf.get();
  st.stagedEntry = stagedEntry.get();
  st.dedupKeys = dedupKeys.get();
  st.dedupDegraded = !dedupKeys;
  st.nextFirstSeen = nextFirstSeen;
  st.prior = previous.isOpen() ? &priorByPath : nullptr;
  st.readMetadata = readMetadata;
  st.previous = previous.isOpen() ? &previous : nullptr;
  st.stats = &stats;

  // xteink-pokemon: a stopped scan to go on from (resumeFile). Its kind decides what is left: the walk (with the
  // previous books matched so far) or only the sorting.
  ResumePoint resume;
  bool resumed = false;
  if (keepStage) {
    // The walk's matching needs the previous books' table first; the sorting needs nothing of the previous index.
    if (peek.kind == RESUME_WALK && previous.isOpen() && !buildPriorByPath(previous, priorByPath)) {
      LOG_LIBIDX_ERR("cannot stage the previous index; rebuild deferred");
      return false;
    }
    resumed = loadResumeFile(resume, rootPath, readMetadata, priorIdentity, folderStagePath.c_str(), st,
                             peek.kind == RESUME_WALK ? st.prior : nullptr);
    if (resumed) {
      stats = resume.h.stats;
      stats.resumedAt = st.books;
      stats.resumedPhase = resume.h.kind == RESUME_STAGED ? 2 : 1;
      buildControl.progress.books = st.books;
      LOG_INF("LIBIDX", "going on from a stopped scan: %u books, %s", static_cast<unsigned>(st.books),
              resume.h.kind == RESUME_STAGED ? "sorting" : resume.h.walkDone ? "walk done" : "in the walk");
    } else {
      LOG_INF("LIBIDX", "a stopped scan's files do not match this card or setting: starting over");
      keepStage = false;
      dropResumeFile();
      removeBuildScratch(folderStagePath.c_str());
      priorByPath.close();
      st = WalkState{};
      st.nameBuf = nameBuf.get();
      st.stagedEntry = stagedEntry.get();
      st.dedupKeys = dedupKeys.get();
      st.dedupDegraded = !dedupKeys;
      st.nextFirstSeen = nextFirstSeen;
      st.prior = previous.isOpen() ? &priorByPath : nullptr;
      st.readMetadata = readMetadata;
      st.previous = previous.isOpen() ? &previous : nullptr;
      st.stats = &stats;
    }
  }
  const bool resumedStaged = resumed && resume.h.kind == RESUME_STAGED;
  const bool resumedWalkDone = resumed && resume.h.kind == RESUME_WALK && resume.h.walkDone != 0;
  if (!resumed && previous.isOpen() && !buildPriorByPath(previous, priorByPath)) {
    LOG_LIBIDX_ERR("cannot stage the previous index; rebuild deferred");
    return false;
  }
  // From here a cancel keeps what is done (the walk's state, or the final stage), any other failure starts over.
  keepStage = false;
  const auto stopKept = [&](const uint8_t kind, const bool walkDone) {
    if (!buildCancelled()) return;
    keepStage = saveResumeFile(kind, walkDone, rootPath, st, priorIdentity, partialIdentity,
                               kind == RESUME_WALK ? st.prior : nullptr, stats, folderStagePath.c_str());
  };

  // xteink-pokemon: indexes of the books found so far, at these counts, when there is no previous index to show
  // meanwhile (one would hide its books the walk has not reached yet).
  static constexpr uint16_t PARTIAL_AT[] = {100, 500, 2000, 5000};
  const BuildCallbacks* const control = buildControl.callbacks;
  const bool partials = control && control->partialIndexes && !previous.isOpen();
  const auto nextPartialAt = [&]() -> uint16_t {
    if (!partials) return 0;
    for (const uint16_t at : PARTIAL_AT) {
      if (at > st.books) return at;
    }
    return 0;
  };

  if (!resumedStaged) {
    if (!resumedWalkDone) {
      LibraryMetadataCache metadataCache;
      if (readMetadata) {
        metadataCache.open(&serviceSort, &buildCancelled);
        st.metadataCache = &metadataCache;
      }

      bool append = resumed;  // the books staged before a stop (or a milestone) stay where they are
      bool stageFlushed = false;
      bool stageClosed = false;
      bool foldersClosed = false;
      LOG_DBG("LIBIDX", "phase prepare/prior: %ums", static_cast<unsigned>(millis() - startMs));
      [[maybe_unused]] const uint32_t walkStartMs = millis();
      while (true) {
        bool opened = false;
        if (append) {
          st.stage = Storage.open(STAGE_PATH, O_RDWR);
          st.folders = Storage.open(folderStagePath.c_str(), O_RDWR);
          opened = st.stage && st.folders && st.stage.seekSet(static_cast<size_t>(st.books) * STAGE_STRIDE) &&
                   st.folders.seekSet(st.folderBytes);
        } else {
          opened = Storage.openFileForWrite("LIBIDX", STAGE_PATH, st.stage) &&
                   Storage.openFileForWrite("LIBIDX", folderStagePath, st.folders);
        }
        if (!opened) {
          LOG_LIBIDX_ERR("cannot open staging files");
          if (st.stage) st.stage.close();
          if (st.folders) st.folders.close();
          return false;
        }
        st.pauseAt = nextPartialAt();
        {
          serialization::BufferedFileWriter stageOut(st.stage, LIBRARY_IO_BUFFER_SIZE);
          st.stageOut = &stageOut;
          walk(st, rootPath, 0);
          st.stageOut = nullptr;
          stageFlushed = stageOut.flush();
        }
        stageClosed = st.stage.close();
        foldersClosed = st.folders.close();
        if (!st.pausedForPublish || !stageFlushed || !stageClosed || !foldersClosed) break;

        // A milestone: the index of the books so far, then on from where the walk stepped out.
        publishPartialIndex(st, folderStagePath.c_str(), stats, partialIdentity);
        st.failed = false;
        st.stopping = false;
        st.pausedForPublish = false;
        if (buildCancelled()) {
          st.failed = true;
          st.stopping = true;  // the frames of the milestone say where to go on
          break;
        }
        st.resuming = true;
        st.resumeDepth = st.stopDepth;
        st.activeDedupCount = st.dedupKeys ? st.stopDedupCount : 0;
        append = true;
      }
      st.metadataCache = nullptr;
      metadataCache.close();
      LOG_DBG("LIBIDX", "phase walk/metadata/stage: %ums", static_cast<unsigned>(millis() - walkStartMs));

      if (st.failed || !stageFlushed || !stageClosed || !foldersClosed) {
        if (st.stopping && stageFlushed && stageClosed && foldersClosed) stopKept(RESUME_WALK, false);
        if (!keepStage) {
          if (previous.ioFailed() && !buildCancelled()) {
            char text[112];
            LOG_LIBIDX_ERR("previous index read failed: %s", readFaultText(previous, text, sizeof(text)));
          }
          LOG_LIBIDX_ERR("staging failed (walk failed %d, flush %d, close %d, folders close %d, %u books); keeping the "
                         "previous index",
                         st.failed ? 1 : 0, stageFlushed ? 1 : 0, stageClosed ? 1 : 0, foldersClosed ? 1 : 0,
                         static_cast<unsigned>(st.books));
        }
        return false;
      }
    }

    setBuildPhase(BuildPhase::Organizing);
    if (buildCancelled()) {
      stopKept(RESUME_WALK, true);
      return false;
    }

    stats.books = st.books;
    stats.folders = st.folderId;
    stats.duplicatesDropped = st.duplicatesDropped;
    stats.unreadableSkipped = st.unreadableSkipped;
    stats.dedupDegraded = st.dedupDegraded;
    stats.dedupAllocFailed = !dedupKeys;
    stats.unchanged = st.reused;
    stats.enriched = st.enriched;

    if (previous.isOpen() && previous.header().formatVersion == CLIX_FORMAT_VERSION &&
        previous.header().foldVersion == CLIX_FOLD_VERSION &&
        previous.header().metadataEnabled == static_cast<uint8_t>(readMetadata) && st.books == priorCount &&
        st.reused == priorCount && stats.metadataReused == priorCount && st.creationTimesUnchanged &&
        st.unreadableSkipped == 0 && !st.dedupDegraded &&
        (previous.header().flags & (CLIX_FLAG_RANKS_DEGRADED | CLIX_FLAG_DEDUP_DEGRADED | CLIX_FLAG_ARRIVAL_DEGRADED)) ==
            0) {
      previous.close();
      noteReadRetries(previous);
      stats.walkMs = millis() - startMs;
      LOG_INF("LIBIDX", "unchanged: %u reused, %u parsed, no replacement, %ums",
              static_cast<unsigned>(stats.metadataReused), static_cast<unsigned>(stats.parsed),
              static_cast<unsigned>(stats.walkMs));
      return true;
    }

    [[maybe_unused]] const uint32_t reconcileStartMs = millis();
    if (st.unresolved > 0) {
      // A cancel in here leaves the stage half patched: no resume file, the next scan starts over.
      if (!resolveUnmatchedBooks(st, previous, priorByPath, stats)) return false;
    } else {
      stats.removed = priorByPath.size() - priorByPath.claimedCount();
    }
    LOG_DBG("LIBIDX", "phase reconcile: %ums", static_cast<unsigned>(millis() - reconcileStartMs));
  } else {
    setBuildPhase(BuildPhase::Organizing);
  }

  // The walk-only allocations are released before the sorts.
  previous.close();
  priorByPath.close();
  st.previous = nullptr;
  st.prior = nullptr;
  st.nameBuf = nullptr;
  st.stagedEntry = nullptr;
  st.dedupKeys = nullptr;
  nameBuf.reset();
  stagedEntry.reset();
  dedupKeys.reset();

  // The stage is final now (reconciliation patched its firstSeen fields): the organize passes read a copy of it.
  {
    uint32_t mirrorUnits = 0;
    loadStageMirror(st.books, st.stagePackedBytes, mirrorUnits);
  }
  struct StageMirrorRelease {
    ~StageMirrorRelease() { releaseStageMirror(); }
  } stageMirrorRelease;

  [[maybe_unused]] const uint32_t titleStartMs = millis();
  if (!writeTitleOrder(st.books)) {
    stopKept(RESUME_STAGED, true);
    if (!keepStage) LOG_LIBIDX_ERR("title sort failed; keeping the previous index");
    return false;
  }
  LOG_DBG("LIBIDX", "phase title order: %ums", static_cast<unsigned>(millis() - titleStartMs));

  [[maybe_unused]] const uint32_t emitStartMs = millis();
  const bool ok = emitIndex(folderStagePath.c_str(), st, stats);
  if (!ok) stopKept(RESUME_STAGED, true);
  LOG_DBG("LIBIDX", "phase author/orders/emit: %ums", static_cast<unsigned>(millis() - emitStartMs));

  if (ok) Storage.remove(PARTIAL_MARK_PATH);  // the whole card is in the index now
  if (ok) noteReadRetries(previous);
  stats.walkMs = millis() - startMs;
  stats.indexReplaced = ok;
  LOG_INF("LIBIDX",
          "%s: %u books, %u folders, %u parsed, %u metadata reused, %u cached, replaced %u, %u dup dropped, "
          "%u unreadable, %ums",
          ok ? "built" : "FAILED", static_cast<unsigned>(stats.books), static_cast<unsigned>(stats.folders),
          static_cast<unsigned>(stats.parsed), static_cast<unsigned>(stats.metadataReused),
          static_cast<unsigned>(stats.metadataCached), static_cast<unsigned>(stats.indexReplaced),
          static_cast<unsigned>(stats.duplicatesDropped), static_cast<unsigned>(stats.unreadableSkipped),
          static_cast<unsigned>(stats.walkMs));
  return ok;
}

namespace {
std::atomic<bool> indexDirty{true};
std::atomic<const char*> dirtyReason{"boot"};
std::atomic<bool> buildRunning{false};
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
RTC_NOINIT_ATTR
#endif
uint32_t pathRevision;

void advancePathRevision() { std::atomic_ref(pathRevision).fetch_add(1, std::memory_order_relaxed); }
}  // namespace

void invalidateLibraryIndex(const char* reason) {
  advancePathRevision();
  if (!keepsStoppedScan(reason)) {
    // xteink-pokemon: books may have come or gone: a stopped scan cannot go on (dropped now, or by the next build if
    // one is running; a flag alone would not outlive a sleep).
    resumeStale.store(true, std::memory_order_relaxed);
    if (!buildRunning.load()) dropResumeFile();
  }
  dirtyReason.store(reason ? reason : "other", std::memory_order_relaxed);
  indexDirty.store(true, std::memory_order_relaxed);
}

bool libraryIndexNeedsRefresh() { return indexDirty.load(std::memory_order_relaxed); }

const char* libraryIndexDirtyReason() {
  return indexDirty.load(std::memory_order_relaxed) ? dirtyReason.load(std::memory_order_relaxed) : "";
}

uint32_t libraryPathRevision() { return std::atomic_ref(pathRevision).load(std::memory_order_relaxed); }

void resetLibraryPathRevision() { std::atomic_ref(pathRevision).store(0, std::memory_order_relaxed); }

void restoreLibraryIndexAfterSleep() {
  indexDirty.store(false, std::memory_order_relaxed);
  dirtyReason.store("", std::memory_order_relaxed);
}

uint16_t libraryBookLimit() { return CLIX_MAX_RECORDS; }

bool libraryBuildRunning() { return buildRunning.load(); }

bool stoppedScanPending() { return Storage.exists(RESUME_PATH) || Storage.exists(PARTIAL_MARK_PATH); }

bool installStagedLibraryIndex() { return installNewIndex(); }

namespace {
// Copies `len` bytes at `from` in `in` to `out`; `keep` (optional) drops elements of `stride` bytes and may rewrite
// the ones it keeps.
template <typename Keep>
bool copySection(HalFile& in, serialization::BufferedFileWriter& out, uint8_t* buf, const uint32_t from,
                 const uint32_t len, const size_t stride, bool (*stopped)(), Keep keep) {
  if (!in.seekSet(from)) return false;
  const size_t chunk = LIBRARY_IO_BUFFER_SIZE / stride * stride;
  uint32_t done = 0;
  uint32_t element = 0;
  while (done < len) {
    const size_t want = std::min<uint32_t>(chunk, len - done);
    if (in.read(buf, want) != static_cast<int>(want)) return false;
    for (size_t at = 0; at + stride <= want; at += stride, ++element) {
      if (keep(element, buf + at)) out.write(buf + at, stride);
    }
    done += want;
    if (stopped && stopped()) return false;
    delay(1);  // the idle task's turn (the edit runs on a background task)
  }
  return true;
}

void padTo(serialization::BufferedFileWriter& out, const uint32_t offset) {
  static const uint8_t zeros[64] = {};
  while (out.position() < offset) out.write(zeros, std::min<size_t>(sizeof(zeros), offset - out.position()));
}
}  // namespace

bool stageLibraryIndexWithout(const uint64_t* pathHashes, const size_t count, uint16_t& removed,
                              bool (*stopped)()) {
  removed = 0;
  if (count == 0) return true;
  ClixHeader head{};
  std::vector<uint16_t> drop;  // ordinals, ascending
  {
    LibraryIndexFile index;
    if (!index.open(INDEX_PATH)) return false;
    head = index.header();
    for (uint16_t k = 0; k < head.bookCount; ++k) {
      ClixRecord record{};
      uint64_t hash = 0;
      if (!index.readRecord(k, record) || !index.readPathHash(record, hash)) return false;
      for (size_t i = 0; i < count; ++i) {
        if (pathHashes[i] == hash) {
          drop.push_back(k);
          break;
        }
      }
      if ((k & 0x3F) == 0x3F) {
        if (stopped && stopped()) return false;
        delay(1);
      }
    }
  }
  if (drop.empty()) return true;

  const uint32_t n = head.bookCount;
  ClixHeader next = head;
  next.bookCount = static_cast<uint16_t>(n - drop.size());
  layoutSections(next, head.folderLen, head.nameLen);
  const auto dropped = [&drop](const uint32_t ordinal) {
    return std::binary_search(drop.begin(), drop.end(), static_cast<uint16_t>(ordinal));
  };

  auto buf = makeUniqueNoThrow<uint8_t[]>(LIBRARY_IO_BUFFER_SIZE);
  if (!buf) return false;
  HalFile in;
  HalFile outFile;
  if (!Storage.openFileForRead("LIBIDX", INDEX_PATH, in)) return false;
  if (!Storage.openFileForWrite("LIBIDX", NEW_PATH, outFile)) return false;
  bool ok = true;
  {
    serialization::BufferedFileWriter out(outFile, LIBRARY_IO_BUFFER_SIZE);
    out.write(&next, sizeof(next));
    padTo(out, next.folderStart);
    const auto keepAll = [](uint32_t, uint8_t*) { return true; };
    ok = copySection(in, out, buf.get(), head.folderStart, head.folderLen, 1, stopped, keepAll);
    padTo(out, next.recordStart);
    ok = ok && copySection(in, out, buf.get(), head.recordStart, n * sizeof(ClixRecord), sizeof(ClixRecord), stopped,
                           [&dropped](const uint32_t k, uint8_t*) { return !dropped(k); });
    padTo(out, next.permStart);
    // Each order lists ordinals: the dropped ones go, the ones after them move down.
    const uint32_t orders = head.formatVersion >= 4 ? 5u : 3u;
    for (uint32_t p = 0; ok && p < orders; ++p) {
      ok = copySection(in, out, buf.get(), head.permStart + p * n * sizeof(uint16_t), n * sizeof(uint16_t),
                       sizeof(uint16_t), stopped, [&drop](uint32_t, uint8_t* at) {
                         uint16_t ordinal = 0;
                         memcpy(&ordinal, at, sizeof(ordinal));
                         const auto below = std::lower_bound(drop.begin(), drop.end(), ordinal);
                         if (below != drop.end() && *below == ordinal) return false;
                         ordinal = static_cast<uint16_t>(ordinal - (below - drop.begin()));
                         memcpy(at, &ordinal, sizeof(ordinal));
                         return true;
                       });
    }
    if (ok && head.formatVersion >= 5) {
      ok = copySection(in, out, buf.get(), head.permStart + orders * n * sizeof(uint16_t), n * sizeof(uint32_t),
                       sizeof(uint32_t), stopped, [&dropped](const uint32_t k, uint8_t*) { return !dropped(k); });
    }
    padTo(out, next.nameStart);
    ok = ok && copySection(in, out, buf.get(), head.nameStart, head.nameLen, 1, stopped, keepAll);
    ok = out.flush() && ok && out.position() == next.selfSize;
  }
  in.close();
  ok = outFile.close() && ok;
  if (!ok) {
    LOG_LIBIDX_ERR("index edit failed; the live index stays");
    Storage.remove(NEW_PATH);
    return false;
  }
  removed = static_cast<uint16_t>(drop.size());
  LOG_INF("LIBIDX", "index edit: %u of %u books dropped", static_cast<unsigned>(removed), static_cast<unsigned>(n));
  return true;
}

const char* libraryScanRoot() {
  // xteink-pokemon: the books live in /book (or /books) when the card has one; FAT names ignore case.
  for (const char* dir : {"/book", "/books"}) {
    HalFile f = Storage.open(dir);
    const bool isDir = f && f.isDirectory();
    if (f) f.close();
    if (isDir) return dir;
  }
  return "/";
}

bool buildLibraryIndex(const char* rootPath, BuildStats& stats, const bool readMetadata,
                       const BuildCallbacks* callbacks) {
  // One build at a time (the background scan runs on its own task): scratch files and buildControl are shared.
  bool expected = false;
  if (!buildRunning.compare_exchange_strong(expected, true)) {
    stats = BuildStats{};
    stats.failure = BuildFailure::Error;
    LOG_LIBIDX_ERR("a build is already running");
    return false;
  }
  struct RunningFlag {
    ~RunningFlag() { buildRunning.store(false); }
  } runningFlag;
  lastBuildErrorText[0] = '\0';
  // Clear before scanning, not after: a file mutation during the scan must
  // survive as a request for another reconciliation.
  indexDirty.exchange(false, std::memory_order_relaxed);
  advancePathRevision();
  buildControl = BuildControl{};
  buildControl.callbacks = callbacks;
  buildControl.lastPollMs = buildControl.lastProgressMs = millis();
  if (rootPath && *rootPath && normalizeLibraryRootAliases(rootPath).empty()) rootPath = libraryScanRoot();
  // A change on the card since a scan stopped means walking it again from the start.
  const bool mayResume = !resumeStale.exchange(false, std::memory_order_relaxed);
  const bool ok = rebuildLibraryIndex(rootPath, stats, readMetadata, mayResume);
  if (!ok && stats.failure == BuildFailure::None)
    stats.failure = buildControl.cancelled ? BuildFailure::Cancelled : BuildFailure::Error;
  buildControl = BuildControl{};
  // Retry only what another scan could change. Unreadable files and a capped
  // duplicate tracker come from the card's contents, so re-dirtying for them
  // would rescan on every Library visit until the files themselves change.
  if (!ok || stats.ranksDegraded || stats.dedupAllocFailed || stats.arrivalDegraded)
    invalidateLibraryIndex(ok ? "build_degraded" : "build_failed");
  return ok;
}

const char* lastBuildError() { return lastBuildErrorText; }

void forceStageMirrorForTests(const bool on) { stageMirrorForced = on; }

}  // namespace library
