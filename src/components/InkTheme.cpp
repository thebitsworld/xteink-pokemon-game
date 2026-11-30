#include "InkTheme.h"

#include <GfxRenderer.h>
#include <HalGPIO.h>

#include <algorithm>

#include "AppCapabilities.h"
#include "fontIds.h"

const ink::Theme& inkTheme(const GfxRenderer& renderer) {
  static ink::Theme theme;
  static bool built = false;
  if (built) return theme;
  ink::FontIds fonts;
  fonts.lexend10 = LEXENDDECA_10_FONT_ID;
  fonts.lexend12 = LEXENDDECA_12_FONT_ID;
  fonts.lexend14 = LEXENDDECA_14_FONT_ID;
  fonts.lexend16 = LEXENDDECA_16_FONT_ID;
  ink::Device device = ink::Device::X4;
  const int longSide = std::max(renderer.getScreenWidth(), renderer.getScreenHeight());
  if (longSide >= 1200) {
    device = ink::Device::Plus;
    fonts.lexend18 = INK_LEXEND_18_FONT_ID;
    fonts.lexend22 = INK_LEXEND_22_FONT_ID;
  } else if (gpio.deviceIsX3()) {
    device = ink::Device::X3;
  }
  theme = ink::themeFor(device, CROSSINK_APP_CAP_TOUCH != 0, fonts);
  built = true;
  return theme;
}
