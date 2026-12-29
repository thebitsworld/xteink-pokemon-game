#pragma once
#include <HalStorage.h>
#include <InflateStream.h>

#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>

#include "ZipDirectoryCache.h"

enum class ZipStreamStatus {
  More,
  Done,
  Error,
};

struct ZipStreamInflateCtx {
  InflateStream reader;
  HalFile* file = nullptr;
  size_t fileRemaining = 0;
  uint8_t* readBuf = nullptr;
  size_t readBufSize = 0;
};

class ZipFileStreamReader {
 public:
  ZipFileStreamReader() = default;
  ~ZipFileStreamReader();
  ZipFileStreamReader(const ZipFileStreamReader&) = delete;
  ZipFileStreamReader& operator=(const ZipFileStreamReader&) = delete;

  // ownedPsram: the unpacker keeps its state in PSRAM of its own, so the member can be read across framebuffer draws;
  // false without PSRAM. The archive is open only inside begin() and pump().
  bool begin(const std::string& zipPath, const char* filename, size_t chunkSize,
             ZipDirectoryCache* directoryCache = nullptr, bool ownedPsram = false);
  ZipStreamStatus pump(Print& out, size_t maxOutputBytes = 0);
  void abort();
  size_t produced() const { return totalProduced; }
  size_t expectedSize() const { return uncompressedSize; }

 private:
  std::string zipPath;
  uint16_t method = 0;
  uint32_t dataOffset = 0;
  uint32_t compressedSize = 0;
  uint32_t uncompressedSize = 0;
  size_t chunkSize = 0;
  size_t totalProduced = 0;
  size_t compressedConsumed = 0;
  uint8_t* readBuffer = nullptr;
  uint8_t* outputBuffer = nullptr;
  ZipStreamInflateCtx inflateCtx;
  bool active = false;
};

class ZipFile {
  friend class ZipFileStreamReader;

 public:
  struct FileStatSlim {
    uint16_t method;             // Compression method
    uint32_t compressedSize;     // Compressed size
    uint32_t uncompressedSize;   // Uncompressed size
    uint32_t localHeaderOffset;  // Offset of local file header
  };

  struct ZipDetails {
    uint32_t centralDirOffset;
    uint32_t centralDirSize;
    size_t eocdOffset;
    uint16_t totalEntries;
    bool isSet;
    // Local headers live below this offset of the book file (the central
    // directory's offset, or the end of the scanned entries when repaired).
    uint32_t localLimit;
    // The directory comes from a rebuilt sidecar file (see repairDirectory).
    bool repaired;
  };

  // Target for batch uncompressed size lookup (sorted by hash, then len)
  struct SizeTarget {
    uint64_t hash;   // FNV-1a 64-bit hash of normalized path
    uint16_t len;    // Length of path for collision reduction
    uint16_t index;  // Caller's index (e.g. spine index)
  };

  // Target and result for batch central-directory identity lookup. The full
  // path check prevents a hash collision from treating unrelated files as
  // byte-identical.
  struct EntryTarget {
    uint64_t hash;
    uint16_t len;
    uint16_t index;
    const char* path;
  };

  struct EntryIdentity {
    uint32_t crc32 = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
    bool found = false;
  };

  // FNV-1a 64-bit hash computed from char buffer (no std::string allocation)
  static uint64_t fnvHash64(const char* s, size_t len) {
    uint64_t hash = 14695981039346656037ull;
    for (size_t i = 0; i < len; i++) {
      hash ^= static_cast<uint8_t>(s[i]);
      hash *= 1099511628211ull;
    }
    return hash;
  }

 private:
  const std::string& filePath;
  HalFile file;
  // Rebuilt central directory of a ZIP whose own one is missing or damaged.
  HalFile repairFile;
  ZipDetails zipDetails = {};
  ZipDirectoryCache* directoryCache = nullptr;
  bool prepareDirectoryCache();
  // The directory held in RAM, when walking it gives the same result as the scan on the card.
  const ZipDirectoryCache* scannableDirectory();
  std::unordered_map<std::string, FileStatSlim> fileStatSlimCache;

  // Cursor for sequential central-dir scanning optimization
  uint32_t lastCentralDirPos = 0;
  bool lastCentralDirPosValid = false;

