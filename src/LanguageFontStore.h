#pragma once

#include <cstddef>
#include <cstdint>

class GfxRenderer;

// The script font of the active UI language (PLAN 200). The built-in faces carry Latin and Vietnamese only; a
// language written in Cyrillic, Hebrew or Arabic brings its letters as a .cplf file in the language bundle
// (/.crossink/languages/scripts/<script>-<bits>bit.cplf, scripts/build_language_fonts.py). At boot the file is
// copied into the asset cache once (the end of the hyphenation region's bank 1, kept free for it), mapped like the
// built-in faces (flash mmap; a PSRAM snapshot of the SD image on the Plus) and attached to every UI and reading
// font id as a per-glyph fallback. No RAM beyond the face records; no TTF needed on the X3 / X4.
namespace LanguageFontStore {

constexpr size_t REGION_SIZE = 384 * 1024;
constexpr const char* DIRECTORY = "/.crossink/languages/scripts";

// The script a UI language code needs beyond the built-in faces ("cyrillic", "hebrew", "arabic"), nullptr for
// Latin-script languages.
const char* scriptFor(const char* languageCode);

// After storage, I18n and the built-in fonts are up and before the filename fallback attaches: install the
// language's script font from the SD card when it changed, map it, attach it. Leaves the renderer untouched when
// the language needs none or no valid font is available (missing letters then draw as the replacement glyph).
void attach(GfxRenderer& renderer, const char* languageCode);

// The attached font's script, or nullptr.
const char* attachedScript();

}  // namespace LanguageFontStore
