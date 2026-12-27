#include <cassert>
#include <iostream>
#include <vector>
#include "driver/Uc8279Driver.h"
#include "lut/Uc8279X3Luts.h"

// Net source frames (VSH minus VSL) a pixel gets from one LUT row. These are
// counts from the table bytes, not a measurement of panel charge.
static long netFrames(const std::vector<uint8_t>& row) {
  long net = 0;
  for (size_t g = 0; g + 5 <= row.size(); g += 7)
    for (size_t k = 1; k <= 4; ++k) {
      const long frames = row[g + k] & 0x3F;
      net += row[g] * ((row[g + k] >> 6) == 1 ? frames : (row[g + k] >> 6) == 2 ? -frames : 0);
    }
  return net;
}

// Net frames for bit `mask` of plane byte 0 over DRFs [from, end).
static long ledger(const freeink::EpdBus& bus, size_t from, uint8_t mask) {
  long net = 0;
  for (size_t i = from; i < bus.drfs.size(); ++i) {
    const auto& r = bus.drfs[i];
    const bool o = r.oldByte & mask, n = r.newByte & mask;  // 1 = white
    net += netFrames(r.rows[o && n ? 1 : n ? 2 : o ? 3 : 4]);
  }
  return net;
}

struct Net {
  long black, white;  // net frames of a pixel that is black ink / white paper on the page
};

// xteink-pokemon: ten trips of waking to one page and going to deep sleep under a `sleepByte` screen, with a Direct
// gray image opened and left in each trip if asked.
static Net sleepTrips(uint8_t trials, uint8_t sleepByte, bool image) {
  using namespace freeink;
  constexpr size_t n = 792 / 8 * 528;
  EpdBus b;
  Uc8279Driver d;
  std::vector<uint8_t> page(n, 0x0F), sleep(n, sleepByte), lsb(n, 0xAA), msb(n, 0xCC);
  d.setPanelTrials(trials);
  for (int trip = 0; trip < 10; ++trip) {
    d.begin(b);
    d.display(b, page.data(), nullptr, RefreshMode::Fast, false);
    if (image) {
      d.beginGrayscale(b, page.data(), GrayscaleMode::Direct, RefreshMode::Half, false);
      d.copyGrayscaleLsb(b, lsb.data());
      d.copyGrayscaleMsb(b, msb.data());
      d.displayGray(b, page.data(), false, nullptr, true);
      d.display(b, page.data(), nullptr, RefreshMode::Fast, false);
    }
    d.display(b, sleep.data(), nullptr, RefreshMode::Half, true);
    d.deepSleep(b);
  }
  return {ledger(b, 0, 0x80), ledger(b, 0, 0x01)};
}

// xteink-pokemon: a page shown again and again after a Direct gray image, awake.
static Net imageTrips(uint8_t trials) {
  using namespace freeink;
  constexpr size_t n = 792 / 8 * 528;
  EpdBus b;
  Uc8279Driver d;
  std::vector<uint8_t> page(n, 0x0F), lsb(n, 0xAA), msb(n, 0xCC);
  d.setPanelTrials(trials);
  d.begin(b);
  d.display(b, page.data(), nullptr, RefreshMode::Full, false);
  const size_t trips = b.drfs.size();
  for (int trip = 0; trip < 6; ++trip) {
    d.beginGrayscale(b, page.data(), GrayscaleMode::Direct, RefreshMode::Half, false);
    d.copyGrayscaleLsb(b, lsb.data());
    d.copyGrayscaleMsb(b, msb.data());
    d.displayGray(b, page.data(), true, nullptr, true);
    const auto before = b.refreshes;
    d.display(b, page.data(), nullptr, RefreshMode::Full, false);
    assert(b.refreshes == before + (trials ? 1 : 2) && b.newPlane == page && b.oldPlane == page);
  }
  return {ledger(b, trips, 0x80), ledger(b, trips, 0x01)};
}