  bool loadFileStatSlim(const char* filename, FileStatSlim* fileStat);
  long getDataOffset(const FileStatSlim& fileStat);
  bool loadZipDetails();
  // Rebuilds the entry list from the local file headers (and data descriptors)
  // into a sidecar file under REPAIR_DIR, or reuses one made for this file.
  bool repairDirectory();
  // The file the central-directory cursor reads: the book or the sidecar.
  HalFile* directoryFile();
  bool enumerateFilePathsImpl(void* context, void (*callback)(void*, std::string_view));

 public:
  static constexpr const char* REPAIR_DIR = "/.crosspoint/zip-repair";
  // Sidecar path for a book; exposed for tests and cache cleanup.
  static std::string repairPathFor(const std::string& zipPath);

  explicit ZipFile(const std::string& filePath, ZipDirectoryCache* cache = nullptr)
      : filePath(filePath), directoryCache(cache) {}
  ~ZipFile() = default;
  // Zip file can be opened and closed by hand in order to allow for quick calculation of inflated file size
  // It is NOT recommended to pre-open it for any kind of inflation due to memory constraints
  bool isOpen() const { return !!file; }
  bool open();
  bool close();
  bool loadAllFileStatSlims();
  bool getInflatedFileSize(const char* filename, size_t* size);
  // Is the entry there for a scan on the card? The directory in RAM answers when it lists the same.
  bool scanListsEntry(const char* filename);
  // Batch lookup: scan ZIP central dir once and fill sizes for matching targets.
  // targets must be sorted by (hash, len). sizes[target.index] receives uncompressedSize.
  // Returns number of targets matched.
  int fillUncompressedSizes(const SizeTarget* targets, size_t targetCount, uint32_t* sizes, size_t sizeCount);
  // Batch lookup for duplicate detection. Targets must be sorted by (hash,
  // len); identities[target.index] receives the ZIP entry's CRC and sizes.
  // Returns matches, or -1 on open/header/directory read failure. For callers
  // that must preserve the cursor's duplicate-name behavior, a nonzero
  // exactScanEntryLimit requires a complete bounded scan and rejects duplicate
  // matches or embedded-NUL names.
  int fillEntryIdentities(const EntryTarget* targets, size_t targetCount, EntryIdentity* identities,
                          size_t identityCount, size_t exactScanEntryLimit = 0);
  // Due to the memory required to run each of these, it is recommended to not preopen the zip file for multiple
  // These functions will open and close the zip as needed
  uint8_t* readFileToMemory(const char* filename, size_t* size = nullptr, bool trailingNullByte = false);
  bool readStoredFileToStream(const char* filename, Print& out);
  // xteink-pokemon: where an entry stored without compression lies in the ZIP file (data offset and length), so a
  // decoder can read it in place. False for a compressed or missing entry.
  bool storedEntryRange(const char* filename, uint32_t* offset, uint32_t* length);
  // xteink-pokemon: an entry's place in the ZIP (method, sizes, local header), kept by a caller so a later lookup of
  // it skips the central directory (a book's cover found once, PLAN 158). After useEntryPlace this ZipFile answers
  // only the entries given to it.
  struct EntryPlace {
    uint16_t method = 0;
    uint32_t compressedSize = 0;
    uint32_t uncompressedSize = 0;
    uint32_t localHeaderOffset = 0;
  };
  bool entryPlace(const char* filename, EntryPlace* place);
  void useEntryPlace(const char* filename, const EntryPlace& place);
  bool readFileToStream(const char* filename, Print& out, size_t chunkSize, bool allowEarlyStop = false);
  std::unique_ptr<ZipFileStreamReader> openFileStream(const char* filename, size_t chunkSize);

  template <typename F>
  bool enumerateFilePaths(F&& callback) {
    // Stack-only adapter preserves capturing and const callbacks without
    // std::function or another copy of the central-directory parser.
    auto visit = [&callback](std::string_view path) { callback(path); };
    return enumerateFilePathsImpl(
        &visit, [](void* context, std::string_view path) { (*static_cast<decltype(visit)*>(context))(path); });
  }
};
