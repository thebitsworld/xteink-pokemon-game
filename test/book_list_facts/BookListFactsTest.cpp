// PLAN 188: what the Library and Today keep in RAM about each book, and what drops it. The card is a map here, and the
// reads the screens would make on it are counted.
#include "util/BookListFacts.h"

#include <gtest/gtest.h>

#include <map>
#include <string>
#include <vector>

using namespace tab_screens;

namespace {
uint32_t paths = 0;  // library::libraryPathRevision()
Revisions now() { return {epoch(), paths}; }

struct Card {
  struct Book {
    float percent = 10.0f;
    bool finished = false;
  };
  std::map<std::string, Book> books;
  int reads = 0;
};

std::string cacheOf(const int i) { return "/.crosspoint/epub_" + std::to_string(1000 + i); }

class BookListFactsTest : public ::testing::Test {
 protected:
  void SetUp() override {
    bookChanged({});
    for (int i = 0; i < 40; ++i) card.books[cacheOf(i)] = {static_cast<float>(i), i % 5 == 0};
  }

  float percent(const int i) {
    return bookFacts().percent(cacheOf(i), &now, [&] {
      ++card.reads;
      return card.books[cacheOf(i)].percent;
    });
  }
  bool finished(const int i) {
    return bookFacts().finished(cacheOf(i), &now, [&] {
      ++card.reads;
      return FinishedMark{card.books[cacheOf(i)].finished};
    });
  }

  // The Library: the recent books (is it finished, for Reading), then a page of nine with their progress.
  int libraryVisit(const int recents) {
    screenEntered("Library");
    card.reads = 0;
    for (int i = 0; i < recents; ++i) EXPECT_EQ(finished(i), card.books[cacheOf(i)].finished) << i;
    for (int i = 0; i < 9; ++i) {
      EXPECT_FLOAT_EQ(percent(i), card.books[cacheOf(i)].percent) << i;
      EXPECT_EQ(finished(i), card.books[cacheOf(i)].finished) << i;
    }
    screenLeft("Library", {});
    return card.reads;
  }

  // A reader's visit as ActivityManager reports it; the reader writes the card, its saves report themselves.
  void read(const int i, const float percentAfter, const bool finishedAfter, const char* reader = "EpubReader") {
    screenEntered("Reader");
    screenLeft("Reader", {});
    screenEntered(reader);
    card.books[cacheOf(i)] = {percentAfter, finishedAfter};
    screenLeft(reader, cacheOf(i));
  }

  Card card;
};
}  // namespace

TEST_F(BookListFactsTest, AfterReadingOnlyThatBookIsReadAgain) {
  EXPECT_EQ(libraryVisit(10), 10 + 9);
  EXPECT_EQ(libraryVisit(10), 0);
  read(3, 55.0f, true);
  EXPECT_EQ(libraryVisit(10), 2);  // 19 when leaving a book dropped every book
  EXPECT_EQ(libraryVisit(10), 0);
}

TEST_F(BookListFactsTest, AFullRecentListAndAPageStayOnEveryDevice) {
  libraryVisit(18);
  read(17, 99.0f, false);
  EXPECT_EQ(libraryVisit(18), 1);
}

TEST_F(BookListFactsTest, TextAndXtcReadersDropTheirBookAtExit) {
  for (const char* reader : {"TxtReader", "XtcReader"}) {
    percent(4);
    read(4, percent(4) + 7.0f, false, reader);
    card.reads = 0;
    EXPECT_FLOAT_EQ(percent(4), card.books[cacheOf(4)].percent);
    EXPECT_EQ(card.reads, 1);
  }
}

TEST_F(BookListFactsTest, AReaderThatLostItsBookDropsEveryPercentage) {
  libraryVisit(10);
  screenEntered("EpubReader");
  for (int i = 0; i < 9; ++i) card.books[cacheOf(i)].percent += 1.0f;
  screenLeft("EpubReader", {});
  EXPECT_EQ(libraryVisit(10), 9);
}

