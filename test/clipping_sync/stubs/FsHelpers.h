#pragma once
#include <HalStorage.h>

#include <string>
namespace FsHelpers {
inline bool directoryIterationFailed(FsFile&) { return false; }
inline bool hasEpubExtension(const std::string& s) { return s.ends_with(".epub"); }
inline bool isEpubReaderBook(const std::string& s) { return hasEpubExtension(s); }
}  // namespace FsHelpers
