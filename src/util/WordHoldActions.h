#pragma once

#include <cstdint>

// What a held word offers on touch readers (PLAN 255). Bit n stands for action n of TextSelectionOverlay.
namespace word_hold {

constexpr uint8_t LOOKUP = 1 << 0;
constexpr uint8_t HIGHLIGHT = 1 << 1;
constexpr uint8_t ASK_AI = 1 << 2;

constexpr uint8_t mask(const bool lookup, const bool highlight, const bool askAi) {
  return static_cast<uint8_t>((lookup ? LOOKUP : 0) | (highlight ? HIGHLIGHT : 0) | (askAi ? ASK_AI : 0));
}

// The actions this firmware has at all; the settings page has a switch for each.
#if CROSSINK_ASK_AI || CROSSINK_AI_VOICE
constexpr uint8_t BUILT = LOOKUP | HIGHLIGHT | ASK_AI;
#else
constexpr uint8_t BUILT = LOOKUP | HIGHLIGHT;
#endif

// `usable`: what this reader can do with the selection. With nothing left of it, all of it is offered.
constexpr uint8_t offered(const uint8_t wanted, const uint8_t usable) {
  const uint8_t both = wanted & usable;
  return both ? both : usable;
}

// The switches after a change: with none of `built` left on, those from before it, or all of them.
constexpr uint8_t kept(const uint8_t now, const uint8_t before, const uint8_t built = BUILT) {
  if (now & built) return now;
  return before & built ? before : LOOKUP | HIGHLIGHT | ASK_AI;
}

constexpr bool isSingle(const uint8_t actions) { return actions != 0 && (actions & (actions - 1)) == 0; }

// The action to run as the finger lifts, 0 for the toolbar. `chosen` is the Long-press Text setting's action (0 for
// Ask), which only counts for a word held without a drag.
constexpr uint8_t atRelease(const uint8_t offeredActions, const uint8_t chosen, const bool heldStill) {
  if (isSingle(offeredActions)) return offeredActions;
  return heldStill ? static_cast<uint8_t>(chosen & offeredActions) : 0;
}

}  // namespace word_hold
