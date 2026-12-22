#include <ButtonInputBuffer.h>
#include <gtest/gtest.h>
#include <util/HeldReleaseSuppression.h>

namespace {
constexpr uint8_t RIGHT = 1u << 3;

struct Counts {
  int turns = 0;     // presses the reader saw
  int releases = 0;  // releases it saw: they belong to presses that already turned the page
};

// Quick taps of a front key into the real button queue, sampled every 2 ms, against a main loop that needs loopMs
// per frame. The front keys' suppression as in MappedInputManager: it hides the button until it is over.
Counts tap(const int taps, const uint32_t downMs, const uint32_t upMs, const uint32_t loopMs) {
  ButtonInputBuffer buffer;
  buffer.reset(0, 0);
  bool suppressed = false;
  Counts seen;
  uint32_t nextLoop = 0;
  const uint32_t end = taps * (downMs + upMs) + 20 * loopMs + 1000;
  for (uint32_t now = 0; now < end; now += 2) {
    const bool down = now < taps * (downMs + upMs) && now % (downMs + upMs) < downMs;
    buffer.sample(down ? RIGHT : 0, now);
    if (now < nextLoop) continue;
    nextLoop = now + loopMs;
    const auto frame = buffer.take(now);
    const bool pressed = frame.state & RIGHT, edge = frame.pressed & RIGHT, released = frame.released & RIGHT;
    if (heldReleaseSuppressionOver(pressed, edge, released)) suppressed = false;
    if (edge && !suppressed) {
      ++seen.turns;
      suppressed = true;  // the page turned on the press
    }
    if (released && !suppressed) ++seen.releases;
  }
  return seen;
}
}  // namespace

TEST(HeldReleaseSuppression, EveryQuickTapTurnsAPageWhileTheLoopIsBusy) {
  for (const uint32_t loopMs : {10u, 40u, 80u, 120u, 200u}) {
    const Counts seen = tap(10, 60, 60, loopMs);
    EXPECT_EQ(seen.turns, 10) << "loop " << loopMs << " ms";
    EXPECT_EQ(seen.releases, 0) << "loop " << loopMs << " ms";
  }
}

TEST(HeldReleaseSuppression, StaysThroughTheHoldAndItsRelease) {
  EXPECT_FALSE(heldReleaseSuppressionOver(true, false, false));
  EXPECT_FALSE(heldReleaseSuppressionOver(false, false, true));
  EXPECT_TRUE(heldReleaseSuppressionOver(false, false, false));
  EXPECT_TRUE(heldReleaseSuppressionOver(true, true, false));
}
