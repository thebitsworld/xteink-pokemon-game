#pragma once

#include <cmath>
#include <cstdint>

// What a sync the reader starts by itself (opening, closing, sleep) does with a book's position. Unlike Sync Book
// there is nobody at the screen, so it never moves the page and never overwrites a position that moved on the server
// since this reader last saw it: those are offered to the reader instead. Pure, host tested (test/auto_sync).
namespace AutoSyncDecision {
constexpr float SAME = 0.001f;  // as Sync Book: 0.1 percentage points

inline bool same(const float a, const float b) { return std::fabs(a - b) <= SAME; }

struct Input {
  float local = 0;
  bool localChanged = false;  // moved here since the last upload
  bool hasRemote = false;
  float remote = 0;
  bool hasSeen = false;  // the server's position when this reader last synced the book
  float seen = 0;
  // How far apart two places may be without asking when the book was never synced: the open book's percentage is counted
  // from its pages, the server's from its text.
  float tolerance = SAME;
};

enum class Action : uint8_t {
  Nothing,    // leave both as they are
  InSync,     // the same place: nothing to send or ask
  Upload,     // this reader is ahead and the server has not moved
  Offer,      // only the server moved: ask before going there
  BothMoved,  // both did: tell the reader and ask
};

inline Action decide(const Input& in) {
  if (!in.hasRemote) return in.localChanged ? Action::Upload : Action::Nothing;
  if (same(in.local, in.remote)) return Action::InSync;
  const bool behind = in.local < in.remote;
  // Never synced before: furthest wins, as Smart Sync does, but going there is asked.
  if (!in.hasSeen && behind) return in.remote - in.local > in.tolerance ? Action::Offer : Action::Nothing;
  if (!in.hasSeen) return Action::Upload;
  const bool serverMoved = !same(in.remote, in.seen);
  if (in.localChanged) {
    if (serverMoved) return Action::BothMoved;
    // Paged back here on purpose, or a declined offer: a server that only moves books forward would refuse it, and
    // Sync Book still offers the choice.
    return behind ? Action::Nothing : Action::Upload;
  }
  return serverMoved && behind ? Action::Offer : Action::Nothing;
}

// A position kept from an earlier sync, met again when the book opens. The page may have been turned here since.
inline Action onOpen(const float local, const bool localChanged, const float remote) {
  if (same(local, remote)) return Action::InSync;
  if (localChanged) return Action::BothMoved;
  return local < remote ? Action::Offer : Action::Upload;
}
}  // namespace AutoSyncDecision
