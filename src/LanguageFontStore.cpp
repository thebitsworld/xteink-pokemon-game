#include "LanguageFontStore.h"

#include <AssetCacheStorage.h>
#include <EpdFont.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <LanguageCache.h>
#include <LanguageFontFormat.h>
#include <Logging.h>
#include <Memory.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#include "components/InkTheme.h"
#include "fontIds.h"

namespace LanguageFontStore {
namespace {

constexpr const char* TAG = "LANGFONT";

struct LanguageScript {
  const char* code;
  const char* script;
};
// UI language code -> script font. Keep in step with LANGUAGE_SCRIPTS in scripts/build_language_fonts.py.
constexpr LanguageScript kLanguageScripts[] = {
    {"RU", "cyrillic"}, {"UK", "cyrillic"}, {"BE", "cyrillic"}, {"BG", "cyrillic"},
    {"KK", "cyrillic"}, {"HE", "hebrew"},   {"AR", "arabic"},   {"FA", "arabic"},
};

#if CROSSINK_INK_LARGE_FONTS
// The Plus: the 1-bit notoui set under the ids main.cpp registers it with.
constexpr uint8_t kBits = 1;
struct Target {
  int fontId;
  uint8_t points;
};
constexpr Target kTargets[] = {
    {INK_UI_10_FONT_ID, 10}, {INK_UI_12_FONT_ID, 12}, {INK_UI_14_FONT_ID, 14},   {INK_UI_16_FONT_ID, 16},
    {INK_UI_18_FONT_ID, 18}, {UI_10_FONT_ID, 14},     {UI_12_FONT_ID, 16},       {SMALL_FONT_ID, 12},
    {NOTOSANS_14_FONT_ID, 14}, {NOTOSANS_16_FONT_ID, 16},
};
#else
// X3 / X4 / X4 Pro / X4 Classic: the 2-bit Noto Sans set (UI and built-in reading font).
constexpr uint8_t kBits = 2;
struct Target {
  int fontId;
  uint8_t points;
};
constexpr Target kTargets[] = {
    {NOTOSANS_10_FONT_ID, 10}, {NOTOSANS_12_FONT_ID, 12}, {NOTOSANS_14_FONT_ID, 14}, {NOTOSANS_16_FONT_ID, 16},
    {UI_10_FONT_ID, 10},       {UI_12_FONT_ID, 12},       {SMALL_FONT_ID, 8},
};
#endif

AssetCacheStorage storage;
AssetCacheStorage::Mapping mapping;
language_font::Face faces[language_font::MAX_FACES];
EpdFontData faceData[language_font::MAX_FACES];
// Constructed in place once the faces are known (EpdFont has no default constructor).
alignas(EpdFont) unsigned char fontStorage[language_font::MAX_FACES][sizeof(EpdFont)];
const char* attached_ = nullptr;

EpdFont* fontAt(size_t i) { return reinterpret_cast<EpdFont*>(fontStorage[i]); }

bool regionOffset(size_t& offset) {
  const size_t size = storage.size();
  if (size < 2 * language_cache::SLOT_SIZE) return false;
  const size_t capacity = language_cache::slotOffset(size, 0);
  // HyphenationPackStore keeps this tail out of its local packs only when its region is this large.
  if (capacity < 4 * REGION_SIZE) return false;
  offset = capacity - REGION_SIZE;
  return true;
}

void scriptPath(const char* script, char (&path)[96]) {
  std::snprintf(path, sizeof(path), "%s/%s-%ubit.cplf", DIRECTORY, script, unsigned(kBits));
}

bool sameFont(const language_font::Header& a, const language_font::Header& b) {
  return a.fileSize == b.fileSize && a.crc == b.crc && a.bits == b.bits && !std::strcmp(a.script, b.script);
}

bool wanted(const language_font::Header& h, const char* script) {
  return h.bits == kBits && !std::strcmp(h.script, script) && h.fileSize <= REGION_SIZE;
}

// Copies the SD file into the region: body first, the header (with its magic) last, so an interrupted copy leaves
// no valid font behind.
bool install(HalFile& file, const language_font::Header& source, size_t offset) {
  if (!storage.begin(true)) {
    LOG_ERR(TAG, "Asset cache unavailable for the script font");
    return false;
  }
  const size_t eraseBytes = (source.fileSize + 4095u) & ~size_t(4095u);
  if (!storage.erase(offset, eraseBytes)) {
    LOG_ERR(TAG, "Cannot erase the script font region");
    return false;
  }
  constexpr size_t CHUNK = 4096;
  auto buffer = makeUniqueNoThrow<uint8_t[]>(CHUNK);
  if (!buffer) {
    LOG_ERR(TAG, "No memory to copy the script font");
    return false;
  }
  uint8_t head[language_font::HEADER_SIZE];
  if (!file.seekSet(0) || file.read(head, sizeof(head)) != static_cast<int>(sizeof(head))) return false;
  static constexpr uint8_t zero[4] = {0, 0, 0, 0};
  uint32_t crc = language_font::crc32Update(0, head, language_font::CRC_OFFSET);
  crc = language_font::crc32Update(crc, zero, sizeof(zero));
  crc = language_font::crc32Update(crc, head + language_font::CRC_OFFSET + 4,
                                   sizeof(head) - language_font::CRC_OFFSET - 4);
  for (size_t done = sizeof(head); done < source.fileSize;) {
    const size_t n = std::min<size_t>(CHUNK, source.fileSize - done);
    if (file.read(buffer.get(), n) != static_cast<int>(n) || !storage.write(offset + done, buffer.get(), n)) {
      LOG_ERR(TAG, "Cannot copy the script font at %u", unsigned(done));
      return false;
    }
    crc = language_font::crc32Update(crc, buffer.get(), n);
    done += n;
  }
  if (crc != source.crc) {
    LOG_ERR(TAG, "Script font on the card fails its CRC");
    return false;
  }
  if (!storage.write(offset, head, sizeof(head))) return false;
  LOG_INF(TAG, "Installed %s (%u bytes)", source.script, unsigned(source.fileSize));
  return true;
}

}  // namespace

const char* scriptFor(const char* languageCode) {
  if (!languageCode) return nullptr;
  for (const auto& entry : kLanguageScripts) {
    if (!std::strcmp(entry.code, languageCode)) return entry.script;
  }
  return nullptr;
}

const char* attachedScript() { return attached_; }

void attach(GfxRenderer& renderer, const char* languageCode) {
  if (attached_) return;
  const char* script = scriptFor(languageCode);
  if (!script) return;
  if (!storage.begin(false)) {
    LOG_ERR(TAG, "Asset cache unavailable");
    return;
  }
  size_t offset = 0;
  if (!regionOffset(offset)) {
    LOG_ERR(TAG, "Asset cache too small for a script font");
    return;
  }

  uint8_t head[language_font::HEADER_SIZE];
  language_font::Header installed;
  const bool haveInstalled = storage.read(offset, head, sizeof(head)) &&
                             language_font::parseHeader(head, sizeof(head), installed) && wanted(installed, script);

  char path[96];
  scriptPath(script, path);
  HalFile file;
  if (Storage.exists(path) && Storage.openFileForRead(TAG, path, file)) {
    language_font::Header source;
    const bool valid = file.read(head, sizeof(head)) == static_cast<int>(sizeof(head)) &&
                       language_font::parseHeader(head, sizeof(head), source) && wanted(source, script) &&
                       file.fileSize() == source.fileSize;
    if (!valid) {
      LOG_ERR(TAG, "Not a %s script font: %s", script, path);
    } else if (!haveInstalled || !sameFont(installed, source)) {
      if (!install(file, source, offset)) {
        file.close();
        return;
      }
      installed = source;
    }
    file.close();
  } else if (!haveInstalled) {
    LOG_ERR(TAG, "No %s script font: copy the language bundle again (%s)", script, path);
    return;
  }

  if (!storage.map(offset, installed.fileSize, mapping)) {
    LOG_ERR(TAG, "Cannot map the script font");
    return;
  }
  // Checked on every boot: the region shares a bank with the hyphenation packs.
  if (language_font::fileCrc(mapping.data, mapping.size) != installed.crc ||
      !language_font::parseHeader(mapping.data, mapping.size, installed) ||
      !language_font::parseFaces(mapping.data, mapping.size, installed, faces)) {
    LOG_ERR(TAG, "Installed script font is damaged: copy the language bundle again");
    AssetCacheStorage::unmap(mapping);
    return;
  }
  for (uint16_t i = 0; i < installed.faceCount; ++i) {
    faceData[i] = language_font::fontData(mapping.data, faces[i], installed.bits == 2);
    new (fontStorage[i]) EpdFont(&faceData[i]);
  }
  const auto find = [&](uint8_t points, bool bold) -> const EpdFont* {
    for (uint16_t i = 0; i < installed.faceCount; ++i) {
      if (faces[i].pointSize == points && faces[i].bold == bold) return fontAt(i);
    }
    return nullptr;
  };
  unsigned count = 0;
  for (const auto& target : kTargets) {
    const EpdFont* bold = find(target.points, true);
    const EpdFont* regular = find(target.points, false);
    if (!regular) regular = bold;
    if (!regular) {
      LOG_ERR(TAG, "No %u pt face in the %s font", unsigned(target.points), script);
      continue;
    }
    if (renderer.setLanguageFallback(target.fontId, regular, bold)) ++count;
  }
  attached_ = script;
  language_font::setActiveIdentity(installed.crc);
  LOG_INF(TAG, "%s attached to %u fonts (%u faces, %u bytes)", script, count, unsigned(installed.faceCount),
          unsigned(installed.fileSize));
}

}  // namespace LanguageFontStore
