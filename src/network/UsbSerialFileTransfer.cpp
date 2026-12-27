#include "UsbSerialFileTransfer.h"

#include <FilePublication.h>
#include <Memory.h>
#include <SyncJsonAllocator.h>
#include <TransferWriteCheckpoint.h>

#include "ProtectedPaths.h"
#include "UsbProgressSync.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"

extern GfxRenderer renderer;

#include <AppVersion.h>
#include <Arduino.h>
#include <BookKey.h>
#include <FsHelpers.h>
#include <HalStorage.h>
#include <LibraryBuilder.h>
#include <Logging.h>
#include <SdCardFontSystem.h>
#include <esp_heap_caps.h>
#include <esp_rom_crc.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <algorithm>
#include <cmath>
#include <atomic>
#include <cstring>
#include <memory>
#include <string>

#include "BluetoothInput.h"
#include "HalTiltSensor.h"
#if defined(FREEINK_DEVICE_METALIO_PLUS) && FREEINK_DEVICE_METALIO_PLUS
#include <BoardMetalioPlus.h>
#include <MetalioPlusBoard.h>

#include "activities/RenderLock.h"
#include "platform/PlusBattery.h"
#include "platform/PlusClean.h"
#include "platform/PlusScreenWipe.h"
#include "platform/PlusHeadset.h"
#include "platform/PlusAudio.h"
#include "platform/PlusBtUart.h"
#include <driver/gpio.h>
#include <esp_timer.h>
#include "platform/PlusVcom.h"
#endif
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "activities/boot_sleep/ImageFolderIndex.h"
#include "util/BookCacheUtils.h"
#include "util/BookMoveUtils.h"

#if defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO && !ARDUINO_USB_MODE && !defined(SIMULATOR)
#define CROSSINK_USB_RX_OVERFLOW_ENABLED
#include <USBCDC.h>
#endif

namespace UsbSerialFileTransfer {
namespace {

constexpr uint8_t CMD_MAGIC[] = {'C', 'M', 'N', 'D'};
constexpr uint8_t ACK = 0x06;
constexpr size_t SERIAL_CHUNK_SIZE = 256;
constexpr size_t FILE_BUFFER_SIZE = 4096;
constexpr size_t PATH_BUFFER_SIZE = 256;
constexpr size_t LINE_BUFFER_SIZE = 80;
constexpr size_t REMOVE_RECURSIVE_MAX_DEPTH = 8;
constexpr uint32_t SHORT_TIMEOUT_MS = 1000;
constexpr uint32_t HEADER_TIMEOUT_MS = 2000;
constexpr uint32_t CHUNK_TIMEOUT_MS = 45000;
constexpr uint32_t WRITE_TIMEOUT_MS = 1000;
constexpr const char* TEMP_UPLOAD_PATH = FilePublication::USB_SERIAL_STAGE;
constexpr const char* INTERNAL_DIR = "/.crosspoint";
constexpr const char* HIDDEN_ITEMS[] = {"System Volume Information", "XTCache"};

#ifndef CROSSINK_FIRMWARE_DEVICE_TYPE
#define CROSSINK_FIRMWARE_DEVICE_TYPE "unknown"
#endif

uint8_t commandMatchPos = 0;
char lineBuffer[LINE_BUFFER_SIZE] = {};
size_t lineBufferPos = 0;
uint8_t transferBuffer[SERIAL_CHUNK_SIZE];
// Set once per process() call from the caller's screen context; read by every command handler.
bool fileTransferAllowed = false;
std::string usbResumeBook;
uint32_t usbBookSession = 0;
bool usbSessionAtHome = false;

#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
std::atomic<uint32_t> rxDroppedBytes{0};

void onCdcEvent(void*, esp_event_base_t, int32_t eventId, void* eventData) {
  if (eventId != ARDUINO_USB_CDC_RX_OVERFLOW_EVENT || !eventData) return;
  const auto* const data = static_cast<const arduino_usb_cdc_event_data_t*>(eventData);
  rxDroppedBytes.fetch_add(static_cast<uint32_t>(data->rx_overflow.dropped_bytes), std::memory_order_relaxed);
}
#endif

// Only native USB exposes the CDC overflow event used to reject incomplete uploads.
#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
uint32_t rxOverflowCount() { return rxDroppedBytes.load(std::memory_order_relaxed); }

bool rxOverflowedSince(const uint32_t snapshot, uint32_t& dropped) {
  const uint32_t current = rxOverflowCount();
  if (current == snapshot) return false;
  dropped = current - snapshot;
  return true;
}

void writeRxOverflowError(const uint32_t snapshot) {
  uint32_t dropped = 0;
  (void)rxOverflowedSince(snapshot, dropped);
  logSerial.printf("ERR:rx_overflow:dropped=%lu\n", static_cast<unsigned long>(dropped));
}
#endif

bool writeRaw(const uint8_t* data, size_t length) {
  if (length == 0) return true;
  size_t sent = 0;
  const unsigned long started = millis();
  while (sent < length) {
    const size_t written = logSerial.write(data + sent, length - sent);
    serviceSerialTx();
    if (written > length - sent) break;
    sent += written;
    if (sent == length) return true;
    if (millis() - started >= WRITE_TIMEOUT_MS) break;
    vTaskDelay(1);
  }
  LOG_ERR("USB", "Serial write incomplete: %zu/%zu bytes", sent, length);
  return false;
}

bool writeLine(const char* line) { return writeRaw(reinterpret_cast<const uint8_t*>(line), strlen(line)); }

bool writeAck() { return writeRaw(&ACK, 1); }

uint32_t readLe32(const uint8_t* data) {
  return static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8) |
         (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[3]) << 24);
}

bool writeLe32(uint32_t value) {
  uint8_t data[4] = {static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8), static_cast<uint8_t>(value >> 16),
                     static_cast<uint8_t>(value >> 24)};
  return writeRaw(data, sizeof(data));
}

bool readExact(uint8_t* buffer, size_t length, uint32_t timeoutMs, size_t* receivedOut = nullptr,
               const char* busyKind = nullptr) {
  size_t received = 0;
  const unsigned long deadline = millis() + timeoutMs;
  unsigned long nextBusyAt = millis() + 3000;
  while (received < length) {
    // An ACK can still be queued when the host starts waiting for it. Keep
    // native USB moving instead of relying on the next BUSY message to flush it.
    serviceSerialTx();
    const int available = logSerial.available();
    if (available > 0) {
      const size_t wanted = std::min(length - received, static_cast<size_t>(available));
      const size_t bytesRead = logSerial.read(buffer + received, wanted);
      if (bytesRead > 0 && bytesRead <= wanted) {
        received += bytesRead;
        nextBusyAt = millis() + 3000;
        continue;
      }
    }

    if (static_cast<long>(millis() - deadline) >= 0) {
      if (receivedOut) *receivedOut = received;
      return false;
    }

    if (busyKind && static_cast<long>(millis() - nextBusyAt) >= 0) {
      logSerial.printf("BUSY:%s:%lu/%lu\n", busyKind, static_cast<unsigned long>(received),
                       static_cast<unsigned long>(length));
      nextBusyAt = millis() + 5000;
    }

    // USB transfers run on the Arduino loop task, which is intentionally not
    // subscribed to the task watchdog. Block for a tick so priority-0 idle tasks run.
    vTaskDelay(1);
  }
  if (receivedOut) *receivedOut = received;
  return true;
}

