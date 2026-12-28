// PLAN 220: the read state of every book in the library index. The card is a map here; the pass below is
// LibraryStateScan's without the index file, and it counts the books it has to look up on the card.
#include <gtest/gtest.h>

#include <map>
#include <string>

#include "util/BookListFacts.h"

using namespace tab_screens;

namespace {
using States = LibraryBookStates;
constexpr uint8_t bit(const BookKind k) { return 1u << static_cast<uint8_t>(k); }
constexpr uint8_t bit(const BookState s) { return 1u << static_cast<uint8_t>(s); }
constexpr uint8_t ALL_KINDS = 0x1F;
constexpr States::Wanted UNREAD{ALL_KINDS, bit(BookState::Unread)};
constexpr States::Wanted FINISHED{ALL_KINDS, bit(BookState::Finished)};
constexpr States::Wanted NOT_FINISHED{ALL_KINDS, bit(BookState::Unread) | bit(BookState::Opened)};

CacheFolder folderOf(const int i) { return CacheFolder{true, i % 7 == 3, 0x9E3779B97F4A7C15ull * (i + 1)}; }
std::string cacheOf(const int i) {
  const auto f = folderOf(i);
  return std::string("/.crosspoint/") + (f.xtc ? "xtc_" : "epub_") + std::to_string(f.number);
}

class LibraryBookStatesTest : public ::testing::Test {
 protected:
  static constexpr int BOOKS = 253;
  States states;
  std::map<int, BookState> card;  // books with a cache folder; the others are Unread
  uint32_t generation = 1, epochNow = 0, paths = 0;
  int looks = 0, entries = 0;
  bool readable = true;

  void SetUp() override {
    for (int i = 0; i < BOOKS; i += 5) card[i] = i % 3 == 0 ? BookState::Finished : BookState::Opened;
  }
  static bool isText(const int i) { return i % 11 == 1; }

  // Opens the Library: true answers, however few books are looked up.
  void visit(const bool canList = true) {
    looks = entries = 0;
    ASSERT_TRUE(states.open(generation, BOOKS, epochNow, paths));
    const auto pending = states.pending();
    CacheFolderSet folders(true);
    const bool list = canList && (pending.recheck || pending.unknown > 8);
    if (list) {
      for (const auto& book : card) folders.add(CacheFolder::parse(cacheOf(book.first)));
    }
    if (pending.recheck) states.confirmUnread(list ? &folders : nullptr);
    for (int i = states.next(0); i >= 0; i = states.next(i + 1)) {
      ++entries;
      const uint32_t before = states.changes();
      if (isText(i)) {
        states.put(i, BookKind::Txt, BookState::Unread, true, 0, before);
        continue;
      }
      const auto folder = folderOf(i);
      const BookKind kind = folder.xtc ? BookKind::Xtc : BookKind::Epub;
      if (list && !folders.mayHave(folder)) {
        states.put(i, kind, BookState::Unread, true, folder.tag(), before);
        continue;
      }
      ++looks;
      states.put(i, kind, truth(i), readable, folder.tag(), before);
    }
    ASSERT_EQ(states.pending().all(), 0u);
  }

  BookState truth(const int i) const {
    const auto at = card.find(i);
    return at == card.end() || isText(i) ? BookState::Unread : at->second;
  }

  void check(const States::Wanted wanted) {
    int n = 0;
    for (int i = 0; i < BOOKS; ++i) {
      if (!(wanted.states & bit(truth(i)))) continue;
      EXPECT_EQ(states.find(wanted, n++), i);
    }
    EXPECT_EQ(states.count(wanted), n);
    EXPECT_EQ(states.find(wanted, n), -1);
    EXPECT_EQ(states.find(wanted, -1), -1);
  }
  void checkAll() {
    check(UNREAD);
    check(FINISHED);
    check(NOT_FINISHED);
  }
};
}  // namespace

TEST_F(LibraryBookStatesTest, OnePassAnswersEveryFilterAndStays) {
  visit();
  checkAll();
  EXPECT_EQ(entries, BOOKS);
  EXPECT_LT(looks, 60);  // the 46 with a folder, and hardly any other
  visit();
  checkAll();
  EXPECT_EQ(entries, 0);
  EXPECT_EQ(looks, 0);
}

TEST_F(LibraryBookStatesTest, OnlyTheChangedBookIsLookedUp) {
  visit();
  card[7] = BookState::Finished;  // never opened before
  states.bookChanged(cacheOf(7));
  EXPECT_GE(states.pending().unknown, 1u);
  visit();
  checkAll();
  EXPECT_LE(looks, 3);
  card[0] = BookState::Opened;  // marked unfinished again
  states.bookChanged(cacheOf(0));
  visit();
  checkAll();
  card.erase(5);  // its cache cleared
  states.bookChanged(cacheOf(5));
  visit();
  checkAll();
}

TEST_F(LibraryBookStatesTest, AfterAnotherScreenUnreadBooksNeedOnlyTheListing) {
  visit();
  ++epochNow;
  visit();
  checkAll();
  EXPECT_LT(looks, 10);
  EXPECT_LT(entries, 10);
  card[8] = BookState::Opened;  // opened by a screen that told no one
  ++epochNow;
  visit();
  checkAll();
  ++epochNow;
  visit(false);  // the folders cannot be listed
  checkAll();
}

