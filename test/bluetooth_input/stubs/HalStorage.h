#pragma once
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <map>
#include <string>
// A card in memory, empty at first.
struct HalFile {
  std::string* data = nullptr;
  int read(void* out, size_t size) {
    size = std::min(size, data->size());
    std::memcpy(out, data->data(), size);
    return static_cast<int>(size);
  }
  size_t write(const void* in, size_t size) {
    data->append(static_cast<const char*>(in), size);
    return size;
  }
  void close() {}
};
struct StorageStub {
  std::map<std::string, std::string> files;
  bool openFileForRead(const char*, const char* path, HalFile& file) {
    const auto found = files.find(path);
    if (found == files.end()) return false;
    file.data = &found->second;
    return true;
  }
  bool openFileForWrite(const char*, const char* path, HalFile& file) {
    file.data = &(files[path] = "");
    return true;
  }
  bool mkdir(const char*) { return true; }
  bool remove(const char* path) { return files.erase(path) != 0; }
  bool rename(const char* from, const char* to) {
    files[to] = files[from];
    return remove(from);
  }
};
inline StorageStub Storage;
