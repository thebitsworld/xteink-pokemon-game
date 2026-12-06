#pragma once

#include "components/themes/BaseTheme.h"

namespace TouchActionButtons {

inline int defaultHeight() { return 56; }
inline int defaultGap() { return 16; }

struct Layout {
  Rect buttons[2];
};

inline Layout vertical(const Rect& container, unsigned char, int, int) { return Layout{{container, container}}; }

}  // namespace TouchActionButtons
