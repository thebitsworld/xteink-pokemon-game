#pragma once

#include <HalStorage.h>
#include <Logging.h>
#include <Print.h>
#include <ZipFile.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include "StagedChapterSupport.h"

// A long chapter's XHTML unpacked in parts, so its first page need not wait for the rest (CrossInk 02d28a22). The file
// at `path` is a private one until complete(): the parser asks for the bytes it is about to read, and the idle reader
// for the rest. The book and the file are open only inside a call, so nothing is left open for sleep, USB Drive, a
// card remount or a deleted book. ZipFileStreamReader checks the member's unpacked size.
struct StagedChapter final : Print {
  static constexpr size_t CHUNK = 16 * 1024;
  static constexpr size_t IDLE_CHUNK = 32 * 1024;
  static constexpr size_t MIN_CHAPTER_SIZE = 96 * 1024;

  ZipFileStreamReader zip;

  explicit StagedChapter(std::string path) : path_(std::move(path)) {}

  size_t total() const { return total_; }
  size_t written() const { return written_; }
  bool complete() const { return complete_; }
  bool failed() const { return failed_; }

  // After zip.begin(): unpacks the first part. False leaves the chapter to the whole-chapter path.
  bool start() {
    total_ = zip.expectedSize();
    if (total_ < MIN_CHAPTER_SIZE) return false;
    if (!extend(CHUNK)) return false;
    LOG_DBG("SCT", "Chapter of %u bytes is unpacked in parts", static_cast<unsigned>(total_));
    return true;
  }

  // The next part, whoever needs it.
  bool advance() { return complete_ || extend(written_ + std::min(IDLE_CHUNK, total_ - written_)); }

  // Has at least the first `wanted` bytes in the file on return.
  bool extend(const size_t wanted) {
    if (failed_ || wanted > total_) return false;
    if (complete_ || (written_ >= wanted && wanted < total_)) return true;
    const size_t target = std::max(wanted, written_ + std::min(CHUNK, total_ - written_));
    output_ = Storage.open(path_.c_str(), O_WRONLY | O_CREAT | O_APPEND);
    if (!output_ || output_.size() != written_) {
      LOG_ERR("SCT", "Staged chapter file is not the %u bytes written", static_cast<unsigned>(written_));
      output_.close();
      fail();
      return false;
    }
    ZipStreamStatus status = ZipStreamStatus::More;
    // At the end one more step makes the unpacker report the end of the stream.
    while (status == ZipStreamStatus::More && (written_ < target || target == total_)) {
      const size_t before = written_;
      status = zip.pump(*this, written_ < target ? target - written_ : 1);
      if (status == ZipStreamStatus::More && written_ == before) status = ZipStreamStatus::Error;
    }
    const bool closed = output_.close();
    if (status == ZipStreamStatus::Error || !closed || (status == ZipStreamStatus::Done && written_ != total_)) {
      LOG_ERR("SCT", "Staged chapter failed at %u of %u bytes", static_cast<unsigned>(written_),
              static_cast<unsigned>(total_));
      fail();
      return false;
    }
    complete_ = status == ZipStreamStatus::Done;
    if (complete_) {
      LOG_DBG("SCT", "Staged chapter is whole (%u bytes)", static_cast<unsigned>(total_));
      zip.abort();  // its buffers are not needed for the rest of the layout
    }
    return written_ >= wanted;
  }

  size_t write(const uint8_t value) override { return write(&value, 1); }
  size_t write(const uint8_t* bytes, const size_t count) override {
    if (count > total_ - written_ || output_.write(bytes, count) != count) return 0;
    written_ += count;
    return count;
  }

 private:
  const std::string path_;
  HalFile output_;
  size_t total_ = 0;
  size_t written_ = 0;
  bool complete_ = false;
  bool failed_ = false;

  void fail() {
    failed_ = true;
    zip.abort();
  }
};
