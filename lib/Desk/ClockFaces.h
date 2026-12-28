#pragma once

// Desk's clock faces (SETTINGS.deskClockFace): the parts that need no screen - which face, where the hands point, which
// segments a digit lights. Every frame follows from the time alone: the battery saver's deep-sleep ticks draw the last
// minute again to give the panel its previous frame, and that copy must match what is on the glass.
// Pure code, tested on the host (test/desk).

#include <cmath>
#include <cstdint>

namespace desk {

// Saved by number: append only.
enum class ClockFace : uint8_t { Digits, Dial, Cards, Segments, Calendar, Count };

inline ClockFace clockFaceOf(const uint8_t saved) {
  return saved < static_cast<uint8_t>(ClockFace::Count) ? static_cast<ClockFace>(saved) : ClockFace::Digits;
}

struct ClockPoint {
  int x = 0;
  int y = 0;
};

// The point `length` from the centre towards `sixtieths` of the dial (0 = 12 o'clock, clockwise, y down).
inline ClockPoint dialPoint(const int cx, const int cy, const float sixtieths, const float length) {
  const float a = sixtieths * 6.0f * 3.14159265f / 180.0f;
  return {cx + static_cast<int>(std::lround(length * std::sin(a))),
          cy - static_cast<int>(std::lround(length * std::cos(a)))};
}

// The hour hand's place in sixtieths of the dial; it creeps on with the minutes.
inline float hourHandAt(const int hour, const int minute) {
  return static_cast<float>(hour % 12) * 5.0f + static_cast<float>(minute) / 12.0f;
}

// Segments of a digit, bit 0 = a (top), then b, c, d, e, f clockwise, bit 6 = g (middle). 0 for anything but 0-9.
inline uint8_t digitSegments(const int digit) {
  constexpr uint8_t kSegments[10] = {0x3F, 0x06, 0x5B, 0x4F, 0x66, 0x6D, 0x7D, 0x07, 0x7F, 0x6F};
  return digit >= 0 && digit <= 9 ? kSegments[digit] : 0;
}

}  // namespace desk
