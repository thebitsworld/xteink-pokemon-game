#include "UiFontSystem.h"

UiFontSystem uiFontSystem;

#if CROSSINK_SCALABLE_FONTS

#include <BakedFont.h>
#include <GfxRenderer.h>
#include <HalScalableFont.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Memory.h>
#include <OwnedFileSwap.h>
#include <SdCardFont.h>
#include <Utf8.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <memory>
#include <new>

#include "CrossPointSettings.h"
#include "SdCardFontSystem.h"
#include "components/InkTheme.h"
#include "fontIds.h"

namespace {
constexpr char TAG[] = "UIFONT";
constexpr char BAKED_FILE[] = "/.crosspoint/ui-font.bin";

struct MenuSize {
  uint8_t points;
  bool regular;
  bool bold;
  bool optional;  // small notes: they stay in the built-in font when the family has nothing this small
};
struct Target {
  int fontId;
  uint8_t points;
};
#if CROSSINK_INK_LARGE_FONTS
constexpr MenuSize kSizes[] = {
    {12, true, true, false}, {14, true, true, false}, {16, true, true, false}, {18, false, true, false}};
constexpr Target kTargets[] = {{INK_UI_12_FONT_ID, 12}, {INK_UI_14_FONT_ID, 14}, {INK_UI_16_FONT_ID, 16},
                               {INK_UI_18_FONT_ID, 18}, {UI_10_FONT_ID, 14},     {UI_12_FONT_ID, 16},
                               {SMALL_FONT_ID, 12}};
#else
constexpr MenuSize kSizes[] = {{8, true, false, true},
                               {10, true, true, false},
                               {12, true, true, false},
                               {14, true, true, false},
                               {16, true, true, false}};
constexpr Target kTargets[] = {{SMALL_FONT_ID, 8},      {UI_10_FONT_ID, 10},     {UI_12_FONT_ID, 12},
                               {INK_UI_10_FONT_ID, 10}, {INK_UI_12_FONT_ID, 12}, {INK_UI_14_FONT_ID, 14},
                               {INK_UI_16_FONT_ID, 16}};
#endif

HeapByteBuffer block;
baked_font::Face faces[baked_font::MAX_FACES];
size_t faceCount = 0;
alignas(EpdFont) uint8_t fontStorage[baked_font::MAX_FACES][sizeof(EpdFont)];
bool paused = false;

const EpdFont* fontFor(const uint8_t points, const bool bold) {
  for (size_t i = 0; i < faceCount; ++i) {
    if (faces[i].points == points && faces[i].bold == bold) return reinterpret_cast<const EpdFont*>(fontStorage[i]);
  }
  return nullptr;
}

void attach(GfxRenderer& renderer) {
#if !CROSSINK_INK_LARGE_FONTS
  if (faceCount) {
    renderer.copyFont(NOTOSANS_10_FONT_ID, INK_UI_10_FONT_ID);
    renderer.copyFont(NOTOSANS_12_FONT_ID, INK_UI_12_FONT_ID);
    renderer.copyFont(NOTOSANS_14_FONT_ID, INK_UI_14_FONT_ID);
    renderer.copyFont(NOTOSANS_16_FONT_ID, INK_UI_16_FONT_ID);
  }
#endif
  for (const auto& target : kTargets) {
    const EpdFont* bold = paused ? nullptr : fontFor(target.points, true);
    const EpdFont* regular = paused ? nullptr : fontFor(target.points, false);
    renderer.setUiFonts(target.fontId, regular ? regular : bold, bold);
  }
}

// A card prepared on another reader may lack this one's sizes.
bool complete(const size_t count) {
  return std::all_of(std::begin(kSizes), std::end(kSizes), [count](const MenuSize& size) {
    const auto has = [&](const bool bold) {
      return std::any_of(faces, faces + count,
                         [&](const baked_font::Face& face) { return face.points == size.points && face.bold == bold; });
    };
    return size.optional || ((!size.regular || has(false)) && (!size.bold || has(true)));
  });
}

// Shows a checked block; the old one goes only after nothing points into it.
bool show(GfxRenderer& renderer, HeapByteBuffer&& next, const size_t bytes, const char* family) {
  const size_t before = faceCount;
  faceCount = 0;
  attach(renderer);
  const size_t count = next ? baked_font::parse(next.get(), bytes, family, faces) : 0;
  if (!count || !complete(count)) {
    if (before && block) {
      // faces may be half overwritten: point them at the old block again.
      baked_font::Header header;
      std::memcpy(&header, block.get(), sizeof(header));
      faceCount = baked_font::parse(block.get(), header.bytes, header.family, faces);
      attach(renderer);
    }
    return false;
  }
  block = std::move(next);
  for (size_t i = 0; i < count; ++i) new (fontStorage[i]) EpdFont(&faces[i].data);
  faceCount = count;
  attach(renderer);
  return true;
}

HeapByteBuffer allocate(const size_t bytes) {
#ifdef SIMULATOR
  return makeAlignedByteBufferNoThrow(bytes);
#else
  return makeAlignedByteBufferNoThrow(bytes, MemoryPool::Psram);
#endif
}

bool loadBaked(GfxRenderer& renderer, const char* family) {
  HalFile file;
  if (!OwnedFileSwap::recover(BAKED_FILE) || !Storage.exists(BAKED_FILE) ||
      !Storage.openFileForRead(TAG, BAKED_FILE, file)) {
    return false;
  }
  const size_t bytes = file.size();
  HeapByteBuffer next;
  if (bytes >= sizeof(baked_font::Header) && bytes <= baked_font::MAX_BYTES) next = allocate(bytes);
  const bool read = next && file.read(next.get(), bytes) == static_cast<int>(bytes);
  file.close();
  return read && show(renderer, std::move(next), bytes, family);
}

const uint8_t* bitmapOf(const void* context, const EpdFontData* data, const EpdGlyph* glyph) {
  // Thousands of letters are drawn from outlines here: let the idle task run (task watchdog).
  static uint8_t letters = 0;
  if (++letters % 32 == 0) delay(1);
  return static_cast<const GfxRenderer*>(context)->getGlyphBitmap(data, glyph);
}

using Error = UiFontSystem::Error;

Error bakeOutlines(GfxRenderer& renderer, const SdCardFontFamilyInfo& family, baked_font::Writer& writer) {
  const auto* regularFile = family.findFile(0, 0);
  const auto* boldFile = family.findFile(0, 1);
  if (!regularFile) return Error::Read;
  freeink::font::FtFont::RenderOptions options;
  options.hinting = freeink::font::FtFont::HintingMode::Auto;
  // One face open at a time.
  for (const bool bold : {false, true}) {
    const auto* file = bold && boldFile ? boldFile : regularFile;
    HalScalableFont font;
    size_t bytes = 0;
    if (!HalScalableFont::fileSize(file->path.c_str(), bytes, HalScalableFont::MaxFilenameFileBytes)) {
      return Error::Read;
    }
    const auto mode =
        bytes > HalScalableFont::MaxFileBytes ? HalScalableFont::FileMode::Filename : HalScalableFont::FileMode::Auto;
    if (!font.openFile(file->path.c_str(), HalScalableFont::MaxFilenameFileBytes, options, mode)) {
      return font.lastLoadError() == FontLoadError::Memory ? Error::Memory : Error::Read;
    }
    for (const auto& size : kSizes) {
      if (bold ? !size.bold : !size.regular) continue;
      const EpdFont* sized = font.atSize(size.points);
      if (!sized) return Error::Memory;
      if (!writer.addFace(*sized, size.points, bold, bold && !boldFile, bitmapOf, &renderer)) return Error::Read;
    }
  }
  return Error::None;
}

Error bakeBitmaps(GfxRenderer& renderer, const SdCardFontFamilyInfo& family, baked_font::Writer& writer) {
  const auto sizes = family.availableSizes();
  std::string letters;
  letters.reserve(1200);
  for (size_t i = 0; const uint32_t cp = baked_font::codepointAt(i); ++i) utf8AppendCodepoint(cp, letters);
  for (const auto& size : kSizes) {
    const uint8_t source = baked_font::sourceSize(sizes.data(), sizes.size(), size.points);
    if (!source) {
      if (size.optional) continue;
      return Error::Size;
    }
    const auto* file = family.findFile(source, 0);
    auto font = makeUniqueNoThrow<SdCardFont>();
    if (!font) return Error::Memory;
    if (!file || !font->load(file->path.c_str())) return Error::Read;
    for (const bool bold : {false, true}) {
      if (bold ? !size.bold : !size.regular) continue;
      const uint8_t style = bold && font->getEpdFont(1) ? 1 : 0;
      font->prewarm(letters.c_str(), 1u << style);
      const EpdFont* face = font->getEpdFont(style);
      if (font->lastPrewarmFailed()) return Error::Memory;
      if (!face || !writer.addFace(*face, size.points, bold, bold && style == 0, bitmapOf, &renderer)) {
        return Error::Read;
      }
    }
  }
  return Error::None;
}

Error bake(GfxRenderer& renderer, const char* name) {
  const unsigned long started = millis();
  sdFontSystem.ensureRegistry();
  const auto* family = sdFontSystem.registry().findFamily(name);
  if (!family) return Error::Read;
  ScalableFontAccess access;
  // A streamed reader font keeps its file open, and SdFat cannot open it twice; books load it again.
  if (std::strcmp(SETTINGS.sdFontFamilyName, name) == 0) sdFontSystem.releaseLoadedFont(renderer);
  auto memory = allocate(baked_font::MAX_BYTES);
  if (!memory) return Error::Memory;
  baked_font::Writer writer(memory.get(), baked_font::MAX_BYTES, name);
  const Error error =
      family->isScalable() ? bakeOutlines(renderer, *family, writer) : bakeBitmaps(renderer, *family, writer);
  if (error != Error::None) return error;
  const size_t bytes = writer.finish();
  if (!bytes) return Error::Read;
  auto exact = allocate(bytes);
  if (!exact) return Error::Memory;
  std::memcpy(exact.get(), memory.get(), bytes);
  memory.reset();
  // Later boots read this file only: drawing the letters takes too long to do there.
  if (!OwnedFileSwap::save(TAG, BAKED_FILE, exact.get(), bytes)) return Error::Save;
  if (!show(renderer, std::move(exact), bytes, name)) return Error::Read;
  LOG_INF(TAG, "%s prepared: %u faces, %u KB in %lu ms", name, unsigned(faceCount), unsigned(bytes / 1024),
          millis() - started);
  return Error::None;
}
}  // namespace

