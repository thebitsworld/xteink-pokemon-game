#include "UiAppHelpers.h"

#include <Memory.h>

#include <array>

namespace UiAppThemeDetail {

// In PSRAM on readers that have it (3.4 KB of internal RAM).
freeink::ui::ThemeTokens* tokenSlots() {
  return extmemSingleton<std::array<freeink::ui::ThemeTokens, 2>>().data();
}

}  // namespace UiAppThemeDetail
