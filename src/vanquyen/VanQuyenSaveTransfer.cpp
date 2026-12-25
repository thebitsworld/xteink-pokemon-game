#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenSaveTransfer.h"

#include <HalStorage.h>
#include <Logging.h>

#include <memory>
#include <new>

namespace vanquyen::save_transfer {
namespace {

[[maybe_unused]] constexpr const char* LOG_TAG = "VanQuyenTransfer";

bool removeIfPresent(const char* path) { return !Storage.exists(path) || Storage.remove(path); }

// rename() refuses to overwrite, so the destination is cleared first.
bool replaceWith(const char* from, const char* to) { return removeIfPresent(to) && Storage.rename(from, to); }

bool clearBackup() {
  return Storage.ensureDirectoryExists(BACKUP_DIRECTORY) && removeIfPresent(BACKUP_BAK) && removeIfPresent(BACKUP_PATH);
}

// Idempotent: a file an interrupted run already moved is no longer live, and
// its backup is left alone.
bool moveLiveFilesToBackup() {
  if (!Storage.ensureDirectoryExists(BACKUP_DIRECTORY)) return false;
  if (Storage.exists(SAVE_BAK) && !replaceWith(SAVE_BAK, BACKUP_BAK)) return false;
  return !Storage.exists(SAVE_PATH) || replaceWith(SAVE_PATH, BACKUP_PATH);
}

// Undoes an interrupted moveLiveFilesToBackup().
bool restoreBackup() {
  if (!Storage.exists(SAVE_PATH) && Storage.exists(BACKUP_PATH) && !Storage.rename(BACKUP_PATH, SAVE_PATH)) return false;
  return Storage.exists(SAVE_BAK) || !Storage.exists(BACKUP_BAK) || Storage.rename(BACKUP_BAK, SAVE_BAK);
}

ReadResult checkSaveFile(const char* path) {
  std::unique_ptr<State> state(new (std::nothrow) State{});
  return state ? readSaveFile(path, *state) : ReadResult::Error;
}

}  // namespace

ReadResult readSaveFile(const char* path, State& out) {
  if (!Storage.exists(path)) return ReadResult::Missing;
  std::unique_ptr<uint8_t[]> bytes(new (std::nothrow) uint8_t[SAVE_BYTES]);
  if (!bytes) return ReadResult::Error;
  HalFile file = Storage.open(path, O_RDONLY);
  if (!file) return ReadResult::Error;
  // Older versions are shorter: decodeState() checks the size their header names.
  const int got = file.read(bytes.get(), SAVE_BYTES);
  file.close();
  if (got < 0) return ReadResult::Error;
  const auto size = static_cast<size_t>(got);
  if (savedVersion(bytes.get(), size) > SAVE_VERSION) return ReadResult::NewerVersion;
  return decodeState(bytes.get(), size, out) ? ReadResult::Ok : ReadResult::Corrupt;
}

bool hasLocalSave() { return Storage.exists(SAVE_PATH) || Storage.exists(SAVE_BAK); }

ReadResult verifyStaged() { return checkSaveFile(STAGING_PATH); }

bool commitStaged() {
  // Clearing the old backup must come before the commit point: once READY
  // exists, step 4 may already be filling the backup folder.
  if (Storage.exists(READY_PATH) || !clearBackup()) return false;
  return Storage.rename(STAGING_PATH, READY_PATH);
}

void discardStaged() { removeIfPresent(STAGING_PATH); }

ApplyResult applyPending() {
  if (!Storage.exists(READY_PATH)) return ApplyResult::Nothing;
  const ReadResult ready = checkSaveFile(READY_PATH);
  if (ready == ReadResult::Corrupt) {
    // Checked before the commit, so the card lost it: keep the old save.
    LOG_ERR(LOG_TAG, "Received save went bad, keeping the old one");
    return restoreBackup() && Storage.remove(READY_PATH) ? ApplyResult::Restored : ApplyResult::Pending;
  }
  if (ready != ReadResult::Ok) return ApplyResult::Pending;
  if (!moveLiveFilesToBackup() || !Storage.rename(READY_PATH, SAVE_PATH)) {
    LOG_ERR(LOG_TAG, "Received save not installed yet");
    return ApplyResult::Pending;
  }
  LOG_INF(LOG_TAG, "Installed the received save");
  return ApplyResult::Installed;
}

bool pendingNeedsNewerFirmware() { return checkSaveFile(READY_PATH) == ReadResult::NewerVersion; }

bool moveLocalSaveToBackup() {
  // Never over a received save that still waits to be installed.
  return !Storage.exists(READY_PATH) && clearBackup() && moveLiveFilesToBackup();
}

}  // namespace vanquyen::save_transfer

#endif
