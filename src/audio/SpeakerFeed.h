#pragma once

// Writing to plusaudio from a task when the output may close under it (the chip switches between the speaker and the
// Bluetooth headphones, or loses them): the write returns at once then, and what was queued is gone unheard.
// Nothing of the hardware here (host test: test/speaker_feed).

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace speaker {

// Writes `count` samples, waiting for room. Ends early, with how many went in, when `going` says so or the output closed.
template <typename Write, typename IsOpen, typename Going>
size_t writeAll(const int16_t* pcm, const size_t count, Write&& write, IsOpen&& isOpen, Going&& going) {
  size_t done = 0;
  while (done < count && going()) {
    const size_t n = write(pcm + done, count - done);
    if (n == 0 && !isOpen()) break;
    done += n;
  }
  return done;
}

// An open output whose clock stopped (headphones out of range before the chip says so): it still has samples to play and
// takes none. A player closes it then, which is to it as an output that was lost.
class StallWatch {
 public:
  static constexpr uint32_t STALL_MS = 2000;
  // On every pass, with what the speaker has to play.
  bool stalled(const size_t pending, const uint32_t nowMs) {
    if (pending == 0 || pending != pending_) {
      pending_ = pending;
      sinceMs_ = nowMs;
      return false;
    }
    return nowMs - sinceMs_ >= STALL_MS;
  }

 private:
  size_t pending_ = 0;
  uint32_t sinceMs_ = 0;
};

// Samples on their way to the speaker, kept until they were heard: lost() makes those that were not wait again.
// For sound that cannot be read a second time from a file.
class Feed {
 public:
  // `buffer` holds `capacity` samples (null: no room at all).
  void begin(int16_t* buffer, const size_t capacity) {
    buffer_ = buffer;
    capacity_ = buffer ? capacity : 0;
    clear();
  }
  void clear() { head_ = size_ = queued_ = 0; }
  size_t room() const { return capacity_ - size_; }
  size_t push(const int16_t* pcm, size_t count) {
    count = std::min(count, room());
    for (size_t done = 0; done < count;) {
      const size_t at = (head_ + size_) % capacity_;
      const size_t run = std::min(count - done, capacity_ - at);
      memcpy(buffer_ + at, pcm + done, run * sizeof(int16_t));
      size_ += run;
      done += run;
    }
    return count;
  }
  // What the speaker has not got yet, and its next part in one piece.
  size_t waiting() const { return size_ - queued_; }
  size_t next(const int16_t*& pcm) const {
    if (waiting() == 0) return 0;
    const size_t at = (head_ + queued_) % capacity_;
    pcm = buffer_ + at;
    return std::min(waiting(), capacity_ - at);
  }
  void sent(const size_t count) { queued_ += std::min(count, waiting()); }
  // The speaker still has `pending` samples to play; the ones before them are done with.
  void heard(const size_t pending) {
    if (pending >= queued_) return;
    const size_t gone = queued_ - pending;
    head_ = (head_ + gone) % capacity_;
    size_ -= gone;
    queued_ = pending;
  }
  // The output closed. How many samples wait again.
  size_t lost() {
    const size_t again = queued_;
    queued_ = 0;
    return again;
  }

 private:
  int16_t* buffer_ = nullptr;
  size_t capacity_ = 0;
  size_t head_ = 0;
  size_t size_ = 0;
  size_t queued_ = 0;  // of size_, from head_ on
};

}  // namespace speaker
