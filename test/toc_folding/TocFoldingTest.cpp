#include <gtest/gtest.h>

#include <algorithm>
#include <vector>

#include "src/util/TocFolding.h"

namespace {
TocFolding make(const std::vector<int>& levels) {
  TocFolding toc;
  EXPECT_TRUE(toc.begin(static_cast<int>(levels.size())));
  for (size_t i = 0; i < levels.size(); ++i) toc.setLevel(static_cast<int>(i), static_cast<uint8_t>(levels[i]));
  toc.finish();
  return toc;
}

// The entries that show, by row; checks that rows and entries agree both ways.
std::vector<int> shown(const TocFolding& toc, const int entries) {
  std::vector<int> result;
  for (int i = 0; i < entries; i = toc.entryAfter(i)) result.push_back(i);
  EXPECT_EQ(static_cast<int>(result.size()), toc.rows());
  for (size_t row = 0; row < result.size(); ++row) {
    EXPECT_EQ(toc.entryAt(static_cast<int>(row)), result[row]);
    EXPECT_EQ(toc.rowOf(result[row]), static_cast<int>(row));
  }
  return result;
}

using Entries = std::vector<int>;
//                            0  1  2  3  4  5  6  7
const std::vector<int> BOOK{1, 2, 3, 3, 2, 1, 2, 1};
}  // namespace

TEST(TocFolding, AFlatTableIsAsBefore) {
  for (const auto& levels : {Entries{1, 1, 1}, Entries{0, 0, 0}, Entries{3, 2, 1}, Entries{1}, Entries{}}) {
    TocFolding toc = make(levels);
    const int count = static_cast<int>(levels.size());
    EXPECT_FALSE(toc.foldable());
    EXPECT_EQ(toc.rows(), count);
    for (int i = 0; i < count; ++i) {
      EXPECT_FALSE(toc.hasChildren(i));
      EXPECT_EQ(toc.rowOf(i), i);
      EXPECT_EQ(toc.entryAt(i), i);
      EXPECT_EQ(toc.parentOf(i), -1);
      toc.toggle(i);
      toc.reveal(i);
    }
    EXPECT_EQ(toc.rows(), count);
  }
}

TEST(TocFolding, EverythingIsOpenAtFirst) {
  const TocFolding toc = make(BOOK);
  EXPECT_TRUE(toc.foldable());
  EXPECT_EQ(shown(toc, 8), (Entries{0, 1, 2, 3, 4, 5, 6, 7}));
  for (const int i : {0, 1, 5}) EXPECT_TRUE(toc.hasChildren(i)) << i;
  for (const int i : {2, 3, 4, 6, 7}) EXPECT_FALSE(toc.hasChildren(i)) << i;
}

TEST(TocFolding, FoldsABranchAndKeepsWhatIsFoldedInIt) {
  TocFolding toc = make(BOOK);
  toc.toggle(1);
  EXPECT_EQ(shown(toc, 8), (Entries{0, 1, 4, 5, 6, 7}));
  toc.toggle(0);
  EXPECT_EQ(shown(toc, 8), (Entries{0, 5, 6, 7}));
  toc.toggle(5);
  EXPECT_EQ(shown(toc, 8), (Entries{0, 5, 7}));
  toc.toggle(0);
  EXPECT_EQ(shown(toc, 8), (Entries{0, 1, 4, 5, 7}));
  EXPECT_FALSE(toc.isOpen(1));
  toc.toggle(4);  // nothing under it
  EXPECT_EQ(toc.rows(), 5);
}

TEST(TocFolding, SkippedLevels) {
  //                        0  1  2  3  4  5
  TocFolding toc = make({3, 1, 4, 2, 5, 1});
  EXPECT_EQ(toc.parentOf(0), -1);
  EXPECT_EQ(toc.parentOf(2), 1);
  EXPECT_EQ(toc.parentOf(3), 1);
  EXPECT_EQ(toc.parentOf(4), 3);
  EXPECT_FALSE(toc.hasChildren(0));
  toc.toggle(1);
  EXPECT_EQ(shown(toc, 6), (Entries{0, 1, 5}));
}

TEST(TocFolding, ASelectionInsideAFoldedBranchGoesToTheBranch) {
  TocFolding toc = make(BOOK);
  toc.toggle(1);
  EXPECT_EQ(toc.entryAt(toc.rowOf(3)), 1);
  toc.toggle(0);
  EXPECT_EQ(toc.entryAt(toc.rowOf(3)), 0);
  EXPECT_EQ(toc.entryAt(toc.rowOf(7)), 7);
}

