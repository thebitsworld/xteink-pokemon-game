#include <algorithm>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <type_traits>
#include <vector>
// Inspect private state without adding test-only methods to the SDK API.
#define private public
#include "FreeInkDisplay.h"
#include "src/driver/Ssd1677Driver.h"
#include "src/driver/Uc8179Driver.h"
#include "src/driver/Uc8279X4Driver.h"
#include "src/lut/Ssd1677Luts.h"
#include "src/lut/X4ProTextAaLuts.h"
#include "src/lut/X4ProImageLuts.h"
#undef private

using namespace freeink;
using Bytes = std::vector<uint8_t>;

static uint8_t lastRegister(const EpdBus& bus, uint8_t command) {
  for (auto i = bus.writes.rbegin(); i != bus.writes.rend(); ++i)
    if (i->command == command && !i->bytes.empty()) return i->bytes[0];
  assert(false);
  return 0;
}

static const Bytes& lastPlane(const EpdBus& bus, uint8_t command) {
  for (auto i = bus.writes.rbegin(); i != bus.writes.rend(); ++i)
    if (i->command == command) return i->bytes;
  assert(false);
  static const Bytes empty;
  return empty;
}

static Bytes frame(unsigned seed) {
  Bytes b(48000);
  for (size_t i = 0; i < b.size(); ++i) b[i] = uint8_t((i * 37 + i / 100 * 11 + seed) ^ (i >> 8));
  return b;
}

template <class Driver>
static void testStream(bool reverse, unsigned gateOffset) {
  Driver d;
  EpdBus bus;
  const auto a = frame(3), b = frame(89);
  for (bool invert : {false, true}) {
    bus.clear();
    d.streamPlane(bus, 0x13, a.data(), invert);
    assert(bus.writes.size() == 1);
    const auto& w = bus.writes.front();
    assert(w.transactions == 1 && w.bytes.size() == 60000);
    for (unsigned y = 0; y < 600; ++y)
      for (unsigned x = 0; x < 100; ++x) {
        uint8_t expected = 0xff;
        if (y >= gateOffset && y < gateOffset + 480) {
          unsigned row = y - gateOffset;
          if (reverse) row = 479 - row;
          expected = a[row * 100 + x];
          if (invert) expected = uint8_t(~expected);
        }
        assert(w.bytes[y * 100 + x] == expected);
      }
  }
  bus.clear();
  d.streamPlaneXor(bus, 0x13, a.data(), b.data());
  assert(bus.writes.size() == 1 && bus.writes[0].transactions == 1);
  assert(bus.writes[0].bytes.size() == 60000);
  for (unsigned y = 0; y < 600; ++y)
    for (unsigned x = 0; x < 100; ++x) {
      uint8_t expected = 0xff;
      if (y >= gateOffset && y < gateOffset + 480) {
        unsigned row = y - gateOffset;
        if (reverse) row = 479 - row;
        expected = a[row * 100 + x] ^ b[row * 100 + x];
      }
      assert(bus.writes[0].bytes[y * 100 + x] == expected);
    }
  d._grayRefreshedOnce = true;
  d._oldPlaneValid = true;
  d._needFullClear = false;
  bus.clear();
  d.displayGrayscaleBase(bus, a.data(), RefreshMode::Full, false);
  assert(lastRegister(bus, 0xe5) == 0x1e);  // honor Full even after an AA page
  for (const auto& w : bus.writes)
    if (w.command == 0x10 || w.command == 0x13) assert(w.transactions == 1);
}

static void testSsd() {
  const auto b = frame(33);
  for (auto mode : {RefreshMode::Full, RefreshMode::Half, RefreshMode::Fast}) {
    EpdBus bus;
    Ssd1677Driver d;
    d.begin(bus);
    bus.clear();
    d.display(bus, b.data(), nullptr, mode, false);
    assert(lastRegister(bus, 0x22) == (mode == RefreshMode::Full ? 0xf7 : 0xd7));
    bus.clear();
    d.display(bus, b.data(), nullptr, RefreshMode::Fast, false);
    assert(lastRegister(bus, 0x22) == 0xfc);
  }
  // The first-paint-after-boot/wake promotion must survive turnOff. A caller that powers
  // the panel down on every refresh (CrossPoint's sunlight fading fix) otherwise never
  // consumes the one-shot, and its differential FAST cannot clear the sleep screen.
  {
    EpdBus bus;
    Ssd1677Driver d;
    d.begin(bus);
    // The activation value is not the LAST 0x22 write here: 0xfc does not self-power-off,
    // so the driver follows it with the separate 0x22=0x03 power-down sequence.
    const auto activated = [&bus](uint8_t seq) {
      for (const auto& w : bus.writes)
        if (w.command == 0x22 && !w.bytes.empty() && w.bytes[0] == seq) return true;
      return false;
    };
    bus.clear();
    d.display(bus, b.data(), nullptr, RefreshMode::Fast, true);
    assert(activated(0xd7) && !activated(0xfc));
    bus.clear();
    d.display(bus, b.data(), nullptr, RefreshMode::Fast, true);
    assert(activated(0xfc) && !activated(0xd7));
  }
  EpdBus bus;
  Ssd1677Driver d;
  d.begin(bus);
  bus.clear();
  d.displayGray(bus, b.data(), false, nullptr, false);
  assert(lastRegister(bus, 0x22) == 0xcc && d._isScreenOn);
  d.deepSleep(bus);
  assert(lastRegister(bus, 0x22) == 3 && !d._isScreenOn);
  bus.clear();
  d.displayGray(bus, b.data(), true, nullptr, false);
  assert(lastRegister(bus, 0x22) == 0xcf && !d._isScreenOn);
}

template <class Driver>
static void testAsyncFrame() {
  Driver driver;
  FreeInkDisplay display(12, 11, 13, 18, 14, 6);
  display._driver = &driver;
  display.begin();
  const auto submitted = frame(27), redrawn = frame(94);
  std::memcpy(display.getFrameBuffer(), submitted.data(), submitted.size());
  display.displayBufferAsync(FreeInkDisplay::FAST_REFRESH);
  assert(display.isRefreshPending());
  std::memcpy(display.getFrameBuffer(), redrawn.data(), redrawn.size());
  display.completeDisplay();
  // Finish must sync the frame actually submitted, even after the caller draws.
  const auto& old = display._bus.writes.back();
  assert(old.command == 0x10 && old.bytes.size() == 60000);
  for (unsigned y = 0; y < 480; ++y) {
    unsigned dst;
    if constexpr (std::is_same<Driver, Uc8179Driver>::value)
      dst = 479 - y;
    else
      dst = 120 + y;
    assert(std::equal(submitted.begin() + y * 100, submitted.begin() + (y + 1) * 100, old.bytes.begin() + dst * 100));
  }
  assert(!display.isRefreshPending());
  // Shadow-free entry points require the live frame to survive until finish.
  std::memcpy(display.getFrameBuffer(), redrawn.data(), redrawn.size());
  display.triggerDisplay(FreeInkDisplay::FAST_REFRESH, false);
  display.completeDisplay();
  const auto& next = display._bus.writes.back();
  unsigned firstRow = std::is_same<Driver, Uc8179Driver>::value ? 479 : 0;
  unsigned offset = std::is_same<Driver, Uc8179Driver>::value ? 0 : 12000;
  assert(std::equal(redrawn.begin() + firstRow * 100, redrawn.begin() + (firstRow + 1) * 100,
                    next.bytes.begin() + offset));
#ifdef EINK_DISPLAY_SINGLE_BUFFER_MODE
  std::memcpy(display.getFrameBuffer(), submitted.data(), submitted.size());
  display.displayAsyncImpl(FreeInkDisplay::FAST_REFRESH, false, true);
  display.completeDisplay();
  const auto& noShadow = display._bus.writes.back();
  assert(std::equal(submitted.begin() + firstRow * 100, submitted.begin() + (firstRow + 1) * 100,
                    noShadow.bytes.begin() + offset));
#endif
  display.releaseBuffers();
  free(driver._grayBase);
}

#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
// cleanupGrayscaleWithPreviousBuffer() only ever runs at the tail (or abort point) of a
// grayscale plane pass, and those passes use the write framebuffer as plane scratch. So
// frameBufferActive is the only thing that can be the displayed B/W frame: with the secondary
// away the driver must be told there is no baseline, never handed the plane. Handing it over
// rebases the controller's previous-frame RAM from the page's own glyph plane.
static void testGrayCleanupBaseline() {
  const auto page = frame(51), planeScratch = frame(77);

  // Secondary resident: the displayed frame is the baseline, and the write buffer is restored
  // from it so the next B/W draw starts from a real frame rather than plane bytes.
  {
    Uc8279X4Driver driver;
    FreeInkDisplay display(12, 11, 13, 18, 14, 6);
    display._driver = &driver;
    display.begin();
    std::memcpy(display.getFrameBuffer(), page.data(), page.size());
    display.displayBuffer(FreeInkDisplay::FAST_REFRESH);  // swaps: frameBufferActive == page
    std::memcpy(display.getFrameBuffer(), planeScratch.data(), planeScratch.size());
    display._bus.clear();
    display.cleanupGrayscaleWithPreviousBuffer();
    assert(std::count_if(display._bus.writes.begin(), display._bus.writes.end(),
                         [](const auto& w) { return w.command == 0x10; }) == 1);
    assert(driver._oldPlaneValid);
    assert(std::equal(page.begin(), page.end(), display.getFrameBuffer()));
    display.releaseBuffers();
    free(driver._grayBase);
  }

  // Secondary released, then lent: in both cases no copy of the displayed frame exists, so
  // nothing may be streamed into controller RAM and the driver must fall back to a clean sync.
  for (bool lend : {false, true}) {
    Uc8279X4Driver driver;
    FreeInkDisplay display(12, 11, 13, 18, 14, 6);
    display._driver = &driver;
    display.begin();
    std::memcpy(display.getFrameBuffer(), page.data(), page.size());
    display.displayBuffer(FreeInkDisplay::FAST_REFRESH);
    assert(driver._oldPlaneValid);
    if (lend)
      assert(display.borrowSecondaryBuffer(nullptr) != nullptr);
    else
      assert(display.releaseSecondaryBuffer());
    std::memcpy(display.getFrameBuffer(), planeScratch.data(), planeScratch.size());
    display._bus.clear();
    display.cleanupGrayscaleWithPreviousBuffer();
    for (const auto& w : display._bus.writes) assert(w.command != 0x10 && w.command != 0x13);
    assert(driver._needFullClear && !driver._oldPlaneValid);
    if (lend) assert(display.returnSecondaryBuffer());
    display.releaseBuffers();
    free(driver._grayBase);
  }
}
#endif

// A driver with no grayscale implementation must never advertise support.
class BwOnlyDriver : public PanelDriver {
 public:
  uint32_t spiHz() const override { return 10000000; }
  BusyPolarity busyPolarity() const override { return BusyPolarity::ActiveHigh; }
  PanelGeometry geometry() const override { return {800, 480, 100, 48000}; }
  void begin(EpdBus&) override {}
  void deepSleep(EpdBus&) override {}
  void display(EpdBus&, const uint8_t*, const uint8_t*, RefreshMode, bool) override {}
};

