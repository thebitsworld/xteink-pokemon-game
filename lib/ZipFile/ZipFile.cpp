#include "ZipFile.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <InflateStream.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

struct ZipInflateCtx {
  HalFile* file = nullptr;
  size_t fileRemaining = 0;
  uint8_t* readBuf = nullptr;
  size_t readBufSize = 0;
};

namespace {
constexpr uint16_t ZIP_METHOD_STORED = 0;
constexpr uint16_t ZIP_METHOD_DEFLATED = 8;
constexpr size_t ONE_SHOT_DEFLATE_MAX_COMPRESSED_BYTES = 32768;

// RAII zip: opens the zip if not already open, closes on destruction only if
// it performed the open.  Removes the wasOpen/close boilerplate from every method.
class ScopedOpenClose final {
 public:
  [[nodiscard]] explicit ScopedOpenClose(ZipFile& zf) : zf(zf), needsClose(!zf.isOpen()) {
    if (needsClose) ok = zf.open();
  }
  ~ScopedOpenClose() {
    if (needsClose && ok) zf.close();
  }
  ScopedOpenClose(const ScopedOpenClose&) = delete;
  ScopedOpenClose& operator=(const ScopedOpenClose&) = delete;
  ScopedOpenClose(ScopedOpenClose&&) = delete;
  ScopedOpenClose& operator=(ScopedOpenClose&&) = delete;
  explicit operator bool() const { return ok || !needsClose; }

 private:
  ZipFile& zf;
  bool needsClose = false;
  bool ok = true;  // true when zip was already open (no open() call needed)
};

constexpr uint32_t ZIP_CENTRAL_DIR_SIGNATURE = 0x02014b50;
constexpr size_t ZIP_CENTRAL_DIR_HEADER_SIZE = 46;
constexpr size_t ZIP_CENTRAL_DIR_CHUNK_SIZE = 2048;
constexpr size_t SD_SECTOR_SIZE = 512;
constexpr uint16_t ZIP_MAX_STORED_NAME_LEN = 255;  // callers pass a 256-byte name buffer

struct CentralDirEntry {
  uint32_t entryStart = 0;  // file offset of this entry's signature
  uint16_t method = 0;
  uint32_t crc32 = 0;
  uint32_t compressedSize = 0;
  uint32_t uncompressedSize = 0;
  uint16_t nameLen = 0;
  uint32_t localHeaderOffset = 0;
  bool nameStored = false;  // false when the name was too long and skipped
};

// Sequential reader for the ZIP central directory. The previous loops made
// ~13 locked SD calls per entry (nine 2-4 byte reads plus seeks); every chapter,
// image and stylesheet lookup scans this directory from the start, so large
// EPUBs paid that thousands of times per lookup. This reads 2 KiB chunks and
// parses entries from RAM; if the buffer cannot be allocated it falls back to
// one header read, one name read and one seek per entry. A directory already
// held in RAM is walked in place, by the same parser and without the card.
class CentralDirCursor final {
 public:
  CentralDirCursor(HalFile& file, const uint32_t offset, const ZipDirectoryCache* const cached = nullptr)
      : file(file), cached(cached) {
    if (!cached) {
      buf = makeUniqueNoThrow<uint8_t[]>(ZIP_CENTRAL_DIR_CHUNK_SIZE);
      if (!buf) LOG_ERR("ZIP", "Central directory buffer alloc failed; using unbuffered scan");
    }
    data = cached ? cached->bytes.get() : buf.get();
    restart(offset);
  }

  void restart(const uint32_t offset) {
    if (cached) {
      ok = offset >= cached->offset && offset - cached->offset <= cached->length;
      filePos = cached->offset + cached->length;
      fill = cached->length;
      off = ok ? offset - cached->offset : fill;
      return;
    }
    ok = file.seek(offset);
    filePos = offset;
    fill = 0;
    off = 0;
  }

  bool valid() const { return ok; }

  // File offset of the next unread entry.
  uint32_t position() const { return filePos - static_cast<uint32_t>(fill - off); }

  // Reads the next entry. `name` must hold ZIP_MAX_STORED_NAME_LEN + 1 bytes.
  // Returns false at the end of the directory or on a read/seek failure.
  bool next(CentralDirEntry& entry, char* name) {
    if (!ok) return false;
    entry.entryStart = position();
    uint8_t direct[ZIP_CENTRAL_DIR_HEADER_SIZE];
    const uint8_t* header = direct;
    if (data) {
      if (!ensure(ZIP_CENTRAL_DIR_HEADER_SIZE)) return false;
      header = data + off;
    } else if (!readDirect(direct, ZIP_CENTRAL_DIR_HEADER_SIZE)) {
      return false;
    }

    uint32_t signature = 0;
    uint16_t extraLen = 0;
    uint16_t commentLen = 0;
    memcpy(&signature, header, 4);
    if (signature != ZIP_CENTRAL_DIR_SIGNATURE) return false;
    memcpy(&entry.method, header + 10, 2);
    memcpy(&entry.crc32, header + 16, 4);
    memcpy(&entry.compressedSize, header + 20, 4);
    memcpy(&entry.uncompressedSize, header + 24, 4);
    memcpy(&entry.nameLen, header + 28, 2);
    memcpy(&extraLen, header + 30, 2);
    memcpy(&commentLen, header + 32, 2);
    memcpy(&entry.localHeaderOffset, header + 42, 4);
    if (data) off += ZIP_CENTRAL_DIR_HEADER_SIZE;

    entry.nameStored = entry.nameLen <= ZIP_MAX_STORED_NAME_LEN;
    if (entry.nameStored) {
      if (data) {
        if (!ensure(entry.nameLen)) return false;
        memcpy(name, data + off, entry.nameLen);
        off += entry.nameLen;
      } else if (!readDirect(reinterpret_cast<uint8_t*>(name), entry.nameLen)) {
        return false;
      }
      name[entry.nameLen] = '\0';
    } else if (!skip(entry.nameLen)) {
      return false;
    }
    // Like the old scan, report this entry even if its trailing fields cannot
    // be skipped; the failed seek ends the scan at the next call.
    skip(static_cast<size_t>(extraLen) + commentLen);
    return true;
  }

 private:
  // Makes `count` (<= chunk size) bytes available at data[off].
  bool ensure(const size_t count) {
    if (fill - off >= count) return true;
    if (cached) return false;
    memmove(buf.get(), buf.get() + off, fill - off);
    fill -= off;
    off = 0;
    while (fill < count) {
      // End on a sector boundary, so that every later chunk is one transfer of
      // whole sectors. A split sector costs SdFat another card command.
      size_t wanted = ZIP_CENTRAL_DIR_CHUNK_SIZE - fill;
      const size_t split = (filePos + wanted) % SD_SECTOR_SIZE;
      if (wanted > split) wanted -= split;
      const int got = file.read(buf.get() + fill, wanted);
      if (got <= 0) return false;
      fill += static_cast<size_t>(got);
      filePos += static_cast<uint32_t>(got);
    }
    return true;
  }

  bool readDirect(uint8_t* out, const size_t count) {
    if (count == 0) return true;
    const int got = file.read(out, count);
    if (got < 0 || static_cast<size_t>(got) != count) return false;
    filePos += static_cast<uint32_t>(count);
    return true;
  }

