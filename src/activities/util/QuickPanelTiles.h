#pragma once

#include <I18n.h>

#include <cstdint>

// xteink-pokemon: the switch tiles of the swipe-down panel on touch readers (X4 Pro, Metalio Plus), in the panel's
// order. Each kind's bit in CrossPointSettings::quickPanelHidden hides it (Settings > Controls > Quick panel tiles).
// Persisted by bit: append new kinds, never reorder.
enum class QuickTileKind : uint8_t { Wifi, Bluetooth, AutoRotate, Rotate, Touch, Dark, Light, Sound, Count };

constexpr int QUICK_TILE_KINDS = static_cast<int>(QuickTileKind::Count);
static_assert(QUICK_TILE_KINDS <= 8, "quickPanelHidden holds one bit per kind");

// Whether this reader has the tile at all (build and hardware). The panel also hides Rotate outside an EPUB or TXT
// book: it turns the page under it.
bool quickTileAvailable(QuickTileKind kind);
StrId quickTileLabel(QuickTileKind kind);

constexpr bool quickTileHidden(const uint8_t hiddenMask, const QuickTileKind kind) {
  return ((hiddenMask >> static_cast<uint8_t>(kind)) & 1U) != 0;
}
