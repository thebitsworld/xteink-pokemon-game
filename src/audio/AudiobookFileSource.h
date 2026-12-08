#pragma once

// A file on the card as the audiobook code's byte source (lib/Audiobook AudioByteSource): positioned reads through
// HalFile, which takes the storage lock per call, so the decode task and the main loop can each hold one.

#include <AudioByteSource.h>
#include <HalStorage.h>

#include <string>

namespace audiobook {

class FileSource final : public ByteSource {
 public:
  bool open(const std::string& path) {
    close();
    if (!Storage.openFileForRead("ABK", path, file_)) return false;
    size_ = file_.fileSize64();
    return true;
  }
  void close() {
    if (file_) file_.close();
    size_ = 0;
  }
  int readAt(const uint64_t pos, uint8_t* dst, const size_t len) override {
    if (!file_ || !file_.seek64(pos)) return -1;
    return file_.read(dst, len);
  }
  uint64_t size() const override { return size_; }

 private:
  HalFile file_;
  uint64_t size_ = 0;
};

}  // namespace audiobook
