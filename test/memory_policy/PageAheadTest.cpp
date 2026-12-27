#include <Memory.h>
#include <gtest/gtest.h>

#include <vector>

#include "PageAhead.h"

namespace {
constexpr size_t PLANE = 48000;
using Step = PageAhead::Step;

struct PageAheadTest : testing::Test {
  void SetUp() override { fakeheap::reset(true); }
  void TearDown() override { EXPECT_TRUE(fakeheap::live.empty()); }
  PageAhead::Key key(const int page = 5) const {
    PageAhead::Key k;
    k.section = this;
    k.spine = 1;
    k.page = page;
    k.layout = 7;
    k.font = 3;
    return k;
  }
};

TEST_F(PageAheadTest, StepsEndAndAPageIsServedOnlyWhenWhole) {
  PageAhead ahead;
  EXPECT_EQ(ahead.nextStep(key(), true), Step::Prepare);
  ASSERT_TRUE(ahead.prepare(key(), true, true, PLANE));
  for (const auto step : {Step::Glyphs, Step::Text, Step::Gray}) {
    EXPECT_EQ(ahead.nextStep(key(), true), step);
    EXPECT_FALSE(ahead.holds(key(), false));
    ahead.advance();
  }
  EXPECT_EQ(ahead.nextStep(key(), true), Step::Settled);
  EXPECT_TRUE(ahead.holds(key(), true));
  EXPECT_TRUE(ahead.holds(key(), false));  // a cleanup turn uses the text
  EXPECT_FALSE(ahead.holds(key(6), false));
  EXPECT_TRUE(ahead.isFor(this, 5));
  EXPECT_FALSE(ahead.isFor(this, 6));
  EXPECT_FALSE(ahead.isFor(&ahead, 5));
  ahead.drop();
  EXPECT_FALSE(ahead.isFor(this, 5));
  EXPECT_FALSE(ahead.holds(key(), false));
  EXPECT_EQ(ahead.nextStep(key(), true), Step::Prepare);
}

TEST_F(PageAheadTest, NothingIsLeftToDoAfterARefusalOrAPageWithoutText) {
  PageAhead ahead;
  ahead.refuse(key(), true);
  EXPECT_EQ(ahead.nextStep(key(), true), Step::Settled);
  EXPECT_FALSE(ahead.holds(key(), false));

  // Gray wanted, no text: one plane, and settled for the same question.
  ASSERT_TRUE(ahead.prepare(key(6), true, false, PLANE));
  ahead.advance();
  ahead.advance();
  EXPECT_EQ(ahead.nextStep(key(6), true), Step::Settled);
  EXPECT_TRUE(ahead.holds(key(6), false));
  EXPECT_FALSE(ahead.holds(key(6), true));
}

TEST_F(PageAheadTest, EveryPartOfTheKeyCounts) {
  PageAhead ahead;
  ASSERT_TRUE(ahead.prepare(key(), false, true, PLANE));
  ahead.advance();
  ahead.advance();
  ASSERT_TRUE(ahead.holds(key(), false));
  const auto refused = [&](auto&& change) {
    auto other = key();
    change(other);
    return !ahead.holds(other, false) && ahead.nextStep(other, false) == Step::Prepare;
  };
  EXPECT_TRUE(refused([](auto& k) { k.section = &k; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.spine; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.page; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.layout; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.font; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.left; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.top; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.orientation; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.textDarkness; }));
  EXPECT_TRUE(refused([](auto& k) { ++k.background; }));
  EXPECT_TRUE(refused([](auto& k) { k.inverted = true; }));
  EXPECT_TRUE(refused([](auto& k) { k.foregroundBlack = false; }));
}

TEST_F(PageAheadTest, PsramIsReusedKeptFreeForBooksAndNeverReplacedByInternalRam) {
  PageAhead ahead;
  ASSERT_TRUE(ahead.prepare(key(), true, true, PLANE));
  const auto attempts = fakeheap::external.attempts;
  EXPECT_EQ(attempts, 3);
  ASSERT_TRUE(ahead.prepare(key(6), true, true, PLANE));
  EXPECT_EQ(fakeheap::external.attempts, attempts);
  EXPECT_EQ(fakeheap::internal.attempts, 0);

  PageAhead second;
  fakeheap::external.free = 1024 * 1024 + PLANE;  // one plane above the reserve, three wanted
  EXPECT_FALSE(second.prepare(key(), true, true, PLANE));
  EXPECT_EQ(second.nextStep(key(), true), Step::Settled);
  EXPECT_EQ(fakeheap::external.attempts, attempts);
  EXPECT_EQ(fakeheap::internal.attempts, 0);
}

TEST_F(PageAheadTest, TheCheckingBuildCountsAPlaneThatDiffersInOneBit) {
  PageAhead ahead;
  ASSERT_TRUE(ahead.prepare(key(), false, true, PLANE));
  memset(ahead.bw(), 0xFF, PLANE);
  std::vector<uint8_t> drawn(PLANE, 0xFF);
  const auto same = PageAhead::samePlanes;
  const auto different = PageAhead::differentPlanes;
  ahead.expectSame("bw", drawn.data(), ahead.bw());
  EXPECT_EQ(PageAhead::samePlanes, same + 1);
  drawn.back() ^= 1;
  ahead.expectSame("bw", drawn.data(), ahead.bw());
  EXPECT_EQ(PageAhead::samePlanes, same + 1);
  EXPECT_EQ(PageAhead::differentPlanes, different + 1);
}
}  // namespace
