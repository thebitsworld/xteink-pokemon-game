// The FreeInkDisplay driver of the Metalio Plus (EpdiyLcdDriver) over the real glue, the real
// epdiy core and the virtual glass of virtual_panel.c:
//
//   gray    a gray commit runs the profile of its base: Fast the page turn (GL16V), Half and Full the
//           clean table (GC16 48), so anti-aliased pages get the reader's clean pass
//   wake    the wake hook through the driver: epdiyLcdRebuildNext() after begin, then the sleep
//           screen drawn again with the same driver calls. A match drives nothing and the next
//           page turns from the glass with GL16V, every pixel netting its row old -> new; a rebuilt
//           screen one pixel off is refused and the next push runs blind; a B/W sleep screen
//           through display() the same way
//
// Built by run.sh against FreeInkDisplay's pro_stubs, in a copy of the driver's include tree.
#include <BoardConfig.h>

#include <cstdio>
#include <cstring>

#include "src/driver/EpdiyLcdDriver.h"

extern "C" {
#include "e0470_epaper_waveform.h"
#include "epdiy.h"
#include "virtual_panel.h"
}

extern "C" int esp_rom_printf(const char* format, ...) {
  (void)format;
  return 0;
}

namespace freeink {
bool railsOk() { return true; }
void railsOff() {}
// metalioPlusEpdiyConfig() (BoardMetalioPlus.cpp), power hooks doing nothing.
const EpdiyLcdConfig& testEpdiyConfig() {
  static const EpdiyLcdConfig cfg = {{8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1},
                                     16, 40, 4, 17, 35, 8, 20, {9, 4, 10, 60}, 32,
                                     {&railsOk, &railsOk, &railsOff, nullptr}, 18, 19, true};
  return cfg;
}
}  // namespace freeink

namespace {

constexpr int W = VP_W, H = VP_H;
int failures = 0;

void check(bool ok, const char* test, const char* what) {
  std::printf("%s %s: %s\n", ok ? "  ok  " : "  FAIL", test, what);
  if (!ok) ++failures;
}

// xteink-pokemon: what the glue drives (EpdiyLcd.cpp waveformFor): GC16 48 for a clean or full push, GL16V for a
// page turn. The names stay from the self-built tables they stood for; those were run-class tables (net Φ(new) -
// Φ(old)), these are not, so a pixel is checked against the net of the row it ran.
const EpdWaveformPhases* clean() { return e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GC16); }
const EpdWaveformPhases* a3() { return e0470_waveform_phases(&E0470_GL16V_WAVEFORM, MODE_GL16); }

int rowNet(const EpdWaveformPhases* table, int to, int from) {
  int net = 0;
  for (int f = 0; f < table->phases; ++f) {
    const int a = e0470_phase_action(table, f, to, from);
    net += a == 1 ? 1 : a == 2 ? -1 : 0;
  }
  return net;
}

// A gray page in the native frame: base (set = white), LSB plane (level 6 on the Plus), MSB alone (level 8).
struct Page {
  uint8_t base[W / 8 * H], lsb[W / 8 * H], msb[W / 8 * H];
  int8_t want[H][W];
  void make(int shift) {
    std::memset(base, 0xFF, sizeof(base)), std::memset(lsb, 0, sizeof(lsb)), std::memset(msb, 0, sizeof(msb));
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        const int band = (y + shift) / 38 % 4, col = (x + 3 * shift) / 64 % 5;
        const int level = col == 4 ? 15 : band == 0 ? 0 : band == 1 ? 6 : band == 2 ? 8 : 15;
        set(x, y, level);
      }
  }
  void set(int x, int y, int level) {
    const int i = y * (W / 8) + x / 8;
    const uint8_t m = static_cast<uint8_t>(0x80 >> (x % 8));
    base[i] = static_cast<uint8_t>(level == 15 ? base[i] | m : base[i] & ~m);
    lsb[i] = static_cast<uint8_t>(level == 6 ? lsb[i] | m : lsb[i] & ~m);
    msb[i] = static_cast<uint8_t>(level == 8 ? msb[i] | m : msb[i] & ~m);
    want[y][x] = static_cast<int8_t>(level);
  }
};

freeink::EpdBus g_bus;

// The calls FreeInkDisplay makes for a combined gray page (displayGrayscaleBase, the two planes,
// displayGray).
bool drawGray(freeink::PanelDriver& d, const Page& p, freeink::RefreshMode base, const EpdWaveformPhases* expect) {
  vp_expect(expect);
  d.displayGrayscaleBase(g_bus, p.base, base, false);
  d.copyGrayscaleLsb(g_bus, p.lsb);
  d.copyGrayscaleMsb(g_bus, p.msb);
  d.displayGray(g_bus, p.lsb, false, nullptr, false);
  return d.displayCommitted();
}

int wrongLevels(const Page& p) {
  int n = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) n += vp_level(x, y) != p.want[y][x];
  return n;
}

// Pixels whose net since vp_net_reset() is not `table`'s row from -> to (0 for an undriven pixel).
int offRow(const Page& from, const Page& to, const EpdWaveformPhases* table) {
  int n = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x)
      n += vp_net(x, y) != (vp_driven(x, y) ? rowNet(table, to.want[y][x], from.want[y][x]) : 0);
  return n;
}

Page g_a, g_b, g_c;

