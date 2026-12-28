#include <gtest/gtest.h>

#include "AutoSyncDecision.h"
#include "BookmarkSyncState.h"

using namespace AutoSyncDecision;
using BookmarkSyncState::Entries;
using BookmarkSyncState::Entry;
using BookmarkSyncState::Place;
using BookmarkSyncState::State;

namespace {
Input input(float local, bool changed, float remote, float seen = -1) {
  Input in;
  in.local = local;
  in.localChanged = changed;
  in.hasRemote = true;
  in.remote = remote;
  in.hasSeen = seen >= 0;
  in.seen = seen;
  return in;
}

Entry entry(const char* id, State state, uint16_t spine = 0, float progress = 0) {
  Entry e;
  strcpy(e.id, id);
  e.state = state;
  e.spine = spine;
  e.progress = progress;
  e.xpath = "/body/DocFragment[1]";
  return e;
}
constexpr const char* A = "aaaaaaaaaaaaaaaa";
constexpr const char* B = "bbbbbbbbbbbbbbbb";
constexpr const char* C = "0123456789abcdef";
}  // namespace

TEST(AutoSyncDecision, ServerWithoutTheBook) {
  Input in;
  in.local = 0.2f;
  EXPECT_EQ(decide(in), Action::Nothing);
  in.localChanged = true;
  EXPECT_EQ(decide(in), Action::Upload);
}

TEST(AutoSyncDecision, SamePlaceNeverAsks) {
  EXPECT_EQ(decide(input(0.5f, true, 0.5005f, 0.1f)), Action::InSync);
  EXPECT_EQ(decide(input(0.5f, false, 0.5f)), Action::InSync);
}

TEST(AutoSyncDecision, OneSideMoved) {
  EXPECT_EQ(decide(input(0.5f, true, 0.4f, 0.4f)), Action::Upload);
  EXPECT_EQ(decide(input(0.4f, false, 0.5f, 0.4f)), Action::Offer);
}

TEST(AutoSyncDecision, BothMovedAlwaysAsksWhicheverIsFurther) {
  EXPECT_EQ(decide(input(0.6f, true, 0.5f, 0.4f)), Action::BothMoved);
  EXPECT_EQ(decide(input(0.45f, true, 0.5f, 0.4f)), Action::BothMoved);
  EXPECT_EQ(decide(input(0.45f, true, 0.3f, 0.4f)), Action::BothMoved);
}

TEST(AutoSyncDecision, DeclinedOfferIsNotRepeated) {
  // "Stay here" records the server's position as seen.
  EXPECT_EQ(decide(input(0.4f, true, 0.5f, 0.5f)), Action::Nothing);
  EXPECT_EQ(decide(input(0.4f, false, 0.5f, 0.5f)), Action::Nothing);
  // Reading past it sends again.
  EXPECT_EQ(decide(input(0.55f, true, 0.5f, 0.5f)), Action::Upload);
}

TEST(AutoSyncDecision, FirstSyncOfABook) {
  EXPECT_EQ(decide(input(0.6f, true, 0.5f)), Action::Upload);
  EXPECT_EQ(decide(input(0.4f, true, 0.5f)), Action::Offer);
}

TEST(AutoSyncDecision, KeptPositionMetAtOpen) {
  EXPECT_EQ(onOpen(0.5f, false, 0.5f), Action::InSync);
  EXPECT_EQ(onOpen(0.4f, false, 0.5f), Action::Offer);
  EXPECT_EQ(onOpen(0.6f, true, 0.5f), Action::BothMoved);
}

TEST(BookmarkSyncState, OnlyAnExplicitDeletionReachesTheServer) {
  Entries entries{entry(A, State::Synced, 1, 0.1f), entry(B, State::Synced, 2, 0.2f)};
  // The bookmark file was lost: both are forgotten, neither becomes a deletion.
  Entries lost = entries;
  EXPECT_TRUE(BookmarkSyncState::dropLost(lost, {}));
  EXPECT_TRUE(lost.empty());
  EXPECT_TRUE(BookmarkSyncState::removed(entries, {1, 0.1f}));
  EXPECT_EQ(entries[0].state, State::Deleted);
  EXPECT_FALSE(BookmarkSyncState::dropLost(entries, {{2, 0.2f}}));
  ASSERT_EQ(entries.size(), 2u);
  BookmarkSyncState::sent(entries, A);
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_STREQ(entries[0].id, B);
}