TEST_F(BookListFactsTest, ScreensOverTheBookKeepTheOthers) {
  libraryVisit(10);
  screenEntered("EpubReader");
  for (const char* over : {"EpubReaderDrawer", "EpubReaderChapterSelection", "FrontlightPanel", "DictionaryDefinition"}) {
    screenEntered(over);
    screenLeft(over, {});
  }
  screenLeft("EpubReader", cacheOf(0));
  EXPECT_EQ(libraryVisit(10), 2);
}

// A sync, a game, File Transfer, the file browser and any screen nobody classified: on the way in and on the way out,
// as an answer may be read while the screen is open, before it writes.
TEST_F(BookListFactsTest, OtherScreensDropEveryPercentage) {
  for (const char* other : {"NearbySync", "KOReaderSync", "FileBrowser", "CrossPointWebServer", "UsbDrive", "BookStats",
                            "ClearCache", "Sleep", "A new screen"}) {
    SCOPED_TRACE(other);
    libraryVisit(10);
    screenEntered(other);
    EXPECT_FLOAT_EQ(percent(2), card.books[cacheOf(2)].percent);
    card.books[cacheOf(2)].percent += 1.0f;
    screenLeft(other, {});
    EXPECT_EQ(libraryVisit(10), 9);
  }
}

TEST_F(BookListFactsTest, ASaveOnATabScreenDropsOnlyItsBook) {
  libraryVisit(10);
  card.books[cacheOf(6)] = {80.0f, true};  // marked finished, a USB sync at Home, its stats removed...
  bookChanged(cacheOf(6));
  EXPECT_EQ(libraryVisit(10), 2);
}

TEST_F(BookListFactsTest, AnUnknownBookOrAPathChangeDropsEverything) {
  libraryVisit(10);
  for (auto& book : card.books) book.second = {1.0f, false};
  bookChanged({});
  EXPECT_EQ(libraryVisit(10), 19);
  for (auto& book : card.books) book.second = {2.0f, true};
  ++paths;  // deleted, moved, renamed, uploaded, scanned
  EXPECT_EQ(libraryVisit(10), 19);
}

TEST_F(BookListFactsTest, AChangeDuringTheReadIsNotOverwritten) {
  const float old = bookFacts().percent(cacheOf(1), &now, [&] {
    const float read = card.books[cacheOf(1)].percent;
    card.books[cacheOf(1)].percent = 70.0f;
    bookChanged(cacheOf(1));
    return read;
  });
  EXPECT_FLOAT_EQ(old, 1.0f);
  EXPECT_FLOAT_EQ(percent(1), 70.0f);

  bookFacts().finished(cacheOf(1), &now, [&] {
    ++paths;
    return FinishedMark{true};
  });
  EXPECT_FALSE(finished(1));

  bookFacts().percent(cacheOf(2), &now, [&] {
    invalidate();
    return 99.0f;
  });
  EXPECT_FLOAT_EQ(percent(2), 2.0f);
}

TEST_F(BookListFactsTest, AFailedReadIsTriedAgain) {
  EXPECT_LT(bookFacts().percent(cacheOf(1), &now, [] { return -1.0f; }), 0.0f);
  EXPECT_FLOAT_EQ(percent(1), 1.0f);
  // An unsure mark is shown (an older copy of the stats may have answered) and asked for again.
  EXPECT_TRUE(bookFacts().finished(cacheOf(1), &now, [] { return FinishedMark{true, false}; }));
  EXPECT_FALSE(finished(1));
}

// Pokemon, then the Library: ~70 ms a book on the X4 Pro if the marks went too. A mark read past an unreadable file was
// never kept, so it is asked for again without waiting for anything.
TEST_F(BookListFactsTest, AFinishedMarkSurvivesOtherScreensAndAnUnsureOneWasNeverKept) {
  EXPECT_TRUE(finished(5));
  EXPECT_FALSE(bookFacts().finished(cacheOf(10), &now, [] { return FinishedMark{false, false}; }));
  screenEntered("PokemonTab");
  screenLeft("PokemonTab", {});
  card.reads = 0;
  EXPECT_TRUE(finished(5));
  EXPECT_EQ(card.reads, 0);
  EXPECT_TRUE(finished(10));
  EXPECT_EQ(card.reads, 1);
}