  bool skip(const size_t count) {
    const size_t buffered = fill - off;
    if (count <= buffered) {
      off += count;
      return true;
    }
    if (cached) {
      ok = false;
      return false;
    }
    const size_t rest = count - buffered;
    fill = 0;
    off = 0;
    if (!file.seekCur(static_cast<int64_t>(rest))) {
      ok = false;
      return false;
    }
    filePos += static_cast<uint32_t>(rest);
    return true;
  }

  HalFile& file;
  const ZipDirectoryCache* const cached;
  std::unique_ptr<uint8_t[]> buf;
  const uint8_t* data = nullptr;  // cached directory, buf, or null for unbuffered reads
  uint32_t filePos = 0;           // file offset just past the bytes in data
  size_t fill = 0;
  size_t off = 0;
  bool ok = true;
};

size_t zipFillCallback(void* vctx, const uint8_t** data) {
  auto* ctx = static_cast<ZipInflateCtx*>(vctx);
  if (ctx->fileRemaining == 0) return 0;

  const size_t toRead = ctx->fileRemaining < ctx->readBufSize ? ctx->fileRemaining : ctx->readBufSize;
  const int result = ctx->file->read(ctx->readBuf, toRead);
  if (result < 0) {
    LOG_ERR("ZIP", "Failed to read compressed data: %d", result);
    return 0;
  }
  const size_t bytesRead = static_cast<size_t>(result);
  ctx->fileRemaining -= bytesRead;

  *data = ctx->readBuf;
  return bytesRead;
}

size_t zipStreamFillCallback(void* vctx, const uint8_t** data) {
  auto* ctx = static_cast<ZipStreamInflateCtx*>(vctx);
  if (!ctx->file || ctx->fileRemaining == 0) return 0;

  const size_t toRead = ctx->fileRemaining < ctx->readBufSize ? ctx->fileRemaining : ctx->readBufSize;
  const int result = ctx->file->read(ctx->readBuf, toRead);
  if (result < 0) {
    LOG_ERR("ZIP", "Failed to read cooperative compressed data: %d", result);
    return 0;
  }
  const size_t bytesRead = static_cast<size_t>(result);
  ctx->fileRemaining -= bytesRead;

  *data = ctx->readBuf;
  return bytesRead;
}
}  // namespace

ZipFileStreamReader::~ZipFileStreamReader() { abort(); }

bool ZipFileStreamReader::begin(const std::string& zipPathIn, const char* filename, const size_t chunkSizeIn,
                                ZipDirectoryCache* directoryCache, const bool ownedPsram) {
  abort();
  if (!filename || filename[0] == '\0' || chunkSizeIn == 0) {
    return false;
  }

  ZipFile zip(zipPathIn, directoryCache);
  const ScopedOpenClose zipOpen{zip};
  if (!zipOpen) return false;

  ZipFile::FileStatSlim fileStat = {};
  if (!zip.loadFileStatSlim(filename, &fileStat)) return false;

  const long offset = zip.getDataOffset(fileStat);
  if (offset < 0) return false;

  zipPath = zipPathIn;
  method = fileStat.method;
  dataOffset = static_cast<uint32_t>(offset);
  compressedSize = fileStat.compressedSize;
  uncompressedSize = fileStat.uncompressedSize;
  chunkSize = chunkSizeIn;
  totalProduced = 0;
  compressedConsumed = 0;

  readBuffer = static_cast<uint8_t*>(malloc(chunkSize));
  if (!readBuffer) {
    LOG_ERR("ZIP", "Failed to allocate cooperative read buffer (free=%u, maxAlloc=%u, chunk=%zu)", ESP.getFreeHeap(),
            ESP.getMaxAllocHeap(), chunkSize);
    abort();
    return false;
  }
  outputBuffer = static_cast<uint8_t*>(malloc(chunkSize));
  if (!outputBuffer) {
    LOG_ERR("ZIP", "Failed to allocate cooperative output buffer (free=%u, maxAlloc=%u, chunk=%zu)", ESP.getFreeHeap(),
            ESP.getMaxAllocHeap(), chunkSize);
    abort();
    return false;
  }

  if (method == ZIP_METHOD_DEFLATED) {
    inflateCtx.fileRemaining = compressedSize;
    inflateCtx.readBuf = readBuffer;
    inflateCtx.readBufSize = chunkSize;
    if (!inflateCtx.reader.init(true, ownedPsram)) {
      LOG_ERR("ZIP", "Failed to init cooperative inflate reader (free=%u, maxAlloc=%u, chunk=%zu)", ESP.getFreeHeap(),
              ESP.getMaxAllocHeap(), chunkSize);
      abort();
      return false;
    }
    inflateCtx.reader.setFill(zipStreamFillCallback, &inflateCtx);
  } else if (method != ZIP_METHOD_STORED) {
    LOG_ERR("ZIP", "Unsupported compression method");
    abort();
    return false;
  }

  active = true;
  return true;
}

ZipStreamStatus ZipFileStreamReader::pump(Print& out, const size_t maxOutputBytes) {
  if (!active) return ZipStreamStatus::Error;

  HalFile zipFile;
  if (!Storage.openFileForRead("ZIP", zipPath, zipFile)) {
    return ZipStreamStatus::Error;
  }

  if (method == ZIP_METHOD_STORED) {
    if (!zipFile.seek(dataOffset + totalProduced)) {
      zipFile.close();
      return ZipStreamStatus::Error;
    }
    // As the deflated branch: the whole request in one opening of the archive.
    const size_t remaining = static_cast<size_t>(uncompressedSize) - totalProduced;
    size_t budget = maxOutputBytes > 0 ? std::min(remaining, maxOutputBytes) : remaining;
    while (budget > 0) {
      const int readResult = zipFile.read(outputBuffer, std::min(chunkSize, budget));
      const size_t dataRead = readResult > 0 ? static_cast<size_t>(readResult) : 0;
      if (dataRead == 0 || out.write(outputBuffer, dataRead) != dataRead) {
        LOG_ERR("ZIP", "Failed to copy stored stream data: %d", readResult);
        zipFile.close();
        return ZipStreamStatus::Error;
      }
      totalProduced += dataRead;
      budget -= dataRead;
    }
    zipFile.close();
    if (totalProduced == static_cast<size_t>(uncompressedSize)) {
      active = false;
      return ZipStreamStatus::Done;
    }
    return ZipStreamStatus::More;
  }

  if (!zipFile.seek(dataOffset + compressedConsumed)) {
    zipFile.close();
    return ZipStreamStatus::Error;
  }

  inflateCtx.file = &zipFile;
  size_t pumped = 0;
  bool success = false;
  ZipStreamStatus result = ZipStreamStatus::More;

  while (true) {
    size_t produced = 0;
    const size_t beforeRemaining = inflateCtx.fileRemaining;
    const size_t outputLimit =
        maxOutputBytes > 0 ? std::min(chunkSize, maxOutputBytes - pumped) : static_cast<size_t>(chunkSize);
    if (outputLimit == 0) {
      success = true;
      break;
    }

    const InflateStream::Status status = inflateCtx.reader.readAtMost(outputBuffer, outputLimit, &produced);
    compressedConsumed += beforeRemaining - inflateCtx.fileRemaining;
    inflateCtx.file = nullptr;

    totalProduced += produced;
    pumped += produced;
    if (totalProduced > static_cast<size_t>(uncompressedSize)) {
      LOG_ERR("ZIP", "Decompressed size exceeds expected (%zu > %zu)", totalProduced,
              static_cast<size_t>(uncompressedSize));
      result = ZipStreamStatus::Error;
      break;
    }

    if (produced > 0 && out.write(outputBuffer, produced) != produced) {
      result = ZipStreamStatus::Error;
      break;
    }

    if (status == InflateStream::Status::Done) {
      if (totalProduced != static_cast<size_t>(uncompressedSize)) {
        LOG_ERR("ZIP", "Decompressed size mismatch (expected %zu, got %zu)", static_cast<size_t>(uncompressedSize),
                totalProduced);
        result = ZipStreamStatus::Error;
      } else {
        active = false;
        result = ZipStreamStatus::Done;
      }
      success = result != ZipStreamStatus::Error;
      break;
    }

    if (status == InflateStream::Status::Error) {
      LOG_ERR("ZIP", "Decompression failed");
      result = ZipStreamStatus::Error;
      break;
    }

    if (maxOutputBytes > 0 && pumped >= maxOutputBytes) {
      success = true;
      result = ZipStreamStatus::More;
      break;
    }

    inflateCtx.file = &zipFile;
  }

  inflateCtx.file = nullptr;
  zipFile.close();
  if (!success && result == ZipStreamStatus::Error) {
    return ZipStreamStatus::Error;
  }
  return result;
}