class CombinedGrayDriver : public BwOnlyDriver {
 public:
  GrayscaleCapabilities grayscaleCapabilities(GrayscaleMode mode = GrayscaleMode::Overlay) const override {
    if (mode != GrayscaleMode::Overlay) return {};
    return {GrayscaleEncoding::OverlayMasks, GrayscaleBase::Combined, true, false, true};
  }
};

static void testCapabilities() {
  FreeInkDisplay display(1, 2, 3, 4, 5, 6);
  assert(!display.grayscaleCapabilities().supported());
  BwOnlyDriver bw;
  display._driver = &bw;
  assert(!display.grayscaleCapabilities().supported());
  assert(!display.supportsStripGrayscale());

  Ssd1677Driver ssd;
  display._driver = &ssd;
  auto caps = display.grayscaleCapabilities();
  assert(caps.supported() && caps.encoding == GrayscaleEncoding::OverlayMasks);
  assert(caps.stripUploads && caps.asyncBase && !caps.stagingWhileBusy);
  assert(caps.base == GrayscaleBase::Separate);
  assert(display.supportsStripGrayscale() == caps.stripUploads);
  assert(display.supportsAsyncGrayscaleBase() == caps.asyncBase);
  assert(display.grayscaleCapabilities(GrayscaleMode::Absolute).supported());
  assert(!display.grayscaleCapabilities(static_cast<GrayscaleMode>(255)).supported());
  display._inversionDirty = true;
  assert(!display.grayscaleCapabilities().asyncBase);
  assert(display.grayscaleCapabilities().stripUploads);
  assert(!display.supportsAsyncGrayscaleBase());
  display._inversionDirty = false;

  CombinedGrayDriver combined;
  display._driver = &combined;
  assert(display.combinesGrayscaleBase());
  assert(display.supportsBusyGrayscaleStaging());
  assert(!display.supportsAsyncGrayscaleBase());
  display._inverted = true;
  caps = display.grayscaleCapabilities();
  assert(!caps.supported() && !caps.stripUploads && !caps.asyncBase && !caps.stagingWhileBusy);
  assert(!display.combinesGrayscaleBase() && !display.supportsBusyGrayscaleStaging());
  assert(!display.supportsStripGrayscale());
  display._inverted = false;

  Uc8179Driver uc8179;
  Uc8279X4Driver uc8279;
  for (PanelDriver* driver : {static_cast<PanelDriver*>(&uc8179), static_cast<PanelDriver*>(&uc8279)}) {
    display._driver = driver;
    caps = display.grayscaleCapabilities();
    assert(caps.supported() && !caps.stripUploads && !caps.asyncBase && !caps.stagingWhileBusy);
    assert(display.grayscaleCapabilities(GrayscaleMode::Absolute).supported());
    assert(!display.grayscaleCapabilities(GrayscaleMode::Absolute).stripUploads);
  }
  // Queries must neither start a refresh nor write the panel bus.
  assert(display._bus.writes.empty() && !display.isRefreshPending());
}

static void testAbsolutePipeline() {
  Ssd1677Driver driver;
  FreeInkDisplay display(1, 2, 3, 4, 5, 6);
  display._driver = &driver;
  display.begin();
  const auto bw = frame(33), lsb = frame(14), msb = frame(29);
  std::memcpy(display.getFrameBuffer(), bw.data(), bw.size());
  const auto absolute = GrayscaleMode::Absolute;
  assert(display.grayscaleCapabilities(absolute).base == GrayscaleBase::Combined);
  for (bool strips : {false, true}) {
    display._bus.clear();
    assert(display.displayGrayscaleBase(absolute));
    assert(display._bus.writes.empty());
    if (strips) {
      for (unsigned y = 0; y < 480; y += 80) {
        display.writeGrayscalePlaneStrip(FreeInkDisplay::GRAY_PLANE_LSB, lsb.data() + y * 100, y, 80);
        display.writeGrayscalePlaneStrip(FreeInkDisplay::GRAY_PLANE_MSB, msb.data() + y * 100, y, 80);
      }
    } else
      display.copyGrayscaleBuffers(lsb.data(), msb.data());
    Bytes plane0, plane1;
    for (const auto& w : display._bus.writes) {
      if (w.command == 0x24) plane0.insert(plane0.end(), w.bytes.begin(), w.bytes.end());
      if (w.command == 0x26) plane1.insert(plane1.end(), w.bytes.begin(), w.bytes.end());
    }
    assert(plane0.size() == lsb.size() && plane1.size() == msb.size());
    for (size_t i = 0; i < lsb.size(); ++i) {
      assert(plane0[i] == uint8_t(~lsb[i]) && plane1[i] == uint8_t(~msb[i]));
    }
    for (const auto& w : display._bus.writes) assert(w.command != 0x20);
    display.displayGrayBuffer(false);
    assert(std::count_if(display._bus.writes.begin(), display._bus.writes.end(),
                         [](const auto& w) { return w.command == 0x20; }) == 1);
    assert(lastRegister(display._bus, 0x22) == 0xCC);
    assert(driver._isScreenOn && driver._needsGrayClear);
    display.cleanupGrayscaleBuffers(bw.data());
    assert(driver._needsGrayClear);
    display._bus.clear();
    display.displayBufferAsync(FreeInkDisplay::FAST_REFRESH);
    assert(lastRegister(display._bus, 0x22) == 0xD7);
    display.waitRefreshComplete();
    assert(!driver._needsGrayClear);
  }
  // Explicit shutdown must use its own activation after the gray refresh wait.
  assert(display.displayGrayscaleBase(absolute));
  display.copyGrayscaleBuffers(lsb.data(), msb.data());
  display._bus.clear();
  display.displayGrayBuffer(true);
  std::vector<uint8_t> activations;
  for (const auto& w : display._bus.writes) {
    if (w.command == 0x22) activations.push_back(w.bytes.at(0));
  }
  assert((activations == std::vector<uint8_t>{0xCC, 0x03}));
  assert(!driver._isScreenOn && driver._needsGrayClear);
  for (unsigned failure = 0; failure < 6; ++failure) {
    assert(display.displayGrayscaleBase(absolute));
    display._bus.clear();
    if (failure == 0) display.copyGrayscaleLsbBuffers(lsb.data());  // missing MSB
    if (failure == 1) display.writeGrayscalePlaneStrip(FreeInkDisplay::GRAY_PLANE_LSB, lsb.data(), 80, 80);
    if (failure == 2) display.writeGrayscalePlaneStrip(FreeInkDisplay::GRAY_PLANE_LSB, lsb.data(), 0, 481);
    if (failure == 3) display.copyGrayscaleLsbBuffers(nullptr);
    if (failure == 4) {
      display.copyGrayscaleBuffers(lsb.data(), msb.data());
      display.copyGrayscaleLsbBuffers(lsb.data());  // duplicate plane
    }
    if (failure == 5) {
      display.copyGrayscaleMsbBuffers(msb.data());
      display.copyGrayscaleLsbBuffers(lsb.data());
    }
    display.displayGrayBuffer();
    for (const auto& w : display._bus.writes) assert(w.command != 0x20);
    display.cleanupGrayscaleBuffers(nullptr);
    display._bus.clear();
    display.displayBuffer(FreeInkDisplay::FAST_REFRESH, true);
    assert(lastRegister(display._bus, 0x22) == 0xD7);
  }
  assert(display.displayGrayscaleBase(absolute));
  display.copyGrayscaleLsbBuffers(lsb.data());
  display.setInverted(true);
  assert(display._grayscaleMode == GrayscaleMode::Overlay);
  assert(!display.displayGrayscaleBase(absolute));
  display.setInverted(false);
  display._bus.clear();
  assert(display.displayGrayscaleBase(absolute));
  assert(display._bus.writes.empty() && display._inversionDirty);
  display.copyGrayscaleBuffers(lsb.data(), msb.data());
  display.displayGrayBuffer();
  assert(!display._inversionDirty);
  assert(display.displayGrayscaleBase(absolute));
  display.deepSleep();
  assert(display._grayscaleMode == GrayscaleMode::Overlay);
  display.releaseBuffers();

  Ssd1677Config unsupported = ssd1677DefaultConfig();
  unsupported.absoluteGrayscale = false;
  Ssd1677Driver other(unsupported);
  FreeInkDisplay noAbsolute(1, 2, 3, 4, 5, 6);
  noAbsolute._driver = &other;
  assert(!noAbsolute.displayGrayscaleBase(absolute));
  assert(noAbsolute._bus.writes.empty());
}

template <class Driver>
static void testUltraChipAbsolute(bool reverse, unsigned gateOffset, bool inverted) {
  for (bool snapshot : {false, true})
    for (bool turnOff : {false, true}) {
      Driver driver;
      FreeInkDisplay display(1, 2, 3, 4, 5, 6);
      display._driver = &driver;
      display.begin();
      if (!snapshot) {
        free(driver._grayBase);
        driver._grayBase = nullptr;
      }
      const auto bw = frame(91), lsb = frame(13), msb = frame(29);
      memcpy(display.getFrameBuffer(), bw.data(), bw.size());
      assert(display.displayGrayscaleBase(GrayscaleMode::Absolute));
      display._bus.clear();
      display.copyGrayscaleBuffers(lsb.data(), msb.data());
      for (unsigned p = 0; p < 2; ++p) {
        const auto& input = p ? msb : lsb;
        const auto command = p ? 0x13 : 0x10;
        const auto it = std::find_if(display._bus.writes.begin(), display._bus.writes.end(),
                                     [command](const auto& w) { return w.command == command; });
        assert(it != display._bus.writes.end() && it->bytes.size() == 60000);
        for (unsigned y = 0; y < 600; ++y)
          for (unsigned x = 0; x < 100; ++x) {
            uint8_t expected = 0xff;
            if (y >= gateOffset && y < gateOffset + 480) {
              unsigned row = y - gateOffset;
              if (reverse) row = 479 - row;
              expected = input[row * 100 + x];
              if (inverted) expected = uint8_t(~expected);
            }
            assert(it->bytes[y * 100 + x] == expected);
          }
      }
      if (snapshot) assert(memcmp(driver._grayBase, bw.data(), bw.size()) == 0);
      display.displayGrayBuffer(turnOff);
      assert(driver._isScreenOn == !turnOff);
      assert(driver._needFullClear && !driver._absoluteInput);
      display.cleanupGrayscaleBuffers(bw.data());
      assert(driver._needFullClear);
      display.displayBuffer(FreeInkDisplay::FAST_REFRESH);
      assert(!driver._needFullClear);
      // Incomplete uploads are canceled without a gray activation and still force a clean.
      assert(display.displayGrayscaleBase(GrayscaleMode::Absolute));
      display.copyGrayscaleLsbBuffers(lsb.data());
      display._bus.clear();
      display.displayGrayBuffer();
      for (const auto& w : display._bus.writes) assert(w.command != 0x12);
      display.cleanupGrayscaleBuffers(bw.data());
      assert(driver._needFullClear && !driver._absoluteInput);
      display.displayGrayscaleBase(FreeInkDisplay::HALF_REFRESH);
      assert(!driver._absoluteInput);
      display.releaseBuffers();
      free(driver._grayBase);
      driver._grayBase = nullptr;
    }
}

