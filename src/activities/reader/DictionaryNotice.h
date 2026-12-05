#pragma once

class GfxRenderer;

// xteink-pokemon: Look Up stays visible without a dictionary (touch hold, word-select toolbar, reader menu, the
// long-press shortcut); choosing it then says why nothing happens and where to fix it, instead of hiding the action.
namespace DictionaryNotice {

// True when the SD card has a dictionary folder (/.dictionaries or /dictionaries).
bool dictionaryFolderPresent();

// Shows a toast: "No dictionary installed" with where to copy one, or "No dictionary set" with where to choose one
// when the card already has a dictionary folder. Blocks for a moment so it can be read, then returns.
void show(const GfxRenderer& renderer);

}  // namespace DictionaryNotice
