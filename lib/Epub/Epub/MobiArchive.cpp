#include "MobiArchive.h"

#if defined(CROSSINK_MOBI)

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Mobi.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

namespace mobiarchive {
namespace {

// Bump when the converter's output changes, so books convert again.
constexpr uint32_t CONVERTER_VERSION = 1;
constexpr uint32_t STAMP_MAGIC = 0x4D4F4231;  // "MOB1"
using Stamp = std::array<uint32_t, 5>;

std::string stampPath(const std::string& cachePath) { return cachePath + "/mobi.src"; }

bool sourceStamp(const std::string& bookPath, Stamp& stamp) {
  FsFile file;
  if (!Storage.openFileForRead("MOBI", bookPath, file)) return false;
  const uint64_t size = file.fileSize64();
  const uint32_t modified = file.modificationTime();
  file.close();
  if (size == 0) return false;
  stamp = {STAMP_MAGIC, CONVERTER_VERSION, static_cast<uint32_t>(size), static_cast<uint32_t>(size >> 32), modified};
  return true;
}

class FileSource : public mobi::Source {
 public:
  explicit FileSource(FsFile& file) : file_(file), size_(file.fileSize()) {}
  size_t size() const override { return size_; }
  bool read(const size_t offset, uint8_t* out, const size_t length) override {
    if (offset > size_ || length > size_ - offset) return false;
    if (offset != position_ && !file_.seekSet(offset)) return false;
    size_t done = 0;
    while (done < length) {
      const int n = file_.read(out + done, length - done);
      if (n <= 0) {
        position_ = SIZE_MAX;
        return false;
      }
      done += static_cast<size_t>(n);
    }
    position_ = offset + length;
    return true;
  }

 private:
  FsFile& file_;
  size_t size_;
  size_t position_ = 0;
};

// Small writes (ZIP headers, names) gathered into card-sized ones.
class FileSink : public mobi::Sink {
 public:
  explicit FileSink(FsFile& file) : file_(file) {}
  bool write(const uint8_t* data, size_t length) override {
    while (length > 0) {
      if (used_ == 0 && length >= sizeof(buffer_)) return file_.write(data, length) == length;
      const size_t n = std::min(length, sizeof(buffer_) - used_);
      std::memcpy(buffer_ + used_, data, n);
      used_ += n;
      data += n;
      length -= n;
      if (used_ == sizeof(buffer_) && !flush()) return false;
    }
    return true;
  }
  bool flush() {
    if (used_ == 0) return true;
    const bool ok = file_.write(buffer_, used_) == used_;
    used_ = 0;
    return ok;
  }

 private:
  FsFile& file_;
  uint8_t buffer_[4096];
  size_t used_ = 0;
};

}  // namespace

std::string archivePath(const std::string& cachePath) { return cachePath + "/mobi.epub"; }

bool upToDate(const std::string& bookPath, const std::string& cachePath) {
  Stamp current{};
  if (!sourceStamp(bookPath, current) || !Storage.exists(archivePath(cachePath).c_str())) return false;
  FsFile file;
  if (!Storage.openFileForRead("MOBI", stampPath(cachePath), file)) return false;
  Stamp stored{};
  const bool read = file.size() == sizeof(stored) && file.read(stored.data(), sizeof(stored)) == sizeof(stored);
  file.close();
  return read && stored == current;
}

Status convert(const std::string& bookPath, const std::string& cachePath, uint32_t* elapsedMs) {
  const uint32_t start = millis();
  Stamp stamp{};
  if (!sourceStamp(bookPath, stamp)) return Status::Unreadable;
  if (!Storage.exists(cachePath.c_str()) && !Storage.mkdir(cachePath.c_str())) return Status::WriteFailed;
  const std::string target = archivePath(cachePath);
  const std::string temporary = target + ".tmp";
  Storage.remove(stampPath(cachePath).c_str());
  Storage.remove(temporary.c_str());

  FsFile in;
  if (!Storage.openFileForRead("MOBI", bookPath, in)) return Status::Unreadable;
  FsFile out;
  if (!Storage.openFileForWrite("MOBI", temporary, out)) {
    in.close();
    return Status::WriteFailed;
  }
  FileSource source(in);
  auto sink = std::unique_ptr<FileSink>(new (std::nothrow) FileSink(out));
  mobi::Info info;
  mobi::Result result = sink ? mobi::convertToEpub(source, *sink, &info) : mobi::Result::OutOfMemory;
  if (result == mobi::Result::Ok && !(sink->flush() && out.sync())) result = mobi::Result::WriteFailed;
  out.close();
  in.close();
  const uint32_t elapsed = millis() - start;
  if (elapsedMs != nullptr) *elapsedMs = elapsed;
  if (result != mobi::Result::Ok) {
    Storage.remove(temporary.c_str());
    LOG_ERR("MOBI", "%s: %s after %lu ms", bookPath.c_str(), mobi::resultName(result),
            static_cast<unsigned long>(elapsed));
    switch (result) {
      case mobi::Result::Drm:
        return Status::Drm;
      case mobi::Result::OutOfMemory:
      case mobi::Result::TooLarge:
        return Status::OutOfMemory;
      case mobi::Result::WriteFailed:
        return Status::WriteFailed;
      default:
        return Status::Unreadable;
    }
  }
  Storage.remove(target.c_str());
  if (!Storage.rename(temporary.c_str(), target.c_str())) {
    Storage.remove(temporary.c_str());
    return Status::WriteFailed;
  }
  FsFile stampFile;
  if (Storage.openFileForWrite("MOBI", stampPath(cachePath), stampFile)) {
    stampFile.write(stamp.data(), sizeof(stamp));
    stampFile.sync();
    stampFile.close();
  }
  LOG_INF("MOBI", "%s: %s, %u parts, %u images, %u toc, %lu ms", bookPath.c_str(), info.kf8 ? "KF8" : "KF7",
          static_cast<unsigned>(info.parts), static_cast<unsigned>(info.images), static_cast<unsigned>(info.tocEntries),
          static_cast<unsigned long>(elapsed));
  return Status::Ok;
}

bool readInfo(const std::string& bookPath, std::string& title, std::string& author) {
  FsFile in;
  if (!Storage.openFileForRead("MOBI", bookPath, in)) return false;
  FileSource source(in);
  mobi::Info info;
  const mobi::Result result = mobi::readInfo(source, info);
  in.close();
  if (result != mobi::Result::Ok && result != mobi::Result::Drm) return false;
  title = info.title;
  author = info.author;
  return true;
}

}  // namespace mobiarchive

#endif  // CROSSINK_MOBI