void ZipFileStreamReader::abort() {
  active = false;
  inflateCtx.reader.deinit();
  inflateCtx.file = nullptr;
  inflateCtx.fileRemaining = 0;
  inflateCtx.readBuf = nullptr;
  inflateCtx.readBufSize = 0;
  if (readBuffer) {
    free(readBuffer);
    readBuffer = nullptr;
  }
  if (outputBuffer) {
    free(outputBuffer);
    outputBuffer = nullptr;
  }
  zipPath.clear();
  method = 0;
  dataOffset = 0;
  compressedSize = 0;
  uncompressedSize = 0;
  chunkSize = 0;
  totalProduced = 0;
  compressedConsumed = 0;
}

bool ZipFile::enumerateFilePathsImpl(void* context, void (*callback)(void*, std::string_view)) {
  if (!fileStatSlimCache.empty()) {
    for (const auto& entry : fileStatSlimCache) callback(context, entry.first);
    return true;
  }
  ScopedOpenClose guard(*this);
  if (!guard || !loadZipDetails()) return false;
  HalFile* const dir = directoryFile();
  if (!dir) return false;
  CentralDirCursor cursor(*dir, zipDetails.centralDirOffset);
  CentralDirEntry entry;
  char name[ZIP_MAX_STORED_NAME_LEN + 1];
  for (uint16_t i = 0; i < zipDetails.totalEntries; ++i) {
    if (!cursor.next(entry, name)) return false;
    if (entry.nameStored) callback(context, std::string_view{name, entry.nameLen});
  }
  return true;
}

bool ZipFile::loadAllFileStatSlims() {
  const ScopedOpenClose zip{*this};
  if (!zip) return false;

  if (!loadZipDetails()) return false;

  char itemName[ZIP_MAX_STORED_NAME_LEN + 1];
  fileStatSlimCache.clear();
  fileStatSlimCache.reserve(zipDetails.totalEntries);

  HalFile* const dir = directoryFile();
  if (!dir) return false;
  CentralDirCursor cursor(*dir, zipDetails.centralDirOffset);
  CentralDirEntry entry;
  while (cursor.next(entry, itemName)) {
    if (!entry.nameStored) continue;  // oversized names cannot be looked up
    FileStatSlim fileStat = {};
    fileStat.method = entry.method;
    fileStat.compressedSize = entry.compressedSize;
    fileStat.uncompressedSize = entry.uncompressedSize;
    fileStat.localHeaderOffset = entry.localHeaderOffset;
    fileStatSlimCache.emplace(itemName, fileStat);
  }

  // Set cursor to start of central directory for sequential access
  lastCentralDirPos = zipDetails.centralDirOffset;
  lastCentralDirPosValid = true;

  return true;
}

namespace {
uint16_t directoryU16(const uint8_t* p) { return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8); }
uint32_t directoryU32(const uint8_t* p) {
  return static_cast<uint32_t>(directoryU16(p)) | (static_cast<uint32_t>(directoryU16(p + 2)) << 16);
}
}  // namespace

bool ZipFile::prepareDirectoryCache() {
  if (!directoryCache || !psramHeapAvailable()) return false;
  auto& cache = *directoryCache;
  // Each Epub::load starts a new cache lifetime. Also reject observable changes
  // within that lifetime, including same-size replacements with a new timestamp.
  const uint32_t modified = file.modificationTime();
  if (cache.attempted && (cache.path != filePath || cache.fileSize != file.size() || cache.modified != modified)) {
    cache.clear();
    zipDetails.isSet = false;
  }
  if (cache.attempted) return !!cache.bytes;
  cache.attempted = true;
  cache.path = filePath;
  cache.fileSize = file.size();
  cache.modified = modified;
  if (!loadZipDetails()) return false;
  cache.offset = zipDetails.centralDirOffset;
  cache.length = zipDetails.centralDirSize;
  cache.count = zipDetails.totalEntries;
  constexpr size_t maxDirectoryBytes = 1024 * 1024;
  constexpr size_t reserveBytes = 1024 * 1024;
  const auto heap = byteHeapSnapshot(MemoryPool::Psram);
  if (!cache.count || cache.count == UINT16_MAX || cache.length > maxDirectoryBytes ||
      cache.length < static_cast<size_t>(cache.count) * 46 ||
      (!zipDetails.repaired && (cache.offset > cache.fileSize || cache.length > cache.fileSize - cache.offset)) || heap.free < reserveBytes + cache.length ||
      heap.largest < cache.length)
    return false;
  auto bytes = makePsramByteBufferNoThrow(cache.length);
  if (!bytes) {
    LOG_ERR("ZIP", "Directory cache allocation failed; using SD scan");
    return false;
  }
  HalFile* const dir = directoryFile();
  if (!dir || !dir->seek(cache.offset) || dir->read(bytes.get(), cache.length) != static_cast<int>(cache.length)) {
    LOG_ERR("ZIP", "Directory cache read failed; using SD scan");
    return false;
  }
  cache.sameAsScan = cache.offset <= zipDetails.eocdOffset && cache.length == zipDetails.eocdOffset - cache.offset;
  size_t offset = 0;
  for (uint32_t i = 0; i < cache.count; ++i) {
    if (offset > cache.length || cache.length - offset < 46 || directoryU32(bytes.get() + offset) != 0x02014b50) {
      LOG_ERR("ZIP", "Invalid directory cache entry; using SD scan");
      return false;
    }
    const uint8_t* entry = bytes.get() + offset;
    const size_t length = 46u + directoryU16(entry + 28) + directoryU16(entry + 30) + directoryU16(entry + 32);
    if (length > cache.length - offset || directoryU16(entry + 34) != 0 || directoryU32(entry + 20) == UINT32_MAX ||
        directoryU32(entry + 24) == UINT32_MAX || directoryU32(entry + 42) >= zipDetails.localLimit)
      return false;
    if (memchr(entry + 46, 0, directoryU16(entry + 28))) cache.sameAsScan = false;
    offset += length;
  }
  // Never install a partially parsed directory, or unsupported trailing records.
  if (offset != cache.length) return false;
  LOG_DBG("ZIP", "PSRAM directory: %u entries, %u bytes", cache.count, cache.length);
  cache.bytes = std::move(bytes);
  return true;
}

