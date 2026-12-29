#pragma once

#include <Arduino.h>
#include <Epub.h>
#include <HalStorage.h>
#include <Logging.h>

#include <cstdint>
#include <optional>
#include <string>

#include "ProgressRecord.h"
#include "sync/ProgressBookIterator.h"
#include "util/InPlaceFileWrite.h"

namespace EpubReaderUtils {

struct Progress {
  int spineIndex = 0;
  int pageNumber = 0;
  int pageCount = 0;
  bool hasPageCount = false;
  uint32_t visibleTextOffset = 0;
  bool hasVisibleTextOffset = false;
  bool offsetCountsImageText = false;  // see progress_record::Fields
};

// `unreadable` tells a file that is there but gives no position from a missing (or empty) one. Read twice: a card read
// can fail once in passing.
inline progress_record::Slot readProgressSlot(const char* moduleName, const std::string& path,
                                              bool* unreadable = nullptr) {
  if (unreadable) *unreadable = false;
  if (!Storage.exists(path.c_str())) return {};
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (attempt > 0) delay(10);
    FsFile file;
    if (!Storage.openFileForRead(moduleName, path, file)) continue;
    uint8_t data[progress_record::RECORD_BYTES] = {};
    const size_t size = file.fileSize();
    const size_t wanted = std::min(size, sizeof(data));
    const int n = file.read(data, wanted);
    file.close();
    if (size == 0) return {};
    if (n < 0 || static_cast<size_t>(n) != wanted) continue;
    const auto slot = progress_record::decode(data, size);
    if (slot.kind != progress_record::SlotKind::Invalid) return slot;
  }
  LOG_ERR(moduleName, "Unreadable progress record: %s", path.c_str());
  if (unreadable) *unreadable = true;
  return {};
}

inline bool copyProgress(const progress_record::Slot& slot, Progress& progress) {
  if (slot.kind == progress_record::SlotKind::Invalid) return false;
  const auto& f = slot.fields;
  progress = {f.spineIndex,        f.pageNumber == UINT16_MAX ? 0 : f.pageNumber,
              f.pageCount,         f.hasPageCount,
              f.visibleTextOffset, f.hasVisibleTextOffset,
              f.offsetCountsImageText};
  return true;
}

// Read one explicit file (used when importing a legacy snapshot).
inline bool readProgressFile(const char* moduleName, const std::string& path, Progress& progress) {
  return copyProgress(readProgressSlot(moduleName, path), progress);
}

enum class ProgressRead : uint8_t { Loaded, Missing, Unreadable };

inline ProgressRead readProgressPath(const std::string& path, Progress& progress, const char* moduleName = "ERS") {
  bool primaryUnreadable = false;
  bool backupUnreadable = false;
  const auto primary = readProgressSlot(moduleName, path, &primaryUnreadable);
  const auto backup = readProgressSlot(moduleName, path + ".bak", &backupUnreadable);
  const auto newest = progress_record::newest(primary, backup);
  if (newest != progress_record::NONE &&
      copyProgress(newest == progress_record::PRIMARY ? primary : backup, progress)) {
    return ProgressRead::Loaded;
  }
  return primaryUnreadable || backupUnreadable ? ProgressRead::Unreadable : ProgressRead::Missing;
}

inline bool loadProgressPath(const std::string& path, Progress& progress, const char* moduleName = "ERS") {
  return readProgressPath(path, progress, moduleName) == ProgressRead::Loaded;
}

inline bool loadProgress(const Epub& epub, Progress& progress, const char* moduleName = "ERS") {
  return loadProgressPath(epub.getCachePath() + "/progress.bin", progress, moduleName);
}

// Saves a position into the older slot of the book's cache directory. Writing progress.bin any other way would lose to
// a newer slot beside it. Returns true on success.
inline bool saveProgressFields(const std::string& bookPath, const std::string& cachePath,
                               const progress_record::Fields& fields) {
  const std::string path = cachePath + "/progress.bin";
  const std::string backupPath = path + ".bak";
  const auto primary = readProgressSlot("ERS", path);
  bool backupUnreadable = false;
  const auto backup = readProgressSlot("ERS", backupPath, &backupUnreadable);
  const auto newest = progress_record::newest(primary, backup);
  if (newest != progress_record::NONE &&
      progress_record::sameFields(newest == progress_record::PRIMARY ? primary.fields : backup.fields, fields))
    return true;
  uint8_t record[progress_record::RECORD_BYTES];
  progress_record::encode(fields, progress_record::nextProgressSeq(primary, backup, fields), record);
  const auto& target = progress_record::target(primary, backup) == progress_record::PRIMARY ? path : backupPath;
  if (!writeFileInPlace("ERS", target.c_str(), record, sizeof(record))) return false;
  // Neither slot told its sequence number: should the other one read well again later, it must not beat this save.
  if (newest == progress_record::NONE && backupUnreadable &&
      !writeFileInPlace("ERS", backupPath.c_str(), record, sizeof(record))) {
    LOG_ERR("ERS", "Could not replace unreadable %s", backupPath.c_str());
  }
  ProgressBookIterator::rememberPath(bookPath, cachePath);
  return true;
}

// Persists reader progress for an EPUB to its cache directory. Returns true on success.
inline bool saveProgress(Epub& epub, int spineIndex, int pageNumber, int pageCount,
                         const std::optional<uint32_t> visibleTextOffset = std::nullopt) {
  if (spineIndex < 0 || spineIndex > 0xFFFF || pageNumber < 0 || pageNumber > 0xFFFF || pageCount < 0 ||
      pageCount > 0xFFFF) {
    LOG_ERR("ERS", "Progress values out of range: spine=%d page=%d count=%d", spineIndex, pageNumber, pageCount);
    return false;
  }
  const progress_record::Fields fields{static_cast<uint16_t>(spineIndex), static_cast<uint16_t>(pageNumber),
                                       static_cast<uint16_t>(pageCount),  true,
                                       visibleTextOffset.value_or(0),     visibleTextOffset.has_value()};
  return saveProgressFields(epub.getPath(), epub.getCachePath(), fields);
}

}  // namespace EpubReaderUtils
