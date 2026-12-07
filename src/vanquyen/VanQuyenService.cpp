#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenService.h"

#include <HalStorage.h>
#include <Logging.h>
#include <TrustedTime.h>

namespace vanquyen {

namespace {

constexpr const char* SAVE_DIR = "/.crosspoint";
constexpr const char* SAVE_PATH = "/.crosspoint/vanquyen.bin";
constexpr const char* SAVE_TMP = "/.crosspoint/vanquyen.tmp";
constexpr const char* SAVE_BAK = "/.crosspoint/vanquyen.bak";

enum class ReadResult : uint8_t { Ok, Missing, Corrupt };

ReadResult readSave(const char* path, State& out) {
  if (!Storage.exists(path)) return ReadResult::Missing;
  FsFile file = Storage.open(path, O_RDONLY);
  if (!file) return ReadResult::Corrupt;
  uint8_t bytes[SAVE_BYTES];
  const int got = file.read(bytes, sizeof(bytes));
  file.close();
  if (got != static_cast<int>(sizeof(bytes)) || !decodeState(bytes, sizeof(bytes), out)) return ReadResult::Corrupt;
  return ReadResult::Ok;
}

// Whole days of the trusted clock; 0 while it is unknown (no daily cap then).
uint32_t trustedDayIndex() {
  const int64_t now = trustedtime::trustedNow();
  return now > 0 ? static_cast<uint32_t>(now / 86400) : 0;
}

// Hash of the book's first BOOK_HASH_HEAD_BYTES and its size, read in small
// chunks so the loop task's stack stays small. 0 when the file cannot be read.
uint32_t hashBookFile(const std::string& path) {
  if (path.empty()) return 0;
  FsFile file = Storage.open(path.c_str(), O_RDONLY);
  if (!file) return 0;
  const uint64_t size = file.size();
  uint32_t hash = BOOK_HASH_SEED;
  uint8_t chunk[256];
  size_t total = 0;
  while (total < BOOK_HASH_HEAD_BYTES) {
    const int got = file.read(chunk, sizeof(chunk));
    if (got <= 0) break;
    hash = bookHashUpdate(hash, chunk, static_cast<size_t>(got));
    total += static_cast<size_t>(got);
  }
  file.close();
  return bookHashFinish(hash, size);
}

}  // namespace

bool VanQuyenService::ensureLoaded() {
  if (loaded_) return true;
  State state{};
  ReadResult result = readSave(SAVE_PATH, state);
  if (result != ReadResult::Ok) {
    // A save cut off between its renames leaves only the backup.
    const ReadResult backup = readSave(SAVE_BAK, state);
    if (backup == ReadResult::Ok) {
      LOG_ERR("VanQuyen", "Main save unreadable, using the backup");
      result = ReadResult::Ok;
    } else if (result == ReadResult::Corrupt || backup == ReadResult::Corrupt) {
      // Never start over on top of a damaged save: the reader keeps its credit
      // pending and the screen reports the error.
      LOG_ERR("VanQuyen", "Save is damaged");
      return false;
    }
  }
  state_ = result == ReadResult::Ok ? state : State{};
  loaded_ = true;
  return true;
}

bool VanQuyenService::save(const State& state) {
  if (!Storage.ensureDirectoryExists(SAVE_DIR)) return false;
  uint8_t bytes[SAVE_BYTES];
  encodeState(state, bytes);
  {
    FsFile file = Storage.open(SAVE_TMP, O_WRONLY | O_CREAT | O_TRUNC);
    if (!file) return false;
    const bool ok = file.write(bytes, sizeof(bytes)) == sizeof(bytes) && file.sync();
    file.close();
    if (!ok) return false;
  }
  State check{};
  if (readSave(SAVE_TMP, check) != ReadResult::Ok) return false;
  if (Storage.exists(SAVE_BAK)) Storage.remove(SAVE_BAK);
  if (Storage.exists(SAVE_PATH) && !Storage.rename(SAVE_PATH, SAVE_BAK)) return false;
  return Storage.rename(SAVE_TMP, SAVE_PATH);
}

LoadStatus VanQuyenService::load(State& out) {
  if (!ensureLoaded()) return LoadStatus::Error;
  out = state_;
  return Storage.exists(SAVE_PATH) || Storage.exists(SAVE_BAK) ? LoadStatus::Ok : LoadStatus::Fresh;
}

bool VanQuyenService::breakthrough(State& out) {
  if (!ensureLoaded()) return false;
  State next = state_;
  if (!vanquyen::breakthrough(next) || !save(next)) return false;
  state_ = next;
  out = state_;
  return true;
}

void VanQuyenService::beginReadingSession(const std::string& bookPath) {
  sessionActive_ = false;
  if (!ensureLoaded()) return;
  bookHash_ = hashBookFile(bookPath);
  element_ = elementForHash(bookHash_);
  lastPercent_ = 0;
  if (!tracker_.beginSession()) {
    LOG_ERR("VanQuyen", "Failed to retry unsaved reading credit");
    return;
  }
  sessionActive_ = true;
}

void VanQuyenService::setBookProgressPercent(const uint8_t percent) {
  if (!sessionActive_) return;
  lastPercent_ = percent;
  tracker_.setBookProgressPercent(percent);
}

void VanQuyenService::onSuccessfulPageTurn(const uint32_t nowMs) {
  if (sessionActive_) tracker_.onSuccessfulPageTurn(nowMs);
}

void VanQuyenService::checkpointIfDue(const uint32_t nowMs) {
  if (sessionActive_) tracker_.checkpointIfDue(nowMs);
}

void VanQuyenService::flushOnExit(const uint32_t nowMs) {
  if (!sessionActive_) return;
  if (!tracker_.flushOnExit(nowMs)) {
    LOG_ERR("VanQuyen", "Retaining unsaved reading credit for the next session");
  }
  // Under a minute left over: the tracker credits nothing, but reaching the
  // end of a book after real reading still counts it as finished.
  if (lastPercent_ >= BOOK_DONE_PERCENT && tracker_.creditedSeconds() >= 60) {
    State next = state_;
    if (noteBookProgress(next, bookHash_, lastPercent_) && save(next)) state_ = next;
  }
  sessionActive_ = false;
}

bool VanQuyenService::creditFromTracker(void* context, const uint16_t minutes, const uint8_t bookProgressPercent) {
  return static_cast<VanQuyenService*>(context)->creditMinutes(minutes, bookProgressPercent);
}

bool VanQuyenService::creditMinutes(const uint16_t minutes, const uint8_t bookProgressPercent) {
  if (minutes == 0 || !ensureLoaded()) return false;
  State next = state_;
  vanquyen::creditMinutes(next, minutes, element_, trustedDayIndex());
  noteBookProgress(next, bookHash_, bookProgressPercent);
  if (!save(next)) {
    LOG_ERR("VanQuyen", "Failed to save credited reading");
    return false;
  }
  state_ = next;
  return true;
}

VanQuyenService& deviceVanQuyenService() {
  // Heap, not .bss: the C3's lower heap region must keep room for the framebuffer.
  static auto& service = *new VanQuyenService();
  return service;
}

}  // namespace vanquyen

#endif
