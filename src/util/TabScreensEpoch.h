#pragma once
// xteink-pokemon (2026-12-17): RAM caches of what the tab screens show (books' progress, completion, Today's data) stay
// valid while the reader only moves between the tab screens (Today, Library, Apps, Settings). Entering any other
// screen (a book, a sync, a game, File Transfer...) may change them, so ActivityManager moves this epoch then and the
// caches read the card again.
#include <atomic>
#include <cstdint>
#include <cstring>

namespace tab_screens {

inline std::atomic<uint32_t>& epochCounter() {
  static std::atomic<uint32_t> counter{0};
  return counter;
}

inline uint32_t epoch() { return epochCounter().load(std::memory_order_relaxed); }
inline void invalidate() { epochCounter().fetch_add(1, std::memory_order_relaxed); }

// The screens that only show data: entering one of them keeps the caches.
inline bool isTabScreen(const char* name) {
  return std::strcmp(name, "Home") == 0 || std::strcmp(name, "Library") == 0 ||
         std::strcmp(name, "Applications") == 0 || std::strcmp(name, "Settings") == 0;
}

}  // namespace tab_screens