TEST(BookmarkSyncState, DeletingAnUnsentBookmarkSendsNothing) {
  Entries entries{entry(A, State::New, 1, 0.1f)};
  EXPECT_TRUE(BookmarkSyncState::removed(entries, {1, 0.1f}));
  EXPECT_TRUE(entries.empty());
}

TEST(BookmarkSyncState, TwoBookmarksAtOneTextShareAnId) {
  Entries entries{entry(A, State::Synced, 1, 0.1f), entry(A, State::Synced, 1, 0.1001f)};
  EXPECT_TRUE(BookmarkSyncState::removed(entries, {1, 0.1f}));
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].state, State::Synced);  // the other one keeps it alive on the server
}

TEST(BookmarkSyncState, PuttingABookmarkBackCancelsItsDeletion) {
  Entries entries{entry(A, State::Deleted)};
  BookmarkSyncState::add(entries, entry(A, State::Synced, 1, 0.1f));
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].state, State::New);
}

TEST(BookmarkSyncState, ServerDeletionRemovesOnlyWhatWasSynced) {
  Entries entries{entry(A, State::Synced, 1, 0.1f), entry(B, State::New, 2, 0.2f)};
  EXPECT_TRUE(BookmarkSyncState::received(entries, entry(A, State::New), true));
  EXPECT_EQ(entries[0].state, State::IncomingDeleted);
  EXPECT_FALSE(BookmarkSyncState::received(entries, entry(B, State::New), true));
  EXPECT_EQ(entries[1].state, State::New);  // made here, not sent yet: stays
  EXPECT_FALSE(BookmarkSyncState::received(entries, entry(C, State::New), true));
  EXPECT_EQ(entries.size(), 2u);
  // Restored elsewhere before this reader applied the deletion.
  EXPECT_TRUE(BookmarkSyncState::received(entries, entry(A, State::New), false));
  EXPECT_EQ(entries[0].state, State::Synced);
}

TEST(BookmarkSyncState, ServerAdditionComesOnce) {
  Entries entries;
  EXPECT_TRUE(BookmarkSyncState::received(entries, entry(C, State::New, 3, 0.5f), false));
  EXPECT_FALSE(BookmarkSyncState::received(entries, entry(C, State::New, 3, 0.5f), false));
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_EQ(entries[0].state, State::Incoming);
  EXPECT_FALSE(BookmarkSyncState::known(entries, {3, 0.5f}));  // not in the bookmark file yet
}

TEST(BookmarkSyncState, IncomingIsBounded) {
  Entries entries;
  char id[17];
  for (unsigned i = 0; i < 300; ++i) {
    snprintf(id, sizeof(id), "%016x", i);
    BookmarkSyncState::received(entries, entry(id, State::New), false);
  }
  EXPECT_EQ(entries.size(), BookmarkSyncState::MAX_ENTRIES);
}

TEST(BookmarkSyncState, AnotherAccountStartsAfreshWithoutDeletions) {
  Entries entries{entry(A, State::Synced, 1, 0.1f), entry(B, State::Deleted), entry(C, State::Incoming)};
  BookmarkSyncState::scopeChanged(entries);
  ASSERT_EQ(entries.size(), 1u);
  EXPECT_STREQ(entries[0].id, A);
  EXPECT_EQ(entries[0].state, State::New);
}

TEST(BookmarkSyncState, IdsAreChecked) {
  EXPECT_TRUE(BookmarkSyncState::validId(C));
  EXPECT_FALSE(BookmarkSyncState::validId("ko-3456789abcdef"));
  EXPECT_FALSE(BookmarkSyncState::validId("0123"));
  EXPECT_FALSE(BookmarkSyncState::validId(nullptr));
}
