#include <SpeakerFeed.h>
#include <gtest/gtest.h>

#include <deque>
#include <numeric>
#include <vector>

namespace {
using speaker::Feed;

// plusaudio as the players see it: a short queue, and closed it takes nothing and returns at once.
struct FakeSpeaker {
  bool open = true;
  size_t capacity = 8;
  std::deque<int16_t> queue;
  std::vector<int16_t> heard;
  int calls = 0;

  size_t write(const int16_t* pcm, const size_t count) {
    ++calls;
    if (!open) return 0;
    const size_t n = std::min(count, capacity - queue.size());
    queue.insert(queue.end(), pcm, pcm + n);
    return n;
  }
  void play(size_t count) {
    for (; count > 0 && !queue.empty(); --count) {
      heard.push_back(queue.front());
      queue.pop_front();
    }
  }
  void close() {
    open = false;
    queue.clear();
  }
};

std::vector<int16_t> numbers(const size_t count) {
  std::vector<int16_t> pcm(count);
  std::iota(pcm.begin(), pcm.end(), int16_t{1});
  return pcm;
}

TEST(SpeakerWriteAll, EndsWhenTheOutputCloses) {
  FakeSpeaker out;
  const auto pcm = numbers(20);
  const auto write = [&](const int16_t* p, const size_t n) { return out.write(p, n); };
  const auto isOpen = [&] { return out.open; };
  out.close();
  EXPECT_EQ(speaker::writeAll(pcm.data(), pcm.size(), write, isOpen, [] { return true; }), 0u);
  EXPECT_EQ(out.calls, 1);  // it did not go round and round

  out.open = true;
  int rounds = 0;
  EXPECT_EQ(speaker::writeAll(pcm.data(), pcm.size(), write, isOpen,
                              [&] {
                                if (++rounds == 2) out.close();
                                return true;
                              }),
            8u);
}

TEST(SpeakerWriteAll, WaitsForRoomWhileOpenAndStopsWhenAsked) {
  FakeSpeaker out;
  const auto pcm = numbers(20);
  const auto write = [&](const int16_t* p, const size_t n) {
    const size_t taken = out.write(p, n);
    if (taken == 0) out.play(3);  // a full queue: the next try finds room
    return taken;
  };
  const auto isOpen = [&] { return out.open; };
  EXPECT_EQ(speaker::writeAll(pcm.data(), pcm.size(), write, isOpen, [] { return true; }), 20u);
  out.play(20);
  EXPECT_EQ(out.heard, pcm);
  EXPECT_EQ(speaker::writeAll(pcm.data(), pcm.size(), write, isOpen, [] { return false; }), 0u);
}

// One pass of a player's loop.
void step(Feed& feed, FakeSpeaker& out) {
  const size_t pending = out.queue.size();
  if (!out.open) {
    feed.lost();
    return;
  }
  feed.heard(pending);
  const int16_t* pcm = nullptr;
  if (const size_t n = feed.next(pcm)) feed.sent(out.write(pcm, n));
}

TEST(SpeakerFeed, NothingIsLostWhenTheOutputCloses) {
  for (size_t closeAt = 0; closeAt < 40; ++closeAt) {
    int16_t buffer[11];  // no multiple of what goes through: it wraps everywhere
    Feed feed;
    feed.begin(buffer, 11);
    FakeSpeaker out;
    const auto pcm = numbers(60);
    size_t given = 0;
    for (size_t pass = 0; out.heard.size() < pcm.size() && pass < 500; ++pass) {
      given += feed.push(pcm.data() + given, std::min<size_t>(4, pcm.size() - given));
      if (pass == closeAt) out.close();
      step(feed, out);
      if (!out.open && pass > closeAt + 3) out.open = true;
      out.play(pass % 3);
      // As a player does on every pass: what was heard since does not come again.
      if (out.open) feed.heard(out.queue.size());
    }
    EXPECT_EQ(out.heard, pcm) << closeAt;
  }
}

TEST(SpeakerFeed, KeepsWhatTheSpeakerStillHas) {
  int16_t buffer[8];
  Feed feed;
  feed.begin(buffer, 8);
  const auto pcm = numbers(10);
  EXPECT_EQ(feed.push(pcm.data(), 10), 8u);
  EXPECT_EQ(feed.room(), 0u);
  feed.sent(5);
  EXPECT_EQ(feed.waiting(), 3u);
  feed.heard(2);
  EXPECT_EQ(feed.room(), 3u);
  feed.heard(4);  // never more than it was given
  EXPECT_EQ(feed.lost(), 2u);
  EXPECT_EQ(feed.waiting(), 5u);
  const int16_t* next = nullptr;
  EXPECT_EQ(feed.next(next), 5u);
  EXPECT_EQ(next[0], 4);
  feed.clear();
  EXPECT_EQ(feed.next(next), 0u);
}

TEST(SpeakerStallWatch, OnlyAnOutputThatPlaysNothing) {
  speaker::StallWatch watch;
  uint32_t now = 0xFFFFFF00u;  // millis() may wrap meanwhile
  const auto pass = [&](const size_t pending, const uint32_t ms) { return watch.stalled(pending, now += ms); };
  for (int i = 0; i < 500; ++i) EXPECT_FALSE(pass(0, 20));  // nothing to play
  for (size_t i = 0; i < 500; ++i) EXPECT_FALSE(pass(1000 + i % 2, 20));
  EXPECT_FALSE(pass(1000, 20));
  EXPECT_FALSE(pass(1000, 1900));  // a dropped link that may come back: shorter than this
  EXPECT_TRUE(pass(1000, 100));
  EXPECT_FALSE(pass(0, 20));  // closed
  EXPECT_FALSE(pass(1000, 5000));
}

TEST(SpeakerFeed, WithoutABufferItTakesNothing) {
  Feed feed;
  feed.begin(nullptr, 8);
  const int16_t sample = 1;
  EXPECT_EQ(feed.push(&sample, 1), 0u);
  EXPECT_EQ(feed.lost(), 0u);
}

}  // namespace