void UiFontSystem::begin(GfxRenderer& renderer) {
  const char* wanted = SETTINGS.uiFontFamily;
  if (!wanted[0]) return;
  const unsigned long started = millis();
  if (loadBaked(renderer, wanted)) {
    LOG_INF(TAG, "%s: %u faces in %lu ms", wanted, unsigned(faceCount), millis() - started);
    return;
  }
  LOG_ERR(TAG, "No prepared copy of %s: built-in menu font", wanted);
}

void UiFontSystem::listFamilies(std::vector<Family>& families) {
  families.clear();
  sdFontSystem.ensureRegistry();
  const auto& found = sdFontSystem.registry().getFamilies();
  families.reserve(found.size() + 1);  // the picker puts Default first
  for (const auto& family : found) {
    if (family.name.size() >= sizeof(SETTINGS.uiFontFamily)) continue;
    bool usable = true;
    if (!family.isScalable()) {
      const auto sizes = family.availableSizes();
      usable = std::all_of(std::begin(kSizes), std::end(kSizes), [&](const MenuSize& size) {
        return size.optional || baked_font::sourceSize(sizes.data(), sizes.size(), size.points) != 0;
      });
      family.releaseDetails();
    }
    families.push_back({family.name, usable});
  }
}

UiFontSystem::Error UiFontSystem::select(GfxRenderer& renderer, const char* family) {
  if (family[0]) return bake(renderer, family);
  faceCount = 0;
  attach(renderer);
  block.reset();
  return Error::None;
}

void UiFontSystem::pause(GfxRenderer& renderer, const bool pausedNow) {
  if (paused == pausedNow) return;
  paused = pausedNow;
  if (faceCount) attach(renderer);
}

bool UiFontSystem::active() const { return faceCount != 0; }

bool UiFontSystem::usesThemeIds() const {
#if CROSSINK_INK_LARGE_FONTS
  return false;
#else
  return faceCount != 0;
#endif
}

#else

void UiFontSystem::begin(GfxRenderer&) {}
void UiFontSystem::listFamilies(std::vector<Family>& families) { families.clear(); }
UiFontSystem::Error UiFontSystem::select(GfxRenderer&, const char*) { return Error::None; }
void UiFontSystem::pause(GfxRenderer&, bool) {}
bool UiFontSystem::active() const { return false; }
bool UiFontSystem::usesThemeIds() const { return false; }

#endif
