#pragma once

// A queue of 16-bit samples between one producer and one consumer task (PlusAudio's microphone and speaker queues).
// The storage is the caller's (PSRAM on the reader). The counters only grow, so neither side takes a lock.

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

class PcmQueue {
 public:
  void attach(int16_t* storage, const size_t samples) {
    buf_ = storage;
    size_ = storage ? samples : 0;
    head_.store(0);
    tail_.store(0);
    dropped_.store(0);
  }
  size_t used() const { return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire); }
  size_t room() const { return size_ - used(); }

  // Producer: queues what fits, returns how many.
  size_t push(const int16_t* src, size_t n) {
    if (size_ == 0) return 0;
    const size_t h = head_.load(std::memory_order_relaxed);
    n = std::min(n, size_ - (h - tail_.load(std::memory_order_acquire)));
    const size_t at = h % size_, first = std::min(n, size_ - at);
    memcpy(buf_ + at, src, first * sizeof(int16_t));
    memcpy(buf_, src + first, (n - first) * sizeof(int16_t));
    head_.store(h + n, std::memory_order_release);
    return n;
  }
  // Producer that cannot wait (the microphone): what does not fit is lost and counted.
  void pushOrDrop(const int16_t* src, const size_t n) {
    const size_t pushed = push(src, n);
    if (pushed < n) dropped_.fetch_add(n - pushed, std::memory_order_relaxed);
  }
  size_t dropped() const { return dropped_.load(std::memory_order_relaxed); }
  void clearDropped() { dropped_.store(0, std::memory_order_relaxed); }

  // Consumer: takes up to n, returns how many.
  size_t pop(int16_t* dst, size_t n) {
    if (size_ == 0) return 0;
    const size_t t = tail_.load(std::memory_order_relaxed);
    n = std::min(n, head_.load(std::memory_order_acquire) - t);
    const size_t at = t % size_, first = std::min(n, size_ - at);
    memcpy(dst, buf_ + at, first * sizeof(int16_t));
    memcpy(dst + first, buf_, (n - first) * sizeof(int16_t));
    tail_.store(t + n, std::memory_order_release);
    return n;
  }
  // Consumer: forgets everything queued.
  void drop() { tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release); }

 protected:
  int16_t* buf_ = nullptr;
  size_t size_ = 0;

 private:
  std::atomic<size_t> head_{0}, tail_{0}, dropped_{0};
};