// xteink-pokemon: a text page, a Direct gray image, another page, then (if asked) a third page straight after it; whole
// screens of `first`, `next` and `last`. Net frames of one pixel from the first paint on.
static long imageBetween(uint8_t trials, uint8_t first, uint8_t next, const uint8_t* last = nullptr) {
  using namespace freeink;
  constexpr size_t n = 792 / 8 * 528;
  EpdBus b;
  Uc8279Driver d;
  std::vector<uint8_t> page(n, first), lsb(n, 0xAA), msb(n, 0xCC);
  const auto show = [&](uint8_t value) {
    page.assign(n, value);
    d.display(b, page.data(), nullptr, RefreshMode::Half, false);
  };
  d.setPanelTrials(trials);
  d.begin(b);
  show(first);
  d.beginGrayscale(b, page.data(), GrayscaleMode::Direct, RefreshMode::Half, false);
  d.copyGrayscaleLsb(b, lsb.data());
  d.copyGrayscaleMsb(b, msb.data());
  d.displayGray(b, page.data(), true, nullptr, true);
  show(next);
  if (last) show(*last);
  return ledger(b, 0, 0x80);
}

// xteink-pokemon: TRIAL_X3_BALANCED: a gray image opened and left while awake adds no net drive if the same page comes
// back, and sleep / wake trips stay as they are without it. (Without it, the images' one-way drive of white pixels happens to cancel that of a black
// sleep screen, so in that one mix the white pixel ends with more net drive with the trial on: what the sleep leaves.)
static void testBalanced() {
  constexpr uint8_t on = freeink::PanelDriver::TRIAL_X3_BALANCED;
  const auto compare = [&](const char* what, Net off, Net trial) {
    std::cout << what << ": black / white pixel " << off.black << " / " << off.white << " off, " << trial.black
              << " / " << trial.white << " on" << std::endl;
  };
  const Net images = imageTrips(on);
  compare("6 gray image trips awake", imageTrips(0), images);
  assert(images.black == 0 && images.white == 0);
  // Another page after the image: what the page before left on a pixel is not paid back with the trial on.
  constexpr uint8_t white = 0xFF, black = 0x00;
  const long erasedOff = imageBetween(0, black, white), erasedOn = imageBetween(on, black, white);
  const long inkedOff = imageBetween(0, white, black, &white), inkedOn = imageBetween(on, white, black, &white);
  std::cout << "black, image, white: " << erasedOff << " off, " << erasedOn << " on" << std::endl
            << "white, image, black, white: " << inkedOff << " off, " << inkedOn << " on" << std::endl;
  assert(erasedOff == 0 && erasedOn == 26);
  assert(inkedOff == 26 && inkedOn == -26);
  for (uint8_t sleep : {0xFF, 0x00}) {
    const char* screen = sleep ? "white" : "black";
    const Net off = sleepTrips(0, sleep, false), trial = sleepTrips(on, sleep, false);
    const Net imagesOff = sleepTrips(0, sleep, true), imagesTrial = sleepTrips(on, sleep, true);
    std::cout << screen << " sleep screen, ";
    compare("10 trips", off, trial);
    std::cout << screen << " sleep screen, ";
    compare("10 trips with a gray image", imagesOff, imagesTrial);
    assert(trial.black == off.black && trial.white == off.white);
    assert(imagesTrial.black == off.black && imagesTrial.white == off.white);
  }
}

// xteink-pokemon: everything the X3's UC8279d driver sends over one long session, as one hash.
static uint64_t sessionHash() {
  using namespace freeink;
  constexpr size_t n = 792 / 8 * 528;
  EpdBus bus;
  Uc8279Driver d;
  std::vector<uint8_t> a(n, 0x88), b(n, 0x3C), lsb(n, 0xAA), msb(n, 0xCC);
  const auto gray = [&](GrayscaleMode mode) {
    d.beginGrayscale(bus, a.data(), mode, RefreshMode::Half, false);
    d.copyGrayscaleLsb(bus, lsb.data());
    d.copyGrayscaleMsb(bus, msb.data());
    d.displayGray(bus, a.data(), false, nullptr, mode != GrayscaleMode::Overlay);
    d.cleanupGrayscaleBuffers(bus, a.data());
  };
  d.begin(bus);
  d.display(bus, a.data(), nullptr, RefreshMode::Fast, false);
  d.display(bus, b.data(), nullptr, RefreshMode::Fast, true);
  d.display(bus, a.data(), nullptr, RefreshMode::Fast, false);
  d.display(bus, b.data(), nullptr, RefreshMode::Half, false);
  for (auto mode : {GrayscaleMode::Overlay, GrayscaleMode::Absolute, GrayscaleMode::Direct}) {
    gray(mode);
    d.display(bus, b.data(), nullptr, RefreshMode::Fast, false);
    gray(mode);
    d.display(bus, b.data(), nullptr, RefreshMode::Full, false);
  }
  d.requestResync(1);
  d.display(bus, a.data(), nullptr, RefreshMode::Fast, false);
  d.deepSleep(bus);
  d.begin(bus);
  d.display(bus, b.data(), nullptr, RefreshMode::Fast, false);
  return bus.hash;
}