static void testUc8179GrayShadeSplit() {
  Uc8179Driver driver;
  freeink::EpdBus bus;
  driver.begin(bus);
  const auto bw = frame(91), lsb = frame(13), msb = frame(29);
  for (auto mode : {GrayscaleMode::Absolute, GrayscaleMode::Overlay}) {
    driver.beginGrayscale(bus, bw.data(), mode, RefreshMode::Half, false);
    driver.copyGrayscaleLsb(bus, lsb.data());
    driver.copyGrayscaleMsb(bus, msb.data());
    bus.clear();
    driver.displayGray(bus, bw.data(), false, nullptr, mode == GrayscaleMode::Absolute);
    const auto light =
        std::find_if(bus.writes.begin(), bus.writes.end(), [](const auto& w) { return w.command == 0x22; });
    const auto dark =
        std::find_if(bus.writes.begin(), bus.writes.end(), [](const auto& w) { return w.command == 0x23; });
    assert(light != bus.writes.end() && dark != bus.writes.end());
    assert(light->bytes.size() == 42 && dark->bytes.size() == 42);
    assert(light->bytes[0] == 0x20 && light->bytes[1] == 2 && light->bytes[2] == 2);
    auto expected = light->bytes;
    expected[2] = 1;
    expected[3] = 2;
    assert(dark->bytes == expected);
    std::vector<size_t> pllWrites;
    size_t refresh = bus.writes.size();
    for (size_t i = 0; i < bus.writes.size(); ++i) {
      if (bus.writes[i].command == 0x30 && bus.writes[i].bytes.size() == 1) pllWrites.push_back(i);
      if (bus.writes[i].command == 0x12) refresh = i;
    }
    if (mode == GrayscaleMode::Absolute) {
      assert(pllWrites.size() == 2);
      assert(bus.writes[pllWrites[0]].bytes[0] == 0x05 && bus.writes[pllWrites[1]].bytes[0] == 0x06);
      assert(pllWrites[0] < refresh && refresh < pllWrites[1]);
    } else {
      assert(pllWrites.empty());
    }
  }
  free(driver._grayBase);
}

template <class Driver>
static void testDirectSleep() {
  Driver driver;
  FreeInkDisplay display(1, 2, 3, 4, 5, 6);
  display._driver = &driver;
  display.begin();
  const auto bw = frame(11), lsb = frame(17), msb = frame(29);
  std::memcpy(display.getFrameBuffer(), bw.data(), bw.size());
  const auto activations = [&]() {
    return std::count_if(display._bus.writes.begin(), display._bus.writes.end(),
                         [](const auto& w) { return w.command == 0x12; });
  };
  assert(display.grayscaleCapabilities(GrayscaleMode::Direct).base == GrayscaleBase::Combined);
  for (auto fallback : {FreeInkDisplay::HALF_REFRESH, FreeInkDisplay::FAST_REFRESH}) {
    driver.setReaderRefresh(true);
    assert(display.displayGrayscaleBase(GrayscaleMode::Overlay));
    display.copyGrayscaleBuffers(lsb.data(), msb.data());
    display.displayGrayBuffer(false);
    display.cleanupGrayscaleBuffers(bw.data());
    display._bus.clear();
    assert(display.displayGrayscaleBase(GrayscaleMode::Direct, fallback));
    assert(activations() == 0);
    display.copyGrayscaleBuffers(lsb.data(), msb.data());
    assert(activations() == 0);
    if constexpr (std::is_same_v<Driver, Uc8279X4Driver>) {
      for (unsigned p = 0; p < 2; ++p) {
        const auto& source = p ? msb : lsb;
        const auto uploaded = lastPlane(display._bus, p ? 0x13 : 0x10);
        assert(uploaded.size() == 60000);
        for (unsigned i = 0; i < source.size(); ++i)
          assert(uploaded[12000 + i] == uint8_t(~source[i]));
      }
    }
    display.displayGrayBuffer(false);
    assert(activations() == 1);
    display.cleanupGrayscaleBuffers(bw.data());
    display.displayBuffer(FreeInkDisplay::FAST_REFRESH, false);
    assert(activations() > 1);
  }
  display._bus.clear();
  assert(display.displayGrayscaleBase(GrayscaleMode::Direct));
  display.copyGrayscaleLsbBuffers(lsb.data());
  display.displayGrayBuffer(false);
  assert(activations() == 0);
  display.deepSleep();
  free(driver._grayBase);
}

static void testUc8279X4WaveformSelection() {
  Uc8279X4Driver driver;
  EpdBus bus;
  driver.begin(bus);
  const auto bw = frame(11);
  Bytes lsb(48000, 0), msb(48000, 0);
  const auto bank = [&]() {
    std::vector<Bytes> rows(5);
    for (const auto& w : bus.writes)
      if (w.command >= 0x20 && w.command <= 0x24 && w.bytes.size() == 49) rows[w.command - 0x20] = w.bytes;
    for (const auto& row : rows) assert(row.size() == 49);
    return rows;
  };
  const auto render = [&](GrayscaleMode mode, uint8_t mask, bool factory) {
    std::fill(msb.begin(), msb.end(), mask);
    driver.beginGrayscale(bus, bw.data(), mode, RefreshMode::Half, false);
    driver.copyGrayscaleLsb(bus, lsb.data());
    driver.copyGrayscaleMsb(bus, msb.data());
    bus.clear();
    driver.displayGray(bus, bw.data(), false, nullptr, factory);
    unsigned panelSettings = 0;
    for (const auto& w : bus.writes) {
      if (w.command == 0x00) {
        assert(w.bytes == Bytes({driver._cfg.psr0, driver._cfg.psr1}));
        ++panelSettings;
      }
    }
    assert(panelSettings == 2);
    return bank();
  };
  const auto quality = render(GrayscaleMode::Direct, 0, false);
  assert(quality[2] != quality[3]);
  assert(render(GrayscaleMode::Absolute, 0, false) == quality);
  for (uint8_t variant : {0x02, 0x03, 0x67, 0x68, 0x69}) {
    BoardConfig::ACTIVE.displayControllerVariant = variant;
    assert(driver.grayscaleCapabilities(GrayscaleMode::Direct).supported());
    const auto quality = render(GrayscaleMode::Direct, 0, false);
    const auto* packet = kX4ProImage;
    constexpr unsigned packetRow[5] = {0, 1, 3, 2, 4};
    for (unsigned reg = 0; reg < 5; ++reg) {
      const unsigned row = packetRow[reg];
      assert(quality[reg] == Bytes(packet + 9 + row * 49, packet + 9 + (row + 1) * 49));
    }
    // Dark gray selects 0x22 and light gray 0x23, so 0x22 must end darker: fewer frames
    // towards white (rail 2) after the last frame towards black (rail 1).
    const auto whiteTail = [](const Bytes& lut) {
      int frames = 0;
      for (unsigned group = 0; group < 7; ++group)
        for (unsigned phase = 1; phase <= 4; ++phase) {
          const uint8_t cell = lut[group * 7 + phase];
          if ((cell >> 6) == 1) frames = 0;
          if ((cell >> 6) == 2) frames += cell & 0x3F;
        }
      return frames;
    };
    assert(whiteTail(quality[2]) < whiteTail(quality[3]));
    assert(lastPlane(bus, 0x01) == Bytes({0x17, 0, 0x78, 0x78, 0x14}));
    assert(lastPlane(bus, 0x2A) == Bytes({0, 0, 0}));
    assert(lastRegister(bus, 0x82) == 0x24);
    assert(lastRegister(bus, 0x30) == driver._cfg.pll);
    assert(lastRegister(bus, 0x03) == driver._cfg.pfs);
    assert(lastRegister(bus, 0xe1) == driver._cfg.gateScan);
    unsigned paints = 0;
    for (const auto& w : bus.writes) paints += w.command == 0x12;
    assert(paints == 1);
    for (uint8_t mask : {0x00, 0x01, 0x03}) {
      const auto text = render(GrayscaleMode::Overlay, mask, false);
      assert(text != quality);
      assert(text[2] == text[3]);
      const uint8_t timing = variant < 0x67 ? 2 : 3;
      for (unsigned t = 0; t < 5; ++t) {
        Bytes expected = {1, 2, timing, 1, 1, 1, 1, 0, 0, 0, 0, 0, 1, 1};
        expected.resize(49, 0);
        if (t == 1) expected[3] |= 0x40;
        if (t == 2 || t == 3) expected[2] |= 0x80;
        if (t == 4) expected[3] |= 0x80;
        assert(text[t] == expected);
      }
    }
    assert(render(GrayscaleMode::Overlay, 0x07, false) == quality);
    assert(render(GrayscaleMode::Overlay, 0, true) == quality);
    // An image pass must not leave the next sparse page on the quality bank.
    assert(render(GrayscaleMode::Overlay, 0x01, false) != quality);
  }
  BoardConfig::ACTIVE.board = BoardConfig::Board::XteinkX4;
  BoardConfig::ACTIVE.displayControllerVariant = 0x68;
  const auto legacy = render(GrayscaleMode::Direct, 0, false);
  assert(legacy != quality);
  BoardConfig::ACTIVE.board = BoardConfig::Board::XteinkX4Classic;
  for (uint8_t variant : {0x02, 0x03, 0x68, 0x69}) {
    BoardConfig::ACTIVE.displayControllerVariant = variant;
    const auto classic = render(GrayscaleMode::Direct, 0, false);
    assert(classic == legacy);
    for (const auto& w : bus.writes)
      assert(w.command != 0x01 && w.command != 0x2A && w.command != 0x82);
    unsigned paints = 0;
    for (const auto& w : bus.writes) paints += w.command == 0x12;
    assert(paints == 1);
    assert(render(GrayscaleMode::Absolute, 0, false) == classic);
    assert(render(GrayscaleMode::Overlay, 0x07, false) == classic);
    assert(render(GrayscaleMode::Overlay, 0, true) == classic);
    assert(render(GrayscaleMode::Overlay, 0x01, false) != classic);
  }
  BoardConfig::ACTIVE.displayControllerVariant = 0x67;
  assert(!driver.grayscaleCapabilities(GrayscaleMode::Direct).supported());
  BoardConfig::ACTIVE.board = BoardConfig::Board::XteinkX4;
  BoardConfig::ACTIVE.displayControllerVariant = 0x68;
  assert(render(GrayscaleMode::Direct, 0, false) == legacy);
  BoardConfig::ACTIVE.displayControllerVariant = 0x67;
  assert(!driver.grayscaleCapabilities(GrayscaleMode::Direct).supported());
  BoardConfig::ACTIVE.board = BoardConfig::Board::XteinkX4Pro;
  BoardConfig::ACTIVE.displayControllerVariant = 0xff;
  assert(render(GrayscaleMode::Direct, 0, false) == legacy);
  BoardConfig::ACTIVE.displayControllerVariant = 0x68;
  free(driver._grayBase);
}

static void testStickyAbsolute() {
  BoardConfig::ACTIVE.board = BoardConfig::Board::Sticky;
  auto& driver = static_cast<Ssd1677Driver&>(ssd1677Driver());
  assert(driver._cfg.grayPowerUpFirst);
  assert(driver._cfg.fullSeqOverride == 0xF7);
  assert(driver.grayscaleCapabilities(GrayscaleMode::Absolute).supported());
  FreeInkDisplay display(1, 2, 3, 4, 5, 6);
  display._driver = &driver;
  display.begin();
  const auto bw = frame(33), lsb = frame(14), msb = frame(29);
  std::memcpy(display.getFrameBuffer(), bw.data(), bw.size());
  display._bus.clear();
  assert(display.displayGrayscaleBase(GrayscaleMode::Absolute));
  assert(display._bus.writes.empty());
  display.copyGrayscaleBuffers(lsb.data(), msb.data());
  display.displayGrayBuffer(false);
  assert(lastRegister(display._bus, 0x22) == 0xCC);
  assert(driver._isScreenOn);
  display.cleanupGrayscaleBuffers(bw.data());
  display._bus.clear();
  display.displayBuffer(FreeInkDisplay::FAST_REFRESH);
  assert(lastRegister(display._bus, 0x22) == 0xF7);
  display.releaseBuffers();
}

