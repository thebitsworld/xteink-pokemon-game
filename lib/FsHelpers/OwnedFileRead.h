#pragma once

#include <Arduino.h>
#include <Logging.h>

#include "OwnedFileSwap.h"

namespace OwnedFileSwap {
enum class ReadResult : uint8_t { Loaded, Missing, Unreadable };

// Reads up to `capacity` bytes, `minimum` at least. A file (or its backup) that is there but does not read is
// Unreadable, after a second try: a card read can fail once in passing. An empty file counts as missing.
inline ReadResult read(const char* tag, const std::string& path, uint8_t* data, const size_t capacity,
                       const size_t minimum, size_t& length) {
  length = 0;
  if (!Storage.exists(path.c_str()) && !Storage.exists((path + ".bak").c_str())) return ReadResult::Missing;
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (attempt > 0) delay(10);
    if (!recover(path)) continue;
    HalFile file;
    if (!Storage.openFileForRead(tag, path, file)) continue;
    const size_t size = file.fileSize();
    const int n = file.read(data, capacity);
    file.close();
    if (size == 0) return ReadResult::Missing;
    if (n < 0 || static_cast<size_t>(n) < minimum) continue;
    length = static_cast<size_t>(n);
    return ReadResult::Loaded;
  }
  LOG_ERR(tag, "Unreadable: %s", path.c_str());
  return ReadResult::Unreadable;
}
}  // namespace OwnedFileSwap
