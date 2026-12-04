#include "KeyboardLayoutSet.h"

#include "CrossPointSettings.h"

namespace keyboard_layouts {
namespace {

uint8_t forLanguage(const Language language) {
  for (uint8_t i = 0; i < COUNT; ++i) {
    if (ALL[i].language == language) return i;
  }
  return 0;  // English
}

constexpr uint16_t ALL_BITS = static_cast<uint16_t>((uint32_t{1} << COUNT) - 1);

uint16_t layoutBit(const uint8_t i) { return i < COUNT ? bitAt(i) : 0; }

}  // namespace

uint16_t enabled() {
  const uint16_t configured = static_cast<uint16_t>(SETTINGS.keyboardLayouts & ALL_BITS);
  if (configured != 0) {
    // URL and credential fields still need a Latin layout even when a settings
    // file was hand-edited to contain only Cyrillic or Hebrew.
    return (configured & LATIN_BITS) != 0
               ? configured
               : static_cast<uint16_t>(configured | layoutBit(0));
  }

  return static_cast<uint16_t>(layoutBit(forLanguage(I18N.getLanguage())) | layoutBit(0));
}

uint8_t startingIndex() {
  const uint8_t preferred = forLanguage(I18N.getLanguage());
  if (enabled() & layoutBit(preferred)) return preferred;
  return nextIndex(preferred);
}

uint8_t nextIndex(const uint8_t current) {
  const uint16_t mask = enabled();
  const uint8_t start = current < COUNT ? current : 0;
  for (uint8_t step = 1; step <= COUNT; ++step) {
    const uint8_t i = static_cast<uint8_t>((start + step) % COUNT);
    if (mask & bitAt(i)) return i;
  }
  return current;
}

}  // namespace keyboard_layouts
