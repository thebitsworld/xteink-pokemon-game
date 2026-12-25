#pragma once

#include <string>

namespace FsHelpers {
inline std::string decodeUriEscapes(const std::string& path) {
  std::string out;
  for (size_t i = 0; i < path.size(); ++i) {
    if (path[i] == '%' && i + 2 < path.size()) {
      out += static_cast<char>(std::stoi(path.substr(i + 1, 2), nullptr, 16));
      i += 2;
    } else {
      out += path[i];
    }
  }
  return out;
}
inline std::string normalisePath(const std::string& path) { return path; }
}  // namespace FsHelpers
