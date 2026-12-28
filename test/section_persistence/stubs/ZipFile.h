#pragma once

#include <Print.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

class ZipFile {};  // Epub's destructor needs the type

enum class ZipStreamStatus { More, Done, Error };

// A chapter's member, unpacked: what the reader of the real archive would hand out.
class ZipFileStreamReader {
 public:
  inline static std::string contents;
  inline static size_t failAt = SIZE_MAX;
  bool begin() {
    produced_ = 0;
    return !contents.empty();
  }
  ZipStreamStatus pump(Print& out, const size_t limit) {
    const size_t count = std::min(limit, contents.size() - produced_);
    if (produced_ + count > failAt) return ZipStreamStatus::Error;
    if (out.write(reinterpret_cast<const uint8_t*>(contents.data()) + produced_, count) != count)
      return ZipStreamStatus::Error;
    produced_ += count;
    return produced_ == contents.size() ? ZipStreamStatus::Done : ZipStreamStatus::More;
  }
  void abort() {}
  size_t expectedSize() const { return contents.size(); }

 private:
  size_t produced_ = 0;
};
