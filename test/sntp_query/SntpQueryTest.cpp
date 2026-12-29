#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "SntpQuery.h"

namespace {

constexpr uint32_t NTP_2027 = 1798761600UL + sntpquery::UNIX_EPOCH_IN_NTP;  // 2027-01-01 00:00 UTC

// Servers that answer after a delay (or never) on a clock that only moves while waiting.
class FakeNet {
 public:
  static constexpr uint32_t NEVER = UINT32_MAX;
  std::vector<uint32_t> answersAfterMs;
  bool networkUp = true;
  std::vector<int> asked;
  uint32_t clock = UINT32_MAX - 500;  // millis() wraps during the query

  uint32_t now() const { return clock; }
  uint64_t token() { return 0x1122334400000000ULL + ++tokens_; }
  void pause(const uint32_t ms) { clock += ms; }
  bool send(const size_t server, const uint8_t* packet, const size_t length) {
    if (!networkUp) return false;
    EXPECT_EQ(length, sntpquery::PACKET_BYTES);
    asked.push_back(static_cast<int>(server));
    if (answersAfterMs[server] != NEVER) flying_.push_back({clock + answersAfterMs[server], reply(packet)});
    return true;
  }
  size_t receive(uint8_t* buffer, const size_t capacity, const uint32_t waitMs) {
    size_t first = flying_.size();
    for (size_t i = 0; i < flying_.size(); ++i) {
      if (flying_[i].at - clock > waitMs) continue;
      if (first == flying_.size() || flying_[i].at - clock < flying_[first].at - clock) first = i;
    }
    if (first == flying_.size()) {
      clock += waitMs;
      return 0;
    }
    clock = flying_[first].at;
    const auto data = flying_[first].data;
    flying_.erase(flying_.begin() + static_cast<long>(first));
    EXPECT_GE(capacity, data.size());
    std::memcpy(buffer, data.data(), data.size());
    return data.size();
  }
  static std::vector<uint8_t> reply(const uint8_t* request) {
    std::vector<uint8_t> data(sntpquery::PACKET_BYTES, 0);
    data[0] = 4 << 3 | 4;
    data[1] = 1;
    std::memcpy(data.data() + 24, request + 40, 8);
    sntpquery::putBe32(data.data() + 40, NTP_2027);
    sntpquery::putBe32(data.data() + 44, 0x80000000UL);
    return data;
  }

 private:
  struct Flying {
    uint32_t at;
    std::vector<uint8_t> data;
  };
  std::vector<Flying> flying_;
  uint32_t tokens_ = 0;
};

}  // namespace

TEST(SntpQuery, FirstServerAnswers) {
  FakeNet net;
  net.answersAfterMs = {60, 60, 60};
  sntpquery::Time time;
  EXPECT_EQ(sntpquery::ask<3>(net, 10000, time), 0);
  EXPECT_EQ(net.asked, (std::vector<int>{0}));
  EXPECT_EQ(time.seconds, 1798761600LL);
  EXPECT_EQ(time.micros, 500000U);
}

// The fault this file is for: the first server silent, the others never asked within 10 s.
TEST(SntpQuery, SilentServersDoNotKeepTheOthersFromBeingAsked) {
  FakeNet net;
  net.answersAfterMs = {FakeNet::NEVER, FakeNet::NEVER, 60};
  const uint32_t startedAt = net.now();
  sntpquery::Time time;
  EXPECT_EQ(sntpquery::ask<3>(net, 10000, time), 2);
  EXPECT_EQ(net.now() - startedAt, 2 * sntpquery::WAIT_MS + 60);
}

TEST(SntpQuery, LateAnswerOfAnEarlierServerCounts) {
  FakeNet net;
  net.answersAfterMs = {3000, FakeNet::NEVER, FakeNet::NEVER};
  sntpquery::Time time;
  EXPECT_EQ(sntpquery::ask<3>(net, 10000, time), 0);
  EXPECT_EQ(net.asked, (std::vector<int>{0, 1}));
}

TEST(SntpQuery, GivesUpAtTheTimeout) {
  FakeNet net;
  net.answersAfterMs = {FakeNet::NEVER, FakeNet::NEVER, FakeNet::NEVER};
  const uint32_t startedAt = net.now();
  sntpquery::Time time;
  EXPECT_EQ(sntpquery::ask<3>(net, 10000, time), -1);
  EXPECT_EQ(net.now() - startedAt, 10000U);
  EXPECT_EQ(net.asked, (std::vector<int>{0, 1, 2, 0, 1}));

  FakeNet down;
  down.networkUp = false;
  const uint32_t downAt = down.now();
  EXPECT_EQ(sntpquery::ask<3>(down, 10000, time), -1);
  EXPECT_EQ(down.now() - downAt, 10000U);
}

TEST(SntpQuery, RefusesWhatIsNoAnswerToTheQuestion) {
  uint8_t request[sntpquery::PACKET_BYTES];
  sntpquery::buildRequest(request, 0x0102030405060708ULL);
  EXPECT_EQ(request[0], 0x23);
  const auto good = FakeNet::reply(request);
  sntpquery::Time time;
  ASSERT_TRUE(sntpquery::parseReply(good.data(), good.size(), 0x0102030405060708ULL, time));
  EXPECT_FALSE(sntpquery::parseReply(good.data(), good.size(), 0x0102030405060709ULL, time));
  EXPECT_FALSE(sntpquery::parseReply(good.data(), good.size() - 1, 0x0102030405060708ULL, time));
  const auto refused = [&](const size_t at, const uint8_t value) {
    auto bad = good;
    bad[at] = value;
    return !sntpquery::parseReply(bad.data(), bad.size(), 0x0102030405060708ULL, time);
  };
  EXPECT_TRUE(refused(0, 0xE4));  // clock not synchronized
  EXPECT_TRUE(refused(0, 0x23));  // a client packet
  EXPECT_TRUE(refused(1, 0));     // kiss of death
  EXPECT_TRUE(refused(1, 16));
  auto noTime = good;
  std::fill(noTime.begin() + 40, noTime.end(), uint8_t{0});
  EXPECT_FALSE(sntpquery::parseReply(noTime.data(), noTime.size(), 0x0102030405060708ULL, time));
}

TEST(SntpQuery, GoesOnAfterTheNtpEraEndsIn2036) {
  uint8_t request[sntpquery::PACKET_BYTES];
  sntpquery::buildRequest(request, 1);
  auto reply = FakeNet::reply(request);
  sntpquery::putBe32(reply.data() + 40, 100);
  sntpquery::Time time;
  ASSERT_TRUE(sntpquery::parseReply(reply.data(), reply.size(), 1, time));
  EXPECT_EQ(time.seconds, 4294967296LL + 100 - 2208988800LL);
}