const ZipDirectoryCache* ZipFile::scannableDirectory() {
  return prepareDirectoryCache() && directoryCache->sameAsScan ? directoryCache : nullptr;
}

bool ZipFile::scanListsEntry(const char* filename) {
  const ScopedOpenClose zip{*this};
  if (!zip) return false;
  ZipDirectoryCache* const cache = directoryCache;
  if (!scannableDirectory()) directoryCache = nullptr;
  size_t size = 0;
  const bool listed = getInflatedFileSize(filename, &size);
  directoryCache = cache;
  return listed;
}

bool ZipFile::loadFileStatSlim(const char* filename, FileStatSlim* fileStat) {
  if (!fileStatSlimCache.empty()) {
    const auto it = fileStatSlimCache.find(filename);
    if (it != fileStatSlimCache.end()) {
      *fileStat = it->second;
      return true;
    }
    return false;
  }

  const ScopedOpenClose zip{*this};
  if (!zip) return false;

  if (prepareDirectoryCache()) {
    const auto& cache = *directoryCache;
    const std::string_view wanted(filename);
    size_t offset = 0;
    for (uint32_t i = 0; i < cache.count; ++i) {
      const uint8_t* entry = cache.bytes.get() + offset;
      const uint16_t nameLength = directoryU16(entry + 28);
      if (wanted == std::string_view(reinterpret_cast<const char*>(entry + 46), nameLength)) {
        *fileStat = {directoryU16(entry + 10), directoryU32(entry + 20), directoryU32(entry + 24),
                     directoryU32(entry + 42)};
        return true;
      }
      offset += 46u + nameLength + directoryU16(entry + 30) + directoryU16(entry + 32);
    }
    return false;
  }
  if (!loadZipDetails()) return false;

  // Phase 1: Try scanning from cursor position first
  const uint32_t startPos = lastCentralDirPosValid ? lastCentralDirPos : zipDetails.centralDirOffset;
  bool wrapped = false;
  bool found = false;

  char itemName[ZIP_MAX_STORED_NAME_LEN + 1];
  HalFile* const dir = directoryFile();
  if (!dir) return false;
  CentralDirCursor cursor(*dir, startPos);
  CentralDirEntry entry;

  while (true) {
    if (!cursor.next(entry, itemName)) {
      // End of central directory
      if (!wrapped && lastCentralDirPosValid && startPos != zipDetails.centralDirOffset) {
        // Wrap around to beginning
        cursor.restart(zipDetails.centralDirOffset);
        wrapped = true;
        continue;
      }
      break;
    }

    // If we've wrapped and reached our start position, stop
    if (wrapped && entry.entryStart >= startPos) {
      break;
    }

    if (entry.nameStored && strcmp(itemName, filename) == 0) {
      fileStat->method = entry.method;
      fileStat->compressedSize = entry.compressedSize;
      fileStat->uncompressedSize = entry.uncompressedSize;
      fileStat->localHeaderOffset = entry.localHeaderOffset;
      // Found it! Update cursor to next entry
      lastCentralDirPos = cursor.position();
      lastCentralDirPosValid = true;
      found = true;
      break;
    }
  }

  return found;
}

long ZipFile::getDataOffset(const FileStatSlim& fileStat) {
  const ScopedOpenClose zip{*this};
  if (!zip) return -1;

  constexpr auto localHeaderSize = 30;

  uint8_t pLocalHeader[localHeaderSize];
  const uint64_t fileOffset = fileStat.localHeaderOffset;

  file.seek(fileOffset);
  const int readResult = file.read(pLocalHeader, localHeaderSize);

  if (readResult != localHeaderSize) {
    LOG_ERR("ZIP", "Something went wrong reading the local header: %d", readResult);
    return -1;
  }

  if (pLocalHeader[0] + (pLocalHeader[1] << 8) + (pLocalHeader[2] << 16) + (pLocalHeader[3] << 24) !=
      0x04034b50 /* ZIP local file header signature */) {
    LOG_ERR("ZIP", "Not a valid zip file header");
    return -1;
  }

  const uint16_t filenameLength = pLocalHeader[26] + (pLocalHeader[27] << 8);
  const uint16_t extraOffset = pLocalHeader[28] + (pLocalHeader[29] << 8);
  return fileOffset + localHeaderSize + filenameLength + extraOffset;
}

bool ZipFile::loadZipDetails() {
  if (zipDetails.isSet) {
    return true;
  }

  const ScopedOpenClose zip{*this};
  if (!zip) return false;

  const size_t fileSize = file.size();
  if (fileSize < 22) {
    LOG_ERR("ZIP", "File too small to be a valid zip");
    return false;  // Minimum EOCD size is 22 bytes
  }

  // We scan the last 1KB (or the whole file if smaller) for the EOCD signature
  // 0x06054b50 is stored as 0x50, 0x4b, 0x05, 0x06 in little-endian
  const int scanRange = fileSize > 1024 ? 1024 : fileSize;
  const auto buffer = static_cast<uint8_t*>(malloc(scanRange));
  if (!buffer) {
    LOG_ERR("ZIP", "Failed to allocate memory for EOCD scan buffer");
    return false;
  }

  if (!file.seek(fileSize - scanRange) || file.read(buffer, scanRange) != scanRange) {
    LOG_ERR("ZIP", "Failed to read ZIP end-of-directory record");
    free(buffer);
    return false;
  }

  // Scan backwards for the signature
  int foundOffset = -1;
  for (int i = scanRange - 22; i >= 0; i--) {
    constexpr uint32_t signature = 0x06054b50;
    uint32_t candidate = 0;
    memcpy(&candidate, buffer + i, sizeof(candidate));
    if (candidate == signature) {
      foundOffset = i;
      break;
    }
  }

  if (foundOffset == -1) {
    free(buffer);
    // A cut download loses the directory at the end of the file: rebuild it.
    LOG_INF("ZIP", "EOCD signature not found; rebuilding the entry list");
    return repairDirectory();
  }

  // Now extract the values we need from the EOCD record
  // Relative positions within EOCD:
  // Offset 10: Total number of entries (2 bytes)
  // Offset 16: Offset of start of central directory with respect to the starting disk number (4 bytes)
  memcpy(&zipDetails.totalEntries, buffer + foundOffset + 10, sizeof(zipDetails.totalEntries));
  memcpy(&zipDetails.centralDirOffset, buffer + foundOffset + 16, sizeof(zipDetails.centralDirOffset));
  memcpy(&zipDetails.centralDirSize, buffer + foundOffset + 12, sizeof(zipDetails.centralDirSize));
  zipDetails.eocdOffset = fileSize - scanRange + static_cast<size_t>(foundOffset);
  zipDetails.localLimit = zipDetails.centralDirOffset;
  zipDetails.repaired = false;
  free(buffer);

  // A directory that overlaps the EOCD or does not start with a directory
  // header was cut or overwritten: rebuild the list from the local headers.
  bool damaged = zipDetails.centralDirOffset > zipDetails.eocdOffset ||
                 zipDetails.centralDirSize > zipDetails.eocdOffset - zipDetails.centralDirOffset;
  if (!damaged && zipDetails.totalEntries > 0) {
    uint8_t sig[4] = {};
    damaged = !file.seek(zipDetails.centralDirOffset) || file.read(sig, 4) != 4 ||
              directoryU32(sig) != ZIP_CENTRAL_DIR_SIGNATURE;
  }
  if (damaged) {
    LOG_INF("ZIP", "Central directory damaged; rebuilding the entry list");
    return repairDirectory();
  }
  zipDetails.isSet = true;
  return true;
}