bool readPath(char* output, size_t outputSize) {
  uint8_t lenBytes[2];
  if (!readExact(lenBytes, sizeof(lenBytes), SHORT_TIMEOUT_MS)) {
    writeLine("ERR:path_len\n");
    return false;
  }

  const uint16_t pathLen = static_cast<uint16_t>(lenBytes[0] | (lenBytes[1] << 8));
  if (pathLen == 0 || pathLen >= outputSize) {
    writeLine("ERR:path_too_long\n");
    return false;
  }

  if (!readExact(reinterpret_cast<uint8_t*>(output), pathLen, HEADER_TIMEOUT_MS)) {
    writeLine("ERR:path_read\n");
    return false;
  }
  output[pathLen] = '\0';
  return true;
}

bool normalizeSerialPath(const char* inputPath, char* output, size_t outputSize) {
  if (outputSize == 0) return false;

  std::string path = inputPath && inputPath[0] ? inputPath : "/";
  if (path == "/sdcard") {
    path = "/";
  } else if (path.rfind("/sdcard/", 0) == 0) {
    path.erase(0, 7);
  }

  std::string normalized = FsHelpers::normalisePath(path);
  if (normalized.empty()) {
    normalized = "/";
  } else if (normalized.front() != '/') {
    normalized.insert(normalized.begin(), '/');
  }
  while (normalized.size() > 1 && normalized.back() == '/') {
    normalized.pop_back();
  }

  if (normalized.size() >= outputSize) {
    writeLine("ERR:path_too_long\n");
    return false;
  }

  strncpy(output, normalized.c_str(), outputSize);
  output[outputSize - 1] = '\0';
  return true;
}

bool isProtectedPathSegment(const char* name) {
  return (!SETTINGS.showHiddenFiles && name[0] == '.') ||
         std::any_of(HIDDEN_ITEMS, HIDDEN_ITEMS + std::size(HIDDEN_ITEMS),
                     [name](const char* item) { return strcmp(name, item) == 0; });
}

bool isProtectedPath(const char* path) {
  if (!path || protectedpaths::isSensitivePath(path, false, true)) return true;

  int start = 0;
  const int length = strlen(path);
  while (start < length) {
    if (path[start] == '/') {
      start++;
      continue;
    }

    int end = start;
    while (end < length && path[end] != '/') {
      end++;
    }

    char segment[PATH_BUFFER_SIZE];
    const int segmentLen = end - start;
    if (segmentLen <= 0 || static_cast<size_t>(segmentLen) >= sizeof(segment)) {
      return true;
    }
    memcpy(segment, path + start, segmentLen);
    segment[segmentLen] = '\0';

    if (isProtectedPathSegment(segment)) {
      return true;
    }

    start = end + 1;
  }
  return false;
}

bool parentPath(const char* path, char* output, size_t outputSize) {
  const char* lastSlash = strrchr(path, '/');
  if (!lastSlash || lastSlash == path) {
    if (outputSize < 2) return false;
    strcpy(output, "/");
    return true;
  }

  const size_t length = lastSlash - path;
  if (length >= outputSize) return false;
  memcpy(output, path, length);
  output[length] = '\0';
  return true;
}

bool storageExistsOrRoot(const char* path) { return strcmp(path, "/") == 0 || Storage.exists(path); }

bool readNormalizedPath(char* output, size_t outputSize) {
  char rawPath[PATH_BUFFER_SIZE];
  return readPath(rawPath, sizeof(rawPath)) && normalizeSerialPath(rawPath, output, outputSize);
}

bool ensureFileTransferAllowed() {
  if (fileTransferAllowed) return true;
  writeLine("ERR:not_on_home\n");
  return false;
}

bool isDirectory(const char* path, bool& directory) {
  HalFile file = Storage.open(path);
  if (!file) return false;
  directory = file.isDirectory();
  file.close();
  return true;
}

void clearCachesForPath(const char* path) { clearBookCachePreservingUserState(path); }

bool removeRecursive(const char* path, size_t depth = 0) {
  if (isProtectedPath(path)) return false;
  if (depth > REMOVE_RECURSIVE_MAX_DEPTH) {
    LOG_ERR("USB", "Remove failed: directory nesting too deep at %s", path);
    return false;
  }

  HalFile file = Storage.open(path);
  if (!file) return false;

  if (!file.isDirectory()) {
    file.close();
    library::invalidateLibraryIndex("serial_delete");
    const bool removed = Storage.remove(path);
    if (removed) clearCachesForPath(path);
    return removed;
  }

  HalFile child = file.openNextFile();
  while (child) {
    char name[PATH_BUFFER_SIZE];
    child.getName(name, sizeof(name));
    child.close();

    std::string childPath(path);
    if (childPath.back() != '/') childPath += "/";
    childPath += name;

    if (!removeRecursive(childPath.c_str(), depth + 1)) {
      file.close();
      return false;
    }

    yield();
    child = file.openNextFile();
  }
  file.close();
  return Storage.rmdir(path);
}

