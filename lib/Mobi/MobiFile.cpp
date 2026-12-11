#include "MobiFile.h"

#if defined(CROSSINK_MOBI)

#include <HalStorage.h>
#include <Logging.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <new>

namespace mobifile {
namespace {

class FileSource : public mobi::Source {
 public:
  explicit FileSource(FsFile& file, Progress progress = nullptr, void* context = nullptr)
      : file_(file), size_(file.fileSize()), progress_(progress), context_(context) {}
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
    if (progress_ != nullptr && size_ > 0) {
      bytesRead_ += length;
      const uint64_t share = static_cast<uint64_t>(bytesRead_) * 100 / size_;
      const uint8_t percent = static_cast<uint8_t>(share > 99 ? 99 : share);
      if (percent != lastPercent_) {
        lastPercent_ = percent;
        progress_(context_, percent);
      }
    }
    return true;
  }

 private:
  FsFile& file_;
  size_t size_;
  size_t position_ = 0;
  Progress progress_;
  void* context_;
  size_t bytesRead_ = 0;
  uint8_t lastPercent_ = 0;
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

mobi::Result convert(const std::string& bookPath, const std::string& epubPath, mobi::Info* info, Progress progress,
                     void* progressContext) {
  const std::string temporary = epubPath + ".tmp";
  Storage.remove(temporary.c_str());
  FsFile in;
  if (!Storage.openFileForRead("MOBI", bookPath, in)) return mobi::Result::NotMobi;
  FsFile out;
  if (!Storage.openFileForWrite("MOBI", temporary, out)) {
    in.close();
    return mobi::Result::WriteFailed;
  }
  FileSource source(in, progress, progressContext);
  std::unique_ptr<FileSink> sink(new (std::nothrow) FileSink(out));
  mobi::Result result = sink ? mobi::convertToEpub(source, *sink, info) : mobi::Result::OutOfMemory;
  if (result == mobi::Result::Ok && !(sink->flush() && out.sync())) result = mobi::Result::WriteFailed;
  out.close();
  in.close();
  if (result == mobi::Result::Ok && !Storage.rename(temporary.c_str(), epubPath.c_str())) {
    result = mobi::Result::WriteFailed;
  }
  if (result != mobi::Result::Ok) {
    Storage.remove(temporary.c_str());
    LOG_ERR("MOBI", "%s: %s", bookPath.c_str(), mobi::resultName(result));
  }
  return result;
}

}  // namespace mobifile

#endif  // CROSSINK_MOBI
