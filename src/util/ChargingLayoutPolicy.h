#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// The decisions of ChargingLayout, without hardware (host test: test/charging_layout).
namespace charging_layout {

// The cable is gone once several reads in a row say so: the X3 and the X4 Pro on a wall charger know it only by the
// current into the battery, which a busy moment can hide.
class CableWatch {
 public:
  static constexpr uint8_t MISSES = 5;
  // One read; true once the cable counts as gone.
  bool gone(const bool connected) {
    misses_ = connected ? 0 : static_cast<uint8_t>(misses_ < MISSES ? misses_ + 1 : MISSES);
    return misses_ >= MISSES;
  }

 private:
  uint8_t misses_ = 0;
};

// The press of Power that wakes the reader, as it would from deep sleep: any press where a short one wakes, else a
// held one. The press that sent it to sleep, still down at the start, does not count.
class PowerWatch {
 public:
  PowerWatch(const bool shortWakes, const uint32_t holdMs) : shortWakes_(shortWakes), holdMs_(holdMs) {}
  bool wake(const bool pressed, const uint32_t nowMs) {
    if (!pressed) {
      armed_ = true;
      down_ = false;
      return false;
    }
    if (!armed_) return false;
    if (!down_) {
      down_ = true;
      downAtMs_ = nowMs;
    }
    return shortWakes_ || nowMs - downAtMs_ >= holdMs_;
  }

 private:
  bool shortWakes_;
  uint32_t holdMs_;
  bool armed_ = false;
  bool down_ = false;
  uint32_t downAtMs_ = 0;
};

// The book being read, then the recent ones, newest first, each once. `wanted` says whether a book is to be laid out.
template <typename Recent, typename Wanted>
std::vector<std::string> booksInOrder(const std::string& open, const Recent& recent, Wanted&& wanted) {
  std::vector<std::string> books;
  books.reserve(recent.size() + 1);
  const auto add = [&](const std::string& path) {
    if (path.empty()) return;
    for (const auto& book : books) {
      if (book == path) return;
    }
    if (wanted(path)) books.push_back(path);
  };
  add(open);
  for (const auto& book : recent) add(book.path);
  return books;
}

}  // namespace charging_layout
