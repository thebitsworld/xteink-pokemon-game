#pragma once

#include <string>
#include <string_view>

// Newer KOReader and Kobalt builds (CREngine DOM 20260812) write the first-sibling index on the two EPUB body steps:
// /body[1]/DocFragment[N]/body[1]/... Bring those to the /body/DocFragment[N]/body/... form this reader parses and
// sends; anything else stays as it is.
inline void normalizeEpubBodies(std::string& xpath) {
  constexpr std::string_view indexedRoot = "/body[1]/DocFragment[";
  constexpr std::string_view root = "/body/DocFragment[";
  if (xpath.starts_with(indexedRoot)) xpath.erase(5, 3);
  if (!xpath.starts_with(root)) return;

  constexpr std::string_view indexedBody = "/body[1]";
  const auto close = xpath.find(']', root.size());
  if (close == std::string::npos || xpath.compare(close + 1, indexedBody.size(), indexedBody) != 0) return;
  const auto suffix = close + 1 + indexedBody.size();
  if (suffix == xpath.size() || xpath[suffix] == '/' || xpath[suffix] == '.') xpath.erase(suffix - 3, 3);
}
