#pragma once
// xteink-pokemon (PLAN 220): the read state of every book in the library index, so that All, Unread and Finished are
// answered by one pass over the books and stay answered between visits. Two bytes a book, by its place in the index
// (title order). Header only and without the card, so it runs in the host tests; library_scan's index is walked by
// src/library/LibraryStateScan.
//
// What makes a book be looked up again:
//  - its stats, progress or cache changed (bookChanged()): the books with its tag, usually that one;
//  - a screen that may change any book closed (epoch): Unread ones, by one look at the cache folders there are. Finished
//    and opened marks stay, as in BookListFacts.h: every writer of a book's stats reports its book;
//  - files came, went or moved, or another index was installed: all of them.
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <new>
#include <string_view>

#include "TabScreensEpoch.h"

namespace tab_screens {

enum class BookKind : uint8_t { Epub, Xtc, Txt, Markdown, Other };
enum class BookState : uint8_t { Unread, Opened, Finished };

// A book's cache folder as a number: "/.crosspoint/epub_<number>" or "xtc_<number>".
struct CacheFolder {
  bool valid = false;
  bool xtc = false;
  uint64_t number = 0;

  static CacheFolder parse(const std::string_view path) {
    const auto slash = path.rfind('/');
    std::string_view name = slash == std::string_view::npos ? path : path.substr(slash + 1);
    CacheFolder folder;
    if (name.substr(0, 5) == "epub_") {
      name.remove_prefix(5);
    } else if (name.substr(0, 4) == "xtc_") {
      name.remove_prefix(4);
      folder.xtc = true;
    } else {
      return folder;
    }
    if (name.empty() || name.size() > 20) return folder;
    for (const char c : name) {
      if (c < '0' || c > '9') return folder;
      folder.number = folder.number * 10 + static_cast<uint64_t>(c - '0');
    }
    folder.valid = true;
    return folder;
  }

  // EPUB folders were named after std::hash before the stable hash; on the readers that is a 32-bit number.
  // In a simulator (64 bits) the two cannot be told apart.
  static constexpr bool LEGACY_NAMES_SHORT = sizeof(size_t) == 4;
  bool maybeLegacy(const bool shortNames = LEGACY_NAMES_SHORT) const {
    return valid && !xtc && (!shortNames || number <= UINT32_MAX);
  }

  // 14 bits; the low 12 are the tag kept for a book.
  uint16_t spot() const {
    uint64_t h = number * 2 + (xtc ? 1 : 0);
    h = (h ^ (h >> 33)) * 0xff51afd7ed558ccdull;
    return static_cast<uint16_t>((h ^ (h >> 33)) & 0x3FFF);
  }
  uint16_t tag() const { return spot() & 0x0FFF; }
};

// Which cache folders the card has, from one listing of /.crosspoint: "no" is certain, "yes" still has to be looked up.
class CacheFolderSet {
 public:
  explicit CacheFolderSet(const bool shortLegacyNames = CacheFolder::LEGACY_NAMES_SHORT) : short_(shortLegacyNames) {}
  void add(const CacheFolder& folder) {
    if (!folder.valid) return;
    bits_[folder.spot() / 8] |= static_cast<uint8_t>(1u << (folder.spot() % 8));
    if (folder.maybeLegacy(short_)) legacy_ = true;
  }
  bool mayHave(const CacheFolder& folder) const { return has(folder.spot()); }
  bool mayHaveTag(const uint16_t tag) const {
    for (uint32_t high = 0; high < 4; ++high) {
      if (has(static_cast<uint16_t>(high << 12 | tag))) return true;
    }
    return false;
  }
  bool mayHaveLegacy() const { return legacy_; }

 private:
  bool has(const uint16_t spot) const { return bits_[spot / 8] & (1u << (spot % 8)); }
  uint8_t bits_[0x4000 / 8] = {};
  bool legacy_ = false;
  bool short_;
};

class LibraryBookStates {
 public:
  virtual ~LibraryBookStates() = default;

  struct Wanted {
    uint8_t kinds = 0;   // bit BookKind
    uint8_t states = 0;  // bit BookState
  };

