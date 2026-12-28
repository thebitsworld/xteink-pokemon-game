#pragma once

#include <cstdint>
#include <string>
#include <vector>

class GfxRenderer;

// Settings > Display > UI font (PLAN 173): the menus in a family of the SD card's font folders. The letters the menus
// need are copied once into /.crosspoint/ui-font.bin (lib/EpdFont/BakedFont.h) and drawn from PSRAM, so later boots
// read one small file and neither USB Drive nor a removed card takes them away. Books keep their own font. Readers
// without PSRAM (X3, X4) have no room for this: every call does nothing there.
class UiFontSystem {
 public:
  enum class Error : uint8_t { None, Read, Memory, Size, Save };
  struct Family {
    std::string name;
    bool usable = true;  // it has a size that fits every menu text
  };

  // Shows the copy prepared when the font was chosen; without it the menus stay in the built-in font.
  // At boot, after the built-in fonts, the language font and the filename font are registered.
  void begin(GfxRenderer& renderer);
  void listFamilies(std::vector<Family>& families);
  // Prepares and shows a family (seconds), "" the built-in font. After an error the font shown before stays. Hold the render
  // lock. The caller saves the setting.
  Error select(GfxRenderer& renderer, const char* family);
  // The built-in font while a Lua app runs. Hold the render lock.
  void pause(GfxRenderer& renderer, bool paused);
  bool active() const;
  // The theme takes INK_UI_* ids: where its usual ids belong to the reader too (not on the Plus).
  bool usesThemeIds() const;
};

extern UiFontSystem uiFontSystem;
