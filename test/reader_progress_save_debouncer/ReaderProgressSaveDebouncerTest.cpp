#include <gtest/gtest.h>

#include "ReadFolderMove.h"
#include "ReaderProgressSaveDebouncer.h"

TEST(ReaderProgressSaveDebouncer, MetadataChangeQueuesSamePosition) {
  ReaderProgressSaveDebouncer debouncer;
  constexpr uint32_t position = (3U << 16) | 50U;

  EXPECT_FALSE(debouncer.observe(position, 100));
  debouncer.markPersisted(position, 100);
  EXPECT_FALSE(debouncer.hasPending());

  EXPECT_FALSE(debouncer.observe(position, 120));
  EXPECT_TRUE(debouncer.hasPending());
  EXPECT_EQ(debouncer.lastObservedPosition(), position);
  EXPECT_EQ(debouncer.lastObservedMetadata(), 120U);
}

TEST(ReaderProgressSaveDebouncer, StaleMetadataSaveDoesNotClearPendingState) {
  ReaderProgressSaveDebouncer debouncer;
  constexpr uint32_t position = (3U << 16) | 50U;

  debouncer.observe(position, 100);
  debouncer.markPersisted(position, 100);
  debouncer.observe(position, 120);

  debouncer.markPersisted(position, 100);
  EXPECT_TRUE(debouncer.hasPending());

  debouncer.markPersisted(position, 120);
  EXPECT_FALSE(debouncer.hasPending());
}

TEST(ReaderProgressSaveDebouncer, MetadataChangeDoesNotCountAsPageTurn) {
  ReaderProgressSaveDebouncer debouncer;
  constexpr uint32_t initialPosition = (3U << 16) | 50U;

  debouncer.observe(initialPosition, 100);
  debouncer.markPersisted(initialPosition, 100);
  EXPECT_FALSE(debouncer.observe(initialPosition, 120));

  for (uint32_t page = 51; page < 60; ++page) {
    EXPECT_FALSE(debouncer.observe((3U << 16) | page, 120));
  }
  EXPECT_TRUE(debouncer.observe((3U << 16) | 60U, 120));
}

TEST(ReaderProgressSaveDebouncer, PositionOnlyCallersKeepExistingBehavior) {
  ReaderProgressSaveDebouncer debouncer;

  EXPECT_FALSE(debouncer.observe(7));
  debouncer.markPersisted(7);
  EXPECT_FALSE(debouncer.hasPending());
  EXPECT_FALSE(debouncer.observe(8));
  EXPECT_TRUE(debouncer.hasPending());
  EXPECT_EQ(debouncer.lastObservedMetadata(), 0U);
}

// One page on and back to the saved page, then out of the book: the page in between used to be saved.
TEST(ReaderProgressSaveDebouncer, ReturningToTheSavedPageIsNotSettled) {
  ReaderProgressSaveDebouncer debouncer;
  EXPECT_FALSE(debouncer.settledAt(26, 316));
  debouncer.observe(26, 316);
  EXPECT_FALSE(debouncer.settledAt(26, 316));
  debouncer.markPersisted(26, 316);
  EXPECT_TRUE(debouncer.settledAt(26, 316));
  EXPECT_FALSE(debouncer.settledAt(26, 320));

  debouncer.observe(27, 316);
  ASSERT_FALSE(debouncer.settledAt(26, 316));
  debouncer.observe(26, 316);
  EXPECT_EQ(debouncer.lastObservedPosition(), 26U);
  EXPECT_FALSE(debouncer.settledAt(26, 316));
  debouncer.markPersisted(26, 316);
  EXPECT_TRUE(debouncer.settledAt(26, 316));
}

TEST(ReaderProgressSaveDebouncer, AStartPageShownForAnUnreadablePlaceWaitsForTheReaderToMove) {
  ReaderProgressSaveDebouncer debouncer;
  constexpr uint32_t start = 3U << 16;
  debouncer.protectFallback(start);
  debouncer.observe(start, 100);
  debouncer.observe(start, 120);  // a repaint or a new page count is no move
  EXPECT_TRUE(debouncer.preservesFallback(start));
  EXPECT_FALSE(debouncer.preservesFallback(start + 1));
  debouncer.observe(start + 1, 120);
  EXPECT_TRUE(debouncer.hasUnreadableProgress());  // not saved yet
  debouncer.markPersisted(start + 1, 120);
  EXPECT_FALSE(debouncer.hasUnreadableProgress());
  EXPECT_FALSE(debouncer.preservesFallback(start));
}

TEST(ReaderProgressSaveDebouncer, APositionFromElsewhereReplacesTheFallback) {
  ReaderProgressSaveDebouncer debouncer;
  debouncer.protectFallback(0);
  debouncer.observe(0, 20);
  debouncer = {};
  debouncer.markPersisted(5, 20);
  EXPECT_FALSE(debouncer.hasPending());
  EXPECT_FALSE(debouncer.hasUnreadableProgress());
  EXPECT_EQ(debouncer.lastObservedPosition(), 5U);
}

TEST(ReadFolderMove, LeavingAtTheEndMarksTheBookFinishedAndPagingBackCancels) {
  int marks = 0;
  bool saves = true;
  const auto mark = [&] {
    ++marks;
    return saves;
  };
  EXPECT_TRUE(confirmReadFolderMove(true, false, true, mark));
  EXPECT_EQ(marks, 1);
  EXPECT_FALSE(confirmReadFolderMove(true, false, false, mark));  // paged back into the book
  EXPECT_TRUE(confirmReadFolderMove(true, true, false, mark));    // finished by hand, anywhere in the book
  EXPECT_FALSE(confirmReadFolderMove(false, false, true, mark));  // the setting is off
  EXPECT_EQ(marks, 1);
  saves = false;
  EXPECT_FALSE(confirmReadFolderMove(true, false, true, mark));
}