  // A screen starts showing the index `generation` with `count` books. False: no memory for the table.
  bool open(const uint32_t generation, const uint16_t count, const uint32_t epochNow, const uint32_t pathsNow) {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint32_t oldGeneration = generation_, oldEpoch = epoch_, oldPaths = paths_;
    // Kept without a table too: current() must not ask for another try on every pass of the main loop.
    generation_ = generation;
    epoch_ = epochNow;
    paths_ = pathsNow;
    if (!cells_ || count_ != count) {
      cells_.reset(count ? allocate(count) : nullptr);
      count_ = cells_ ? count : 0;
      ++changes_;
      return cells_ || !count;
    }
    if (oldGeneration != generation || oldPaths != pathsNow) {
      std::fill_n(cells_.get(), count_, 0);
      ++changes_;
    } else {
      const bool other = oldEpoch != epochNow;
      for (uint32_t i = 0; i < count_; ++i) {
        const uint8_t code = cells_[i] & CODE;
        if (code == BROKEN || code == UNSURE_EPUB || code == UNSURE_XTC) {
          set(i, UNKNOWN);  // a file that could not be read is tried again on the next visit
        } else if (other && code == EPUB) {
          set(i, RECHECK_EPUB);
        } else if (other && code == XTC) {
          set(i, RECHECK_XTC);
        }
      }
      if (other) ++changes_;
    }
    return true;
  }

  // Still the table of this index, with nothing changed on the card that open() has not seen.
  bool current(const uint32_t generation, const uint32_t epochNow, const uint32_t pathsNow) {
    std::lock_guard<std::mutex> lock(mutex_);
    return generation_ == generation && epoch_ == epochNow && paths_ == pathsNow;
  }

  // Frees a table larger than `keep` books.
  void close(const uint32_t keep) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (count_ <= keep) return;
    cells_.reset();
    count_ = 0;
    ++changes_;
  }

  struct Pending {
    uint32_t unknown = 0;
    uint32_t recheck = 0;  // Unread before another screen: confirmUnread() settles most of them without the card
    uint32_t all() const { return unknown + recheck; }
  };
  Pending pending() {
    std::lock_guard<std::mutex> lock(mutex_);
    Pending result;
    for (uint32_t i = 0; i < count_; ++i) {
      const uint8_t code = cells_[i] & CODE;
      if (code == UNKNOWN) ++result.unknown;
      if (code == RECHECK_EPUB || code == RECHECK_XTC) ++result.recheck;
    }
    return result;
  }

