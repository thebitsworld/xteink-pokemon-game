#pragma once
// Ring buffer of raw FT6336U touch-chip frames (question 207): the 16 latest frames that carried a finger or something
// abnormal, plus the age of the latest key frame and the latest panel frame. Answers "when the keys go dead, does the
// chip still report frames in the key area?". 16 x 12 bytes + 20 bytes, no allocation.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace freeink::metalio_plus {

enum class TouchFrameKind : uint8_t { Panel = 0, Key = 1, Garbage = 2, Error = 3 };

struct TouchFrameRing {
  static constexpr uint8_t N = 16;
  struct Entry {
    uint32_t ms;
    uint16_t x, y;
    uint8_t mode, td, kind, irq;
  };
  Entry m[N] = {};
  uint8_t head = 0, count = 0;
  uint32_t keyAtMs = 0, panelAtMs = 0;
  bool hasKey = false, hasPanel = false;
  std::atomic<uint32_t> ver{0};  // odd while a write is in progress

  // d = the 7 bytes read from register 0x00 (any value when kind is Error). An ordinary idle frame does not enter the ring.
  void record(uint32_t ms, TouchFrameKind kind, const uint8_t d[7], uint8_t irq) {
    const bool finger = kind != TouchFrameKind::Error && (d[2] & 0x0F) != 0;
    const uint16_t x = static_cast<uint16_t>(((d[3] & 0x0F) << 8) | d[4]), y = static_cast<uint16_t>(((d[5] & 0x0F) << 8) | d[6]);
    ver.fetch_add(1);
    if (kind == TouchFrameKind::Key) { keyAtMs = ms; hasKey = true; }                   // TOUCH_RING_3
    if (kind == TouchFrameKind::Panel && finger) { panelAtMs = ms; hasPanel = true; }  // TOUCH_RING_4
    if (finger || kind == TouchFrameKind::Garbage || kind == TouchFrameKind::Error || (d[0] & 0x70)) {  // TOUCH_RING_1
      m[head] = {ms, x, y, d[0], d[2], static_cast<uint8_t>(kind), irq};
      head = static_cast<uint8_t>((head + 1) % N);                                       // TOUCH_RING_2
      if (count < N) ++count;
    }
    ver.fetch_add(1);
  }

  // "key=<age in ms of the last key frame, -1 if none> panel=<age in ms of the last panel frame> | ms/mode/td/x/y/kind/irq ..."
  // newest last. Cut at n-1.
  size_t dump(char* out, size_t n, uint32_t now) const {
    if (!n) return 0;
    TouchFrameRing c;
    for (int t = 0; t < 4; ++t) {  // copy consistently with the writer, retry when the copy lands mid-write
      const uint32_t v = ver.load();
      if (v & 1) continue;
      for (uint8_t i = 0; i < N; ++i) c.m[i] = m[i];
      c.head = head; c.count = count; c.keyAtMs = keyAtMs; c.panelAtMs = panelAtMs; c.hasKey = hasKey; c.hasPanel = hasPanel;
      if (v == ver.load()) break;
    }
    size_t at = 0;
    auto append = [&](const char* f, auto... a) {
      if (at + 1 >= n) return;
      const int w = std::snprintf(out + at, n - at, f, a...);
      if (w > 0) at += static_cast<size_t>(w) < n - at ? static_cast<size_t>(w) : n - at - 1;  // TOUCH_RING_6
    };
    append("key=%ld panel=%ld |", c.hasKey ? static_cast<long>(now - c.keyAtMs) : -1L, c.hasPanel ? static_cast<long>(now - c.panelAtMs) : -1L);  // TOUCH_RING_5
    for (uint8_t i = 0; i < c.count; ++i) {
      const Entry& e = c.m[(c.head + N - c.count + i) % N];
      append(" %lu/%02X/%u/%u/%u/%u/%u", static_cast<unsigned long>(e.ms), static_cast<unsigned>(e.mode), static_cast<unsigned>(e.td & 0x0F),
             static_cast<unsigned>(e.x), static_cast<unsigned>(e.y), static_cast<unsigned>(e.kind), static_cast<unsigned>(e.irq));
    }
    return at;
  }
};

}  // namespace freeink::metalio_plus
