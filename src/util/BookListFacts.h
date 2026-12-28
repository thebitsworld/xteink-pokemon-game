#pragma once
// xteink-pokemon (PLAN 188): what the Library and Today show about each book (progress, finished, whether its cover's
// folder was looked up), kept in RAM per book so that leaving a book reads the card again for that book only. Header
// only, so code that saves a book's data can report it without linking the screens (host tests).
//
// Books are known by a hash of their cache folder ("/.crosspoint/epub_..."), which every writer has at hand. No
// strings and no heap: 16 bytes a book, ENTRIES of them, so it may stay while a book is read on the X3 / X4 too.
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <string>
#include <string_view>

#include "LibraryBookStates.h"
#include "TabScreensEpoch.h"

namespace tab_screens {

// Everything a cached answer depends on apart from its own book.
struct Revisions {
  uint32_t epoch = 0;  // tab_screens::epoch(): a screen that may have changed any book
  uint32_t paths = 0;  // library::libraryPathRevision(): files came, went or moved
};

// A finished mark read from the card. Not sure: a file could not be read, so it is shown but not kept.
struct FinishedMark {
  bool finished = false;
  bool sure = true;
};

template <size_t ENTRIES>
class BookFactsTable {
 public:
  using RevisionsNow = Revisions (*)();

  // Each getter answers from RAM, or calls read() without the lock and keeps its answer, unless something changed
  // meanwhile (a save or a sync during the read).

  // A percentage under 0 (unknown, or a read that failed) is not kept.
  template <typename Read>
  float percent(const std::string_view cachePath, const RevisionsNow now, Read&& read) {
    const uint64_t key = keyFor(cachePath);
    uint32_t before;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      settle(now());
      const Entry* entry = find(key);
      if (entry && (entry->known & PERCENT)) return entry->percent;
      before = generation_;
    }
    const float value = read();
    std::lock_guard<std::mutex> lock(mutex_);
    settle(now());
    if (value >= 0.0f && generation_ == before) {
      Entry& entry = findOrAdd(key);
      entry.percent = value;
      entry.known |= PERCENT;
    }
    return value;
  }

  // read() returns a FinishedMark.
  template <typename Read>
  bool finished(const std::string_view cachePath, const RevisionsNow now, Read&& read) {
    const uint64_t key = keyFor(cachePath);
    uint32_t before;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      settle(now());
      const Entry* entry = find(key);
      if (entry && (entry->known & FINISHED)) return entry->known & IS_FINISHED;
      before = generation_;
    }
    const FinishedMark mark = read();
    std::lock_guard<std::mutex> lock(mutex_);
    settle(now());
    if (mark.sure && generation_ == before) {
      Entry& entry = findOrAdd(key);
      entry.known = static_cast<uint8_t>((entry.known & ~IS_FINISHED) | FINISHED | (mark.finished ? IS_FINISHED : 0));
    }
    return mark.finished;
  }

  // True once per book: its cache folder still has to be looked up on the card (an old folder name is renamed then).
  bool takeFolderCheck(const std::string_view cachePath, const RevisionsNow now) {
    std::lock_guard<std::mutex> lock(mutex_);
    settle(now());
    Entry& entry = findOrAdd(keyFor(cachePath));
    const bool first = !(entry.known & FOLDER);
    entry.known |= FOLDER;
    return first;
  }

  // The book's progress or stats were saved or removed, or its cache cleared. Without a path: every book.
  void bookChanged(const std::string_view cachePath) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++generation_;
    if (cachePath.empty()) {
      entries_.fill({});
    } else if (Entry* entry = find(keyFor(cachePath))) {
      entry->known &= FOLDER;
    }
  }

 private:
  enum Known : uint8_t { PERCENT = 1, FINISHED = 2, IS_FINISHED = 4, FOLDER = 8 };
  struct Entry {
    uint64_t key = 0;  // 0: free
    float percent = 0.0f;
    uint8_t known = 0;
  };
  static_assert(sizeof(Entry) == 16);

  static uint64_t keyFor(const std::string_view text) {
    uint64_t hash = 14695981039346656037ull;  // FNV-1a
    for (const char c : text) hash = (hash ^ static_cast<uint8_t>(c)) * 1099511628211ull;
    return hash ? hash : 1;
  }

  void settle(const Revisions& now) {
    if (now.paths != seen_.paths) {
      entries_.fill({});
      ++generation_;
    } else if (now.epoch != seen_.epoch) {
      // Finished stays: every writer of a book's stats reports its book (BookReadingStats::noteChanged), and reading ten
      // of them again takes most of a second on the X4 Pro after a visit to a game.
      for (auto& entry : entries_) entry.known &= static_cast<uint8_t>(~PERCENT);
      ++generation_;
    }
    seen_ = now;
  }

  // The entries are kept in the order of their last use, so a hit moves to the front.
  Entry* find(const uint64_t key) {
    const auto at = std::find_if(entries_.begin(), entries_.end(), [key](const Entry& e) { return e.key == key; });
    if (at == entries_.end()) return nullptr;
    std::rotate(entries_.begin(), at, at + 1);
    return &entries_.front();
  }

  Entry& findOrAdd(const uint64_t key) {
    if (Entry* entry = find(key)) return *entry;
    std::rotate(entries_.begin(), entries_.end() - 1, entries_.end());  // the one not asked for longest goes
    entries_.front() = {};
    entries_.front().key = key;
    return entries_.front();
  }

  std::mutex mutex_;
  std::array<Entry, ENTRIES> entries_{};
  Revisions seen_{};
  uint32_t generation_ = 0;
};

// Room for the recent books (RecentBooksStore keeps up to 18) and about three pages of the Library beside them; 768 bytes.
// The same on every reader: a size picked by FREEINK_DEVICE_* would differ between source files in the simulators,
// where only some of them see it.
constexpr size_t BOOK_FACTS = 48;

inline BookFactsTable<BOOK_FACTS>& bookFacts() {
  static BookFactsTable<BOOK_FACTS> table;
  return table;
}

inline void bookChanged(const std::string_view cachePath) {
  bookFacts().bookChanged(cachePath);
  libraryStates().bookChanged(cachePath);
}

// What ActivityManager reports.
inline void screenEntered(const char* name) {
  const ScreenKind kind = screenKind(name);
  if (kind == ScreenKind::Other) invalidate();
  if (kind == ScreenKind::Book) weekChanged();
}

// After the screen's onExit(), where a reader saves its position and stats. `cachePath`: the cache folder of the book
// the screen had open, empty when it had none.
inline void screenLeft(const char* name, const std::string_view cachePath) {
  const ScreenKind kind = screenKind(name);
  if (kind == ScreenKind::Other || (kind == ScreenKind::Book && cachePath.empty())) {
    invalidate();
  } else if (kind == ScreenKind::Book) {
    bookChanged(cachePath);
    weekChanged();
  }
}

// Leaving a screen, in this order: its book is asked for first (a reader lets go of it in onExit()), then onExit()
// saves, then the book is reported.
template <typename CachePath, typename OnExit>
void leaveScreen(const char* name, CachePath&& cachePath, OnExit&& onExit) {
  const std::string book = cachePath();
  onExit();
  screenLeft(name, book);
}

}  // namespace tab_screens