static void testMetalio() {
  BoardConfig::ACTIVE.board = BoardConfig::Board::MetalioEInk4;
  auto& driver = static_cast<Ssd1677Driver&>(ssd1677Driver());
  EpdBus bus;
  driver.begin(bus);
  assert(lastRegister(bus, 0x3C) == 0x01);
  assert(driver.grayscaleCapabilities(GrayscaleMode::Absolute).supported());
  assert(driver.grayscaleCapabilities().supported());
  const auto bw = frame(42);
  bus.clear();
  // Cold FAST uses the demo's two-partial black pulse, never OTP D7. Both
  // phases run the vendor B/W fast LUT (0xCC activation, no OTP 0xFC).
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x22) == 0xCC);
  unsigned activations = 0;
  std::vector<Bytes> oldPlanes;
  for (const auto& w : bus.writes) {
    if (w.command == 0x20) ++activations;
    if (w.command == 0x26) oldPlanes.push_back(w.bytes);
    if (w.command == 0x22) assert(w.bytes == Bytes({0xCC}));
    if (w.command == 0x32) assert(w.bytes == Bytes(lut_fast_metalio, lut_fast_metalio + 105));
    assert(w.command != 0x1A);
  }
  assert(activations == 2 && bus.waits == 2);
  assert(oldPlanes.size() == 3);
  assert(oldPlanes[0] == Bytes(bw.size(), 0xFF));
  assert(oldPlanes[1] == Bytes(bw.size(), 0x00));
  assert(oldPlanes[2] == bw);
  assert(!driver._customLutActive);
  bus.clear();
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x22) == 0xCC);
  assert(lastRegister(bus, 0x18) == 0x80);
  assert(lastRegister(bus, 0x3C) == 0x80);
  assert(lastRegister(bus, 0x2C) == 0x10);
  for (const auto& w : bus.writes)
    if (w.command == 0x21) assert(w.bytes == Bytes({0, 0}));
  assert(driver._isScreenOn);
  bus.clear();
  driver.displayGray(bus, bw.data(), false, nullptr, false);
  // X4 external-LUT AA path: LUT + voltage tail written, border parked at 0xC0,
  // absolute 0xCC activation.
  assert(lastRegister(bus, 0x22) == 0xCC);
  assert(lastRegister(bus, 0x3C) == 0xC0);
  bool lutWritten = false;
  for (const auto& w : bus.writes)
    if (w.command == 0x32) lutWritten = true;
  assert(lutWritten);
  // Exit grayscale the way the facade does so the next FAST isn't promoted.
  driver.cleanupGrayscaleBuffers(bus, bw.data());
  bus.clear();
  driver.displayStart(bus, bw.data(), bw.data(), RefreshMode::Fast, true);
  assert(lastRegister(bus, 0x22) == 0xCF);  // LUT paint, then analog/clock off
  driver.displayFinish(bus, bw.data());
  assert(lastRegister(bus, 0x22) == 0xCF);
  assert(!driver._isScreenOn);
  // Deferred FAST must resync both planes from the frame retained by the facade.
  assert(lastPlane(bus, 0x24) == bw && lastPlane(bus, 0x26) == bw);
  bus.clear();
  driver.displayStart(bus, bw.data(), nullptr, RefreshMode::Half, true);
  assert(bus.waits == 1);  // black pulse done; target waveform still pending
  unsigned pulses = 0;
  for (const auto& w : bus.writes)
    if (w.command == 0x20) ++pulses;
  assert(pulses == 2);
  assert(lastPlane(bus, 0x26) == Bytes(bw.size(), 0));
  driver.displayFinish(bus, bw.data());
  assert(lastPlane(bus, 0x26) == bw && lastPlane(bus, 0x24) == bw);
  assert(lastRegister(bus, 0x22) == 0xCF);
  driver.deepSleep(bus);
  assert(lastRegister(bus, 0x10) == 0x03);
}

static void testOnePage() {
  BoardConfig::ACTIVE.board = BoardConfig::Board::OnePage;
  auto& driver = static_cast<Ssd1677Driver&>(ssd1677Driver());
  EpdBus bus;
  driver.begin(bus);
  assert(lastPlane(bus, 0x0C) == Bytes({0xAE, 0xC7, 0xC3, 0xC0, 0x80}));
  assert(lastRegister(bus, 0x3C) == 0x01);
  const auto bw = frame(42), next = frame(67);
  // Quick Resume can paint first with sunlight compensation already enabled.
  bus.clear();
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, true);
  assert(lastRegister(bus, 0x22) == 0xD7);
  assert(!driver._isScreenOn);
  bus.clear();
  driver.display(bus, next.data(), nullptr, RefreshMode::Fast, true);
  assert(lastRegister(bus, 0x22) == 0x03);
  assert(!driver._isScreenOn);
  driver.begin(bus);
  // A cold paint clears the old screen; warm turns use Osptek's 0xFC.
  bus.clear();
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x22) == 0xD4);
  assert(lastRegister(bus, 0x1A) == 0x5A);
  bus.clear();
  driver.display(bus, next.data(), nullptr, RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x22) == 0xFC);
  assert(lastPlane(bus, 0x26) == next);
  assert(driver._isScreenOn);
  for (auto mode : {RefreshMode::Half, RefreshMode::Full}) {
    bus.clear();
    driver.display(bus, bw.data(), nullptr, mode, false);
    assert(lastRegister(bus, 0x22) == (mode == RefreshMode::Half ? 0xD4 : 0x34));
  }
  // The partial sequence keeps power on; sunlight compensation powers off separately.
  bus.clear();
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, true);
  assert(lastRegister(bus, 0x22) == 0x03);
  assert(!driver._isScreenOn);
  assert(std::count_if(bus.writes.begin(), bus.writes.end(), [](const auto& w) { return w.command == 0x20; }) == 2);
  bus.clear();
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, true);
  assert(lastRegister(bus, 0x22) == 0x03);
  assert(!driver._isScreenOn);
  // Keep the facade's deferred-refresh and grayscale cleanup contracts.
  bus.clear();
  driver.displayStart(bus, next.data(), bw.data(), RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x22) == 0xD4);
  assert(bus.waits == 0);
  driver.displayFinish(bus, next.data());
  assert(bus.waits == 1);
  bus.clear();
  driver.displayGray(bus, next.data(), false, nullptr, false);
  assert(lastPlane(bus, 0x32) == Bytes(lut_grayscale, lut_grayscale + 105));
  assert(lastRegister(bus, 0x2C) == 0x30);
  driver.cleanupGrayscaleBuffers(bus, next.data());
  bus.clear();
  driver.displayStart(bus, bw.data(), next.data(), RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x22) == 0xFC);
  driver.displayFinish(bus, bw.data());
  // Power-off waits for the deferred partial update to finish.
  bus.clear();
  driver.displayStart(bus, next.data(), bw.data(), RefreshMode::Fast, true);
  assert(lastRegister(bus, 0x22) == 0xFC);
  assert(bus.waits == 0);
  assert(driver._isScreenOn && driver._pendingPowerOff);
  driver.displayFinish(bus, next.data());
  assert(lastRegister(bus, 0x22) == 0x03);
  assert(!driver._isScreenOn && !driver._pendingPowerOff);
}

static void testDeferredGrayBase() {
  Uc8179Driver blocking, deferred;
  EpdBus first, second;
  const auto a = frame(3), b = frame(89), lsb = frame(14), msb = frame(29);
  for (auto pair : {std::pair<Uc8179Driver*, EpdBus*>{&blocking, &first}, {&deferred, &second}}) {
    auto& driver = *pair.first;
    auto& bus = *pair.second;
    driver.begin(bus);
    driver.beginGrayscale(bus, a.data(), GrayscaleMode::Overlay, RefreshMode::Fast, false);
    driver.copyGrayscaleLsb(bus, lsb.data());
    driver.copyGrayscaleMsb(bus, msb.data());
    driver.displayGray(bus, a.data(), false, nullptr, false);
    driver.cleanupGrayscaleBuffers(bus, a.data());
    bus.clear();
  }
  blocking.beginGrayscale(first, b.data(), GrayscaleMode::Overlay, RefreshMode::Fast, false);
  assert(deferred.supportsDeferredGrayscaleBase());
  assert(deferred.displayGrayscaleBaseStart(second, b.data(), RefreshMode::Fast, false));
  assert(deferred._pendingGrayBase && deferred._pendingRefresh);
  // The post-waveform OLD-plane upload must not happen while the base is running.
  assert(second.writes.size() < first.writes.size());
  deferred.displayFinish(second, b.data());
  assert(!deferred._pendingGrayBase && !deferred._pendingRefresh);
  assert(first.writes.size() == second.writes.size());
  for (size_t i = 0; i < first.writes.size(); ++i) {
    assert(first.writes[i].command == second.writes[i].command);
    assert(first.writes[i].bytes == second.writes[i].bytes);
  }
  assert(deferred._bwPlanesSynced && deferred._oldPlaneValid);
  assert(!deferred._redriveAfterGray);
}

static void testDeferredGrayFacadeUsesCurrentDrawFrame() {
  Uc8179Driver driver;
  FreeInkDisplay display(12, 11, 13, 18, 14, 6);
  display._driver = &driver;
  display.begin();
  const auto oldPage = frame(3), nextPage = frame(89);
  memcpy(display.getFrameBuffer(), oldPage.data(), oldPage.size());
  display.displayBuffer(FreeInkDisplay::FAST_REFRESH);
  memcpy(display.getFrameBuffer(), nextPage.data(), nextPage.size());
  display._bus.clear();
#ifdef EINK_DISPLAY_SINGLE_BUFFER_MODE
  assert(display.supportsDeferredGrayscaleBase());
  assert(display.displayGrayscaleBaseAsync(FreeInkDisplay::FAST_REFRESH));
#else
  assert(!display.supportsDeferredGrayscaleBase());
  assert(!display.displayGrayscaleBaseAsync(FreeInkDisplay::FAST_REFRESH));
#endif
  display.waitRefreshComplete();
  // Both the deferred single-buffer path and blocking dual-buffer fallback
  // must upload the newly drawn page, never the previous displayed buffer.
  for (auto command : {0x10, 0x13}) {
    const auto& bytes = lastPlane(display._bus, command);
    assert(bytes.size() == 60000);
    for (unsigned y = 0; y < 600; ++y)
      for (unsigned x = 0; x < 100; ++x) assert(bytes[y * 100 + x] == (y < 480 ? nextPage[(479 - y) * 100 + x] : 0xff));
  }
  display.releaseBuffers();
  free(driver._grayBase);
}

