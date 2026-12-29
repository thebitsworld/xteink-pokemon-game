#pragma once

#include <cstdint>

// Where the chapters of a book start on its progress bar, in 1/10000 of the book. The marks stay at least 1% of the
// bar apart (about 5 px on the narrowest reader), which also bounds the table: of chapters closer than that only the
// first is marked.
struct ChapterMarks {
  static constexpr int WHOLE_BOOK = 10000;
  static constexpr int MIN_GAP = 100;
  static constexpr int CAPACITY = WHOLE_BOOK / MIN_GAP - 1;

  uint16_t count = 0;
  uint16_t at[CAPACITY];

  // Chapters in reading order, each by the part of the book before it (0.0-1.0).
  void add(const float start) {
    const int position = static_cast<int>(start * WHOLE_BOOK);
    const int previous = count > 0 ? at[count - 1] : 0;
    if (count >= CAPACITY || position < previous + MIN_GAP || position >= WHOLE_BOOK) return;
    at[count++] = static_cast<uint16_t>(position);
  }
};