void gray(freeink::PanelDriver& d) {
  const char* t = "gray";
  g_a.make(0), g_b.make(5), g_c.make(11);
  check(drawGray(d, g_a, freeink::RefreshMode::Full, clean()) && wrongLevels(g_a) == 0, t,
        "first page (Full base, after the blind clear) on the glass");
  struct Case {
    freeink::RefreshMode base;
    const Page* page;
    const EpdWaveformPhases* table;
    const char* what;
  } cases[] = {
      {freeink::RefreshMode::Fast, &g_b, a3(), "Fast base: the gray commit runs the page turn (GL16V)"},
      {freeink::RefreshMode::Half, &g_c, clean(), "Half base: the gray commit runs the clean table"},
      {freeink::RefreshMode::Full, &g_a, clean(), "Full base: the gray commit runs the clean table"},
  };
  const Page* from = &g_a;
  for (const Case& c : cases) {
    vp_net_reset();
    const bool ok = drawGray(d, *c.page, c.base, c.table);
    const int wrong = wrongLevels(*c.page), off = offRow(*from, *c.page, c.table);
    std::printf("  %s: %d phases, %d pixels wrong, %d off their row\n", c.what, vp_last_frames(), wrong, off);
    check(ok && vp_last_frames() == c.table->phases && wrong == 0 && off == 0, t, c.what);
    from = c.page;
  }
}

void wake(freeink::PanelDriver& d) {
  const char* t = "wake";
  static Page sleepScreen, offByOne;
  sleepScreen.make(23);
  check(drawGray(d, sleepScreen, freeink::RefreshMode::Full, clean()), t, "gray sleep screen through the driver");
  d.deepSleep(g_bus);

  d.begin(g_bus);
  int updates = vp_updates();
  check(freeink::epdiyLcdRebuildNext(), t, "epdiyLcdRebuildNext() right after begin");
  check(drawGray(d, sleepScreen, freeink::RefreshMode::Full, clean()), t, "the same calls rebuild it: taken");
  check(vp_updates() == updates, t, "the rebuild drives nothing");
  vp_net_reset();
  check(drawGray(d, g_b, freeink::RefreshMode::Full, a3()), t, "first page after the wake (Full base)");
  const int wrong = wrongLevels(g_b), off = offRow(sleepScreen, g_b, a3());
  std::printf("  wake turn: %d phases, %d pixels wrong, %d off their row sleep screen -> new\n", vp_last_frames(), wrong,
              off);
  check(vp_last_frames() == a3()->phases && wrong == 0 && off == 0, t,
        "it turns with GL16V from the levels on the glass");

  check(drawGray(d, sleepScreen, freeink::RefreshMode::Full, clean()), t, "sleep screen again");
  d.deepSleep(g_bus);
  offByOne = sleepScreen;
  offByOne.set(600, 300, offByOne.want[300][600] == 15 ? 0 : 15);
  d.begin(g_bus);
  updates = vp_updates();
  uint32_t blind0, mismatch0, blind, mismatch;
  freeink::epdiyLcdWakeCounts(&blind0, &mismatch0);
  check(freeink::epdiyLcdRebuildNext(), t, "epdiyLcdRebuildNext()");
  check(!drawGray(d, offByOne, freeink::RefreshMode::Full, clean()), t, "a rebuilt screen one pixel off is refused");
  check(vp_updates() == updates, t, "and drives nothing");
  check(drawGray(d, g_c, freeink::RefreshMode::Fast, clean()) && wrongLevels(g_c) == 0, t,
        "the next page runs blind (clear, then the clean table)");
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  check(blind == blind0 + 1 && mismatch == mismatch0 + 1, t, "the blind pass and the refused rebuild are counted");

  // A black and white sleep screen through display(), as the app's kept sleep frame would go back.
  static Page bw;
  bw.make(0);
  std::memset(bw.lsb, 0, sizeof(bw.lsb)), std::memset(bw.msb, 0, sizeof(bw.msb));
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x)
      if (bw.want[y][x] != 0 && bw.want[y][x] != 15) bw.set(x, y, 15);
  vp_expect(clean());
  d.display(g_bus, bw.base, nullptr, freeink::RefreshMode::Full, false);
  check(d.displayCommitted() && wrongLevels(bw) == 0, t, "B/W sleep screen through display()");
  d.deepSleep(g_bus);
  d.begin(g_bus);
  updates = vp_updates();
  check(freeink::epdiyLcdRebuildNext(), t, "epdiyLcdRebuildNext()");
  d.display(g_bus, bw.base, nullptr, freeink::RefreshMode::Full, false);
  check(d.displayCommitted() && vp_updates() == updates, t, "the same display() call rebuilds it: taken, nothing driven");
  vp_net_reset();
  check(drawGray(d, g_b, freeink::RefreshMode::Fast, a3()) && wrongLevels(g_b) == 0 && offRow(bw, g_b, a3()) == 0, t,
        "the next page turns from it with GL16V, 0 pixels off their row");
}

}  // namespace

int main() {
  BoardConfig::ACTIVE.displayWidth = W;
  BoardConfig::ACTIVE.displayHeight = H;
  vp_reset(18, 19);
  freeink::PanelDriver& d = freeink::epdiyLcdDriver();
  d.begin(g_bus);
  gray(d);
  wake(d);
  d.deepSleep(g_bus);
  if (failures) {
    std::printf("driver over the virtual panel: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("driver over the virtual panel: ok\n");
  return 0;
}