static void testGrayscaleWindowBounds() {
  Uc8179Driver driver;
  FreeInkDisplay display(12, 11, 13, 18, 14, 6);
  display._driver = &driver;
  display.begin();
  driver._textAa._onPanel = true;
  assert(display.canUpdateGrayscaleWindow());

  display._bus.clear();
  assert(!display.displayGrayscaleWindow(0, 0, 0, 1));
  assert(!display.displayGrayscaleWindow(0, 0, 1, 0));
  assert(!display.displayGrayscaleWindow(display.getDisplayWidth(), 0, 1, 1));
  assert(!display.displayGrayscaleWindow(0, display.getDisplayHeight(), 1, 1));
  assert(!display.displayGrayscaleWindow(1, 0, UINT16_MAX, 1));
  assert(!display.displayGrayscaleWindow(0, 1, 1, UINT16_MAX));
  assert(display._bus.writes.empty());
  display.releaseBuffers();
}


static void testTextWaveforms() {
  auto polarity = [](unsigned level) { return level == 1 ? 1 : level == 2 ? -1 : 0; };
  const int ssdDose[] = {17, -2, -2, -24};
  for (unsigned row = 0; row < 4; ++row) {
    int dose = 0;
    for (unsigned group = 0; group < 10; ++group)
      for (unsigned phase = 0; phase < 4; ++phase)
        dose += polarity((kX4ProTextSsd1677[row * 10 + group] >> (6 - phase * 2)) & 3) *
                kX4ProTextSsd1677[50 + group * 5 + phase];
    assert(dose == ssdDose[row]);
  }
  const int ucDose[] = {-22, -1, -1, 20};
  for (unsigned row = 1; row <= 4; ++row) {
    int dose = 0;
    for (unsigned group = 0; group < 7; ++group)
      for (unsigned phase = 0; phase < 4; ++phase)
        dose += polarity((kX4ProTextUc8179[row * 42 + group * 6] >> (6 - phase * 2)) & 3) *
                kX4ProTextUc8179[row * 42 + group * 6 + phase + 1] *
                kX4ProTextUc8179[row * 42 + group * 6 + 5];
    assert(dose == ucDose[row - 1]);
  }
  for (const auto* bank : {kX4ProTextUc8279, kX4ProTextUc8279Zhx}) {
    const int doseByRow[] = {-20, -2, -2, 15};
    for (unsigned row = 1; row <= 4; ++row) {
      int dose = 0;
      for (unsigned group = 0; group < 7; ++group)
        for (unsigned phase = 1; phase <= 2; ++phase) {
          const auto v = bank[row * 49 + group * 7 + phase];
          dose += polarity(v >> 6) * (v & 63) * bank[row * 49 + group * 7];
        }
      assert(dose == doseByRow[row - 1]);
    }
  }
}

template<class Driver>
static void testLegacyTextStrips() {
  Driver whole, strips;
  EpdBus a, b;
  whole.begin(a);
  strips.begin(b);
  const auto base = frame(2), lsb = frame(19), msb = frame(25);
  whole.display(a, base.data(), nullptr, RefreshMode::Full, false);
  strips.display(b, base.data(), nullptr, RefreshMode::Full, false);
  strips.setReaderRefresh(true); // image pages still paint their base separately
  a.clear(); b.clear();
  whole.copyGrayscaleLsb(a, lsb.data());
  whole.copyGrayscaleMsb(a, msb.data());
  for (auto plane : {GrayPlane::Lsb, GrayPlane::Msb})
    for (unsigned y = 0; y < 480; y += 80)
      strips.writeGrayscalePlaneStrip(b, plane, (plane == GrayPlane::Lsb ? lsb : msb).data() + y * 100, y, 80);
  assert(lastPlane(a, 0x10) == lastPlane(b, 0x10));
  assert(lastPlane(a, 0x13) == lastPlane(b, 0x13));
  free(whole._grayBase); free(strips._grayBase);
}

static void testTextAaCharge() {
  X4ProTextAa aa;
  aa.allocate(true, 100, 480);
  assert(aa.ready());
  Bytes base(48000, 0xff), zero(48000, 0);
  base[0] = 0x7f;
  auto compose = [&] {
    aa.begin(base.data());
    aa.stage(0, zero.data(), 0, 480);
    aa.stage(1, zero.data(), 0, 480);
    assert(aa.compose());
  };
  compose();
  assert(aa.high()[0] == 0x7f && aa.low()[0] == 0x7f);
  aa.finish(17, -2, -2, -24);
  assert(aa._median == -24);
  compose();
  assert(aa.high()[1] == 0xff && aa.low()[1] == 0); // unchanged white holds
  aa.finish(17, -2, -2, -24);
  base[0] = 0xff;
  compose();
  assert(aa.low()[0] == 0x80); // old black must receive the white drive
  aa.finish(17, -2, -2, -24);
  compose();
  assert(aa.low()[0] == 0x80); // accumulated positive charge needs another pulse
  aa.finish(17, -2, -2, -24);
  for (int i = 0; i < 200; ++i) { compose(); aa.finish(17, -2, -2, -24); }
  assert(aa.low()[0] == 0); // white eventually settles back to hold
  aa.begin(base.data());
  aa.stage(0, zero.data(), 80, 80);
  assert(!aa.compose());
  aa.invalidate();
  assert(!aa.onPanel() && !aa._chargeValid);
  fakeHeapCapsFail = true;
  X4ProTextAa failed;
  failed.allocate(true, 100, 480);
  assert(!failed.ready());
  fakeHeapCapsFail = false;
  // Sized to the panel: a 768x552 page stages in strips and composes whole.
  X4ProTextAa other;
  other.allocate(true, 96, 552);
  Bytes page(96 * 552, 0xff), mask(96 * 552, 0);
  page.back() = 0xfe;
  mask.back() = 0x02;
  other.begin(page.data());
  for (unsigned y = 0; y < 552; y += 184)
    for (unsigned plane = 0; plane < 2; ++plane) other.stage(plane, mask.data() + y * 96, y, 184);
  assert(other.planeComplete(0) && other.planeComplete(1) && other.compose());
  assert(other.high()[96 * 552 - 1] == 0xfc && other.low()[96 * 552 - 1] == 0xfe);
  other.stage(0, mask.data(), 552, 1);  // past the last row
  assert(!other.planeComplete(0));
}

template<class Driver>
static void testOnePassText() {
  // xteink-pokemon: the UltraChip drivers run stock 26120701's text pages on the X4 Classic (PLAN 204).
  const bool stock = BoardConfig::isX4Classic() && !std::is_same_v<Driver, Ssd1677Driver>;
  (void)stock;
  Driver d;
  EpdBus bus;
  d.begin(bus);
  Bytes base(48000, 0xff), lsb(48000, 0), msb(48000, 0);
  base[0] = 0x7f;
  lsb[0] = 0x40;
  msb[0] = 0x20;
  d.display(bus, base.data(), nullptr, RefreshMode::Full, false);
  const auto imageEncoding = d.grayscaleCapabilities(GrayscaleMode::Absolute).encoding;
  d.setReaderRefresh(true);
  const auto caps = d.grayscaleCapabilities();
  assert(caps.base == GrayscaleBase::Combined && caps.stripUploads && !caps.asyncBase);
  assert(d.grayscaleCapabilities(GrayscaleMode::Absolute).encoding == imageEncoding);
  for (bool off : {false, true}) {
    base[1] = off ? 0x0f : 0xf0; // the next page must replace, not overlay, the previous text
    bus.clear();
    d.beginGrayscale(bus, base.data(), GrayscaleMode::Overlay, RefreshMode::Fast, off);
    for (unsigned y = 0; y < 480; y += 80) {
      d.writeGrayscalePlaneStrip(bus, GrayPlane::Lsb, lsb.data() + y * 100, y, 80);
      d.writeGrayscalePlaneStrip(bus, GrayPlane::Msb, msb.data() + y * 100, y, 80);
    }
    assert(bus.writes.empty()); // no intermediate B/W presentation
    d.displayGray(bus, base.data(), off, nullptr, false);
    assert(d._textAa.onPanel() && !d._textAa.active());
    assert(d._textAa.high()[0] == 0x1f);
    assert(d._textAa.high()[1] == base[1]);
    assert((d._textAa.low()[1] & static_cast<uint8_t>(~base[1])) == 0);
    assert((d._textAa.low()[0] & 0xe0) == 0x60); // black + both gray masks
    unsigned activations = 0;
    for (const auto& w : bus.writes) {
      if constexpr (std::is_same_v<Driver, Ssd1677Driver>) {
        if (w.command == 0x22 && w.bytes == Bytes{0xcc}) ++activations;
      } else if (w.command == 0x12) ++activations;
    }
    assert(activations == 1 && d._isScreenOn == !off);
    if constexpr (std::is_same_v<Driver, Ssd1677Driver>) {
      assert(lastPlane(bus, 0x24) == Bytes(d._textAa.high(), d._textAa.high() + 48000));
      assert(lastPlane(bus, 0x26) == Bytes(d._textAa.low(), d._textAa.low() + 48000));
    } else {
      const unsigned row = std::is_same_v<Driver, Uc8179Driver> ? 479 : 120;
      assert(lastPlane(bus, 0x10)[row * 100] == d._textAa.low()[0]);
      assert(lastPlane(bus, 0x13)[row * 100] == d._textAa.high()[0]);
      if constexpr (std::is_same_v<Driver, Uc8279X4Driver>) {
        if (stock) {
          for (const auto& w : bus.writes) assert(w.command != 0x30);  // no PLL write
        } else {
          assert(lastRegister(bus, 0x30) == d._cfg.pll);
        }
        // AA uses the same RAM row order as B/W, including after power-on.
        unsigned panelSettings = 0;
        for (const auto& w : bus.writes) {
          if (w.command != 0x00) continue;
          assert(w.bytes == Bytes({d._cfg.psr0, 0x48}));  // stock one-pass PSR byte 1
          ++panelSettings;
        }
        assert(panelSettings == 2);
        // ids 0x02/0x03: voltage block once, written with the panel powered off.
        const bool qy = BoardConfig::ACTIVE.displayControllerVariant == 2 || BoardConfig::ACTIVE.displayControllerVariant == 3;
        unsigned volts = 0;
        for (size_t i = 0; i < bus.writes.size(); ++i)
          if (bus.writes[i].command == 0x01) { ++volts; assert(i > 0 && bus.writes[i - 1].command == 0x02); }
        assert(volts == (qy && !off && !stock ? 1u : 0u));
      }
    }
    // Change three white pixels across a byte boundary on the second row.
    // Every pixel outside the window, including the first row's AA ink, must hold.
    {
      auto update = base;
      update[100] = 0x00;
      update[101] = 0x7f;
      bus.clear();
      assert(d.canUpdateGrayscaleWindow());
      assert(d.displayGrayscaleWindow(bus, update.data(), 6, 1, 3, 1));
      const auto high = lastPlane(bus, std::is_same_v<Driver, Ssd1677Driver> ? 0x24 : 0x13);
      const auto low = lastPlane(bus, std::is_same_v<Driver, Ssd1677Driver> ? 0x26 : 0x10);
      const size_t wireRow = std::is_same_v<Driver, Ssd1677Driver>  ? 1
                             : std::is_same_v<Driver, Uc8179Driver> ? 478
                                                                    : 121;
      const size_t offset = wireRow * 100;
      assert(high[offset] == 0xfc && high[offset + 1] == 0x7f);
      assert(low[offset] == 0 && low[offset + 1] == 0);
      assert(d._textAa.high()[0] == 0x1f && d._textAa.high()[100] == 0xfc && d._textAa.high()[101] == 0x7f);
      assert(d._textAa.base()[100] == 0xfc && d._textAa.base()[101] == 0x7f);
      const size_t firstVisibleRow = std::is_same_v<Driver, Uc8279X4Driver> ? 120 * 100 : 0;
      for (size_t i = firstVisibleRow; i < firstVisibleRow + 48000; ++i) {
        if (i != offset && i != offset + 1) assert(high[i] == 0xff && low[i] == 0);
      }
    }
    bus.clear();
    d.cleanupGrayscaleBuffers(bus, base.data());
    for (const auto& w : bus.writes) assert(w.command != 0x12 && w.command != 0x20);
  }
  d.setReaderRefresh(false);
  bus.clear();
  d.display(bus, base.data(), nullptr, RefreshMode::Fast, true);
  assert(!d._textAa.onPanel() && !bus.writes.empty());
  d.setReaderRefresh(true);
  d.beginGrayscale(bus, base.data(), GrayscaleMode::Overlay, RefreshMode::Fast, false);
  bus.clear();
  d.cleanupGrayscaleBuffers(bus, base.data());
  assert(!d._textAa.active() && !d._textAa.onPanel() && !bus.writes.empty());
  d.beginGrayscale(bus, base.data(), GrayscaleMode::Overlay, RefreshMode::Fast, false);
  d.copyGrayscaleLsb(bus, lsb.data());
  bus.clear();
  d.displayGray(bus, base.data(), false, nullptr, false);
  assert(bus.writes.empty() && !d._textAa.onPanel()); // refuse incomplete page
  d.setReaderRefresh(false);
  d.display(bus, base.data(), nullptr, RefreshMode::Fast, true);
  assert(!d._textAa.onPanel());
  if constexpr (!std::is_same_v<Driver, Ssd1677Driver>) free(d._grayBase);
}

