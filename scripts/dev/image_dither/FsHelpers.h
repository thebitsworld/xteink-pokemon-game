#pragma once
#include <string>
namespace FsHelpers {
inline bool hasJpgExtension(const std::string& e) { return e == ".jpg" || e == ".jpeg"; }
inline bool hasPngExtension(const std::string& e) { return e == ".png"; }
}  // namespace FsHelpers
