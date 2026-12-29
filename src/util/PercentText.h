#pragma once

#include <cmath>
#include <cstddef>
#include <cstdio>

// "%.*f%%" for 0..100 without printing a float: newlib keeps the buffers of a float conversion for the task's life, and
// in the render task they first land in the middle of the memory a book needs in one piece (CrossPoint #4954).
// The value is scaled in double, which is exact here, and rounded as printf does (a tie goes to the even digit).
inline void formatPercentText(char* out, const size_t len, const float value, const int decimals) {
  if (decimals < 0 || decimals > 2 || !(value >= 0.0f && value <= 100.0f) || std::signbit(value)) {
    snprintf(out, len, "%.*f%%", decimals, static_cast<double>(value));
    return;
  }
  const unsigned scale = decimals == 0 ? 1 : decimals == 1 ? 10 : 100;
  const double scaled = static_cast<double>(value) * scale;
  unsigned rounded = static_cast<unsigned>(scaled);
  const double fraction = scaled - rounded;
  if (fraction > 0.5 || (fraction == 0.5 && rounded % 2 != 0)) ++rounded;
  if (decimals == 0) {
    snprintf(out, len, "%u%%", rounded);
  } else {
    snprintf(out, len, "%u.%0*u%%", rounded / scale, decimals, rounded % scale);
  }
}