// xteink-pokemon: X4 Classic text pages (PLAN 204); the first three from freeink-sdk f588436.
static void testUc8179ClearsRecentInk() {
  Uc8179Driver driver;
  EpdBus bus;
  driver.begin(bus);
  Bytes page(48000, 0xff), noGray(48000, 0);
  driver.display(bus, page.data(), nullptr, RefreshMode::Full, false);
  driver.setReaderRefresh(true);
  const auto turnPage = [&] {
    bus.clear();
    driver.beginGrayscale(bus, page.data(), GrayscaleMode::Overlay, RefreshMode::Fast, false);
    driver.copyGrayscaleLsb(bus, noGray.data());
    driver.copyGrayscaleMsb(bus, noGray.data());
    driver.displayGray(bus, page.data(), false, nullptr, false);
    assert(driver._textAa.onPanel());
    // The first source byte appears on controller row 479.
    return lastPlane(bus, 0x10)[479 * 100];
  };

  page[0] = 0x7f;
  assert(turnPage() == 0x7f);
  page[0] = 0xff;
  assert(turnPage() == 0x80);
  // With stock 26120701 doses (black +6, white -6) the erased pixel is no
  // longer above the hot threshold on the next page, so it holds.
  assert(turnPage() == 0x00);
}

template <typename Driver>
static void testStockTextPolicy() {
  Driver d;
  EpdBus bus;
  d.begin(bus);
  Bytes base(48000, 0xff), lsb(48000, 0), msb(48000, 0);
  base[0] = 0x7f;  // pixel 0 black on every page
  d.setReaderRefresh(true);
  const auto vcomAtRefresh = [&] {
    int vcom = -1;
    for (const auto& w : bus.writes) {
      if (w.command == 0x82) vcom = w.bytes[0];
    }
    return vcom;
  };
  const auto refreshes = [&] {
    unsigned n = 0;
    for (const auto& w : bus.writes) n += w.command == 0x12;
    return n;
  };
  const auto page = [&](RefreshMode fallback) {
    bus.clear();
    d.beginGrayscale(bus, base.data(), GrayscaleMode::Overlay, fallback, false);
    d.writeGrayscalePlaneStrip(bus, GrayPlane::Lsb, lsb.data(), 0, 480);
    d.writeGrayscalePlaneStrip(bus, GrayPlane::Msb, msb.data(), 0, 480);
    d.displayGray(bus, base.data(), false, nullptr, false);
    assert(d._textAa.onPanel());
  };
  constexpr bool uc8179 = std::is_same_v<Driver, Uc8179Driver>;
  // Which stock waveform the last text page uploaded.
  const auto uploaded = [&](const uint8_t* profile) {
    if constexpr (uc8179) {
      // Converted rows: the VCOM row's timing and the hold/white level bytes tell them apart.
      const Bytes& vcom = lastPlane(bus, 0x20);
      if (profile == kTextUc8279First) return vcom[2] == 0x03;
      if (profile == kTextUc8279Clean) return lastPlane(bus, 0x21)[0] == 0x55 && lastPlane(bus, 0x21)[6] == 0xAA;
      if (profile == kTextUc8279Periodic) return vcom[2] == 0x02 && vcom[7] == 0x02 && lastPlane(bus, 0x22)[0] == 0x20;
      return vcom[2] == 0x02 && vcom[7] == 0x01 && lastPlane(bus, 0x22)[0] == 0x00;
    } else {
      for (unsigned r = 0; r < 5; ++r)
        if (lastPlane(bus, 0x20 + r) != Bytes(profile + r * 49, profile + r * 49 + 49)) return false;
      return true;
    }
  };
  const unsigned row = uc8179 ? 479 : 120;  // controller row of source row 0

  const bool zhx = !uc8179 && BoardConfig::ACTIVE.displayControllerVariant == 0x68;
  const auto* periodic = zhx ? kTextUc8279Normal : kTextUc8279Periodic;
  page(RefreshMode::Full);
  assert(refreshes() == 2 && uploaded(zhx ? kTextUc8279Clean : kTextUc8279First) && vcomAtRefresh() == 0x14);
  // Normal pages: VCOM_DC 0x04 and black that stays black held (code 10).
  for (int i = 0; i < 3; ++i) {
    page(RefreshMode::Fast);
    assert(refreshes() == 1 && uploaded(kTextUc8279Normal) && vcomAtRefresh() == 0x04);
    assert((lastPlane(bus, 0x13)[row * 100] & 0x80) && !(lastPlane(bus, 0x10)[row * 100] & 0x80));
  }
  // On 0x68 the fourth turn should still hold the unchanged black pixel.
  page(RefreshMode::Fast);
  assert(uploaded(periodic) && vcomAtRefresh() == 0x04);
  if (zhx) assert((lastPlane(bus, 0x13)[row * 100] & 0x80) && !(lastPlane(bus, 0x10)[row * 100] & 0x80));
  // A B/W refresh restores the default VCOM_DC before it runs.
  d.setReaderRefresh(false);
  bus.clear();
  d.display(bus, base.data(), nullptr, RefreshMode::Fast, false);
  assert(vcomAtRefresh() == 0x14);
  d.setReaderRefresh(true);
  page(RefreshMode::Full);  // back into the reader: GC + first page
  page(RefreshMode::Fast);
  // A full refresh asked for inside the reader is the clean pass: no OTP GC.
  page(RefreshMode::Half);
  assert(refreshes() == 1 && uploaded(kTextUc8279Clean) && vcomAtRefresh() == 0x14);
  if constexpr (!uc8179) assert(lastRegister(bus, 0x50) == 0x97);
  // The same periodic policy applies immediately after a clean pass.
  page(RefreshMode::Fast);
  assert(uploaded(periodic));
  if constexpr (!uc8179) assert(lastRegister(bus, 0x50) == 0xD7);
  // Doses are stock's: first phase of each group only.
  int doses[4];
  textProfileDoses(kTextUc8279Normal, doses);
  assert(doses[0] == 6 && doses[1] == 6 && doses[2] == 0 && doses[3] == -6);
  std::printf("%s stock 26120701 one-pass text policy passed\n", uc8179 ? "UC8179" : "UC8279");
}

static void testUc8279X4LeavingReaderHalf() {
  const auto run = [](RefreshMode mode) {
    Uc8279X4Driver d;
    EpdBus bus;
    d.begin(bus);
    Bytes base(48000, 0xff), lsb(48000, 0), msb(48000, 0);
    base[0] = 0x7f;
    lsb[0] = 0x40;
    msb[0] = 0x20;
    d.display(bus, base.data(), nullptr, RefreshMode::Full, false);
    d.setReaderRefresh(true);
    d.beginGrayscale(bus, base.data(), GrayscaleMode::Overlay, RefreshMode::Fast, true);
    d.writeGrayscalePlaneStrip(bus, GrayPlane::Lsb, lsb.data(), 0, 480);
    d.writeGrayscalePlaneStrip(bus, GrayPlane::Msb, msb.data(), 0, 480);
    d.displayGray(bus, base.data(), true, nullptr, false);
    assert(d._textAa.onPanel());
    d.cleanupGrayscaleBuffers(bus, base.data());
    bus.clear();
    d.setReaderRefresh(false);
    d.display(bus, base.data(), nullptr, mode, true);
    auto writes = bus.writes;
    free(d._grayBase);
    return writes;
  };
  const auto half = run(RefreshMode::Half);
  const auto fast = run(RefreshMode::Fast);
  assert(fast.size() == half.size());
  for (size_t i = 0; i < half.size(); ++i) assert(fast[i].command == half[i].command && fast[i].bytes == half[i].bytes);
}

// Thirty text pages on the X4 Classic: every erased pixel is driven white at once, held white gets its top-up at
// least every fourth page, and a clean asked for inside the reader drives every pixel without an OTP flash.
template <typename Driver>
static void testClassicLongReading() {
  Driver d;
  EpdBus bus;
  d.begin(bus);
  Bytes none(48000, 0), page = frame(0);
  d.display(bus, page.data(), nullptr, RefreshMode::Full, false);
  d.setReaderRefresh(true);
  constexpr bool uc8179 = std::is_same_v<Driver, Uc8179Driver>;
  const bool zhx = !uc8179 && BoardConfig::ACTIVE.displayControllerVariant == 0x68;
  unsigned sinceTopUp = 0;
  for (unsigned n = 1; n <= 30; ++n) {
    const Bytes previous = page;
    page = frame(n * 13);
    const bool clean = n % 15 == 0;
    bus.clear();
    d.beginGrayscale(bus, page.data(), GrayscaleMode::Overlay, clean ? RefreshMode::Half : RefreshMode::Fast, false);
    d.copyGrayscaleLsb(bus, none.data());
    d.copyGrayscaleMsb(bus, none.data());
    d.displayGray(bus, page.data(), false, nullptr, false);
    unsigned refreshes = 0;
    for (const auto& w : bus.writes) refreshes += w.command == 0x12;
    assert(refreshes == 1);
    const Bytes low = lastPlane(bus, 0x10), high = lastPlane(bus, 0x13);
    for (unsigned y = 0; y < 480; ++y) {
      for (unsigned x = 0; x < 100; ++x) {
        const size_t src = y * 100 + x, wire = (uc8179 ? 479 - y : 120 + y) * 100 + x;
        const uint8_t white = high[wire] & low[wire], hold = high[wire] & ~low[wire];
        const uint8_t erased = page[src] & ~previous[src], inked = ~page[src] & previous[src];
        if (n > 1) assert((white & erased) == erased);              // the last page's ink never stays
        assert(((high[wire] | low[wire]) & inked) == 0);            // new ink is driven black
        assert((white & ~page[src]) == 0);
        if (clean) assert(hold == 0);
      }
    }
    // Held white (register 0x22) has white frames in the periodic waveform only.
    const Bytes& held = lastPlane(bus, 0x22);
    const bool topUp = clean || (uc8179 ? held[0] == 0x20 : held == Bytes(kTextUc8279Periodic + 98, kTextUc8279Periodic + 147));
    sinceTopUp = topUp ? 0 : sinceTopUp + 1;
    if (!zhx) assert(sinceTopUp <= 4);
    d.cleanupGrayscaleBuffers(bus, page.data());
    const size_t row0 = (uc8179 ? 479 : 120) * 100;
    for (unsigned x = 0; x < 100; ++x) assert(lastPlane(bus, 0x10)[row0 + x] == page[x]);  // the shown page is back
  }
  free(d._grayBase);
}

