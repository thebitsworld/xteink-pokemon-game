#pragma once

#include <atomic>

// xteink-pokemon: CBZ pages decoded in the background (the page ahead, the whole comic) run on the render task and
// hold the reader for seconds a page. Any input stops them at once (the decoders poll this), so a key or a tap is
// never kept waiting (or lost) behind one.
namespace comic_background {
#if defined(CROSSINK_COMIC)
extern std::atomic<bool> stopRequested;
inline void stop() { stopRequested.store(true, std::memory_order_relaxed); }
#else
inline void stop() {}
#endif
}  // namespace comic_background
