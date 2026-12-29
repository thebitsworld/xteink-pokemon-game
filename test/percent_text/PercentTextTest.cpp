#include <gtest/gtest.h>

#include <cmath>
#include <limits>

#include "util/PercentText.h"

// Every value a status bar can show reads as "%.*f%%" would print it.
TEST(PercentText, MatchesFloatPrintf) {
  for (int decimals = 0; decimals <= 2; ++decimals) {
    const auto check = [decimals](const float value) {
      char expected[32];
      char actual[32];
      snprintf(expected, sizeof(expected), "%.*f%%", decimals, static_cast<double>(value));
      formatPercentText(actual, sizeof(actual), value, decimals);
      EXPECT_STREQ(actual, expected) << value << " with " << decimals << " decimals";
    };
    for (const float value : {0.0f, 100.0f, -0.0f, -1.25f, 100.125f, std::numeric_limits<float>::infinity(),
                              std::numeric_limits<float>::quiet_NaN()})
      check(value);
    const int scale = decimals == 0 ? 1 : decimals == 1 ? 10 : 100;
    for (int i = 0; i < 100 * scale; ++i) {
      const float boundary = (i + 0.5f) / scale;
      check(std::nextafter(boundary, 0.0f));
      check(boundary);
      check(std::nextafter(boundary, 100.0f));
    }
    for (int page = 1; page <= 997; ++page) check(static_cast<float>(page) / 997.0f * 100.0f);
  }
}