TEST(TocFolding, TheEntryBeingReadIsShownAndTheChoiceIsKept) {
  TocFolding toc = make(BOOK);
  toc.toggle(1);
  toc.toggle(0);
  toc.toggle(5);
  std::vector<uint8_t> before(toc.stateBytes());
  ASSERT_TRUE(toc.saveState(before.data()));
  toc.reveal(3);
  EXPECT_EQ(shown(toc, 8), (Entries{0, 1, 2, 3, 4, 5, 7}));
  std::vector<uint8_t> after(toc.stateBytes());
  ASSERT_TRUE(toc.saveState(after.data()));
  EXPECT_EQ(before, after);
  // Folded again by hand, then opened by hand.
  toc.toggle(0);
  EXPECT_FALSE(toc.isOpen(0));
  toc.toggle(0);
  toc.saveState(after.data());
  EXPECT_NE(before, after);
  toc.reveal(-1);  // no entry known for the page
}

TEST(TocFolding, StateGoesToTheSameTableOnly) {
  TocFolding toc = make(BOOK);
  std::vector<uint8_t> state(toc.stateBytes());
  EXPECT_FALSE(toc.saveState(state.data()));
  toc.toggle(0);
  ASSERT_TRUE(toc.saveState(state.data()));

  TocFolding again = make(BOOK);
  EXPECT_TRUE(again.loadState(state.data(), state.size()));
  EXPECT_EQ(shown(again, 8), (Entries{0, 5, 6, 7}));

  TocFolding shorter = make({1, 2, 3, 3, 2, 1, 2});
  EXPECT_FALSE(shorter.loadState(state.data(), state.size()));
  EXPECT_EQ(shorter.rows(), 7);
  TocFolding other = make({1, 1, 2, 3, 2, 1, 2, 1});  // entry 0 has nothing under it here
  EXPECT_TRUE(other.loadState(state.data(), state.size()));
  EXPECT_EQ(other.rows(), 8);
  EXPECT_FALSE(again.loadState(state.data(), state.size() - 1));
  state[0] ^= 0xFF;
  EXPECT_FALSE(again.loadState(state.data(), state.size()));
}

TEST(TocFolding, SavedLevelsGoToTheSameTableAndCacheOnly) {
  using Saved = TocFolding::SavedLevels;
  const auto header = [](const int count, const uint32_t cacheBytes, const bool nested) {
    std::vector<uint8_t> bytes(TocFolding::LEVELS_HEADER_BYTES);
    TocFolding::writeLevelsHeader(bytes.data(), count, cacheBytes, nested);
    return bytes;
  };
  const auto flat = header(3000, 0x12345678, false);
  EXPECT_EQ(TocFolding::readLevelsHeader(flat.data(), 8, 3000, 0x12345678), Saved::Flat);
  EXPECT_EQ(TocFolding::readLevelsHeader(flat.data(), 8, 3001, 0x12345678), Saved::Other);
  EXPECT_EQ(TocFolding::readLevelsHeader(flat.data(), 8, 3000, 0x12345679), Saved::Other);
  EXPECT_EQ(TocFolding::readLevelsHeader(flat.data(), 9, 3000, 0x12345678), Saved::Other);
  auto damaged = flat;
  damaged[1] = 2;
  EXPECT_EQ(TocFolding::readLevelsHeader(damaged.data(), 8, 3000, 0x12345678), Saved::Other);
  const auto nested = header(8, 99, true);
  EXPECT_EQ(TocFolding::readLevelsHeader(nested.data(), 16, 8, 99), Saved::Nested);
  EXPECT_EQ(TocFolding::readLevelsHeader(nested.data(), 15, 8, 99), Saved::Other);

  TocFolding first = make(BOOK);
  TocFolding again;
  ASSERT_TRUE(again.begin(8));
  std::copy(first.levelBytes(), first.levelBytes() + 8, again.levelBytes());
  again.levelBytes()[7] |= 0xC0;  // a damaged byte folds nothing
  EXPECT_TRUE(again.finish());
  EXPECT_EQ(shown(again, 8), (Entries{0, 1, 2, 3, 4, 5, 6, 7}));
  again.beginFlat(8);
  EXPECT_FALSE(again.foldable());
  EXPECT_EQ(again.rows(), 8);
}

TEST(TocFolding, VeryLongTable) {
  constexpr int COUNT = 65535;
  TocFolding toc;
  ASSERT_TRUE(toc.begin(COUNT));
  for (int i = 0; i < COUNT; ++i) toc.setLevel(i, i % 100 == 0 ? 1 : 2);
  ASSERT_TRUE(toc.finish());
  for (int i = 0; i < COUNT; i += 100 * 20) toc.toggle(i);
  const int folded = (COUNT + 1999) / 2000;
  EXPECT_EQ(toc.rows(), COUNT - folded * 99);
  EXPECT_EQ(toc.entryAt(1), 100);
  EXPECT_EQ(toc.rowOf(COUNT - 1), toc.rows() - 1);
  EXPECT_EQ(toc.entryAt(toc.rows() - 1), COUNT - 1);
  EXPECT_EQ(toc.entryAt(toc.rows() + 5), COUNT - 1);
}

TEST(TocFolding, VeryDeepLevelsAreOneLevel) {
  TocFolding toc = make({1, 63, 64, 255, 1});
  EXPECT_FALSE(toc.hasChildren(1));
  toc.toggle(0);
  EXPECT_EQ(shown(toc, 5), (Entries{0, 4}));
}
