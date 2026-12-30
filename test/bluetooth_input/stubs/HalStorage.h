#pragma once
#include <cstddef>
// An empty card.
struct HalFile {
  int read(void*, size_t) { return 0; }
  size_t write(const void*, size_t size) { return size; }
  void close() {}
};
struct StorageStub {
  bool openFileForRead(const char*, const char*, HalFile&) { return false; }
  bool openFileForWrite(const char*, const char*, HalFile&) { return true; }
  bool mkdir(const char*) { return true; }
  bool remove(const char*) { return true; }
  bool rename(const char*, const char*) { return true; }
};
inline StorageStub Storage;
