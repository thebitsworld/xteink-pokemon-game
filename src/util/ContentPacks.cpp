#include "ContentPacks.h"

#include <ArduinoJson.h>

#include <algorithm>

namespace content {
namespace {

constexpr size_t MAX_TEXT = 96;

bool endsWith(const std::string_view text, const std::string_view end) {
  return text.size() > end.size() && text.substr(text.size() - end.size()) == end;
}

bool endsWithAny(const std::string_view name, const std::initializer_list<std::string_view> ends) {
  return std::any_of(ends.begin(), ends.end(), [name](const auto end) { return endsWith(name, end); });
}

bool readFile(const JsonObjectConst object, const Kind kind, File& file) {
  file.name = object["name"] | "";
  file.asset = object["asset"] | "";
  file.sha256 = object["sha256"] | "";
  file.bytes = object["bytes"] | 0u;
  return isSafeName(file.name) && isAllowedFile(kind, file.name) && isSafeName(file.asset) &&
         isHexSha256(file.sha256) && file.bytes > 0 && file.bytes <= MAX_FILE_BYTES;
}

bool readPack(const JsonObjectConst object, const Kind kind, Pack& pack) {
  pack.id = object["id"] | "";
  pack.name = object["name"] | "";
  pack.license = object["license"] | "";
  pack.source = object["source"] | "";
  const JsonArrayConst files = object["files"];
  if (!isSafeName(pack.id) || pack.name.empty() || pack.name.size() > MAX_TEXT || pack.license.empty() ||
      pack.license.size() > MAX_TEXT || pack.source.size() > MAX_TEXT || files.size() == 0 ||
      files.size() > MAX_FILES) {
    return false;
  }
  pack.files.reserve(files.size());
  for (const JsonObjectConst entry : files) {
    File file;
    if (!readFile(entry, kind, file)) return false;
    const bool twice = std::any_of(pack.files.begin(), pack.files.end(),
                                   [&file](const File& other) { return other.name == file.name; });
    if (twice) return false;
    pack.files.push_back(std::move(file));
  }
  const auto has = [&pack](const std::initializer_list<std::string_view> ends) {
    return std::any_of(pack.files.begin(), pack.files.end(),
                       [ends](const File& file) { return endsWithAny(file.name, ends); });
  };
  return kind == Kind::Dictionary ? has({".idx"}) && has({".dict", ".dict.dz"}) : has({".vtts"});
}

}  // namespace

bool isSafeName(const std::string_view name) {
  if (name.empty() || name.size() > 63 || name.front() == '.' || name.back() == '.') return false;
  return std::all_of(name.begin(), name.end(), [](const char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '_' ||
           c == '-';
  });
}

bool isHexSha256(const std::string_view text) {
  return text.size() == 64 && std::all_of(text.begin(), text.end(), [](const char c) {
           return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
         });
}

bool isAllowedFile(const Kind kind, const std::string_view name) {
  if (name == MARKER) return false;
  return kind == Kind::Dictionary
             ? endsWithAny(name, {".ifo", ".idx", ".dict", ".dict.dz", ".syn", ".oft", ".cspt", ".txt"})
             : endsWithAny(name, {".vtts", ".bin", ".txt"});
}

bool parseManifest(const std::string& json, const Kind kind, std::vector<Pack>& packs) {
  packs.clear();
  if (json.size() > MAX_MANIFEST_BYTES) return false;
  JsonDocument doc;
  if (deserializeJson(doc, json) || (doc["version"] | 0) != MANIFEST_VERSION || !doc["packs"].is<JsonArrayConst>()) {
    return false;
  }
  for (const JsonObjectConst object : doc["packs"].as<JsonArrayConst>()) {
    if (packs.size() == MAX_PACKS) break;
    Pack pack;
    if (!readPack(object, kind, pack)) continue;
    const bool twice =
        std::any_of(packs.begin(), packs.end(), [&pack](const Pack& other) { return other.id == pack.id; });
    if (!twice) packs.push_back(std::move(pack));
  }
  return true;
}

std::string signature(const Pack& pack) {
  std::string text = pack.name + "\n" + pack.license + "\n";
  for (const auto& file : pack.files) text += file.sha256 + "  " + file.name + "\n";
  return text;
}

}  // namespace content
