#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>

// xteink-pokemon: which entries of a table of contents show when branches of it are folded (PLAN 254). One byte an
// entry, titles stay on the card. An entry's branch is every entry after it that is deeper, up to the next that is not,
// so levels may be skipped. A flat table keeps nothing: rows and entries are then the same. Pure: host tested.
class TocFolding {
  static constexpr uint8_t LEVEL_MASK = 0x3F;
  static constexpr uint8_t SHOWN = 0x40;   // folded by the reader's choice, open now for the entry being read
  static constexpr uint8_t FOLDED = 0x80;  // the reader's choice, the part that is saved
  static constexpr uint8_t STATE_VERSION = 1;
  static constexpr size_t STATE_HEADER_BYTES = 3;
  static constexpr uint8_t LEVELS_VERSION = 1;

  std::unique_ptr<uint8_t[]> cells;
  int entries = 0;
  int shownRows = 0;

  uint8_t level(const int index) const { return cells[index] & LEVEL_MASK; }

  int branchEnd(const int index) const {
    int end = index + 1;
    while (end < entries && level(end) > level(index)) ++end;
    return end;
  }

  int nextShown(const int index) const { return isOpen(index) ? index + 1 : branchEnd(index); }

  void countRows() {
    shownRows = 0;
    for (int i = 0; i < entries; i = nextShown(i)) ++shownRows;
  }

 public:
  // The levels kept beside the book cache, so that only the first opening reads the whole table there: version, flat or
  // nested, number of entries, size of the cache file they came from; then, of a nested table, one byte an entry.
  static constexpr size_t LEVELS_HEADER_BYTES = 8;
  enum class SavedLevels : uint8_t { Other, Flat, Nested };

  static void writeLevelsHeader(uint8_t* const out, const int count, const uint32_t cacheBytes, const bool nested) {
    out[0] = LEVELS_VERSION;
    out[1] = nested ? 1 : 0;
    out[2] = static_cast<uint8_t>(count);
    out[3] = static_cast<uint8_t>(count >> 8);
    for (int i = 0; i < 4; ++i) out[4 + i] = static_cast<uint8_t>(cacheBytes >> (8 * i));
  }
  // Other: of another table or cache, or damaged. `fileBytes`: the size of the whole record.
  static SavedLevels readLevelsHeader(const uint8_t* const in, const size_t fileBytes, const int count,
                                      const uint32_t cacheBytes) {
    uint8_t expected[LEVELS_HEADER_BYTES];
    const bool nested = in[1] == 1;
    writeLevelsHeader(expected, count, cacheBytes, nested);
    if (!std::equal(expected, expected + LEVELS_HEADER_BYTES, in) ||
        fileBytes != LEVELS_HEADER_BYTES + (nested ? static_cast<size_t>(count) : 0)) {
      return SavedLevels::Other;
    }
    return nested ? SavedLevels::Nested : SavedLevels::Flat;
  }
  // After begin(): one byte an entry, to read saved levels into or to save before anything is folded.
  uint8_t* levelBytes() { return cells.get(); }

  void beginFlat(const int count) {
    entries = shownRows = std::max(0, count);
    cells.reset();
  }
  // Room for `count` entries: setLevel() for each, then finish(). False without memory: the table then counts as flat.
  bool begin(const int count) {
    entries = shownRows = std::max(0, count);
    cells.reset(entries > 0 ? new (std::nothrow) uint8_t[entries]() : nullptr);
    return cells != nullptr || entries == 0;
  }
  void setLevel(const int index, const uint8_t value) {
    if (cells && index >= 0 && index < entries) cells[index] = std::min(value, LEVEL_MASK);
  }
  // Everything open. False: no entry has another under it, nothing to fold.
  bool finish() {
    if (!cells) return false;
    for (int i = 0; i < entries; ++i) cells[i] &= LEVEL_MASK;
    for (int i = 0; i + 1 < entries; ++i) {
      if (hasChildren(i)) return true;
    }
    cells.reset();
    return false;
  }
  bool foldable() const { return cells != nullptr; }
  int rows() const { return cells ? shownRows : entries; }

  bool hasChildren(const int index) const {
    return cells && index >= 0 && index + 1 < entries && level(index + 1) > level(index);
  }
  bool isOpen(const int index) const { return !cells || (cells[index] & (FOLDED | SHOWN)) != FOLDED; }

  // The nearest entry before this one that it is under, -1 = none.
  int parentOf(const int index) const {
    if (!cells || index < 0 || index >= entries) return -1;
    for (int i = index - 1; i >= 0; --i) {
      if (level(i) < level(index)) return i;
    }
    return -1;
  }

  // The row of an entry; one inside a folded branch has the row of that branch.
  int rowOf(const int index) const {
    if (!cells) return index;
    int row = 0;
    for (int i = nextShown(0); i <= index && i < entries; i = nextShown(i)) ++row;
    return row;
  }
  int entryAt(const int row) const {
    if (!cells) return row;
    int index = 0;
    for (int i = 0; i < row && nextShown(index) < entries; ++i) index = nextShown(index);
    return index;
  }
  // The entry after this shown one that shows too, or the number of entries.
  int entryAfter(const int index) const { return cells ? nextShown(index) : index + 1; }

  // Folds or unfolds; what was folded deeper stays so.
  void toggle(const int index) {
    if (!hasChildren(index)) return;
    const bool open = isOpen(index);
    cells[index] = static_cast<uint8_t>(level(index) | (open ? FOLDED : 0));
    countRows();
  }

  // Opens what an entry is under, without changing what is saved.
  void reveal(const int index) {
    for (int i = parentOf(index); i >= 0; i = parentOf(i)) {
      if (cells[i] & FOLDED) cells[i] |= SHOWN;
    }
    if (cells) countRows();
  }

  // Saved state: version, number of entries, one bit an entry (folded).
  size_t stateBytes() const { return STATE_HEADER_BYTES + (static_cast<size_t>(entries) + 7) / 8; }
  // False: nothing is folded, there is no state to keep.
  bool saveState(uint8_t* const out) const {
    if (!cells) return false;
    std::fill(out, out + stateBytes(), uint8_t{0});
    out[0] = STATE_VERSION;
    out[1] = static_cast<uint8_t>(entries);
    out[2] = static_cast<uint8_t>(entries >> 8);
    bool any = false;
    for (int i = 0; i < entries; ++i) {
      if (!(cells[i] & FOLDED)) continue;
      out[STATE_HEADER_BYTES + i / 8] |= static_cast<uint8_t>(1u << (i % 8));
      any = true;
    }
    return any;
  }
  // State of another table, or a damaged one, changes nothing.
  bool loadState(const uint8_t* const in, const size_t size) {
    if (!cells || size != stateBytes() || in[0] != STATE_VERSION || in[1] != static_cast<uint8_t>(entries) ||
        in[2] != static_cast<uint8_t>(entries >> 8)) {
      return false;
    }
    for (int i = 0; i < entries; ++i) {
      const bool folded = in[STATE_HEADER_BYTES + i / 8] & (1u << (i % 8));
      cells[i] = static_cast<uint8_t>(level(i) | (folded && hasChildren(i) ? FOLDED : 0));
    }
    countRows();
    return true;
  }
};