std::string ZipFile::repairPathFor(const std::string& zipPath) {
  char name[17];
  const uint64_t hash = fnvHash64(zipPath.data(), zipPath.size());
  snprintf(name, sizeof(name), "%08x%08x", static_cast<unsigned>(hash >> 32), static_cast<unsigned>(hash));
  return std::string(REPAIR_DIR) + "/" + name + ".bin";
}

HalFile* ZipFile::directoryFile() {
  if (!zipDetails.repaired) return &file;
  if (!repairFile && !Storage.openFileForRead("ZIP", repairPathFor(filePath), repairFile)) return nullptr;
  return &repairFile;
}

namespace {
// Sidecar: header, then central-directory records (46 bytes + name each).
constexpr uint32_t ZIP_REPAIR_MAGIC = 0x525a5843;  // "CXZR"
constexpr uint16_t ZIP_REPAIR_VERSION = 1;
constexpr size_t ZIP_REPAIR_HEADER_SIZE = 24;
constexpr uint32_t ZIP_LOCAL_SIGNATURE = 0x04034b50;
constexpr uint32_t ZIP_DESCRIPTOR_SIGNATURE = 0x08074b50;
constexpr size_t ZIP_LOCAL_HEADER_SIZE = 30;

struct RepairHeader {
  uint16_t count = 0;
  uint32_t sourceSize = 0;
  uint32_t sourceModified = 0;
  uint32_t directorySize = 0;
  uint32_t localLimit = 0;
};

void putU16(uint8_t* p, const uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
void putU32(uint8_t* p, const uint32_t v) {
  putU16(p, static_cast<uint16_t>(v));
  putU16(p + 2, static_cast<uint16_t>(v >> 16));
}

void encodeRepairHeader(const RepairHeader& h, uint8_t* out) {
  putU32(out, ZIP_REPAIR_MAGIC);
  putU16(out + 4, ZIP_REPAIR_VERSION);
  putU16(out + 6, h.count);
  putU32(out + 8, h.sourceSize);
  putU32(out + 12, h.sourceModified);
  putU32(out + 16, h.directorySize);
  putU32(out + 20, h.localLimit);
}

bool decodeRepairHeader(const uint8_t* in, RepairHeader& h) {
  if (directoryU32(in) != ZIP_REPAIR_MAGIC || directoryU16(in + 4) != ZIP_REPAIR_VERSION) return false;
  h.count = directoryU16(in + 6);
  h.sourceSize = directoryU32(in + 8);
  h.sourceModified = directoryU32(in + 12);
  h.directorySize = directoryU32(in + 16);
  h.localLimit = directoryU32(in + 20);
  return true;
}

// Finds the data descriptor of an entry written with flag bit 3 (sizes after
// the data). Accepts a signed descriptor whose compressed size matches its
// distance from the data start, or an unsigned one followed by the next header.
bool findDataDescriptor(HalFile& file, const uint32_t dataStart, const size_t fileSize, uint32_t& crc,
                        uint32_t& compressedSize, uint32_t& uncompressedSize, uint32_t& next) {
  constexpr size_t WINDOW = 16;
  constexpr size_t CHUNK = 512;
  uint8_t buf[CHUNK + WINDOW];
  if (!file.seek(dataStart)) return false;
  uint32_t base = dataStart;  // file offset of buf[0]
  size_t have = 0;
  while (true) {
    const int got = file.read(buf + have, sizeof(buf) - have);
    if (got > 0) have += static_cast<size_t>(got);
    if (have < WINDOW) return false;
    for (size_t i = 0; i + WINDOW <= have; ++i) {
      const uint8_t* p = buf + i;
      const uint32_t at = base + static_cast<uint32_t>(i);
      const uint32_t distance = at - dataStart;
      if (directoryU32(p) == ZIP_DESCRIPTOR_SIGNATURE && directoryU32(p + 8) == distance) {
        crc = directoryU32(p + 4);
        compressedSize = distance;
        uncompressedSize = directoryU32(p + 12);
        next = at + 16;
        return next <= fileSize;
      }
      const uint32_t following = directoryU32(p + 12);
      if (directoryU32(p + 4) == distance &&
          (following == ZIP_LOCAL_SIGNATURE || following == ZIP_CENTRAL_DIR_SIGNATURE)) {
        crc = directoryU32(p);
        compressedSize = distance;
        uncompressedSize = directoryU32(p + 8);
        next = at + 12;
        return true;
      }
    }
    if (got <= 0) return false;
    const size_t keep = WINDOW - 1;
    const size_t consumed = have - keep;
    memmove(buf, buf + consumed, keep);
    base += static_cast<uint32_t>(consumed);
    have = keep;
  }
}
}  // namespace

bool ZipFile::repairDirectory() {
  const std::string sidecar = repairPathFor(filePath);
  const auto fileSize = static_cast<uint32_t>(file.size());
  const uint32_t modified = file.modificationTime();
  if (repairFile) repairFile.close();

  const auto install = [this](const RepairHeader& h) {
    zipDetails.centralDirOffset = ZIP_REPAIR_HEADER_SIZE;
    zipDetails.centralDirSize = h.directorySize;
    zipDetails.eocdOffset = ZIP_REPAIR_HEADER_SIZE + h.directorySize;
    zipDetails.totalEntries = h.count;
    zipDetails.localLimit = h.localLimit;
    zipDetails.repaired = true;
    zipDetails.isSet = true;
    return true;
  };

  // Reuse a sidecar made for this very file (same size and time).
  {
    HalFile existing;
    if (Storage.openFileForRead("ZIP", sidecar, existing)) {
      uint8_t raw[ZIP_REPAIR_HEADER_SIZE];
      RepairHeader h;
      const bool ok = existing.read(raw, sizeof(raw)) == static_cast<int>(sizeof(raw)) &&
                      decodeRepairHeader(raw, h) && h.sourceSize == fileSize && h.sourceModified == modified &&
                      h.count > 0 && existing.size() == ZIP_REPAIR_HEADER_SIZE + h.directorySize;
      existing.close();
      if (ok) return install(h);
    }
  }

  Storage.mkdir(REPAIR_DIR);
  const std::string temp = sidecar + ".tmp";
  HalFile out;
  if (!Storage.openFileForWrite("ZIP", temp, out)) {
    LOG_ERR("ZIP", "Cannot write the rebuilt directory %s", temp.c_str());
    return false;
  }
  uint8_t header[ZIP_REPAIR_HEADER_SIZE] = {};
  bool ok = out.write(header, sizeof(header)) == sizeof(header);

  RepairHeader h;
  h.sourceSize = fileSize;
  h.sourceModified = modified;
  uint32_t pos = 0;
  char name[ZIP_MAX_STORED_NAME_LEN + 1];
  while (ok && h.count < UINT16_MAX - 1 && static_cast<size_t>(pos) + ZIP_LOCAL_HEADER_SIZE <= fileSize) {
    uint8_t local[ZIP_LOCAL_HEADER_SIZE];
    if (!file.seek(pos) || file.read(local, sizeof(local)) != static_cast<int>(sizeof(local)) ||
        directoryU32(local) != ZIP_LOCAL_SIGNATURE)
      break;
    const uint16_t flags = directoryU16(local + 6);
    const uint16_t nameLen = directoryU16(local + 26);
    const uint16_t extraLen = directoryU16(local + 28);
    uint32_t crc = directoryU32(local + 14);
    uint32_t compressedSize = directoryU32(local + 18);
    uint32_t uncompressedSize = directoryU32(local + 22);
    const uint64_t dataStart = static_cast<uint64_t>(pos) + ZIP_LOCAL_HEADER_SIZE + nameLen + extraLen;
    if (dataStart > fileSize) break;
    const bool storeName = nameLen <= ZIP_MAX_STORED_NAME_LEN;
    if (storeName && file.read(name, nameLen) != static_cast<int>(nameLen)) break;
    uint32_t next = 0;
    if (flags & 0x08) {
      if (!findDataDescriptor(file, static_cast<uint32_t>(dataStart), fileSize, crc, compressedSize,
                              uncompressedSize, next))
        break;  // cut inside this entry's data
    } else {
      const uint64_t end = dataStart + compressedSize;
      if (end > fileSize) break;  // cut inside this entry's data
      next = static_cast<uint32_t>(end);
    }
    if (storeName) {
      uint8_t record[ZIP_CENTRAL_DIR_HEADER_SIZE] = {};
      putU32(record, ZIP_CENTRAL_DIR_SIGNATURE);
      putU16(record + 4, 20);            // version made by
      memcpy(record + 6, local + 4, 2);  // version needed
      putU16(record + 8, flags);
      memcpy(record + 10, local + 8, 6);  // method, time, date
      putU32(record + 16, crc);
      putU32(record + 20, compressedSize);
      putU32(record + 24, uncompressedSize);
      putU16(record + 28, nameLen);
      putU32(record + 42, pos);
      ok = out.write(record, sizeof(record)) == sizeof(record) &&
           out.write(reinterpret_cast<const uint8_t*>(name), nameLen) == nameLen;
      h.directorySize += ZIP_CENTRAL_DIR_HEADER_SIZE + nameLen;
      ++h.count;
    }
    pos = next;
  }
  h.localLimit = pos;
  if (ok && h.count > 0) {
    encodeRepairHeader(h, header);
    ok = out.seek(0) && out.write(header, sizeof(header)) == sizeof(header);
  } else {
    ok = false;
  }
  ok = out.close() && ok;
  if (!ok) {
    LOG_ERR("ZIP", "No entries could be rebuilt for %s", filePath.c_str());
    Storage.remove(temp.c_str());
    return false;
  }
  Storage.remove(sidecar.c_str());
  if (!Storage.rename(temp.c_str(), sidecar.c_str())) {
    Storage.remove(temp.c_str());
    return false;
  }
  LOG_INF("ZIP", "Rebuilt %u entries of %s", static_cast<unsigned>(h.count), filePath.c_str());
  return install(h);
}

bool ZipFile::open() {
  if (!Storage.openFileForRead("ZIP", filePath, file)) {
    return false;
  }
  return true;
}

bool ZipFile::close() {
  if (file) {
    // Explicit close() required: member variable persists beyond function scope
    file.close();
  }
  if (repairFile) repairFile.close();
  lastCentralDirPos = 0;
  lastCentralDirPosValid = false;
  return true;
}

bool ZipFile::getInflatedFileSize(const char* filename, size_t* size) {
  FileStatSlim fileStat = {};
  if (!loadFileStatSlim(filename, &fileStat)) {
    return false;
  }

  *size = static_cast<size_t>(fileStat.uncompressedSize);
  return true;
}

int ZipFile::fillUncompressedSizes(const SizeTarget* targets, const size_t targetCount, uint32_t* sizes,
                                   const size_t sizeCount) {
  if (targets == nullptr || sizes == nullptr || targetCount == 0) {
    return 0;
  }

  const ScopedOpenClose zip{*this};
  if (!zip) return 0;

  const ZipDirectoryCache* const cached = scannableDirectory();
  if (!loadZipDetails()) return 0;

  int matched = 0;
  const auto expectedMatches = static_cast<int>(targetCount);
  const SizeTarget* const targetEnd = targets + targetCount;
  char itemName[ZIP_MAX_STORED_NAME_LEN + 1];
  HalFile* const dir = directoryFile();
  if (!dir) return 0;
  CentralDirCursor cursor(*dir, zipDetails.centralDirOffset, cached);
  CentralDirEntry entry;

  while (cursor.next(entry, itemName)) {
    if (!entry.nameStored) continue;

    const uint16_t nameLen = entry.nameLen;
    uint64_t hash = fnvHash64(itemName, nameLen);
    SizeTarget key = {hash, nameLen, 0};

    auto it = std::lower_bound(targets, targetEnd, key, [](const SizeTarget& a, const SizeTarget& b) {
      return a.hash < b.hash || (a.hash == b.hash && a.len < b.len);
    });

    while (it != targetEnd && it->hash == hash && it->len == nameLen) {
      if (it->index < sizeCount) {
        sizes[it->index] = entry.uncompressedSize;
        matched++;
      }
      ++it;
    }

    if (matched >= expectedMatches) {
      break;
    }
  }

  return matched;
}

int ZipFile::fillEntryIdentities(const EntryTarget* targets, const size_t targetCount, EntryIdentity* identities,
                                 const size_t identityCount, const size_t exactScanEntryLimit) {
  if (targets == nullptr || identities == nullptr || targetCount == 0) {
    return 0;
  }

  const ScopedOpenClose zip{*this};
  if (!zip) return -1;

  const ZipDirectoryCache* const cached = scannableDirectory();
  if (!loadZipDetails()) return -1;
  const bool rejectAmbiguous = exactScanEntryLimit != 0;
  if (rejectAmbiguous && (zipDetails.totalEntries > exactScanEntryLimit || zipDetails.centralDirSize > 64 * 1024 ||
                          zipDetails.eocdOffset < zipDetails.centralDirOffset ||
                          zipDetails.eocdOffset - zipDetails.centralDirOffset != zipDetails.centralDirSize)) {
    return -1;
  }

  int matched = 0;
  const auto expectedMatches = static_cast<int>(targetCount);
  const EntryTarget* const targetEnd = targets + targetCount;
  char itemName[ZIP_MAX_STORED_NAME_LEN + 1];
  HalFile* const dir = directoryFile();
  if (!dir) return -1;
  CentralDirCursor cursor(*dir, zipDetails.centralDirOffset, cached);
  CentralDirEntry entry;
  if (!cursor.valid()) {
    LOG_ERR("ZIP", "Failed to seek ZIP central directory");
    return -1;
  }

  for (uint32_t i = 0; i < zipDetails.totalEntries; ++i) {
    if (!cursor.next(entry, itemName) || !cursor.valid()) {
      LOG_ERR("ZIP", "Failed to read central directory entry %u", static_cast<unsigned>(i));
      return -1;
    }
    if (!entry.nameStored) continue;
    if (rejectAmbiguous && memchr(itemName, '\0', entry.nameLen) != nullptr) return -1;

    EntryIdentity identity;
    identity.crc32 = entry.crc32;
    identity.compressedSize = entry.compressedSize;
    identity.uncompressedSize = entry.uncompressedSize;
    const uint16_t nameLen = entry.nameLen;
    const uint64_t hash = fnvHash64(itemName, nameLen);
    const EntryTarget key = {hash, nameLen, 0, nullptr};
    auto it = std::lower_bound(targets, targetEnd, key, [](const EntryTarget& a, const EntryTarget& b) {
      return a.hash < b.hash || (a.hash == b.hash && a.len < b.len);
    });

    while (it != targetEnd && it->hash == hash && it->len == nameLen) {
      if (it->index < identityCount && it->path != nullptr && memcmp(it->path, itemName, nameLen) == 0 &&
          it->path[nameLen] == '\0') {
        if (rejectAmbiguous && identities[it->index].found) return -1;
        identity.found = true;
        identities[it->index] = identity;
        ++matched;
      }
      ++it;
    }

    if (!rejectAmbiguous && matched >= expectedMatches) {
      break;
    }
  }

  // An understated EOCD entry count could hide a duplicate after the last
  // claimed header. Fall back unless the count and byte length both agree.
  if (rejectAmbiguous && (cursor.position() < zipDetails.centralDirOffset ||
                          cursor.position() - zipDetails.centralDirOffset != zipDetails.centralDirSize)) {
    return -1;
  }
  return matched;
}

uint8_t* ZipFile::readFileToMemory(const char* filename, size_t* size, const bool trailingNullByte) {
  const ScopedOpenClose zip{*this};
  if (!zip) return nullptr;

  FileStatSlim fileStat = {};
  if (!loadFileStatSlim(filename, &fileStat)) return nullptr;

  const long fileOffset = getDataOffset(fileStat);
  if (fileOffset < 0) return nullptr;

  file.seek(fileOffset);

  const auto deflatedDataSize = fileStat.compressedSize;
  const auto inflatedDataSize = fileStat.uncompressedSize;
  const auto dataSize = trailingNullByte ? inflatedDataSize + 1 : inflatedDataSize;
  const auto data = static_cast<uint8_t*>(malloc(dataSize));
  if (data == nullptr) {
    LOG_ERR("ZIP", "Failed to allocate memory for output buffer (%zu bytes)", dataSize);
    return nullptr;
  }

  if (fileStat.method == ZIP_METHOD_STORED) {
    // no deflation, just read content
    const int readResult = file.read(data, inflatedDataSize);

    if (readResult < 0 || static_cast<size_t>(readResult) != inflatedDataSize) {
      LOG_ERR("ZIP", "Failed to read stored data: %d", readResult);
      free(data);
      return nullptr;
    }

    // Continue out of block with data set
  } else if (fileStat.method == ZIP_METHOD_DEFLATED) {
    bool inflated = false;
    if (deflatedDataSize <= ONE_SHOT_DEFLATE_MAX_COMPRESSED_BYTES) {
      auto* compressedData = static_cast<uint8_t*>(malloc(deflatedDataSize));
      if (compressedData) {
        const int readResult = file.read(compressedData, deflatedDataSize);
        if (readResult < 0 || static_cast<size_t>(readResult) != deflatedDataSize) {
          LOG_ERR("ZIP", "Failed to read compressed data: %d", readResult);
          free(compressedData);
          free(data);
          return nullptr;
        }

        InflateStream inflate;
        if (!inflate.init(false)) {
          LOG_ERR("ZIP", "Failed to init one-shot inflate stream");
          free(compressedData);
          free(data);
          return nullptr;
        }
        inflate.setSource(compressedData, deflatedDataSize);
        if (!inflate.read(data, inflatedDataSize)) {
          LOG_ERR("ZIP", "Failed to inflate file");
          free(compressedData);
          free(data);
          return nullptr;
        }
        free(compressedData);
        inflated = true;
      } else {
        LOG_DBG("ZIP", "Falling back to streaming inflate; compressed buffer alloc failed (%zu bytes)",
                static_cast<size_t>(deflatedDataSize));
      }
    }

    if (!inflated) {
      file.seek(fileOffset);
      auto* fileReadBuffer = static_cast<uint8_t*>(malloc(1024));
      if (!fileReadBuffer) {
        LOG_ERR("ZIP", "Failed to allocate memory for zip file read buffer");
        free(data);
        return nullptr;
      }

      ZipInflateCtx ctx;
      ctx.file = &file;
      ctx.fileRemaining = deflatedDataSize;
      ctx.readBuf = fileReadBuffer;
      ctx.readBufSize = 1024;

      // One-shot mode: `data` holds the entire output, so back-references
      // resolve inside it and no 32KB window is allocated.
      InflateStream inflate;
      if (!inflate.init(false)) {
        LOG_ERR("ZIP", "Failed to init inflate stream for %s", filename);
        free(fileReadBuffer);
        free(data);
        return nullptr;
      }
      inflate.setFill(zipFillCallback, &ctx);

      if (!inflate.read(data, inflatedDataSize)) {
        LOG_ERR("ZIP", "Failed to inflate file");
        free(fileReadBuffer);
        free(data);
        return nullptr;
      }
      free(fileReadBuffer);
    }

    // Continue out of block with data set
  } else {
    LOG_ERR("ZIP", "Unsupported compression method");
    free(data);
    return nullptr;
  }

  if (trailingNullByte) data[inflatedDataSize] = '\0';
  if (size) *size = inflatedDataSize;
  return data;
}

bool ZipFile::readStoredFileToStream(const char* filename, Print& out) {
  const ScopedOpenClose zip{*this};
  if (!zip) return false;
  FileStatSlim stat = {};
  if (!loadFileStatSlim(filename, &stat)) return false;
  if (stat.method != ZIP_METHOD_STORED || stat.compressedSize != stat.uncompressedSize) {
    LOG_ERR("ZIP", "Optimizer entry must use STORE: %s", filename);
    return false;
  }
  const long offset = getDataOffset(stat);
  if (offset < 0 || !file.seek(offset)) return false;
  uint8_t buffer[256];
  size_t remaining = stat.uncompressedSize;
  while (remaining) {
    const size_t n = std::min(remaining, sizeof(buffer));
    if (file.read(buffer, n) != static_cast<int>(n) || out.write(buffer, n) != n) {
      LOG_ERR("ZIP", "Stored optimizer entry read/write failed: %s", filename);
      return false;
    }
    remaining -= n;
  }
  return true;
}

bool ZipFile::storedEntryRange(const char* filename, uint32_t* offset, uint32_t* length) {
  const ScopedOpenClose zip{*this};
  if (!zip) return false;
  FileStatSlim stat = {};
  if (!loadFileStatSlim(filename, &stat)) return false;
  if (stat.method != ZIP_METHOD_STORED || stat.compressedSize != stat.uncompressedSize || stat.uncompressedSize == 0)
    return false;
  const long dataOffset = getDataOffset(stat);
  if (dataOffset < 0) return false;
  *offset = static_cast<uint32_t>(dataOffset);
  *length = stat.uncompressedSize;
  return true;
}

bool ZipFile::entryPlace(const char* filename, EntryPlace* place) {
  FileStatSlim stat = {};
  if (!place || !loadFileStatSlim(filename, &stat)) return false;
  place->method = stat.method;
  place->compressedSize = stat.compressedSize;
  place->uncompressedSize = stat.uncompressedSize;
  place->localHeaderOffset = stat.localHeaderOffset;
  return true;
}

void ZipFile::useEntryPlace(const char* filename, const EntryPlace& place) {
  fileStatSlimCache[filename] = {place.method, place.compressedSize, place.uncompressedSize, place.localHeaderOffset};
}

bool ZipFile::readFileToStream(const char* filename, Print& out, const size_t chunkSize, const bool allowEarlyStop) {
  const uint32_t started = micros();
  const ScopedOpenClose zip{*this};
  if (!zip) return false;

  FileStatSlim fileStat = {};
  if (!loadFileStatSlim(filename, &fileStat)) return false;

  const long fileOffset = getDataOffset(fileStat);
  if (fileOffset < 0) return false;

  file.seek(fileOffset);
  const auto deflatedDataSize = fileStat.compressedSize;
  const auto inflatedDataSize = fileStat.uncompressedSize;
  const uint32_t lookupUs = micros() - started;
  uint32_t readInflateUs = 0;
  uint32_t writeUs = 0;

  if (fileStat.method == ZIP_METHOD_STORED) {
    // no deflation, just read content
    const auto buffer = static_cast<uint8_t*>(malloc(chunkSize));
    if (!buffer) {
      LOG_ERR("ZIP", "Failed to allocate memory for buffer");
      return false;
    }

    size_t remaining = inflatedDataSize;
    while (remaining > 0) {
      const uint32_t readStarted = micros();
      const int readResult = file.read(buffer, remaining < chunkSize ? remaining : chunkSize);
      readInflateUs += micros() - readStarted;
      if (readResult <= 0) {
        LOG_ERR("ZIP", "Could not read more stored bytes: %d", readResult);
        free(buffer);
        return false;
      }
      const size_t dataRead = static_cast<size_t>(readResult);

      const uint32_t writeStarted = micros();
      const size_t written = out.write(buffer, dataRead);
      writeUs += micros() - writeStarted;
      if (written != dataRead) {
        free(buffer);
        if (allowEarlyStop) return true;
        LOG_ERR("ZIP", "Failed to write all output bytes to stream");
        return false;
      }
      remaining -= dataRead;
    }

    free(buffer);
    LOG_DBG("ZIP", "Stream %s: lookup=%uus read=%uus write=%uus bytes=%u", filename, static_cast<unsigned>(lookupUs),
            static_cast<unsigned>(readInflateUs), static_cast<unsigned>(writeUs),
            static_cast<unsigned>(inflatedDataSize));
    return true;
  }

  if (fileStat.method == ZIP_METHOD_DEFLATED) {
    ZipInflateCtx ctx;
    ctx.file = &file;
    ctx.fileRemaining = deflatedDataSize;

    auto* fileReadBuffer = static_cast<uint8_t*>(malloc(chunkSize));
    if (!fileReadBuffer) {
      LOG_ERR("ZIP", "Failed to allocate memory for zip file read buffer (free=%u, maxAlloc=%u, chunk=%zu)",
              ESP.getFreeHeap(), ESP.getMaxAllocHeap(), chunkSize);
      return false;
    }

    auto* outputBuffer = static_cast<uint8_t*>(malloc(chunkSize));
    if (!outputBuffer) {
      LOG_ERR("ZIP", "Failed to allocate memory for output buffer (free=%u, maxAlloc=%u, chunk=%zu)", ESP.getFreeHeap(),
              ESP.getMaxAllocHeap(), chunkSize);
      free(fileReadBuffer);
      return false;
    }

    ctx.readBuf = fileReadBuffer;
    ctx.readBufSize = chunkSize;

    InflateStream inflate;
    if (!inflate.init(true)) {
      LOG_ERR("ZIP", "Failed to init inflate stream for %s (free=%u, maxAlloc=%u, chunk=%zu)", filename,
              ESP.getFreeHeap(), ESP.getMaxAllocHeap(), chunkSize);
      free(outputBuffer);
      free(fileReadBuffer);
      return false;
    }
    inflate.setFill(zipFillCallback, &ctx);

    bool success = false;
    size_t totalProduced = 0;

    while (true) {
      size_t produced;
      const uint32_t inflateStarted = micros();
      const InflateStream::Status status = inflate.readAtMost(outputBuffer, chunkSize, &produced);
      readInflateUs += micros() - inflateStarted;

      totalProduced += produced;
      if (totalProduced > static_cast<size_t>(inflatedDataSize)) {
        LOG_ERR("ZIP", "Decompressed size exceeds expected (%zu > %zu)", totalProduced,
                static_cast<size_t>(inflatedDataSize));
        break;
      }

      if (produced > 0) {
        const uint32_t writeStarted = micros();
        const size_t written = out.write(outputBuffer, produced);
        writeUs += micros() - writeStarted;
        if (written != produced) {
          if (allowEarlyStop) {
            success = true;
          } else {
            LOG_ERR("ZIP", "Failed to write all output bytes to stream");
          }
          break;
        }
      }

      if (status == InflateStream::Status::Done) {
        if (totalProduced != static_cast<size_t>(inflatedDataSize)) {
          LOG_ERR("ZIP", "Decompressed size mismatch (expected %zu, got %zu)", static_cast<size_t>(inflatedDataSize),
                  totalProduced);
          break;
        }
        success = true;
        break;
      }

      if (status == InflateStream::Status::Error) {
        LOG_ERR("ZIP", "Decompression failed");
        break;
      }
      // InflateStream::Status::Ok: output buffer full, continue
    }

    free(outputBuffer);
    free(fileReadBuffer);
    LOG_DBG("ZIP", "Stream %s: ok=%d lookup=%uus read/inflate=%uus write=%uus bytes=%u", filename, success,
            static_cast<unsigned>(lookupUs), static_cast<unsigned>(readInflateUs), static_cast<unsigned>(writeUs),
            static_cast<unsigned>(totalProduced));
    return success;  // inflate destructor frees the decompressor state + window
  }

  LOG_ERR("ZIP", "Unsupported compression method");
  return false;
}

std::unique_ptr<ZipFileStreamReader> ZipFile::openFileStream(const char* filename, const size_t chunkSize) {
  auto reader = makeUniqueNoThrow<ZipFileStreamReader>();
  if (!reader) {
    LOG_ERR("ZIP", "Failed to allocate cooperative stream reader");
    return nullptr;
  }
  if (!reader->begin(filePath, filename, chunkSize, directoryCache)) {
    return nullptr;
  }
  return reader;
}