bool handleStatus() {
  char reader[32]{};
  UsbProgressSync::readerId(reader, sizeof(reader));
  char response[224];
  snprintf(response, sizeof(response),
           "STATUS:protocol=1,progress_sync=1,sync_extras=1,sync_book_scope=1,sync_current=1,sync_reader=%s,device=%s,"
           "firmware=%s,"
           "free=%u,largest=%u\n",
           reader, CROSSINK_FIRMWARE_DEVICE_TYPE, AppVersion::version(), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  return writeLine(response);
}

void handleList() {
  char path[PATH_BUFFER_SIZE];
  if (!readNormalizedPath(path, sizeof(path))) return;
  if (!ensureFileTransferAllowed()) return;
  if (isProtectedPath(path)) {
    writeLine("ERR:protected_path\n");
    return;
  }

  HalFile root = Storage.open(path);
  if (!root) {
    writeLine("ERR:opendir\n");
    return;
  }
  if (!root.isDirectory()) {
    root.close();
    writeLine("ERR:not_directory\n");
    return;
  }
  root.close();

  if (!FsHelpers::directoryCanBeEnumerated(path)) {
    writeLine("ERR:list_failed\n");
    return;
  }

  root = Storage.open(path);
  if (!root) {
    writeLine("ERR:opendir\n");
    return;
  }

  logSerial.printf("DIR:%s\n", path);
  HalFile file = root.openNextFile();
  while (file) {
    char name[PATH_BUFFER_SIZE];
    file.getName(name, sizeof(name));
    if (!isProtectedPathSegment(name)) {
      if (file.isDirectory()) {
        logSerial.printf("d|%s\n", name);
      } else {
        logSerial.printf("f|%s|%lu|0\n", name, static_cast<unsigned long>(file.size()));
      }
    }
    file.close();
    yield();
    file = root.openNextFile();
  }
  if (FsHelpers::directoryIterationFailed(root)) {
    LOG_ERR("USB", "Directory listing failed before EOF: %s", path);
    root.close();
    writeLine("ERR:list_failed\n");
    return;
  }
  root.close();
  writeLine("END\n");
}

void handleMkdir() {
  char path[PATH_BUFFER_SIZE];
  if (!readNormalizedPath(path, sizeof(path))) return;
  if (!ensureFileTransferAllowed()) return;
  if (isProtectedPath(path)) {
    writeLine("ERR:protected_path\n");
    return;
  }

  const std::string parentDirectory = FsHelpers::extractFolderPath(path);
  std::string rollbackBoundary = parentDirectory;
  while (rollbackBoundary != "/" && !Storage.exists(rollbackBoundary.c_str())) {
    rollbackBoundary = FsHelpers::extractFolderPath(rollbackBoundary);
  }

  const bool created = Storage.mkdir(path, true);
  if (created || Storage.exists(path)) {
    if (created) {
      const auto visibility = FsHelpers::directoryEntryVisibility(parentDirectory.c_str(), path);
      if (visibility != FsHelpers::DirectoryEntryVisibility::Visible) {
        if (visibility == FsHelpers::DirectoryEntryVisibility::Missing) {
          std::string rollbackPath = path;
          while (rollbackPath != rollbackBoundary) {
            Storage.rmdir(rollbackPath.c_str());
            rollbackPath = FsHelpers::extractFolderPath(rollbackPath);
          }
        }
        writeLine("ERR:mkdir_not_visible\n");
        return;
      }
      ImageFolderIndex::invalidateForPath(path);
      sdFontSystem.markRegistryDirtyForPath(path);
    }
    writeLine("OK\n");
  } else {
    writeLine("ERR:mkdir_failed\n");
  }
}

void handleWrite() {
#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
  const uint32_t rxOverflowAtStart = rxOverflowCount();
#endif
  char path[PATH_BUFFER_SIZE];
  if (!readNormalizedPath(path, sizeof(path))) return;
#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
  if (rxOverflowCount() != rxOverflowAtStart) {
    writeRxOverflowError(rxOverflowAtStart);
    return;
  }
#endif

  uint8_t sizeBytes[4];
  if (!readExact(sizeBytes, sizeof(sizeBytes), HEADER_TIMEOUT_MS)) {
    writeLine("ERR:size\n");
    return;
  }
  const uint32_t expectedSize = readLe32(sizeBytes);

#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
  if (rxOverflowCount() != rxOverflowAtStart) {
    writeRxOverflowError(rxOverflowAtStart);
    return;
  }
#endif

  if (!ensureFileTransferAllowed()) return;
  if (strcmp(path, "/") == 0 || isProtectedPath(path) || protectedpaths::isSensitivePath(path, true, true)) {
    writeLine("ERR:protected_path\n");
    return;
  }

  char parent[PATH_BUFFER_SIZE];
  if (!parentPath(path, parent, sizeof(parent)) || isProtectedPath(parent)) {
    writeLine("ERR:invalid_path\n");
    return;
  }
  if (!Storage.mkdir(parent, true) && !storageExistsOrRoot(parent)) {
    writeLine("ERR:mkdir_failed\n");
    return;
  }

  bool existingIsDirectory = false;
  if (Storage.exists(path) && isDirectory(path, existingIsDirectory) && existingIsDirectory) {
    writeLine("ERR:is_directory\n");
    return;
  }

  Storage.mkdir(INTERNAL_DIR, true);
  Storage.remove(TEMP_UPLOAD_PATH);

  HalFile file;
  if (!Storage.openFileForWrite("USB", TEMP_UPLOAD_PATH, file)) {
    writeLine("ERR:fopen\n");
    return;
  }

  auto fileBuffer = std::unique_ptr<uint8_t[]>(new (std::nothrow) uint8_t[FILE_BUFFER_SIZE]);
  if (!fileBuffer) {
    file.close();
    Storage.remove(TEMP_UPLOAD_PATH);
    writeLine("ERR:oom\n");
    return;
  }
  size_t fileBufferPos = 0;
  uint32_t bytesAccepted = 0;
  auto flushFileBuffer = [&]() {
    if (fileBufferPos == 0) return true;
    const size_t bytesToWrite = fileBufferPos;
    logSerial.printf("BUSY:write:%lu\n", static_cast<unsigned long>(bytesAccepted));
    const bool written = FsHelpers::writeAndCheckpoint(file, fileBuffer.get(), bytesToWrite);
    fileBufferPos = 0;
    return written;
  };

  if (!writeLine("READY\n")) {
    file.close();
    Storage.remove(TEMP_UPLOAD_PATH);
    return;
  }

  uint32_t crc = 0;
  uint32_t remaining = expectedSize;
  while (remaining > 0) {
    const size_t want = std::min(static_cast<uint32_t>(sizeof(transferBuffer)), remaining);
    size_t received = 0;
    if (!readExact(transferBuffer, want, CHUNK_TIMEOUT_MS, &received, "read")) {
      file.close();
      Storage.remove(TEMP_UPLOAD_PATH);
      logSerial.printf("ERR:timeout:%lu/%lu\n", static_cast<unsigned long>(received), static_cast<unsigned long>(want));
      return;
    }

#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
    if (rxOverflowCount() != rxOverflowAtStart) {
      file.close();
      Storage.remove(TEMP_UPLOAD_PATH);
      writeRxOverflowError(rxOverflowAtStart);
      return;
    }
#endif

    crc = esp_rom_crc32_le(crc, transferBuffer, static_cast<uint32_t>(want));
    if (fileBufferPos + want > FILE_BUFFER_SIZE && !flushFileBuffer()) {
      file.close();
      Storage.remove(TEMP_UPLOAD_PATH);
      writeLine("ERR:write\n");
      return;
    }
    memcpy(fileBuffer.get() + fileBufferPos, transferBuffer, want);
    fileBufferPos += want;
    remaining -= want;
    bytesAccepted += static_cast<uint32_t>(want);
    // The host waits for this chunk's ACK before sending more data, so commit
    // the bytes before acknowledging them instead of keeping them only in RAM.
    if (!flushFileBuffer()) {
      file.close();
      Storage.remove(TEMP_UPLOAD_PATH);
      writeLine("ERR:write\n");
      return;
    }
    if (remaining > 0 && !writeAck()) {
      file.close();
      Storage.remove(TEMP_UPLOAD_PATH);
      return;
    }
    yield();
  }

  if (!flushFileBuffer()) {
    file.close();
    Storage.remove(TEMP_UPLOAD_PATH);
    writeLine("ERR:write\n");
    return;
  }
  const bool synced = file.sync();
  const bool closed = file.close();
  if (!synced || !closed) {
    Storage.remove(TEMP_UPLOAD_PATH);
    writeLine("ERR:write\n");
    return;
  }

#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
  if (rxOverflowCount() != rxOverflowAtStart) {
    Storage.remove(TEMP_UPLOAD_PATH);
    writeRxOverflowError(rxOverflowAtStart);
    return;
  }
#endif

  if (expectedSize > 0) {
    // Tell the host the file is saved and ready for its separately written CRC.
    if (!writeAck()) {
      Storage.remove(TEMP_UPLOAD_PATH);
      return;
    }
  }

  uint8_t crcBytes[4];
  size_t crcBytesReceived = 0;
  if (!readExact(crcBytes, sizeof(crcBytes), CHUNK_TIMEOUT_MS, &crcBytesReceived, "checksum")) {
    LOG_ERR("USB", "CRC read timed out after %zu/%zu bytes", crcBytesReceived, sizeof(crcBytes));
    Storage.remove(TEMP_UPLOAD_PATH);
    writeLine("ERR:crc_missing\n");
    return;
  }

  const uint32_t expectedCrc = readLe32(crcBytes);
  if (crc != expectedCrc) {
    Storage.remove(TEMP_UPLOAD_PATH);
    logSerial.printf("ERR:crc:expected=%08lX,actual=%08lX,bytes=%lu\n", static_cast<unsigned long>(expectedCrc),
                     static_cast<unsigned long>(crc), static_cast<unsigned long>(expectedSize));
    return;
  }

  library::invalidateLibraryIndex("serial_write");
  sdFontSystem.markRegistryDirtyForPath(path);
  if (!FilePublication::publish(TEMP_UPLOAD_PATH, path)) {
    Storage.remove(TEMP_UPLOAD_PATH);
    writeLine("ERR:rename_failed\n");
    return;
  }

  if (!clearBookCachePreservingUserState(path, true)) {
    LOG_ERR("USB", "File saved but cache refresh failed: %s", path);
    writeLine("ERR:cache_refresh_failed\n");
    return;
  }
  ImageFolderIndex::invalidateForPath(path);
  sdFontSystem.markRegistryDirtyForPath(path);
  writeLine("OK\n");
}

void handleRemove() {
  char path[PATH_BUFFER_SIZE];
  if (!readNormalizedPath(path, sizeof(path))) return;
  if (!ensureFileTransferAllowed()) return;
  if (strcmp(path, "/") == 0 || isProtectedPath(path) || protectedpaths::isSensitivePath(path, true, true)) {
    writeLine("ERR:protected_path\n");
    return;
  }
  if (!Storage.exists(path)) {
    writeLine("ERR:not_found\n");
    return;
  }

  sdFontSystem.markRegistryDirtyForPath(path);
  if (removeRecursive(path)) {
    ImageFolderIndex::invalidateForPath(path);
    sdFontSystem.markRegistryDirtyForPath(path);
    writeLine("OK\n");
  } else {
    writeLine("ERR:remove_failed\n");
  }
}

void handleRename() {
  char src[PATH_BUFFER_SIZE];
  char dst[PATH_BUFFER_SIZE];
  if (!readNormalizedPath(src, sizeof(src))) return;
  if (!readNormalizedPath(dst, sizeof(dst))) return;
  if (!ensureFileTransferAllowed()) return;

  if (strcmp(src, "/") == 0 || strcmp(dst, "/") == 0 || isProtectedPath(src) ||
      protectedpaths::isSensitivePath(src, true, true) || isProtectedPath(dst)) {
    writeLine("ERR:protected_path\n");
    return;
  }
  if (!Storage.exists(src)) {
    writeLine("ERR:not_found\n");
    return;
  }
  if (Storage.exists(dst)) {
    writeLine("ERR:target_exists\n");
    return;
  }

  char parent[PATH_BUFFER_SIZE];
  if (!parentPath(dst, parent, sizeof(parent)) || isProtectedPath(parent) || !storageExistsOrRoot(parent)) {
    writeLine("ERR:invalid_path\n");
    return;
  }

  // xteink-pokemon: a file keeps its reading progress, settings and recents entry (as the web rename and Folders);
  // a folder moves as before.
  bool sourceIsDirectory = false;
  if (isDirectory(src, sourceIsDirectory) && !sourceIsDirectory) {
    const auto migration = BookMoveUtils::renameFilePreservingBookState(src, dst);
    if (migration == BookMoveUtils::RenameMigrationResult::InvalidBookType) {
      writeLine("ERR:book_type\n");
      return;
    }
    if (migration == BookMoveUtils::RenameMigrationResult::DestinationStateExists) {
      writeLine("ERR:target_state_exists\n");
      return;
    }
    if (migration == BookMoveUtils::RenameMigrationResult::RolledBack) {
      writeLine("ERR:rename_failed\n");
      return;
    }
    library::invalidateLibraryIndex("serial_rename");
    ImageFolderIndex::invalidateForPath(src);
    sdFontSystem.markRegistryDirtyForPath(src);
    ImageFolderIndex::invalidateForPath(dst);
    sdFontSystem.markRegistryDirtyForPath(dst);
    writeLine(migration == BookMoveUtils::RenameMigrationResult::KeepRenamed ? "ERR:state_partly_moved\n" : "OK\n");
    return;
  }

  if (bookkey::moveFile(src, dst)) {
    library::invalidateLibraryIndex("serial_move");
    clearCachesForPath(src);
    if (!clearBookCachePreservingUserState(dst, true)) {
      LOG_ERR("USB", "File moved but cache refresh failed: %s", dst);
      writeLine("ERR:cache_refresh_failed\n");
      return;
    }
    ImageFolderIndex::invalidateForPath(src);
    sdFontSystem.markRegistryDirtyForPath(src);
    ImageFolderIndex::invalidateForPath(dst);
    sdFontSystem.markRegistryDirtyForPath(dst);
    writeLine("OK\n");
  } else {
    writeLine("ERR:rename_failed\n");
  }
}

void handleRead() {
  char path[PATH_BUFFER_SIZE];
  if (!readNormalizedPath(path, sizeof(path))) return;
  if (!ensureFileTransferAllowed()) return;
  if (strcmp(path, "/") == 0 || isProtectedPath(path) || protectedpaths::isSensitivePath(path, true, true)) {
    writeLine("ERR:protected_path\n");
    return;
  }

  bool directory = false;
  if (isDirectory(path, directory) && directory) {
    writeLine("ERR:is_directory\n");
    return;
  }

  HalFile file;
  if (!Storage.openFileForRead("USB", path, file)) {
    writeLine("ERR:fopen\n");
    return;
  }

  const uint64_t fileSize64 = file.fileSize64();
  if (fileSize64 > UINT32_MAX) {
    file.close();
    writeLine("ERR:too_large\n");
    return;
  }

  if (!writeLine("READY\n") || !writeLe32(static_cast<uint32_t>(fileSize64))) {
    file.close();
    return;
  }

  uint32_t crc = 0;
  while (file.available() > 0) {
    const int read = file.read(transferBuffer, sizeof(transferBuffer));
    if (read < 0) {
      file.close();
      writeLine("ERR:read\n");
      return;
    }
    if (read == 0) break;

    if (!writeRaw(transferBuffer, static_cast<size_t>(read))) {
      file.close();
      return;
    }
    crc = esp_rom_crc32_le(crc, transferBuffer, static_cast<uint32_t>(read));
    yield();
  }
  file.close();
  writeLe32(crc);
}

// JSON is framed and checksummed; chunk ACKs bound CDC receive-buffer use.
// The reader checkpoints through the same save path as its pulldown drawer.
// Closing the activity releases its SD handles before USB sync opens the EPUB.
void dispatchProgressSync(JsonVariantConst request, JsonDocument& response) {
  const char* operation = request["op"] | "";
  const bool starting = strcmp(operation, "begin_current") == 0;
  const bool gettingPath = strcmp(operation, "current_path") == 0;
  const bool resuming = strcmp(operation, "resume_current") == 0;
  if (starting || gettingPath || resuming) {
    char reader[32];
    if (!UsbProgressSync::readerId(reader, sizeof(reader)) || strcmp(reader, request["device_id"] | "") != 0) {
      response["error"] = "reader_changed";
      return;
    }
  }
  if (starting) {
    if (!activityManager.canSyncOpenEpubOverUsb()) {
      response["error"] = "no_open_book";
      return;
    }
    std::string path;
    if (!activityManager.closeOpenEpubForUsbSync(path)) {
      response["error"] = "checkpoint_failed";
      return;
    }
    usbResumeBook = std::move(path);
    usbSessionAtHome = false;
    if (++usbBookSession == 0) ++usbBookSession;
    response["session"] = usbBookSession;
    return;
  }
  if (gettingPath || resuming) {
    if (usbResumeBook.empty() || !fileTransferAllowed || !request["session"].is<uint32_t>() ||
        request["session"].as<uint32_t>() != usbBookSession) {
      response["error"] = "reader_changed";
      return;
    }
    if (gettingPath && !Storage.exists(usbResumeBook.c_str()) && FsHelpers::hasEpubExtension(APP_STATE.openEpubPath) &&
        Storage.exists(APP_STATE.openEpubPath.c_str())) {
      // The reader can move a newly finished book to Read during teardown.
      usbResumeBook = APP_STATE.openEpubPath;
    }
    if (gettingPath) {
      response["path"] = usbResumeBook;
    } else {
      if (!Storage.exists(usbResumeBook.c_str())) {
        response["error"] = "invalid_book";
        return;
      }
      activityManager.goToReader(std::move(usbResumeBook));
      usbResumeBook.clear();
      response["resumed"] = true;
    }
    return;
  }
  if (!fileTransferAllowed) {
    response["error"] = "sync_requires_home";
    return;
  }
  RenderLock lock;
  UsbProgressSync::handle(request, response, renderer);
}

bool handleProgressSync() {
  uint8_t lengthBytes[2];
  if (!readExact(lengthBytes, sizeof(lengthBytes), SHORT_TIMEOUT_MS)) {
    writeLine("ERR:sync_header\n");
    return false;
  }
  const size_t length = lengthBytes[0] | (lengthBytes[1] << 8);
  if (!activityManager.canSyncOpenEpubOverUsb() && !ensureFileTransferAllowed()) return false;
  if (!length || length > UsbProgressSync::MAX_REQUEST) {
    writeLine("ERR:sync_size\n");
    return false;
  }
  // Bounded, command-lifetime payloads belong on heap rather than the loop stack.
  auto input = makeUniqueNoThrow<uint8_t[]>(length + 1);
  if (!input) {
    LOG_ERR("USB", "Sync input allocation failed");
    writeLine("ERR:low_memory\n");
    return false;
  }
  if (!writeLine("READY\n")) return false;
  for (size_t at = 0; at < length;) {
    const size_t chunk = std::min(SERIAL_CHUNK_SIZE, length - at);
    if (!readExact(input.get() + at, chunk, CHUNK_TIMEOUT_MS) || !writeAck()) return false;
    at += chunk;
  }
  uint8_t checksum[4];
  if (!readExact(checksum, sizeof(checksum), SHORT_TIMEOUT_MS) ||
      readLe32(checksum) != esp_rom_crc32_le(0, input.get(), length)) {
    writeLine("ERR:sync_crc\n");
    return false;
  }
  input[length] = 0;
  SyncJsonAllocator allocator;
  JsonDocument request(&allocator);
  JsonDocument response(&allocator);
  if (deserializeJson(request, input.get(), length) || !request.is<JsonObject>()) {
    writeLine("ERR:sync_json\n");
    return false;
  }
  dispatchProgressSync(request.as<JsonVariantConst>(), response);
  const size_t size = measureJson(response);
  if (response.overflowed() || !size || size > UsbProgressSync::MAX_RESPONSE) {
    writeLine("ERR:sync_response_size\n");
    return true;
  }
  auto output = makeUniqueNoThrow<uint8_t[]>(size + 1);
  if (!output) {
    LOG_ERR("USB", "Sync output allocation failed");
    writeLine("ERR:low_memory\n");
    return true;
  }
  serializeJson(response, output.get(), size + 1);
  char header[24];
  snprintf(header, sizeof(header), "SYNC:%u\n", static_cast<unsigned>(size));
  if (!writeLine(header) || !writeRaw(output.get(), size)) return true;
  writeLe32(esp_rom_crc32_le(0, output.get(), size));
  return true;
}

ProcessResult handleCommand() {
  uint8_t subCommand = 0;
  if (!readExact(&subCommand, 1, SHORT_TIMEOUT_MS)) {
    writeLine("ERR:cmd\n");
    return ProcessResult::None;
  }

  if (subCommand == 'S') {
    const bool allowed = activityManager.canSyncOpenEpubOverUsb() || ensureFileTransferAllowed();
    return allowed && handleStatus() ? ProcessResult::SyncActivity : ProcessResult::None;
  }

  switch (subCommand) {
    case 'A':
      handleList();
      break;
    case 'K':
      handleMkdir();
      break;
    case 'W':
      handleWrite();
      break;
    case 'R':
      handleRemove();
      break;
    case 'N':
      handleRename();
      break;
    case 'T':
      handleRead();
      break;
    case 'P':
      return handleProgressSync() ? ProcessResult::SyncActivity : ProcessResult::None;
    default:
      writeLine("ERR:unknown_cmd\n");
      break;
  }
  return ProcessResult::None;
}

KeyRequest lastKeyRequest;
TapRequest lastTapRequest;
SwipeRequest lastSwipeRequest;

ProcessResult handleLine() {
  lineBuffer[lineBufferPos] = '\0';
  lineBufferPos = 0;

  if (strcmp(lineBuffer, "CMD:SCREENSHOT") == 0) {
    return ProcessResult::ScreenshotRequested;
  }
#if CROSSINK_SERIAL_INPUT
  // Test builds: press a button from the host (scripts/dev/serial_input.py), so a screen can be walked and
  // screenshotted without hands on the reader.
  if (strncmp(lineBuffer, "CMD:KEY:", 8) == 0) {
    const char* name = lineBuffer + 8;
    const char* colon = strchr(name, ':');
    const size_t length = colon ? static_cast<size_t>(colon - name) : strlen(name);
    if (length == 0 || length >= sizeof(lastKeyRequest.button)) return ProcessResult::None;
    memcpy(lastKeyRequest.button, name, length);
    lastKeyRequest.button[length] = '\0';
    lastKeyRequest.holdMs = colon ? static_cast<unsigned>(strtoul(colon + 1, nullptr, 10)) : 80;
    return ProcessResult::KeyRequested;
  }
  if (strcmp(lineBuffer, "CMD:HEAP") == 0) {
    // The heap as the radios see it: internal (8-bit and DMA-capable), PSRAM, whether Bluetooth is up, and the
    // least the render task's stack ever had free.
    char heap[224];
    snprintf(heap, sizeof(heap), "HEAP internal free %u largest %u min %u | dma free %u largest %u | psram free %u | bt %d | render stack spare %u\n",
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                  static_cast<unsigned>(heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)),
                  static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL)),
                  static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)), bt::running() ? 1 : 0,
                  activityManager.renderTask() ? static_cast<unsigned>(uxTaskGetStackHighWaterMark(activityManager.renderTask())) : 0);
    writeLine(heap);
    return ProcessResult::None;
  }
  // Test builds: print a text file from the card, hidden folders included (the reader's own logs, such as
  // /.crosspoint/library-scan-log.txt), between "CAT:BEGIN" and "CAT:END".
  if (strncmp(lineBuffer, "CMD:CAT:", 8) == 0) {
    HalFile file;
    if (!Storage.openFileForRead("USB", lineBuffer + 8, file)) {
      writeLine("CAT:ERR\n");
      return ProcessResult::None;
    }
    writeLine("CAT:BEGIN\n");
    while (file.available() > 0) {
      const int read = file.read(transferBuffer, sizeof(transferBuffer));
      if (read <= 0 || !writeRaw(transferBuffer, static_cast<size_t>(read))) break;
    }
    file.close();
    writeLine("\nCAT:END\n");
    return ProcessResult::None;
  }