TEST_F(LibraryBookStatesTest, FilesOrAnotherIndexDropEverything) {
  visit();
  card[9] = BookState::Finished;
  ++paths;
  EXPECT_FALSE(states.current(generation, epochNow, paths));
  visit();
  checkAll();
  EXPECT_EQ(entries, BOOKS);
  card[12] = BookState::Finished;
  ++generation;
  visit();
  checkAll();
  EXPECT_EQ(entries, BOOKS);
  ASSERT_TRUE(states.open(generation, BOOKS + 1, epochNow, paths));
  EXPECT_EQ(states.pending().unknown, BOOKS + 1u);
  ASSERT_TRUE(states.open(generation, 0, epochNow, paths));
  EXPECT_EQ(states.count(UNREAD), 0);
}

TEST_F(LibraryBookStatesTest, AnUnknownPathDropsEveryBookATextFileNone) {
  visit();
  states.bookChanged("/.crosspoint/txt_12345");
  EXPECT_EQ(states.pending().all(), 0u);
  states.bookChanged({});
  EXPECT_GT(states.pending().unknown, 200u);
}

TEST_F(LibraryBookStatesTest, AChangeDuringTheLookIsLookedUpAgain) {
  ASSERT_TRUE(states.open(generation, BOOKS, epochNow, paths));
  const uint32_t before = states.changes();
  states.bookChanged(cacheOf(0));
  states.put(0, BookKind::Epub, BookState::Unread, true, folderOf(0).tag(), before);
  EXPECT_EQ(states.next(0), 0);
}

TEST_F(LibraryBookStatesTest, UnreadableBooksAreTriedAgainNextVisit) {
  readable = false;
  visit();
  EXPECT_EQ(states.count(FINISHED), 0);
  readable = true;
  visit();
  checkAll();
  EXPECT_LT(entries, 60);
  states.putBroken(2);
  EXPECT_EQ(states.pending().all(), 0u);
  visit();
  checkAll();
  EXPECT_EQ(entries, 1);
}

TEST_F(LibraryBookStatesTest, HiddenFileTypes) {
  visit();
  int xtc = 0, text = 0;
  for (int i = 0; i < BOOKS; ++i) {
    if (isText(i))
      ++text;
    else if (folderOf(i).xtc)
      ++xtc;
  }
  constexpr uint8_t ANY = 7;
  EXPECT_EQ(states.count({bit(BookKind::Xtc), ANY}), xtc);
  EXPECT_EQ(states.count({bit(BookKind::Txt), ANY}), text);
  EXPECT_EQ(states.count({bit(BookKind::Epub), ANY}), BOOKS - xtc - text);
  EXPECT_EQ(states.count({0, ANY}), 0);
}

TEST_F(LibraryBookStatesTest, ALargeTableIsFreedOnLeaving) {
  visit();
  states.close(BOOKS);
  visit();
  EXPECT_EQ(entries, 0);
  states.close(BOOKS - 1);
  EXPECT_EQ(states.count(UNREAD), 0);
  visit();
  checkAll();
  EXPECT_EQ(entries, BOOKS);
}

// Without memory for the table the lists are empty, and the screen does not start over on every pass of its loop.
TEST(LibraryBookStates, NoMemory) {
  struct Full : LibraryBookStates {
    uint16_t* allocate(uint32_t) override { return nullptr; }
  } states;
  EXPECT_FALSE(states.open(3, 10000, 4, 5));
  EXPECT_TRUE(states.current(3, 4, 5));
  EXPECT_EQ(states.next(0), -1);
  EXPECT_EQ(states.count(UNREAD), 0);
  states.bookChanged({});
  EXPECT_FALSE(states.finished(0));
}

TEST(CacheFolder, Names) {
  EXPECT_TRUE(CacheFolder::parse("/.crosspoint/epub_18446744073709551615").valid);
  EXPECT_EQ(CacheFolder::parse("epub_42").number, 42u);
  EXPECT_TRUE(CacheFolder::parse("/.crosspoint/xtc_7").xtc);
  for (const char* other : {"", "/.crosspoint", "/.crosspoint/epub_", "/.crosspoint/epub_12a", "/.crosspoint/txt_1"})
    EXPECT_FALSE(CacheFolder::parse(other).valid) << other;
}

// Folders an older firmware named by a 32-bit hash: books are not taken for unread because of them.
TEST(CacheFolder, OldNamesKeepUnreadBooksInQuestion) {
  CacheFolderSet folders(true);
  folders.add(CacheFolder::parse("epub_9876543210123"));
  EXPECT_FALSE(folders.mayHaveLegacy());
  folders.add(CacheFolder::parse("xtc_77"));
  EXPECT_FALSE(folders.mayHaveLegacy());
  folders.add(CacheFolder::parse("epub_4000000000"));
  EXPECT_TRUE(folders.mayHaveLegacy());
}

TEST(CacheFolder, SavesReachTheTable) {
  auto& states = libraryStates();
  ASSERT_TRUE(states.open(1, 1, epoch(), 0));
  states.put(0, BookKind::Epub, BookState::Opened, true, folderOf(0).tag(), states.changes());
  ASSERT_EQ(states.pending().all(), 0u);
  bookChanged(cacheOf(0));
  EXPECT_EQ(states.pending().unknown, 1u);
  states.close(0);
}