template<class Driver>
static void testTextAaAllocationFailure() {
  Driver d;
  EpdBus bus;
  fakeHeapCapsFail = true;
  d.begin(bus);
  fakeHeapCapsFail = false;
  d.setReaderRefresh(true);
  assert(!d._textAa.ready());
  assert(d.grayscaleCapabilities().base == GrayscaleBase::Separate);
  if constexpr (!std::is_same_v<Driver, Ssd1677Driver>) free(d._grayBase);
}

// xteink-pokemon: everything a driver sends over one long session - cold start, Fast / Half / Full, power off after a
// refresh, deferred and windowed refreshes, reader page turns, gray overlays, a four-tone image, a deep sleep with the
// shown frame loaded back (Desk's minute tick) and a resync - as one FNV-1a hash of the commands and their bytes.
template <typename Driver>
static uint64_t sessionHash(bool askOff = false) {
  Driver d;
  EpdBus bus;
  uint64_t h = 1469598103934665603ull;
  const auto mix = [&](uint8_t b) { h = (h ^ b) * 1099511628211ull; };
  const auto take = [&] {
    for (const auto& w : bus.writes) {
      mix(w.command);
      for (uint8_t b : w.bytes) mix(b);
      mix(uint8_t(w.bytes.size()));
      mix(uint8_t(w.bytes.size() >> 8));
    }
    bus.clear();
  };
  const auto a = frame(3), b = frame(89), c = frame(140);
  auto small = a;  // a with a small changed area, as a clock digit
  for (unsigned r = 200; r < 240; ++r)
    for (unsigned x = 40; x < 46; ++x) small[r * 100 + x] ^= 0x3c;
  const auto gray = [&](GrayscaleMode mode, const Bytes& base) {
    d.beginGrayscale(bus, base.data(), mode, RefreshMode::Fast, false);
    if (d.grayscaleCapabilities(mode).stripUploads) {
      d.writeGrayscalePlaneStrip(bus, GrayPlane::Lsb, b.data(), 0, 480);
      d.writeGrayscalePlaneStrip(bus, GrayPlane::Msb, c.data(), 0, 480);
    } else {
      d.copyGrayscaleLsb(bus, b.data());
      d.copyGrayscaleMsb(bus, c.data());
    }
    d.displayGray(bus, base.data(), false, nullptr, mode == GrayscaleMode::Absolute);
    d.cleanupGrayscaleBuffers(bus, base.data());
    take();
  };
  const auto show = [&](const Bytes& f, RefreshMode mode, bool off = false) {
    if (askOff) d.setFastRefreshDiffWindow(false);
    d.display(bus, f.data(), nullptr, mode, off);
    take();
  };
  d.begin(bus);
  show(a, RefreshMode::Fast);
  show(b, RefreshMode::Half);
  show(a, RefreshMode::Fast);
  show(small, RefreshMode::Fast, true);
  show(a, RefreshMode::Full);
  if (d.displayStart(bus, small.data(), nullptr, RefreshMode::Fast, false)) d.displayFinish(bus, small.data());
  take();
  d.displayWindow(bus, a.data(), nullptr, 320, 200, 48, 40, false);
  take();
  d.setReaderRefresh(true);
  show(b, RefreshMode::Fast);
  show(c, RefreshMode::Fast);
  for (int i = 0; i < 6; ++i) gray(GrayscaleMode::Overlay, i & 1 ? a : b);
  show(b, RefreshMode::Half);
  d.setReaderRefresh(false);
  show(a, RefreshMode::Fast);
  gray(GrayscaleMode::Overlay, b);
  show(a, RefreshMode::Fast);
  gray(GrayscaleMode::Absolute, a);
  show(b, RefreshMode::Fast);
  show(a, RefreshMode::Half);
  d.deepSleep(bus);
  d.begin(bus);
  d.seedPreviousFrame(bus, a.data());
  d.baselineRestored();
  take();
  show(small, RefreshMode::Fast);
  d.requestResync(1);
  show(a, RefreshMode::Fast);
  return h;
}

// Every reader's panel sends what it sent before 2026-12-26 (the hashes were taken from that code).
static void testPinnedSessions() {
  using Board = BoardConfig::Board;
  struct Pin {
    Board board;
    uint8_t variant;
    uint64_t ssd1677, uc8179, uc8279;
  };
  static constexpr Pin pins[] = {
      {Board::XteinkX4, 0x02, 0xb69a30f621ed4ef3, 0x54a5d2369ec59039, 0xb9f291b1c3158e8c},
      {Board::XteinkX4Pro, 0x02, 0xdd509eb20d1958c7, 0x3c7a5623027015b7, 0x49ab7d719eab53ec},
      {Board::XteinkX4Pro, 0x03, 0xdd509eb20d1958c7, 0x3c7a5623027015b7, 0x49ab7d719eab53ec},
      {Board::XteinkX4Pro, 0x67, 0xdd509eb20d1958c7, 0x3c7a5623027015b7, 0x45e38e9312e7f47f},
      {Board::XteinkX4Pro, 0x68, 0xdd509eb20d1958c7, 0x3c7a5623027015b7, 0x45e38e9312e7f47f},
      {Board::XteinkX4Pro, 0x69, 0xdd509eb20d1958c7, 0x3c7a5623027015b7, 0x45e38e9312e7f47f},
      {Board::XteinkX4Classic, 0x02, 0xdd509eb20d1958c7, 0xa8d4f292bc5be2f9, 0x598dce05f68e7a63},
      {Board::XteinkX4Classic, 0x68, 0xdd509eb20d1958c7, 0xa8d4f292bc5be2f9, 0x49c85183d6dca191},
  };
  const auto profile = BoardConfig::ACTIVE;
  for (const Pin& pin : pins) {
    BoardConfig::ACTIVE.board = pin.board;
    BoardConfig::ACTIVE.displayControllerVariant = pin.variant;
    // Asking for the changed-area refresh to be off is no different from never asking.
    assert(sessionHash<Uc8179Driver>(true) == pin.uc8179 && sessionHash<Uc8279X4Driver>(true) == pin.uc8279);
    const uint64_t got[3] = {sessionHash<Ssd1677Driver>(), sessionHash<Uc8179Driver>(), sessionHash<Uc8279X4Driver>()};
    if (got[0] != pin.ssd1677 || got[1] != pin.uc8179 || got[2] != pin.uc8279) {
      std::printf("board %d variant 0x%02x: 0x%016llx, 0x%016llx, 0x%016llx\n", int(pin.board), pin.variant,
                  (unsigned long long)got[0], (unsigned long long)got[1], (unsigned long long)got[2]);
      std::fflush(stdout);
      assert(!"the bytes sent to a panel changed");
    }
  }
  BoardConfig::ACTIVE = profile;
}

// The controller's two RAM planes as the writes leave them, a PTL window (visible rows from gate 120) included.
struct Uc8279Ram {
  Bytes dtm1 = Bytes(60000, 0x5A), dtm2 = Bytes(60000, 0xA5);  // unknown after power-up
  size_t planeBytes = 0;                                       // everything written to either plane
  Bytes window;                                                // the last refresh's PTL block
  void apply(const EpdBus& bus) {
    bool partial = false;
    Bytes ptl;
    for (const auto& w : bus.writes) {
      if (w.command == 0x91) partial = true;
      if (w.command == 0x92) partial = false, ptl.clear();
      if (w.command == 0x90) ptl = w.bytes;
      if (w.command == 0x12) window = ptl;
      if (w.command != 0x10 && w.command != 0x13) continue;
      Bytes& plane = w.command == 0x10 ? dtm1 : dtm2;
      planeBytes += w.bytes.size();
      if (!partial || ptl.empty()) {
        assert(w.bytes.size() == plane.size());
        plane = w.bytes;
        continue;
      }
      const unsigned x0 = (ptl[0] * 256 + ptl[1]) / 8, x1 = (ptl[2] * 256 + ptl[3]) / 8;
      const unsigned y0 = ptl[4] * 256 + ptl[5], y1 = ptl[6] * 256 + ptl[7], n = x1 - x0 + 1;
      assert(w.bytes.size() == size_t(n) * (y1 - y0 + 1));
      for (unsigned y = y0; y <= y1; ++y)
        std::copy_n(w.bytes.begin() + size_t(y - y0) * n, n, plane.begin() + size_t(y) * 100 + x0);
    }
  }
  static bool holds(const Bytes& plane, const Bytes& f) { return std::equal(f.begin(), f.end(), plane.begin() + 12000); }
};

// xteink-pokemon: a clock or a progress bar through setFastRefreshDiffWindow on the UC8279: only the changed rectangle
// goes out, both planes still hold the shown frame after every step, and the refreshes that follow (Half, Full, gray,
// Fast with the option off again) send what they send without it.
static void testChangedAreaRefresh() {
  Uc8279X4Driver d;
  EpdBus bus;
  Uc8279Ram ram;
  const auto step = [&](const Bytes& f, RefreshMode mode, bool off = false) {
    bus.clear();
    ram.planeBytes = 0;
    d.display(bus, f.data(), nullptr, mode, off);
    ram.apply(bus);
    assert(Uc8279Ram::holds(ram.dtm1, f) && Uc8279Ram::holds(ram.dtm2, f));
    return ram.planeBytes;
  };
  const auto clock = [](unsigned minute) {
    auto f = frame(3);
    for (unsigned r = 200; r < 240; ++r)
      for (unsigned x = 40; x < 46; ++x) f[r * 100 + x] = uint8_t(minute * 29 + 1);
    return f;
  };
  d.begin(bus);
  d.setFastRefreshDiffWindow(true);
  step(clock(0), RefreshMode::Half);
  // Whole frames without the option: 60,000 bytes for each of DTM2 and DTM1.
  const size_t changed = step(clock(1), RefreshMode::Fast);
  assert(changed == 2 * 40 * 6);
  assert((ram.window == Bytes{0x01, 0x40, 0x01, 0x6F, 0x01, 0x40, 0x01, 0x67, 0x01}));  // x 320-367, gates 320-359
  d.setFastRefreshDiffWindow(true);  // asked again before the next refresh: still only the rectangle
  assert(step(clock(2), RefreshMode::Fast) == changed);
  assert(d._isScreenOn && step(clock(2), RefreshMode::Fast, true) == 0 && !d._isScreenOn);  // nothing new: power off
  for (auto mode : {RefreshMode::Half, RefreshMode::Full}) {
    step(clock(3), RefreshMode::Fast);
    const auto withOption = (step(clock(4), mode), bus.writes);
    Uc8279X4Driver plain;
    EpdBus plainBus;
    plain.begin(plainBus);
    plain.display(plainBus, clock(3).data(), nullptr, RefreshMode::Half, false);
    plainBus.clear();
    plain.display(plainBus, clock(4).data(), nullptr, mode, false);
    assert(withOption.size() == plainBus.writes.size());
    for (size_t i = 0; i < withOption.size(); ++i) assert(withOption[i].bytes == plainBus.writes[i].bytes);
  }
  // A gray image takes the planes over; the next Fast sends whole frames again.
  const auto lsb = frame(8), msb = frame(9);
  step(clock(5), RefreshMode::Fast);
  bus.clear();
  d.beginGrayscale(bus, clock(5).data(), GrayscaleMode::Absolute, RefreshMode::Fast, false);
  d.copyGrayscaleLsb(bus, lsb.data());
  d.copyGrayscaleMsb(bus, msb.data());
  d.displayGray(bus, clock(5).data(), false, nullptr, true);
  d.cleanupGrayscaleBuffers(bus, clock(5).data());
  assert(!d._diffRefValid);
  ram.apply(bus);
  assert(step(clock(6), RefreshMode::Fast) >= 120000);  // stock's transition after gray, then one whole Fast
  assert(step(clock(5), RefreshMode::Fast) == 120000);
  assert(step(clock(7), RefreshMode::Fast) == changed);
  // Desk's deep-sleep tick: a fresh controller, the shown frame loaded back, then the new minute.
  d.deepSleep(bus);
  bus.clear();
  ram = Uc8279Ram();
  d.begin(bus);
  d.seedPreviousFrame(bus, clock(7).data());
  d.baselineRestored();
  ram.apply(bus);
  assert(ram.planeBytes == 120000 && Uc8279Ram::holds(ram.dtm1, clock(7)) && Uc8279Ram::holds(ram.dtm2, clock(7)));
  assert(step(clock(8), RefreshMode::Fast) == changed);
  d.setFastRefreshDiffWindow(false);
  assert(step(clock(9), RefreshMode::Fast) == 120000);
}