  // Books that were Unread and have no cache folder still are. Without a listing every one is looked up.
  void confirmUnread(const CacheFolderSet* folders) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (uint32_t i = 0; i < count_; ++i) {
      const uint8_t code = cells_[i] & CODE;
      if (code != RECHECK_EPUB && code != RECHECK_XTC) continue;
      const bool gone = folders && !folders->mayHaveLegacy() && !folders->mayHaveTag(cells_[i] >> TAG_SHIFT);
      set(i, !gone ? UNKNOWN : code == RECHECK_EPUB ? EPUB : XTC);
    }
  }

  // The first book from `from` on that has to be looked up, or -1.
  int next(const uint32_t from) {
    std::lock_guard<std::mutex> lock(mutex_);
    for (uint32_t i = from; i < count_; ++i) {
      if ((cells_[i] & CODE) == UNKNOWN) return static_cast<int>(i);
    }
    return -1;
  }

  uint32_t changes() {
    std::lock_guard<std::mutex> lock(mutex_);
    return changes_;
  }

  // What the card said. `before`: changes() from before the look; when something changed meanwhile the answer is
  // dropped and the book is looked up again. Not sure (a file could not be read): kept for this visit only.
  void put(const uint32_t ordinal, const BookKind kind, const BookState state, const bool sure, const uint16_t tag,
           const uint32_t before) {
    uint8_t code = TXT;
    if (kind == BookKind::Epub) {
      code = sure ? EPUB + static_cast<uint8_t>(state) : UNSURE_EPUB;
    } else if (kind == BookKind::Xtc) {
      code = sure ? XTC + static_cast<uint8_t>(state) : UNSURE_XTC;
    } else {
      code = static_cast<uint8_t>(TXT + static_cast<uint8_t>(kind) - static_cast<uint8_t>(BookKind::Txt));
    }
    std::lock_guard<std::mutex> lock(mutex_);
    if (ordinal < count_ && changes_ == before) cells_[ordinal] = static_cast<uint16_t>(tag << TAG_SHIFT | code);
  }
  // Its index entry could not be read: in no list, and tried again on the next visit.
  void putBroken(const uint32_t ordinal) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ordinal < count_) cells_[ordinal] = BROKEN;
  }

  int count(const Wanted wanted) {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint16_t codes = codesFor(wanted);
    int found = 0;
    for (uint32_t i = 0; i < count_; ++i) found += (codes >> (cells_[i] & CODE)) & 1;
    return found;
  }

  // The `index`-th wanted book's ordinal, or -1.
  int find(const Wanted wanted, int index) {
    std::lock_guard<std::mutex> lock(mutex_);
    const uint16_t codes = codesFor(wanted);
    for (uint32_t i = 0; index >= 0 && i < count_; ++i) {
      if (((codes >> (cells_[i] & CODE)) & 1) && index-- == 0) return static_cast<int>(i);
    }
    return -1;
  }

  bool finished(const uint32_t ordinal) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ordinal >= count_) return false;
    const uint8_t code = cells_[ordinal] & CODE;
    return code == EPUB + static_cast<uint8_t>(BookState::Finished) ||
           code == XTC + static_cast<uint8_t>(BookState::Finished);
  }

  // A book's stats, progress or cache changed. Without a path: every book.
  void bookChanged(const std::string_view cachePath) {
    const CacheFolder folder = CacheFolder::parse(cachePath);
    // A text file is Unread whatever happens to its progress.
    const auto slash = cachePath.rfind('/');
    if (!folder.valid && cachePath.substr(slash == std::string_view::npos ? 0 : slash + 1, 4) == "txt_") return;
    std::lock_guard<std::mutex> lock(mutex_);
    ++changes_;
    // An old folder name does not tell which book it is.
    const bool every = !folder.valid || (CacheFolder::LEGACY_NAMES_SHORT && folder.maybeLegacy());
    const uint16_t tag = folder.tag();
    for (uint32_t i = 0; i < count_; ++i) {
      const uint8_t code = cells_[i] & CODE;
      if (code >= TXT && code <= OTHER) continue;
      if (every || (cells_[i] >> TAG_SHIFT) == tag) set(i, UNKNOWN);
    }
  }

 protected:
  virtual uint16_t* allocate(const uint32_t count) { return new (std::nothrow) uint16_t[count](); }

 private:
  static constexpr uint8_t CODE = 0x0F;
  static constexpr int TAG_SHIFT = 4;
  // EPUB and XTC: + BookState.
  static constexpr uint8_t UNKNOWN = 0, BROKEN = 1, EPUB = 2, UNSURE_EPUB = 5, XTC = 6, UNSURE_XTC = 9, TXT = 10,
                           MARKDOWN = 11, OTHER = 12, RECHECK_EPUB = 13, RECHECK_XTC = 14;

  void set(const uint32_t i, const uint8_t code) { cells_[i] = static_cast<uint16_t>((cells_[i] & ~CODE) | code); }

  static uint16_t codesFor(const Wanted wanted) {
    const auto kind = [&](const BookKind k) { return (wanted.kinds >> static_cast<uint8_t>(k)) & 1; };
    const auto state = [&](const BookState s) { return (wanted.states >> static_cast<uint8_t>(s)) & 1; };
    uint16_t codes = 0;
    const auto add = [&](const bool on, const uint8_t code) { codes |= static_cast<uint16_t>((on ? 1u : 0u) << code); };
    for (const BookState s : {BookState::Unread, BookState::Opened, BookState::Finished}) {
      add(kind(BookKind::Epub) && state(s), EPUB + static_cast<uint8_t>(s));
      add(kind(BookKind::Xtc) && state(s), XTC + static_cast<uint8_t>(s));
    }
    add(kind(BookKind::Epub) && state(BookState::Opened), UNSURE_EPUB);
    add(kind(BookKind::Xtc) && state(BookState::Opened), UNSURE_XTC);
    add(kind(BookKind::Txt) && state(BookState::Unread), TXT);
    add(kind(BookKind::Markdown) && state(BookState::Unread), MARKDOWN);
    add(kind(BookKind::Other) && state(BookState::Unread), OTHER);
    return codes;
  }

  std::mutex mutex_;
  std::unique_ptr<uint16_t[]> cells_;  // tag << 4 | code
  uint32_t count_ = 0;
  uint32_t generation_ = 0;
  uint32_t epoch_ = 0;
  uint32_t paths_ = 0;
  uint32_t changes_ = 0;
};

inline LibraryBookStates& libraryStates() {
  static LibraryBookStates states;
  return states;
}

}  // namespace tab_screens
