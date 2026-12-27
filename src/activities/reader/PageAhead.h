#pragma once

#include <Logging.h>
#include <Memory.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

// The text of the page after the one on screen, drawn while the reader reads (PLAN 214): the next forward turn copies
// it instead of drawing it. Only what the page and its layout decide is in it; the status bar, highlights, bookmarks
// and messages are drawn at the turn as always. Readers with PSRAM only.
#ifndef CROSSINK_PAGE_AHEAD
#if (defined(ARDUINO_ARCH_ESP32) && !defined(BOARD_HAS_PSRAM)) || \
    (defined(SIMULATOR) && !defined(SIMULATOR_DEVICE_X4_PRO) && !defined(SIMULATOR_DEVICE_METALIO_PLUS))
#define CROSSINK_PAGE_AHEAD 0
#else
#define CROSSINK_PAGE_AHEAD 1
#endif
#endif

// A checking build (-DCROSSINK_PAGE_AHEAD_CHECK=1) draws every page served from here the old way too, compares the
// planes byte for byte, and logs ("AHEAD" on serial) what differs, each step's time and the loop task's stack. Its
// turns are slower: for a trial session, never for a release. Simulators always check.
#ifndef CROSSINK_PAGE_AHEAD_CHECK
#ifdef SIMULATOR
#define CROSSINK_PAGE_AHEAD_CHECK 1
#else
#define CROSSINK_PAGE_AHEAD_CHECK 0
#endif
#endif

class PageAhead {
 public:
  // Everything the drawn text depends on. A turn that finds any of it changed draws its page itself.
  struct Key {
    const void* section = nullptr;
    int spine = -1;
    int page = -1;
    uint32_t layout = 0;  // Section::layoutSignature(): font, sizes, spacing, viewport, reading modes
    int font = 0;
    int left = 0;
    int top = 0;
    uint8_t orientation = 0;
    uint8_t textDarkness = 0;
    uint8_t background = 0;
    bool inverted = false;
    bool foregroundBlack = true;
    bool operator==(const Key&) const = default;
  };

  enum class Step : uint8_t { Prepare, Glyphs, Text, Gray, Settled };

  uint8_t* bw() const { return bw_.get(); }
  uint8_t* lsb() const { return gray_ ? lsb_.get() : nullptr; }
  uint8_t* msb() const { return gray_ ? msb_.get() : nullptr; }
  size_t planeBytes() const { return planeBytes_; }

  // What is left to do for the page of `key`, `gray` telling whether its turn will show gray. Settled once it is drawn
  // or was refused, so an idle reader has nothing to do until the next page or a change.
  Step nextStep(const Key& key, const bool gray) const {
    return key_ == key && wantsGray_ == gray ? step_ : Step::Prepare;
  }

  // Takes on the page of `key`: room for its planes. Without it the page is settled, undrawn. `hasText`: a page
  // without text has no gray planes even where the turn would show them.
  bool prepare(const Key& key, const bool gray, const bool hasText, const size_t planeBytes) {
    refuse(key, gray);
    if (planeBytes != planeBytes_) release();
    const bool planes = gray && hasText;
    const size_t missing = (bw_ ? 0 : 1) + (planes && !lsb_ ? 1 : 0) + (planes && !msb_ ? 1 : 0);
    if (missing && !roomFor(missing * planeBytes)) return false;
    if (!bw_) bw_ = allocate(planeBytes);
    if (planes && !lsb_) lsb_ = allocate(planeBytes);
    if (planes && !msb_) msb_ = allocate(planeBytes);
    if (!bw_ || (planes && (!lsb_ || !msb_))) {
      release();
      return false;
    }
    planeBytes_ = planeBytes;
    gray_ = planes;
    step_ = Step::Glyphs;
    return true;
  }
  void refuse(const Key& key, const bool gray) {
    key_ = key;
    wantsGray_ = gray;
    gray_ = false;
    ready_ = false;
    step_ = Step::Settled;
  }

  // The current step is done.
  void advance() {
    step_ = step_ == Step::Glyphs          ? Step::Text
            : step_ == Step::Text && gray_ ? Step::Gray
                                           : Step::Settled;
    ready_ = step_ == Step::Settled;
  }

  void drop() {
    key_ = {};
    ready_ = false;
    step_ = Step::Prepare;
  }
  // The page last asked for, drawn or not.
  bool isFor(const void* section, const int page) const { return key_.section == section && key_.page == page; }
  bool holds(const Key& key, const bool gray) const { return ready_ && key_ == key && (!gray || gray_); }

#if CROSSINK_PAGE_AHEAD_CHECK
  // The smoke test and whoever reads a unit's log look for these lines.
  void expectSame(const char* plane, const uint8_t* drawn, const uint8_t* ahead) const {
    size_t different = 0;
    size_t first = 0;
    for (size_t i = 0; i < planeBytes_; ++i) {
      if (drawn[i] != ahead[i] && different++ == 0) first = i;
    }
    ++(different == 0 ? samePlanes : differentPlanes);
    if (different == 0) {
      LOG_DBG("AHEAD", "Page %d drawn ahead: %s plane same", key_.page, plane);
    } else {
      LOG_ERR("AHEAD", "Page %d drawn ahead: %s plane DIFFERS in %u bytes, first at %u", key_.page, plane,
              static_cast<unsigned>(different), static_cast<unsigned>(first));
    }
  }
  inline static unsigned planesDrawn = 0;
  inline static unsigned turnsServed = 0;
  inline static unsigned samePlanes = 0;
  inline static unsigned differentPlanes = 0;
#endif
#ifdef SIMULATOR
  // A key that arrives at the n-th check for one (-1: none), and how often drawing asked again after it.
  inline static int keyAfterChecks = -1;
  inline static unsigned checksAfterKey = 0;
  static bool simulatedKey() {
    if (keyAfterChecks < 0) return false;
    if (keyAfterChecks > 0) {
      --keyAfterChecks;
      return false;
    }
    ++checksAfterKey;
    return true;
  }
#endif

  static HeapByteBuffer allocate(const size_t bytes) {
#ifdef SIMULATOR
    return makeDefaultByteBufferNoThrow(bytes);
#else
    return makePsramByteBufferNoThrow(bytes);
#endif
  }

 private:
  HeapByteBuffer bw_;
  HeapByteBuffer lsb_;
  HeapByteBuffer msb_;
  size_t planeBytes_ = 0;
  bool gray_ = false;       // the gray planes belong to this page
  bool wantsGray_ = false;  // what the page was taken on for
  bool ready_ = false;
  Step step_ = Step::Prepare;
  Key key_;

  void release() {
    bw_.reset();
    lsb_.reset();
    msb_.reset();
    planeBytes_ = 0;
  }

  static bool roomFor([[maybe_unused]] const size_t bytes) {
#ifdef SIMULATOR
    return true;
#else
    // Books, fonts and covers come first: this is only speed.
    constexpr size_t RESERVE = 1024 * 1024;
    return psramHeapAvailable() && byteHeapSnapshot(MemoryPool::Psram).free >= bytes + RESERVE;
#endif
  }
};
