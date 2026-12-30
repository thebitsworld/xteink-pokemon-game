#pragma once

#include <Memory.h>
#include <stdint.h>

#include <algorithm>
#include <cstring>
#include <memory>

// xteink-pokemon: Floyd-Steinberg error diffusion for pictures that arrive in blocks (JPEG), without a buffer of whole
// rows. A pixel needs the errors of the three above it, the right one of which may lie in the next block: so every row
// of a block stops one pixel before the row above it and keeps those few grays for the next block. The result is the
// same as going through the whole picture row by row.
//
// The grays first go through the mean tones of the 4x4 matrix (DitherUtils.h): paper and ink stay without stray dots.
class JpegDiffusion {
 public:
  // `rows`: the most rows a block covers, a partly covered one included.
  static size_t bytesNeeded(const int width, const int rows) {
    return sizeof(int16_t) * (2 * static_cast<size_t>(width) + 1 + 3 * static_cast<size_t>(rows)) + width + rows +
           heldBefore(rows) + 256;
  }

  bool begin(const int width, const int rows, const bool mono) {
    const size_t bytes = bytesNeeded(width, rows);
    memory = makeUniqueNoThrow<uint8_t[]>(bytes);
    if (!memory) return false;
    memset(memory.get(), 0, bytes);
    maxRows = rows;
    this->mono = mono;
    auto* words = reinterpret_cast<int16_t*>(memory.get());
    errors = words + 1;
    sums = reinterpret_cast<uint16_t*>(errors + width);
    pieces = sums + width;
    right = reinterpret_cast<int16_t*>(pieces + rows);
    corner = right + rows;
    line = reinterpret_cast<uint8_t*>(corner + rows);
    tones = line + width + rows;
    held = tones + 256;
    for (int gray = 0; gray < 256; ++gray) {
      const int toned = mono ? ((gray - 8) * 272) >> 8 : ((gray - 29) * 322) >> 8;
      tones[gray] = static_cast<uint8_t>(std::clamp(toned, 0, 255));
    }
    return true;
  }
  void end() { memory.reset(); }
  bool active() const { return memory != nullptr; }
  int rows() const { return maxRows; }

  // For averaging: a column's sum in the row that goes on in the blocks below, and per row of a block the sum of the
  // column that goes on in the next block.
  uint16_t* columnSums() { return sums; }
  uint16_t* rowPieces() { return pieces; }

  // Where the grays of columns x0.. of the block's row `row` go before diffuse().
  uint8_t* grays(const int row, const int x0) { return line + std::min(row, x0); }

  // Finished pixels of a row: `count` values of the pixel cache, 0 (black) to 3 (white), from column x on.
  struct Span {
    int x, count;
    const uint8_t* values;
  };

  // Diffuses the block's row `row`, columns x0 to x1, top row first; `last`: the picture ends at x1. What comes back
  // begins up to `row` columns before x0 and holds until the next row.
  __attribute__((noinline, optimize("O2"))) Span diffuse(const int row, const int x0, const int x1, const bool last) {
    uint8_t* const kept = held + heldBefore(row);
    const int start = std::max(0, x0 - row);
    const int stop = last ? x1 : std::max(0, x1 - row);
    memcpy(line, kept, x0 - start);
    if (start == 0) right[row] = corner[row] = 0;
    int toRight = right[row], toCorner = corner[row];
    const int first = mono ? 256 : 43, second = 128, third = mono ? 256 : 213;
    const int whole = mono ? 3 : 1;
    const uint8_t* const curve = tones;
    int16_t* below = errors + start;
    uint8_t* pixel = line;
    uint8_t* const end = line + (stop - start);
    for (; pixel < end; ++pixel, ++below) {
      int wanted = curve[*pixel] + *below + toRight;
      if (wanted < 0) wanted = 0;
      if (wanted > 255) wanted = 255;
      const int level = (wanted >= first) + (wanted >= second) * whole + (wanted >= third);
      const int error = wanted - level * 85;
      *pixel = static_cast<uint8_t>(level);
      // Shifts, not divisions (slow on the ESP32-C3); the last share takes what rounding left.
      toRight = (error * 7) >> 4;
      const int toLeft = (error * 3) >> 4, down = (error * 5) >> 4;
      below[-1] = static_cast<int16_t>(below[-1] + toLeft);
      below[0] = static_cast<int16_t>(toCorner + down);
      toCorner = error - toRight - toLeft - down;
    }
    right[row] = static_cast<int16_t>(toRight);
    corner[row] = static_cast<int16_t>(toCorner);
    if (!last) memcpy(kept, end, x1 - stop);
    return {start, stop - start, line};
  }

 private:
  // Row r keeps at most r grays.
  static constexpr size_t heldBefore(const int row) { return static_cast<size_t>(row) * (row - 1) / 2; }

  std::unique_ptr<uint8_t[]> memory;
  int16_t* errors = nullptr;  // for the next row that reaches the column; errors[-1] is written, never read
  uint16_t* sums = nullptr;
  uint16_t* pieces = nullptr;
  int16_t* right = nullptr;   // per row: the last pixel's error for the one beside it,
  int16_t* corner = nullptr;  // and for the one below that
  uint8_t* line = nullptr;
  uint8_t* tones = nullptr;
  uint8_t* held = nullptr;
  int maxRows = 0;
  bool mono = false;
};