#if defined(FREEINK_DEVICE_METALIO_PLUS) && FREEINK_DEVICE_METALIO_PLUS
  if (strcmp(lineBuffer, "CMD:IMU") == 0) {
    // xteink-pokemon: the accelerometer's board-frame sample (g), for calibrating its mount (HalTiltSensor).
    char line[96];
    if (!halTiltSensor.isAvailable()) {
      writeLine("IMU none\n");
      return ProcessResult::None;
    }
    halTiltSensor.wake();
    float ax = 0, ay = 0, az = 0;
    bool ok = false;
    for (int i = 0; i < 20 && !ok; ++i) {
      delay(15);
      ok = halTiltSensor.debugSample(ax, ay, az);
    }
    snprintf(line, sizeof(line), ok ? "IMU ax %.2f ay %.2f az %.2f\n" : "IMU read failed\n", ax, ay, az);
    writeLine(line);
    return ProcessResult::None;
  }
  if (strncmp(lineBuffer, "CMD:BTHS", 8) == 0) {
    // xteink-pokemon: Bluetooth headphones through the BH1098G (PlusHeadset), for trying the chip's mode 2 on a unit:
    // "CMD:BTHS SCAN", "CMD:BTHS CONNECT <12 hex>", "CMD:BTHS SPEAKER", "CMD:BTHS PLAY" (AT+PP=1 again: it toggles),
    // "CMD:BTHS" (status and the devices found).
    // The chip's lines appear in the log as "[BTHS] < ..." in test builds.
    const char* arg = lineBuffer + 8;
    while (*arg == ' ') ++arg;
    if (strcmp(arg, "SCAN") == 0) {
      plus_headset::startScan();
    } else if (strncmp(arg, "CONNECT ", 8) == 0) {
      plus_headset::Device d;
      snprintf(d.address, sizeof(d.address), "%s", arg + 8);
      plus_headset::connect(d);
    } else if (strcmp(arg, "SPEAKER") == 0) {
      plus_headset::useSpeaker();
    } else if (strcmp(arg, "PLAY") == 0) {
      plus_headset::playToggle();
    }
    static const char* const kLinks[] = {"speaker", "switching", "scanning", "ready", "connecting", "connected", "failed"};
    char line[160];
    const plus_headset::Device cur = plus_headset::current();
    snprintf(line, sizeof(line), "BTHS link %s headset %s %s round %d gaveup %d waiting %d\n",
             kLinks[static_cast<int>(plus_headset::link())], cur.address[0] ? cur.address : "-", cur.name,
             plus_headset::retryRound(), plus_headset::gaveUp() ? 1 : 0, plus_headset::waitingForSound() ? 1 : 0);
    writeLine(line);
    plus_headset::Device found[plus_headset::kMaxDevices];
    const int n = plus_headset::devices(found, plus_headset::kMaxDevices);
    for (int i = 0; i < n; ++i) {
      snprintf(line, sizeof(line), "BTHS dev %s %s\n", found[i].address, found[i].name);
      writeLine(line);
    }
    return ProcessResult::None;
  }
  if (strncmp(lineBuffer, "CMD:AUDIO", 9) == 0) {
    // xteink-pokemon: "CMD:AUDIO TONE [ms]" plays a 440 Hz tone through what plusaudio drives now (speaker, Bluetooth
    // headphones or USB-C earbuds) and reports whether it opened and what the I2S clock did; for the mode-2 bug.
    const char* arg = lineBuffer + 9;
    while (*arg == ' ') ++arg;
    char line[224];
    if (strncmp(arg, "TONE", 4) == 0) {
      const char* rest = arg + 4;
      const long ms = strtol(rest, nullptr, 10);
      const uint32_t total = static_cast<uint32_t>(plusaudio::kRate) * static_cast<uint32_t>(ms > 0 ? ms : 2000) / 1000;
      const unsigned long t0 = millis();
      const bool opened = plusaudio::open();
      size_t queued = 0;
      bool drained = false;
      if (opened) {
        int16_t block[256];
        uint32_t n = 0;
        while (n < total) {
          const size_t count = std::min<uint32_t>(256, total - n);
          for (size_t i = 0; i < count; ++i) {
            block[i] = static_cast<int16_t>(8000.0f * sinf(2.0f * 3.14159265f * 440.0f * (n + i) / plusaudio::kRate));
          }
          const size_t put = plusaudio::write(block, count, 500);
          queued += put;
          n += count;
          if (put < count) break;
        }
        drained = plusaudio::playFinish(3000);
      }
      uint32_t rx = 0, tx = 0;
      bool paced = false;
      plusaudio::debugCounts(rx, tx, paced);
      if (opened) plusaudio::close();
      snprintf(line, sizeof(line), "AUDIO tone open %d queued %u drained %d rx_blocks %u tx_frames %u tx_paced %d hs %s %lu ms\n",
               opened ? 1 : 0, static_cast<unsigned>(queued), drained ? 1 : 0,
               static_cast<unsigned>(rx),
               static_cast<unsigned>(tx), paced ? 1 : 0, plus_headset::connected() ? "connected" : "no",
               static_cast<unsigned long>(millis() - t0));
    } else if (strcmp(arg, "CHIPRESET") == 0) {
      // "CMD:AUDIO CHIPRESET": power-cycle the Bluetooth/audio chip (the vendor's BT reset), for a chip whose UART went
      // silent; the next audio open sets its mode again.
      const bool ok = plusaudio::resetChipPower();
      snprintf(line, sizeof(line), "AUDIO chip reset %s\n", ok ? "done" : "failed");
    } else if (strcmp(arg, "CLOCK") == 0) {
      // "CMD:AUDIO CLOCK": what PlusHeadset's clock watch sees now (plusaudio::clockRunning), to set beside PINS.
      snprintf(line, sizeof(line), "AUDIO clock %s (open %d)\n", plusaudio::clockRunning() ? "running" : "none",
               plusaudio::isOpen() ? 1 : 0);
    } else if (strcmp(arg, "PINS") == 0) {
      // Whether the audio chip drives the I2S clock at all now: edges on BCLK (GPIO42) and WS (GPIO43) over ~20 ms,
      // read as plain inputs while plusaudio is closed.
      if (plusaudio::isOpen()) {
        snprintf(line, sizeof(line), "AUDIO pins: plusaudio is open\n");
      } else {
        gpio_reset_pin(GPIO_NUM_42);
        gpio_reset_pin(GPIO_NUM_43);
        gpio_set_direction(GPIO_NUM_42, GPIO_MODE_INPUT);
        gpio_set_direction(GPIO_NUM_43, GPIO_MODE_INPUT);
        gpio_set_pull_mode(GPIO_NUM_42, GPIO_FLOATING);
        gpio_set_pull_mode(GPIO_NUM_43, GPIO_FLOATING);
        int lastB = gpio_get_level(GPIO_NUM_42), lastW = gpio_get_level(GPIO_NUM_43);
        unsigned edgesB = 0, edgesW = 0, highB = 0, samples = 0;
        const int64_t until = esp_timer_get_time() + 20000;
        while (esp_timer_get_time() < until) {
          const int b = gpio_get_level(GPIO_NUM_42), w = gpio_get_level(GPIO_NUM_43);
          edgesB += b != lastB;
          edgesW += w != lastW;
          highB += b;
          lastB = b;
          lastW = w;
          ++samples;
        }
        // Driven or floating: with the ESP's pull-down on, an undriven pin falls low.
        gpio_set_pull_mode(GPIO_NUM_42, GPIO_PULLDOWN_ONLY);
        gpio_set_pull_mode(GPIO_NUM_43, GPIO_PULLDOWN_ONLY);
        delayMicroseconds(200);
        const int pdB = gpio_get_level(GPIO_NUM_42), pdW = gpio_get_level(GPIO_NUM_43);
        gpio_set_pull_mode(GPIO_NUM_42, GPIO_FLOATING);
        gpio_set_pull_mode(GPIO_NUM_43, GPIO_FLOATING);
        snprintf(line, sizeof(line),
                 "AUDIO pins mode %d hs %s: bclk edges %u (high %u of %u) ws edges %u in 20 ms; pulled down: bclk %d ws %d\n",
                 bt_uart::CurrentMode(), plus_headset::connected() ? "connected" : "no", edgesB, highB, samples,
                 edgesW, pdB, pdW);
      }
    } else {
      snprintf(line, sizeof(line), "AUDIO usage: CMD:AUDIO TONE [ms] | CHIPRESET | PINS | CLOCK\n");
    }
    writeLine(line);
    return ProcessResult::None;
  }
  if (strcmp(lineBuffer, "CMD:BOARD") == 0) {
    // The Plus's board report (plus_bringup::boardLines): the TPS65185's factory VCOM, the VCOM in use and its source
    // (ble_chip / nvs_key / tps / fallback), the charger and the gauge; then the BLE chip's panel record.
    plus_bringup::boardLines([](const char* line) {
      writeLine("BOARD ");
      writeLine(line);
      writeLine("\n");
    });
    plus_vcom::reportLines([](const char* line) {
      writeLine("BOARD ");
      writeLine(line);
      writeLine("\n");
    });
    // The gauge's and the charger's registers as the battery page reads them (read-only).
    plus_battery::reportLines([](const char* line) {
      writeLine("BOARD ");
      writeLine(line);
      writeLine("\n");
    });
    return ProcessResult::None;
  }
  // xteink-pokemon: TPS65185 kick-back measurement, N runs (default 5). Prints each run and the spread; applies nothing.
  if (strncmp(lineBuffer, "CMD:VCOMMEASURE", 15) == 0) {
    int runs = lineBuffer[15] == ':' ? atoi(lineBuffer + 16) : 5;
    if (runs < 1) runs = 1;
    if (runs > 20) runs = 20;
    RenderLock lock;  // no page push in between: the measurement holds the rails and scans null frames
    namespace plus = freeink::metalio_plus;
    int okRuns = 0;
    uint32_t sum = 0;
    uint16_t lo = 0xFFFF, hi = 0;
    char line[200];
    for (int i = 0; i < runs; ++i) {
      plus::KickbackRun r;
      plus::measureVcomKickback(r);
      snprintf(line, sizeof(line),
               "KICKBACK run=%d ok=%d mv=%u vcom1=0x%02X vcom2=0x%02X int1=0x%02X frames=%u temp=%d%s %s\n", i + 1,
               r.ok ? 1 : 0, static_cast<unsigned>(r.mv), r.vcom1, r.vcom2, r.int1, static_cast<unsigned>(r.frames),
               r.tempC, r.tempRead ? "C" : "?", r.error ? r.error : "");
      writeLine(line);
      if (r.ok) {
        ++okRuns;
        sum += r.mv;
        if (r.mv < lo) lo = r.mv;
        if (r.mv > hi) hi = r.mv;
      }
      delay(300);
    }
    snprintf(line, sizeof(line), "KICKBACK done ok=%d/%d mean=%u min=%u max=%u spread=%u vcom_in_use=%u source=%s\n", okRuns,
             runs, okRuns ? static_cast<unsigned>(sum / okRuns) : 0u, okRuns ? lo : 0u, okRuns ? hi : 0u,
             okRuns ? static_cast<unsigned>(hi - lo) : 0u, static_cast<unsigned>(plus::vcomMv()),
             plus::vcomSourceName(plus::vcomSource()));
    writeLine(line);
    return ProcessResult::None;
  }
  // VCOM for trying by eye: CMD:VCOM:<mV> (1200-3000, RAM only, from the next panel power-up); CMD:VCOM:0 = back to
  // the chosen source after a restart only (setVcomMvCommand has no undo), so restart to leave.
  if (strncmp(lineBuffer, "CMD:VCOM:", 9) == 0) {
    const int mv = atoi(lineBuffer + 9);
    char line[96];
    if (mv >= 1200 && mv <= 3000) {
      freeink::metalio_plus::setVcomMvCommand(static_cast<uint16_t>(mv));
      snprintf(line, sizeof(line), "VCOM set mv=%u source=command (until restart)\n",
               static_cast<unsigned>(freeink::metalio_plus::vcomMv()));
    } else {
      snprintf(line, sizeof(line), "VCOM refused: %d (1200-3000)\n", mv);
    }
    writeLine(line);
    return ProcessResult::None;
  }
  // Automatic clean pass: CMD:CLEAN prints it, CMD:CLEAN:<budget>,<big> (per-mille, 0 = off) changes it until restart.
  if (strncmp(lineBuffer, "CMD:CLEAN", 9) == 0) {
    if (lineBuffer[9] == ':') {
      char* end = nullptr;
      const long budget = strtol(lineBuffer + 10, &end, 10);
      const long big = end && *end == ',' ? strtol(end + 1, nullptr, 10) : 0;
      plus_clean::setThresholds(static_cast<uint16_t>(budget < 0 ? 0 : budget > 60000 ? 60000 : budget),
                                static_cast<uint16_t>(big < 0 ? 0 : big > 60000 ? 60000 : big));
    }
    uint32_t weight, dirt, cleans;
    uint16_t budget, big;
    plus_clean::status(weight, dirt, cleans, budget, big);
    int8_t tempC = 0;
    const bool tempRead = freeink::metalio_plus::panelTemperatureC(tempC);
    char line[160];
    snprintf(line, sizeof(line), "CLEAN budget=%u big=%u last_weight=%u dirt=%u auto_cleans=%u panel_temp=%d%s\n",
             static_cast<unsigned>(budget), static_cast<unsigned>(big), static_cast<unsigned>(weight),
             static_cast<unsigned>(dirt), static_cast<unsigned>(cleans), tempC, tempRead ? "C" : "?");
    writeLine(line);
    return ProcessResult::None;
  }
  // Screen sweep (src/platform/PlusScreenWipe): CMD:SWEEP prints it, CMD:SWEEP:<bands>,<step>[,<direction>]
  // changes it until restart (bands 0: off; direction 0 the setting's, 1 top to bottom, 2 diagonal, 3 right to left).
  if (strncmp(lineBuffer, "CMD:SWEEP", 9) == 0) {
    if (lineBuffer[9] == ':') {
      char* end = nullptr;
      const long bands = strtol(lineBuffer + 10, &end, 10);
      char* end2 = nullptr;
      const long step = end && *end == ',' ? strtol(end + 1, &end2, 10) : plus_screen_wipe::kStepPhases;
      const long dir = end2 && *end2 == ',' ? strtol(end2 + 1, nullptr, 10) : 0;
      plus_screen_wipe::setShape(static_cast<uint8_t>(bands < 0 ? 0 : bands > 48 ? 48 : bands),
                                 static_cast<uint8_t>(step < 0 ? 0 : step > 20 ? 20 : step),
                                 static_cast<plus_screen_wipe::Direction>(dir < 0 || dir > 3 ? 0 : dir));
    }
    uint8_t bands, step;
    plus_screen_wipe::Direction direction;
    int lastAdded;
    plus_screen_wipe::shape(bands, step, direction, lastAdded);
    char line[112];
    snprintf(line, sizeof(line), "SWEEP bands=%u step=%u %s setting=%u last_wipe_phases=%d\n",
             static_cast<unsigned>(bands), static_cast<unsigned>(step),
             direction == plus_screen_wipe::Direction::TopDown       ? "top-down"
             : direction == plus_screen_wipe::Direction::Diagonal    ? "diagonal"
             : direction == plus_screen_wipe::Direction::RightToLeft ? "right-to-left"
                                                                     : "setting",
             static_cast<unsigned>(SETTINGS.plusScreenAnimation), lastAdded);
    writeLine(line);
    return ProcessResult::None;
  }