TEST_F(BookListFactsTest, TheFolderIsCheckedOnceUntilPathsChange) {
  EXPECT_TRUE(bookFacts().takeFolderCheck(cacheOf(1), &now));
  bookChanged(cacheOf(1));
  EXPECT_FALSE(bookFacts().takeFolderCheck(cacheOf(1), &now));
  ++paths;
  EXPECT_TRUE(bookFacts().takeFolderCheck(cacheOf(1), &now));
}

TEST_F(BookListFactsTest, AFullTableForgetsTheLeastRecentlyAsked) {
  BookFactsTable<4> small;
  int reads = 0;
  const auto ask = [&](const int i) {
    return small.percent(cacheOf(i), &now, [&] {
      ++reads;
      return static_cast<float>(i);
    });
  };
  for (int i = 0; i < 4; ++i) EXPECT_FLOAT_EQ(ask(i), i);
  EXPECT_FLOAT_EQ(ask(0), 0);
  EXPECT_EQ(reads, 4);
  EXPECT_FLOAT_EQ(ask(4), 4);  // takes the place of 1
  EXPECT_FLOAT_EQ(ask(0), 0);
  EXPECT_EQ(reads, 5);
  EXPECT_FLOAT_EQ(ask(1), 1);
  EXPECT_EQ(reads, 6);
}

// Ten pages of nine other books, 90 in all: more than the table holds.
TEST_F(BookListFactsTest, RecentBooksStayWhilePagingWhenTheyAreAskedForBetweenPages) {
  libraryVisit(18);
  for (int page = 0; page < 10; ++page) {
    for (int i = 0; i < 9; ++i) percent(100 + page * 9 + i);
    for (int i = 0; i < 18; ++i) finished(i);
  }
  EXPECT_EQ(libraryVisit(18), 0);
}

// Not asked for meanwhile (paging alone does not), they are read again once, then stay.
TEST_F(BookListFactsTest, RecentBooksAreReadAgainAfterPagingFarPastThem) {
  libraryVisit(18);
  for (int i = 0; i < 90; ++i) percent(100 + i);
  EXPECT_EQ(libraryVisit(18), 18 + 9);
  EXPECT_EQ(libraryVisit(18), 0);
}

// The reader lets go of its book in onExit(), after saving; a list asked in between keeps the old answer otherwise.
TEST_F(BookListFactsTest, LeavingTakesTheBookBeforeOnExitAndReportsItAfter) {
  libraryVisit(10);
  std::string open = cacheOf(3);
  leaveScreen(
      "EpubReader", [&] { return open; },
      [&] {
        percent(3);
        card.books[cacheOf(3)] = {88.0f, true};
        open.clear();
      });
  EXPECT_FLOAT_EQ(percent(3), 88.0f);
  EXPECT_EQ(libraryVisit(10), 1);  // its finished mark; the others stayed, so the path was not empty
}

// Today's week and streak: any reading, whichever book.
TEST_F(BookListFactsTest, TheWeekFollowsEveryReading) {
  uint32_t seen = weekRevision();
  const auto moved = [&seen] {
    const uint32_t was = seen;
    seen = weekRevision();
    return seen != was;
  };
  libraryVisit(10);
  screenEntered("Home");
  screenLeft("Home", {});
  EXPECT_FALSE(moved());
  screenEntered("TxtReader");
  EXPECT_TRUE(moved());
  screenLeft("TxtReader", cacheOf(1));
  EXPECT_TRUE(moved());
  screenEntered("NearbySync");
  EXPECT_TRUE(moved());
  screenLeft("NearbySync", {});
  EXPECT_TRUE(moved());
}
