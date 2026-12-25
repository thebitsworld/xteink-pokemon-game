#pragma once
// xteink-pokemon (2026-12-17, per book since PLAN 188): when the RAM caches behind the tab screens (Today, Library,
// Apps, Settings) must read the card again. ActivityManager tells it which screens were entered and left:
//  - tab screens only show data: nothing changes;
//  - a book: only that book's entry is dropped (BookListFacts.h) and the week's reading;
//  - the screens opened over a book that touch nothing but that book: nothing more;
//  - every other screen (a sync, a game, File Transfer, the file browser...) may change any book: every
//    percentage and the week.
#include <atomic>
#include <cstdint>
#include <cstring>

namespace tab_screens {

inline std::atomic<uint32_t>& epochCounter() {
  static std::atomic<uint32_t> counter{0};
  return counter;
}

inline std::atomic<uint32_t>& weekCounter() {
  static std::atomic<uint32_t> counter{0};
  return counter;
}

inline uint32_t epoch() { return epochCounter().load(std::memory_order_relaxed); }
// Moves with every change of the days' reading time or the streak.
inline uint32_t weekRevision() { return weekCounter().load(std::memory_order_relaxed); }
inline void weekChanged() { weekCounter().fetch_add(1, std::memory_order_relaxed); }
inline void invalidate() {
  epochCounter().fetch_add(1, std::memory_order_relaxed);
  weekChanged();
}

enum class ScreenKind : uint8_t { Tab, Book, OverBook, Other };

// Unknown names are Other on purpose: a new screen drops everything until someone checks what it writes.
inline ScreenKind screenKind(const char* name) {
  const auto in = [name](const auto& names) {
    for (const char* n : names) {
      if (std::strcmp(name, n) == 0) return true;
    }
    return false;
  };
  static constexpr const char* TABS[] = {"Home", "Library", "Applications", "Settings"};
  static constexpr const char* BOOKS[] = {"EpubReader", "XtcReader", "TxtReader"};
  // "Reader" only picks one of the readers; the light panel (also opened from the tabs) changes settings and leaves the
  // rest to screens of their own. The others show or pick something in the open book; what they change is saved by the
  // reader below, whose exit drops the book's entry.
  static constexpr const char* OVER_BOOK[] = {"Reader",
                                              "FrontlightPanel",
                                              "EpubReaderDrawer",
                                              "EpubReaderChapterSelection",
                                              "EpubReaderPercentSelection",
                                              "EpubReaderFootnotes",
                                              "EpubReaderFootnoteSelect",
                                              "FootnoteSheet",
                                              "EpubReaderBookmarkList",
                                              "BookSearch",
                                              "ClipSelection",
                                              "DictionaryWordSelect",
                                              "DictionaryDefinition",
                                              "DictionarySelect",
                                              "DictionarySuggestions",
                                              "XtcReaderMenu",
                                              "XtcReaderChapterSelection"};
  if (in(TABS)) return ScreenKind::Tab;
  if (in(BOOKS)) return ScreenKind::Book;
  if (in(OVER_BOOK)) return ScreenKind::OverBook;
  return ScreenKind::Other;
}

}  // namespace tab_screens