#endif
  if (strncmp(lineBuffer, "CMD:TAP:", 8) == 0) {
    char* end = nullptr;
    lastTapRequest.x = static_cast<int>(strtol(lineBuffer + 8, &end, 10));
    if (!end || *end != ',') return ProcessResult::None;
    lastTapRequest.y = static_cast<int>(strtol(end + 1, &end, 10));
    lastTapRequest.holdMs = (end && *end == ',') ? static_cast<int>(strtol(end + 1, nullptr, 10)) : 0;
    return ProcessResult::TapRequested;
  }
  if (strncmp(lineBuffer, "CMD:SWIPE:", 10) == 0) {
    int v[4] = {};
    const char* p = lineBuffer + 10;
    for (int i = 0; i < 4; ++i) {
      char* end = nullptr;
      v[i] = static_cast<int>(strtol(p, &end, 10));
      if (!end || end == p || (i < 3 && *end != ',')) return ProcessResult::None;
      p = end + 1;
    }
    lastSwipeRequest = {v[0], v[1], v[2], v[3]};
    return ProcessResult::SwipeRequested;
  }
#endif
  return ProcessResult::None;
}

}  // namespace

int relaySyncHttp(void* context, const char* method, const char* endpoint, const char* payload, const char* inputPath,
                  char* response, const size_t capacity, const char* outputPath) {
  auto& failed = *static_cast<bool*>(context);
  if (failed) return 0;
  const auto exchange = [&]() -> int {
    constexpr size_t MAX_HTTP_BYTES = 32768;
    if (!capacity || capacity > MAX_HTTP_BYTES || (response && outputPath)) return 0;
    FsFile source;
    ScopedCleanup closeSource{[&] { source.close(); }};
    if (inputPath && !Storage.openFileForRead("USBSync", inputPath, source)) return 0;
    const size_t length = inputPath ? source.size() : payload ? strlen(payload) : 0;
    if (length > MAX_HTTP_BYTES) return 0;
    SyncJsonAllocator allocator;
    JsonDocument descriptor(&allocator);
    descriptor["method"] = method;
    descriptor["endpoint"] = endpoint;
    descriptor["bytes"] = length;
    descriptor["max_response"] = response ? capacity - 1 : capacity;
    const size_t metaSize = measureJson(descriptor);
    // Reuse the existing foreground serial chunk buffer for metadata and file IO.
    if (descriptor.overflowed() || metaSize >= sizeof(transferBuffer)) return 0;
    serializeJson(descriptor, transferBuffer, sizeof(transferBuffer));
    char header[24];
    snprintf(header, sizeof(header), "HTTP:%u\n", static_cast<unsigned>(metaSize));
    if (!writeLine(header) || !writeRaw(transferBuffer, metaSize)) return 0;
    uint32_t crc = esp_rom_crc32_le(0, transferBuffer, metaSize);
    uint8_t ack;
    if (!readExact(&ack, 1, SHORT_TIMEOUT_MS) || ack != ACK) return 0;
    descriptor.clear();
    for (size_t at = 0; at < length;) {
      const size_t chunk = std::min(sizeof(transferBuffer), length - at);
      if (inputPath) {
        if (source.read(transferBuffer, chunk) != static_cast<int>(chunk)) return 0;
      } else {
        memcpy(transferBuffer, payload + at, chunk);
      }
      crc = esp_rom_crc32_le(crc, transferBuffer, chunk);
      if (!writeRaw(transferBuffer, chunk) || !readExact(&ack, 1, SHORT_TIMEOUT_MS) || ack != ACK) return 0;
      at += chunk;
    }
    if (inputPath && !source.close()) return 0;
    if (!writeLe32(crc)) return 0;
    // Response header: HTTP status (u16 LE), bytes (u32 LE). The CRC covers
    // both header and body so a damaged status cannot acknowledge an upload.
    uint8_t reply[6];
    if (!readExact(reply, sizeof(reply), CHUNK_TIMEOUT_MS)) return 0;
    const unsigned status = reply[0] | (reply[1] << 8);
    const size_t size = readLe32(reply + 2);
    if ((status != 0 && (status < 100 || status > 599)) || size > (response ? capacity - 1 : capacity)) return 0;
    crc = esp_rom_crc32_le(0, reply, sizeof(reply));
    FsFile target;
    std::string outputStagePath;
    bool outputStagePrepared = false;
    bool outputPublished = false;
    bool targetClosed = false;
    ScopedCleanup closeTarget{[&] {
      if (target && !targetClosed && !target.close()) LOG_ERR("USBSync", "Could not close relay output stage");
      if (outputStagePrepared && !outputPublished && !Storage.remove(outputStagePath.c_str()))
        LOG_ERR("USBSync", "Could not remove incomplete relay output stage");
    }};
    if (outputPath && status == 200) {
      if (!FilePublication::recover() || !FilePublication::stagePath(outputPath, "usb-relay", outputStagePath))
        return 0;
      outputStagePrepared = true;
      if (!Storage.openFileForWrite("USBSync", outputStagePath, target)) return 0;
    }
    if (!writeAck()) return 0;
    for (size_t at = 0; at < size;) {
      const size_t chunk = std::min(sizeof(transferBuffer), size - at);
      if (!readExact(transferBuffer, chunk, CHUNK_TIMEOUT_MS)) return 0;
      crc = esp_rom_crc32_le(crc, transferBuffer, chunk);
      if (response) memcpy(response + at, transferBuffer, chunk);
      if (outputPath && status == 200 && !FsHelpers::writeAndCheckpoint(target, transferBuffer, chunk)) return 0;
      if (!writeAck()) return 0;
      at += chunk;
    }
    uint8_t checksum[4];
    if (!readExact(checksum, sizeof(checksum), SHORT_TIMEOUT_MS) || readLe32(checksum) != crc) return 0;
    if (response) response[size] = '\0';
    if (outputPath && status == 200) {
      const bool synced = target.sync();
      const bool closed = target.close();
      targetClosed = true;
      if (!synced || !closed || !FilePublication::publish(outputStagePath.c_str(), outputPath, true, false)) return 0;
      outputPublished = true;
    }
    return status;
  };
  const int status = exchange();
  if (!status) {
    LOG_ERR("USBSync", "HTTP relay interrupted");
    failed = true;
  }
  return status;
}

