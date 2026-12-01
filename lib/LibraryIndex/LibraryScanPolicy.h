#pragma once

#include <string_view>

namespace library {
// Normalize only leading root aliases, not nested user folder names.
inline std::string_view normalizeLibraryRootAliases(std::string_view path) {
  while (!path.empty()) {
    const auto end = path.find('/');
    const auto part = path.substr(0, end);
    if (!part.empty() && part != ".") break;
    if (end == std::string_view::npos) return {};
    path.remove_prefix(end + 1);
  }
  return path;
}

// FAT names are case-insensitive: lower-case `name` against an already lower-case `expected`.
inline bool libraryNameEquals(const std::string_view name, const std::string_view expected) {
  if (name.size() != expected.size()) return false;
  for (size_t i = 0; i < name.size(); ++i) {
    const char c = name[i] >= 'A' && name[i] <= 'Z' ? name[i] + ('a' - 'A') : name[i];
    if (c != expected[i]) return false;
  }
  return true;
}

// Root-only resource folders stay accessible in File Browser. No allocations.
inline bool isLibraryResourceDirectory(std::string_view path) {
  path = normalizeLibraryRootAliases(path);
  const auto root = path.substr(0, path.find('/'));
  // xteink-pokemon: "pokemon" holds the game's art.
  for (const auto name : {std::string_view("fonts"), std::string_view("dictionaries"), std::string_view("plugins"),
                          std::string_view("sleep"), std::string_view("sleep-overlay"), std::string_view("pokemon")}) {
    if (libraryNameEquals(root, name)) return true;
  }
  return false;
}

// Files the firmware itself writes to the card's root (a crash report, the dictionary's lookup history): text
// files, but not books. The same names in a folder are the user's. No allocations.
inline bool isLibraryResourceFile(std::string_view path) {
  path = normalizeLibraryRootAliases(path);
  if (path.find('/') != std::string_view::npos) return false;
  for (const auto name : {std::string_view("crash_report.txt"), std::string_view("dictionary_history.txt")}) {
    if (libraryNameEquals(path, name)) return true;
  }
  return false;
}
}  // namespace library
