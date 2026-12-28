#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// xteink-pokemon (PLAN 124): the list of dictionaries or voices the reader can download, as published beside the fonts
// and quotes (scripts/generate_content_manifest.py). The list only names files; where they go is decided here, so a
// damaged or changed list cannot write anywhere else on the card.
namespace content {

enum class Kind : uint8_t { Dictionary, Voice };

struct File {
  std::string name;    // on the card, inside the pack's folder
  std::string asset;   // on the server, beside the list
  std::string sha256;  // 64 lower-case hex digits
  uint32_t bytes = 0;
};

struct Pack {
  std::string id;  // a dictionary's folder
  std::string name;
  std::string license;
  std::string source;
  std::vector<File> files;

  uint64_t totalBytes() const {
    uint64_t total = 0;
    for (const auto& file : files) total += file.bytes;
    return total;
  }
};

constexpr int MANIFEST_VERSION = 1;
constexpr size_t MAX_MANIFEST_BYTES = 16 * 1024;
constexpr size_t MAX_PACKS = 16;
constexpr size_t MAX_FILES = 10;
constexpr uint32_t MAX_FILE_BYTES = 64u * 1024 * 1024;
// In an installed dictionary's folder: which files the pack had. A folder without it is the user's own.
constexpr char MARKER[] = "pack.txt";

// Letters, digits, '.', '_' and '-', not starting with a dot, at most 63.
bool isSafeName(std::string_view name);
bool isHexSha256(std::string_view text);
// The file types a pack of this kind may bring (and nothing else).
bool isAllowedFile(Kind kind, std::string_view name);

// False: not a list this firmware can read. Packs it cannot use are left out.
bool parseManifest(const std::string& json, Kind kind, std::vector<Pack>& packs);

// What MARKER holds: changes when any file of the pack does.
std::string signature(const Pack& pack);

}  // namespace content
