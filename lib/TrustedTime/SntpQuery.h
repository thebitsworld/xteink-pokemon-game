#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

// xteink-pokemon: one time query over several NTP servers (RFC 5905 client packets). lwIP's own client asks one server,
// waits 15 s for it (SNTP_RECV_TIMEOUT) and only then turns to the next, after a random start delay of up to 5 s: within
// the 10 s a sync may take the other servers were never asked. Here each server gets WAIT_MS before the next one is
// asked too, and a late answer of an earlier one still counts. No network code: the caller brings it (host tests).
namespace sntpquery {

constexpr size_t PACKET_BYTES = 48;
constexpr uint32_t WAIT_MS = 2000;
constexpr uint32_t UNIX_EPOCH_IN_NTP = 2208988800UL;

inline void putBe32(uint8_t* at, const uint32_t value) {
  at[0] = static_cast<uint8_t>(value >> 24);
  at[1] = static_cast<uint8_t>(value >> 16);
  at[2] = static_cast<uint8_t>(value >> 8);
  at[3] = static_cast<uint8_t>(value);
}

inline uint32_t getBe32(const uint8_t* at) {
  return static_cast<uint32_t>(at[0]) << 24 | static_cast<uint32_t>(at[1]) << 16 | static_cast<uint32_t>(at[2]) << 8 |
         at[3];
}

// The token goes where a client writes its send time; the server returns it, which ties an answer to our question.
inline void buildRequest(uint8_t (&packet)[PACKET_BYTES], const uint64_t token) {
  std::fill(packet, packet + PACKET_BYTES, uint8_t{0});
  packet[0] = 4 << 3 | 3;  // version 4, client
  putBe32(packet + 40, static_cast<uint32_t>(token >> 32));
  putBe32(packet + 44, static_cast<uint32_t>(token));
}

struct Time {
  int64_t seconds = 0;  // since 1970, UTC
  uint32_t micros = 0;
};

// False for anything but a synchronized server's answer to the question with this token.
inline bool parseReply(const uint8_t* packet, const size_t length, const uint64_t token, Time& out) {
  if (length < PACKET_BYTES) return false;
  const uint8_t leap = packet[0] >> 6;
  const uint8_t mode = packet[0] & 7;
  const uint8_t stratum = packet[1];
  if (leap == 3 || mode != 4 || stratum == 0 || stratum > 15) return false;  // stratum 0: "go away" (kiss of death)
  if (getBe32(packet + 24) != static_cast<uint32_t>(token >> 32) || getBe32(packet + 28) != static_cast<uint32_t>(token))
    return false;
  const uint32_t seconds = getBe32(packet + 40);
  const uint32_t fraction = getBe32(packet + 44);
  if (seconds == 0 && fraction == 0) return false;
  // The seconds wrap in February 2036; no supported time lies in the first half of the present era (before 1968).
  const int64_t era = (seconds & 0x80000000UL) ? 0 : int64_t{1} << 32;
  out.seconds = era + seconds - UNIX_EPOCH_IN_NTP;
  out.micros = static_cast<uint32_t>(static_cast<uint64_t>(fraction) * 1000000ULL >> 32);
  return true;
}

// Net: uint32_t now() in ms; uint64_t token(); bool send(size_t server, const uint8_t* packet, size_t length), false
// when it could not go out; size_t receive(uint8_t* buffer, size_t capacity, uint32_t waitMs), 0 when nothing came;
// void pause(uint32_t ms). Returns the server that answered, or -1.
template <size_t SERVERS, typename Net>
int ask(Net& net, const uint32_t timeoutMs, Time& out) {
  uint64_t tokens[SERVERS];
  bool asked[SERVERS] = {};
  for (auto& token : tokens) token = net.token();

  const uint32_t startedAt = net.now();
  const auto left = [&]() -> uint32_t {
    const uint32_t spent = net.now() - startedAt;
    return spent >= timeoutMs ? 0 : timeoutMs - spent;
  };
  for (size_t turn = 0; left() > 0; ++turn) {
    const size_t server = turn % SERVERS;
    uint8_t packet[PACKET_BYTES];
    buildRequest(packet, tokens[server]);
    if (net.send(server, packet, sizeof(packet))) {
      asked[server] = true;
    } else {
      net.pause(std::min<uint32_t>(left(), 100));  // no spinning while the network is down
    }
    if (std::none_of(asked, asked + SERVERS, [](const bool was) { return was; })) continue;

    const uint32_t waitFrom = net.now();
    for (;;) {
      const uint32_t waited = net.now() - waitFrom;
      const uint32_t wait = waited >= WAIT_MS ? 0 : std::min<uint32_t>(WAIT_MS - waited, left());
      if (wait == 0) break;
      const size_t length = net.receive(packet, sizeof(packet), wait);
      for (size_t i = 0; length > 0 && i < SERVERS; ++i) {
        if (asked[i] && parseReply(packet, length, tokens[i], out)) return static_cast<int>(i);
      }
    }
  }
  return -1;
}

}  // namespace sntpquery
