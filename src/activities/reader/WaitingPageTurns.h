#pragma once

#include <cstdint>

// Page turns asked for while the reader is still drawing (fixed-page books): each press counts, an opposite press
// takes one back, and at most MAX wait, as in ManualPageTurnQueue.
class WaitingPageTurns {
 public:
  static constexpr int8_t MAX = 5;

  void add(const bool forward) {
    if (forward && turns < MAX) ++turns;
    if (!forward && turns > -MAX) --turns;
  }
  bool empty() const { return turns == 0; }
  bool forward() const { return turns > 0; }
  // One turn is being done now.
  void takeOne() { turns -= turns > 0 ? 1 : turns < 0 ? -1 : 0; }

 private:
  int8_t turns = 0;  // forward positive, back negative
};