int main() {
  testBalanced();
  // The bytes this panel got before 2026-12-26.
  const uint64_t session = sessionHash();
  if (session != 0xfb1b7019b7b5b9b5) std::cout << std::hex << "session 0x" << session << std::dec << std::endl;
  assert(session == 0xfb1b7019b7b5b9b5);
  using namespace freeink;
  // V6.5.5 includes the control tail of the fifth group even with zero drive durations.
  for (const auto& row : kUc8279X3_Xth4) {
    assert(row[28] == 1 && row[33] == 1 && row[34] == 1);
    for (unsigned i = 29; i < 33; ++i) assert(row[i] == 0);
  }
  constexpr size_t n = 792 / 8 * 528;
  EpdBus bus;
  Uc8279Driver driver;
  std::vector<uint8_t> bw(n, 0x88), lsb(n, 0xAA), msb(n, 0xCC);
  assert(driver.grayscaleCapabilities(GrayscaleMode::Absolute).supported());
  assert(driver.grayscaleCapabilities().stripUploads && !driver.grayscaleCapabilities().asyncBase);
  driver.begin(bus);
  driver.displayGrayscaleBase(bus, bw.data(), RefreshMode::Half, false);
  driver.copyGrayscaleLsb(bus, lsb.data());
  driver.copyGrayscaleMsb(bus, msb.data());
  // Inputs are passed unchanged regardless of gray-pixel coverage.
  assert(bus.oldPlane == lsb && bus.newPlane == msb);
  driver.displayGray(bus, bw.data(), false, nullptr, false);
  assert(bus.rawRegisters == std::vector<uint8_t>({0x20, 0x23, 0x22, 0x21, 0x24}));
  assert(bus.lastBank == std::vector<uint8_t>(kUc8279X3_XtfAa[0], kUc8279X3_XtfAa[0] + 49));

  for (bool turnOff : {false, true}) {
    driver.displayGrayscaleBase(bus, bw.data(), RefreshMode::Half, false);
    driver.copyGrayscaleLsb(bus, lsb.data());
    driver.copyGrayscaleMsb(bus, msb.data());
    driver.displayGray(bus, bw.data(), turnOff, nullptr, true);
    assert(bus.rawRegisters == std::vector<uint8_t>({0x20, 0x24, 0x22, 0x23, 0x21}));
    assert(bus.lastBank == std::vector<uint8_t>(kUc8279X3_Xth4[0], kUc8279X3_Xth4[0] + 49));
    // Cleanup must not clear the required physical rebase after an absolute pass.
    driver.cleanupGrayscaleBuffers(bus, bw.data());
    driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, true);
    assert(bus.oldPlane == bw && bus.newPlane == bw);
    assert(bus.lastBwBank == std::vector<uint8_t>(kUc8279X3_BwGc[0]+1, kUc8279X3_BwGc[0]+43));
  }
  for (auto fallback : {RefreshMode::Half, RefreshMode::Fast}) {
    const auto before = bus.refreshes;
    driver.beginGrayscale(bus, bw.data(), GrayscaleMode::Direct, fallback, false);
    driver.copyGrayscaleLsb(bus, lsb.data());
    driver.copyGrayscaleMsb(bus, msb.data());
    assert(bus.refreshes == before);
    assert(bus.oldPlane == lsb && bus.newPlane == msb);
    driver.displayGray(bus, bw.data(), false, nullptr, true);
    assert(bus.refreshes == before + 1);
    assert(bus.lastBank == std::vector<uint8_t>(kUc8279X3_Xth4[0], kUc8279X3_Xth4[0] + 49));
    driver.cleanupGrayscaleBuffers(bus, bw.data());
    driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, true);
    assert(bus.oldPlane == bw && bus.newPlane == bw);
  }
  driver.deepSleep(bus);
  driver.begin(bus);
  driver.display(bus, bw.data(), nullptr, RefreshMode::Fast, false);
  assert(bus.oldPlane == bw && bus.newPlane == bw);
  std::cout << "PASS: UC8279 overlay/absolute LUT mapping, unchanged planes, cleanup and wake\n";
}