void registerUsbCdcOverflowHandler() {
#if defined(CROSSINK_USB_RX_OVERFLOW_ENABLED)
  logSerial.onEvent(onCdcEvent);
#endif
}

ProcessResult process(bool allowed) {
  UsbProgressSync::expireBookList(allowed);
  if (!usbResumeBook.empty()) {
    if (allowed)
      usbSessionAtHome = true;
    else if (usbSessionAtHome)
      usbResumeBook.clear();
  }
  if (!logSerial) return ProcessResult::None;
  fileTransferAllowed = allowed;

  while (logSerial.available() > 0) {
    const int byteValue = logSerial.read();
    if (byteValue < 0) break;

    const uint8_t byte = static_cast<uint8_t>(byteValue);
    if (byte == CMD_MAGIC[commandMatchPos]) {
      commandMatchPos++;
      if (commandMatchPos == sizeof(CMD_MAGIC)) {
        commandMatchPos = 0;
        lineBufferPos = 0;
        return handleCommand();
      }
    } else {
      commandMatchPos = byte == CMD_MAGIC[0] ? 1 : 0;
    }

    if (byte == '\n') {
      const ProcessResult result = handleLine();
      if (result != ProcessResult::None) return result;
      continue;
    }
    if (byte == '\r') continue;

    if (lineBufferPos + 1 < sizeof(lineBuffer)) {
      lineBuffer[lineBufferPos++] = static_cast<char>(byte);
    } else {
      lineBufferPos = 0;
    }
  }

  return ProcessResult::None;
}

const KeyRequest& keyRequest() { return lastKeyRequest; }
const TapRequest& tapRequest() { return lastTapRequest; }
const SwipeRequest& swipeRequest() { return lastSwipeRequest; }

}  // namespace UsbSerialFileTransfer
