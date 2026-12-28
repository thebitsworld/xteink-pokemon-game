#pragma once

#include <HalStorage.h>

#include <cstddef>
#include <cstdint>

// ArduinoJson escapes common whitespace but writes other control bytes verbatim.
// Keep every SD-staged body valid JSON without an expanded in-memory string.
class JsonUploadWriter {
 public:
  explicit JsonUploadWriter(FsFile& file) : file(file) {}
  size_t write(uint8_t value) {
    if (value < 0x20) {
      static constexpr char HEX_DIGITS[] = "0123456789abcdef";
      const char escaped[] = {'\\', 'u', '0', '0', HEX_DIGITS[value >> 4], HEX_DIGITS[value & 15]};
      return emit(reinterpret_cast<const uint8_t*>(escaped), sizeof(escaped)) ? 1 : 0;
    }
    return emit(&value, 1) ? 1 : 0;
  }
  size_t write(const uint8_t* data, size_t length) {
    size_t count = 0;
    while (count < length && write(data[count])) ++count;
    return count;
  }
  bool finish() { return flush() && ok; }

 private:
  bool emit(const uint8_t* data, size_t length) {
    if (!ok) return false;
    for (size_t i = 0; i < length; ++i) {
      if (used == sizeof(buffer) && !flush()) return false;
      buffer[used++] = data[i];
    }
    return true;
  }
  bool flush() {
    if (used) ok = ok && file.write(buffer, used) == used;
    used = 0;
    return ok;
  }
  FsFile& file;
  uint8_t buffer[128];
  size_t used = 0;
  bool ok = true;
};
