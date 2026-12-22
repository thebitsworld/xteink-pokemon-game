#pragma once

// A button whose press already acted (a page turn on press, a long action) has the release of that same press
// suppressed. Called once per input frame: true when the suppression must go. That is a frame without the button, or
// the button's NEXT press: with quick taps during a busy loop the button queue hands over release and press in
// consecutive frames, with no idle frame between, and a suppression kept that long swallowed the whole next press.
constexpr bool heldReleaseSuppressionOver(const bool pressed, const bool pressEdge, const bool releaseEdge) {
  return pressEdge || (!pressed && !releaseEdge);
}