// xteink-pokemon: the same option on the UC8179: whole frames, and tables without drive for pixels that stay.
static void testUc8179ChangedOnly() {
  Uc8179Driver d;
  EpdBus bus;
  const auto a = frame(3), b = frame(89);
  d.begin(bus);
  d.display(bus, a.data(), nullptr, RefreshMode::Half, false);
  d.setFastRefreshDiffWindow(true);
  bus.clear();
  d.display(bus, b.data(), nullptr, RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x00) == 0x3F);  // the uploaded tables
  // White that stays (0x21) and black that stays (0x24): no drive level in any phase.
  for (uint8_t table : {0x21, 0x24}) {
    const Bytes& t = lastPlane(bus, table);
    for (size_t g = 0; g + 6 <= t.size(); g += 6) assert(t[g] == 0);
  }
  const Bytes next = lastPlane(bus, 0x10);
  bus.clear();
  d.display(bus, a.data(), nullptr, RefreshMode::Half, false);
  assert(lastRegister(bus, 0x00) == 0x1F && next.size() == 60000);  // a clean runs the panel's own waveform
  d.setFastRefreshDiffWindow(false);
  bus.clear();
  d.display(bus, b.data(), nullptr, RefreshMode::Fast, false);
  assert(lastRegister(bus, 0x00) == 0x1F);
}

// xteink-pokemon: the X4 Pro waveform trials (PanelDriver::Trial): what each one changes, that it changes nothing
// else, and that no trial writes a voltage register the driver did not write before.
template <typename Driver>
static void testPanelTrials() {
  constexpr bool uc8179 = std::is_same_v<Driver, Uc8179Driver>;
  const auto a = frame(3), b = frame(89);
  struct Step {
    std::vector<EpdBus::Write> half, uiFast, turn;
  };
  const auto run = [&](uint8_t trials) {
    Driver d;
    EpdBus bus;
    Step out;
    d.setPanelTrials(trials);
    d.begin(bus);
    d.display(bus, a.data(), nullptr, RefreshMode::Full, false);
    bus.clear();
    d.display(bus, b.data(), nullptr, RefreshMode::Half, false);
    out.half = bus.writes;
    bus.clear();
    d.display(bus, a.data(), nullptr, RefreshMode::Fast, false);
    out.uiFast = bus.writes;
    bus.clear();
    d.setReaderRefresh(true);
    d.display(bus, b.data(), nullptr, RefreshMode::Fast, false);
    out.turn = bus.writes;
    return out;
  };
  const auto same = [](const std::vector<EpdBus::Write>& x, const std::vector<EpdBus::Write>& y) {
    return std::equal(x.begin(), x.end(), y.begin(), y.end(),
                      [](const auto& p, const auto& q) { return p.command == q.command && p.bytes == q.bytes; });
  };
  const auto voltages = [](const std::vector<EpdBus::Write>& x) {
    unsigned n = 0;
    for (const auto& w : x) n += w.command == 0x01 || w.command == 0x82;
    return n;
  };
  const Step off = run(0), white = run(PanelDriver::TRIAL_CLEAN_FROM_WHITE), held = run(PanelDriver::TRIAL_TURN_CHANGED_ONLY);
  assert(same(run(PanelDriver::TRIAL_X3_BALANCED).half, off.half));
  // From white: the Half's first OLD plane, and only that.
  assert(same(white.uiFast, off.uiFast) && same(white.turn, off.turn) && white.half.size() == off.half.size());
  unsigned differs = 0;
  for (size_t i = 0; i < off.half.size(); ++i) {
    if (off.half[i].bytes == white.half[i].bytes) continue;
    ++differs;
    assert(white.half[i].command == 0x10 && white.half[i].bytes == Bytes(60000, 0xFF));
  }
  assert(differs == 1);
  // Reader turns: five tables more, nothing on other screens; ZHX 0x67-0x69 keep their own waveform.
  assert(same(held.half, off.half) && same(held.uiFast, off.uiFast));
  const bool zhx = !uc8179 && BoardConfig::ACTIVE.displayControllerVariant >= 0x67 &&
                   BoardConfig::ACTIVE.displayControllerVariant <= 0x69;
  assert(zhx ? same(held.turn, off.turn) : held.turn.size() == off.turn.size() + 5);
  for (const Step* s : {&white, &held})
    assert(voltages(s->half) == voltages(off.half) && voltages(s->turn) == voltages(off.turn));

  // The white clean the firmware can add before the sleep picture (panel_trials::AddedClean): the bit set for that one
  // refresh. White over a white OLD plane, then the picture's Half byte for byte as without any of this.
  Driver d;
  EpdBus bus;
  d.begin(bus);
  d.display(bus, a.data(), nullptr, RefreshMode::Full, false);
  d.setPanelTrials(PanelDriver::TRIAL_CLEAN_FROM_WHITE);
  bus.clear();
  d.display(bus, Bytes(48000, 0xFF).data(), nullptr, RefreshMode::Half, false);
  unsigned planes = 0;
  for (const auto& w : bus.writes)
    if (w.command == 0x10 || w.command == 0x13) ++planes, assert(w.bytes == Bytes(60000, 0xFF));
  assert(planes == 3);  // OLD and NEW, then OLD again as the next refresh's baseline
  d.setPanelTrials(0);
  bus.clear();
  d.display(bus, b.data(), nullptr, RefreshMode::Half, false);
  assert(same(bus.writes, off.half));
}

int main(int argc, char** argv) {
  if (argc > 1 && std::strcmp(argv[1], "onepage") == 0) {
    testOnePage();
    std::puts("OnePage Osptek init, partial refresh, power state and grayscale cleanup passed");
    return 0;
  }
  if (argc > 1 && std::strcmp(argv[1], "metalio") == 0) {
    testMetalio();
    std::puts("Metalio refresh, temperature, grayscale fallback and async power-down passed");
    return 0;
  }
  if (argc > 1) {
    testStickyAbsolute();
    std::puts("Sticky absolute capability, activation, power-down and B/W recovery passed");
    return 0;
  }
  testPinnedSessions();
  testChangedAreaRefresh();
  testUc8179ChangedOnly();
  for (auto board : {BoardConfig::Board::XteinkX4, BoardConfig::Board::XteinkX4Pro}) {
    BoardConfig::ACTIVE.board = board;
    for (uint8_t variant : {0x02, 0x67, 0x68, 0x69}) {
      BoardConfig::ACTIVE.displayControllerVariant = variant;
      testPanelTrials<Uc8179Driver>();
      testPanelTrials<Uc8279X4Driver>();
    }
  }
  BoardConfig::ACTIVE = {};
  testTextWaveforms();
  testLegacyTextStrips<Uc8179Driver>();
  testLegacyTextStrips<Uc8279X4Driver>();
  testTextAaCharge();
  for (auto board : {BoardConfig::Board::XteinkX4Pro, BoardConfig::Board::XteinkX4Classic}) {
    BoardConfig::ACTIVE.board = board;
    testOnePassText<Ssd1677Driver>();
    testOnePassText<Uc8179Driver>();
    testTextAaAllocationFailure<Ssd1677Driver>();
    testTextAaAllocationFailure<Uc8179Driver>();
    testTextAaAllocationFailure<Uc8279X4Driver>();
    for (uint8_t variant : {0x02, 0x03, 0x67, 0x68, 0x69}) {
      BoardConfig::ACTIVE.displayControllerVariant = variant;
      testOnePassText<Uc8279X4Driver>();
    }
  }
  // The board is still the X4 Classic here.
  BoardConfig::ACTIVE.displayControllerVariant = 0;
  testUc8179ClearsRecentInk();
  testStockTextPolicy<Uc8179Driver>();
  testClassicLongReading<Uc8179Driver>();
  for (uint8_t variant : {0x02, 0x41, 0x68}) {
    BoardConfig::ACTIVE.displayControllerVariant = variant;
    testStockTextPolicy<Uc8279X4Driver>();
    testUc8279X4LeavingReaderHalf();
    testClassicLongReading<Uc8279X4Driver>();
  }
  BoardConfig::ACTIVE.displayControllerVariant = 0x69;  // as the last variant above left it
  BoardConfig::ACTIVE.board = BoardConfig::Board::XteinkX4Pro;
  testDeferredGrayBase();
  testDeferredGrayFacadeUsesCurrentDrawFrame();
  testGrayscaleWindowBounds();
  testUc8179GrayShadeSplit();
  testUc8279X4WaveformSelection();
  testDirectSleep<Uc8179Driver>();
  testDirectSleep<Uc8279X4Driver>();
  testUltraChipAbsolute<Uc8179Driver>(true, 0, false);
  for (uint8_t variant : {0x02, 0x68, 0x69}) {
    BoardConfig::ACTIVE.displayControllerVariant = variant;
    testUltraChipAbsolute<Uc8279X4Driver>(false, 120, true);
  }
  testAbsolutePipeline();
  testCapabilities();
  testStream<Uc8179Driver>(true, 0);
  testStream<Uc8279X4Driver>(false, 120);
  testSsd();
  testAsyncFrame<Uc8179Driver>();
  testAsyncFrame<Uc8279X4Driver>();
#ifndef EINK_DISPLAY_SINGLE_BUFFER_MODE
  testGrayCleanupBaseline();
#endif
  std::puts("Pro plane bytes, transaction counts, clean refreshes, power state and async frame ownership passed");
}
