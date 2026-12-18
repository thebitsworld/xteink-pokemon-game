// End-to-end draws through the EpdiyLcd glue and the real epdiy core onto the
// virtual glass in virtual_panel.c: what reaches the 8-bit bus, phase by phase, is read
// back the way the vendor firmware drives this panel and compared with the page.
//
//   orientation  begin drives nothing; the first draw is the blind clear, then a portrait page
//                (corners, border, 1 px grid) rotated as the app does
// xteink-pokemon: the glue drives the manufacturer's tables now (GL16V for every partial push, GC16 48 for a clean
// or full one; EpdiyLcd.cpp waveformFor). They are not run-class tables, so through the glue a pixel is checked against
// the net of the table row it ran (rowNet), not against Φ; the self-built A3 and clean tables keep their Φ checks
// through the core (a3grid, test_g1.c).
//
//   gl16         page A (Full), then B as a page turn (Fast, GL16V) and as a clean pass (Half, GC16)
//   partial      one rectangle changes; a page turn drives nothing outside it, a clean pass the whole panel
//   gray4        epdiyLcdDrawGray's four tones land where the planes put them
//   patch        epdiyLcdSetGrayPatches: 16-level patches at even and odd columns and over the edge, laid by the next
//                grey push under the clean table, not by the one after, nor by a page turn or the first push of a wake
//   door4        epdiyLcdDraw4bpp: the 16-band ladder from white, black's checkerboard and gray 7
//   greydoor     a grey screen through the door as the app sends it: TextTurn runs GL16V over the pixels that
//                changed, Clean GC16 over the whole panel; each push one update, every pixel at its row's net
//   wake         after a sleep the next push starts from the level on the glass: the rebuilt
//                sleep screen when its CRC matches, a blind clear when one pixel differs
//   phigrid      every source -> target of the page turn the glue runs, on the glass: each pixel nets its
//                table row from the level it really had; one extra pulse is 1/256
//   ladder16     16 levels through GC16 in the core, 76 px bands and x % 16 columns
//   a3grid       every source -> target of A3 and of the clean table on a 16 x 16 grid, none
//                unknown, none off Φ
//   chain        (test_virtual_panel --chain) 200 pages, 20 menus, 5 library visits, 10 sleeps and
//                wakes, a clean pass every 15 pages, back to white: every pixel at its level and at its
//                row's net after every pass (the closed loop's net is printed, not checked: the
//                manufacturer's tables are not DC-balanced)
//
// Usage: test_virtual_panel [output dir] | test_virtual_panel --chain; with a directory each test writes its image.
#include <EpdiyLcd.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

extern "C" {
#include "e0470/include/e0470_epaper_waveform.h"
#include "epdiy/src/epd_board.h"
#include "epdiy/src/epd_display.h"
#include "epdiy/src/epd_highlevel.h"
#include "epdiy/src/epdiy.h"
#include "virtual_panel.h"
}
#include "g1_ref_tables.h"

extern "C" int esp_rom_printf(const char* format, ...) {
  (void)format;
  return 0;
}

namespace {

constexpr int W = VP_W, H = VP_H;  // native frame
constexpr int LW = H, LH = W;      // portrait frame the app draws in
constexpr int kXoe = 18, kMode = 19;

int failures = 0;
const char* outDir = nullptr;

bool railsOk() { return true; }
void railsOff() {}

// Values of metalioPlusEpdiyConfig() (BoardMetalioPlus.cpp); the board file needs
// the I2C stack, so the bus part is repeated here. Power hooks do nothing. The prefill
// is 32 unless VIRTUAL_PANEL_PREFILL names another (the board's is 250; run.sh runs both).
const freeink::EpdiyLcdConfig& plusConfig() {
  static const freeink::EpdiyLcdConfig cfg = [] {
    freeink::EpdiyLcdConfig c = {{8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1},
                                 16, 40, 4, 17, 35, 8, 20, {9, 4, 10, 60}, 32,
                                 {&railsOk, &railsOk, &railsOff, nullptr}, kXoe, kMode, true};
    if (const char* p = std::getenv("VIRTUAL_PANEL_PREFILL")) c.prefillLines = static_cast<uint8_t>(std::atoi(p));
    return c;
  }();
  return cfg;
}

// A portrait page, one bool per pixel, true = white.
struct Page {
  bool px[LH][LW];
  void fill(bool white) {
    for (auto& row : px)
      for (bool& p : row) p = white;
  }
  void rect(int x, int y, int w, int h, bool white) {
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i) px[j][i] = white;
  }
};

// GfxRenderer::Portrait (app lib/GfxRenderer/GfxRenderer.cpp rotateCoordinates):
// phyX = y, phyY = panelHeight - 1 - x. The facade bit convention is set = white.
void toPanel(const Page& p, uint8_t* fb) {
  memset(fb, 0, W / 8 * H);
  for (int y = 0; y < LH; ++y) {
    for (int x = 0; x < LW; ++x) {
      if (!p.px[y][x]) continue;
      const int px = y, py = H - 1 - x;
      fb[py * (W / 8) + px / 8] |= static_cast<uint8_t>(0x80 >> (px % 8));
    }
  }
}

void check(bool ok, const char* test, const char* what) {
  std::printf("%s %s: %s\n", ok ? "  ok  " : "  FAIL", test, what);
  if (!ok) ++failures;
}

void save(const char* name) {
  if (outDir == nullptr) return;
  const std::string base = std::string(outDir) + "/" + name;
  if (!vp_write_ppm((base + "_portrait.ppm").c_str(), true) || !vp_write_ppm((base + "_native.ppm").c_str(), false)) {
    std::printf("  could not write %s\n", base.c_str());
  }
}

// Mismatches between the glass (read in the vendor's portrait mapping) and the page.
// When the page does not match, the same count under flips tells which axis broke.
int comparePage(const Page& p, const char* test) {
  int miss[4] = {0, 0, 0, 0}, unknown = 0, firstX = -1, firstY = -1;
  for (int y = 0; y < LH; ++y) {
    for (int x = 0; x < LW; ++x) {
      const int got = vp_level_portrait(x, y);
      if (got == VP_UNKNOWN) ++unknown;
      const bool want[4] = {p.px[y][x], p.px[y][LW - 1 - x], p.px[LH - 1 - y][x], p.px[LH - 1 - y][LW - 1 - x]};
      for (int t = 0; t < 4; ++t) {
        if (got != (want[t] ? 15 : 0)) ++miss[t];
      }
      if (got != (p.px[y][x] ? 15 : 0) && firstX < 0) firstX = x, firstY = y;
    }
  }
  if (miss[0] != 0) {
    std::printf("  %s: %d pixels differ (%d unknown), first at portrait (%d,%d); mirrored X %d, mirrored Y %d, "
                "rotated 180 %d\n",
                test, miss[0], unknown, firstX, firstY, miss[1], miss[2], miss[3]);
  }
  return miss[0];
}

const EpdWaveformPhases* gc16() { return e0470_waveform_phases(&E0470_WAVEFORM, MODE_GC16); }
// xteink-pokemon: what the glue drives (EpdiyLcd.cpp waveformFor): GC16 48 for a clean or full push, GL16V for a
// page turn. The names stay from the self-built tables they stood for.
const EpdWaveformPhases* clean() { return e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GC16); }
const EpdWaveformPhases* a3() { return e0470_waveform_phases(&E0470_GL16V_WAVEFORM, MODE_GL16); }

// xteink-pokemon: the net (+1 black, -1 white per phase) of a table's row to <- from: what a pixel driven on that row
// nets on the glass, whatever the table.
int rowNet(const EpdWaveformPhases* table, int to, int from) {
  int net = 0;
  for (int f = 0; f < table->phases; ++f) {
    const int a = e0470_phase_action(table, f, to, from);
    net += a == 1 ? 1 : a == 2 ? -1 : 0;
  }
  return net;
}

bool draw(const Page& p, freeink::EpdiyLcdRefresh mode, const EpdWaveformPhases* table) {
  static uint8_t fb[W / 8 * H];
  toPanel(p, fb);
  vp_expect(table);
  return freeink::epdiyLcdDraw(fb, mode, false);
}

// Text-like page: rows of black "words" of pseudo-random length.
void textPage(Page& p, unsigned seed) {
  p.fill(true);
  for (int y = 60; y + 24 < LH - 60; y += 36) {
    for (int x = 40; x < LW - 80;) {
      seed = seed * 1103515245u + 12345u;
      const int w = 12 + static_cast<int>((seed >> 16) % 90);
      if (x + w > LW - 40) break;
      p.rect(x, y, w, 22, false);
      x += w + 14;
    }
  }
}

Page g_a, g_b, g_c;

void orientation() {
  const char* t = "orientation";
  check(vp_faults() == 0, t, "bus pins D0..D7 and geometry as the vendor board");
  check(vp_updates() == 0 && vp_level(0, 0) == VP_UNKNOWN, t, "begin drives nothing: the glass keeps its image");

  // Corners carry 1, 2, 3 and 4 blocks (top-left, top-right, bottom-left,
  // bottom-right), the edge a 1 px border, the middle a 1 px checkerboard and
  // 1 px lines.
  Page& p = g_a;
  p.fill(true);
  p.rect(0, 0, LW, 1, false), p.rect(0, LH - 1, LW, 1, false);
  p.rect(0, 0, 1, LH, false), p.rect(LW - 1, 0, 1, LH, false);
  const int s = 24, gap = 8, in = 16;
  for (int i = 0; i < 1; ++i) p.rect(in + i * (s + gap), in, s, s, false);
  for (int i = 0; i < 2; ++i) p.rect(LW - in - s - i * (s + gap), in, s, s, false);
  for (int i = 0; i < 3; ++i) p.rect(in + i * (s + gap), LH - in - s, s, s, false);
  for (int i = 0; i < 4; ++i) p.rect(LW - in - s - i * (s + gap), LH - in - s, s, s, false);
  for (int y = 400; y < 600; ++y)
    for (int x = 200; x < 400; ++x) p.px[y][x] = ((x + y) & 1) != 0;
  for (int x = 100; x < 584; x += 3) p.rect(x, 700, 1, 200, false);
  for (int y = 950; y < 1150; y += 3) p.rect(100, y, 484, 1, false);

  check(draw(p, freeink::EpdiyLcdRefresh::Full, clean()), t, "first draw (blind clear, then Full) reports success");
  check(vp_updates() > 1, t, "the blind clear ran before the page");
  check(vp_last_frames() == clean()->phases, t, "Full sends every phase of the clean table");
  check(comparePage(p, t) == 0, t, "glass in the vendor's portrait mapping equals the page, pixel for pixel");
  check(vp_faults() == 0, t, "no frame while XOE/MODE low, padding lines undriven");
  save("1-orientation");
}

void gl16() {
  const char* t = "gl16";
  textPage(g_b, 7);
  check(draw(g_b, freeink::EpdiyLcdRefresh::Fast, a3()), t, "page turn A -> B (Fast) reports success");
  check(comparePage(g_b, t) == 0, t, "after the page turn (GL16V), the glass shows page B");
  save("2-gl16-a-to-b");
  textPage(g_c, 99);
  check(draw(g_c, freeink::EpdiyLcdRefresh::Half, clean()), t, "clean pass B -> C (Half) reports success");
  check(comparePage(g_c, t) == 0, t, "after the clean pass, the glass shows page C");
  check(draw(g_b, freeink::EpdiyLcdRefresh::Fast, a3()), t, "page turn C -> B");
  check(comparePage(g_b, t) == 0, t, "back on page B");
  check(vp_faults() == 0, t, "no bus faults");
}

void partial() {
  const char* t = "partial";
  struct Case {
    freeink::EpdiyLcdRefresh mode;
    const EpdWaveformPhases* table;
    int x, y, w, h;
    const char* name;
    bool wholePanel;  // xteink-pokemon: Half cleans the whole panel (it left ghosts around the changed lines)
  } cases[] = {
      {freeink::EpdiyLcdRefresh::Fast, a3(), 100, 300, 200, 150, "Fast (GL16V)", false},
      {freeink::EpdiyLcdRefresh::Half, clean(), 333, 801, 97, 211, "Half (GC16)", true},
  };
  for (const Case& c : cases) {
    static Page next;
    next = g_b;
    for (int y = c.y; y < c.y + c.h; ++y)
      for (int x = c.x; x < c.x + c.w; ++x) next.px[y][x] = !next.px[y][x];
    check(draw(next, c.mode, c.table), t, c.name);
    int outside = 0, inside = 0;
    for (int y = 0; y < LH; ++y) {
      for (int x = 0; x < LW; ++x) {
        const bool in = x >= c.x && x < c.x + c.w && y >= c.y && y < c.y + c.h;
        const bool d = vp_driven(y, H - 1 - x);  // portrait (x, y) -> native, app mapping
        (in ? inside : outside) += d;
      }
    }
    std::printf("  %s: driven inside %d of %d, outside %d\n", c.name, inside, c.w * c.h, outside);
    if (c.wholePanel) {
      check(outside == LW * LH - c.w * c.h, t, "every pixel outside the changed rectangle is driven too");
    } else {
      check(outside == 0, t, "no pixel outside the changed rectangle is driven");
    }
    check(inside == c.w * c.h, t, "every pixel of the changed rectangle is driven");
    check(comparePage(next, t) == 0, t, "glass equals the new page, inside and outside");
    g_b = next;
  }
  save("3-partial");
}

void gray4() {
  const char* t = "gray4";
  // Base: white page with a black band; LSB plane = dark, MSB only = light, both = dark.
  static Page base;
  base.fill(true);
  base.rect(0, 100, LW, 200, false);
  static Page lsb, msb;
  lsb.fill(false), msb.fill(false);
  lsb.rect(50, 400, 200, 300, true);
  msb.rect(400, 400, 200, 300, true);
  lsb.rect(50, 800, 200, 200, true), msb.rect(50, 800, 200, 200, true);
  msb.rect(400, 150, 100, 100, true);  // light over the black band
  static uint8_t fb[W / 8 * H], l[W / 8 * H], m[W / 8 * H];
  toPanel(base, fb), toPanel(lsb, l), toPanel(msb, m);
  freeink::epdiyLcdStashBase(fb);
  vp_expect(a3());
  // EpdiyLcdDriver::displayGrayscale commits a non-Full base as TextTurn.
  check(freeink::epdiyLcdDrawGray(l, m, freeink::EpdiyLcdRefresh::TextTurn, false), t, "gray commit succeeds");
  int bad = 0, levels[16] = {};
  for (int y = 0; y < LH; ++y) {
    for (int x = 0; x < LW; ++x) {
      const int want = lsb.px[y][x] ? 6 : msb.px[y][x] ? 8 : base.px[y][x] ? 15 : 0;
      const int got = vp_level_portrait(x, y);
      bad += got != want;
      if (got >= 0) levels[got]++;
    }
  }
  std::printf("  pixels at 0/6/8/15: %d %d %d %d, wrong %d\n", levels[0], levels[6], levels[8], levels[15], bad);
  check(bad == 0, t, "tones 0, 6, 8, 15 exactly where base and planes put them");
  save("4-gray-4-tones");
}

// A level per px of a patch that tells a swapped nibble, a shifted column and a flipped patch apart.
int patchLevel(int i, int j) { return (i * 7 + j * 3 + i / 5) % 16; }

struct PatchSet {
  static constexpr int N = 3;
  freeink::EpdiyLcdPatch p[N];
  uint8_t px[N][64 * 40];
  PatchSet() {
    // Even column; odd column; over the right and bottom edges of the scan frame.
    const uint16_t at[N][4] = {{100, 200, 37, 23}, {301, 400, 40, 31}, {W - 10, H - 5, 20, 12}};
    for (int k = 0; k < N; ++k) {
      p[k] = {at[k][0], at[k][1], at[k][2], at[k][3], px[k]};
      const int stride = (p[k].w + 1) / 2;
      memset(px[k], 0, sizeof(px[k]));
      for (int j = 0; j < p[k].h; ++j)
        for (int i = 0; i < p[k].w; ++i)
          px[k][j * stride + i / 2] |= static_cast<uint8_t>(patchLevel(i, j) << (i % 2 ? 4 : 0));
    }
  }
  // The level the glass should hold at native (x, y) with the patches laid on a page of `page`.
  int at(int x, int y, int page) const {
    for (const auto& q : p)
      if (x >= q.x && x < q.x + q.w && y >= q.y && y < q.y + q.h) return patchLevel(x - q.x, y - q.y);
    return page;
  }
};

int patchMisses(const PatchSet* s, int page) {
  int bad = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) bad += vp_level(x, y) != (s ? s->at(x, y, page) : page);
  return bad;
}

void patch() {
  const char* t = "patch";
  static PatchSet set;
  static Page white;
  white.fill(true);
  static uint8_t fb[W / 8 * H], none[W / 8 * H];
  toPanel(white, fb);
  memset(none, 0, sizeof(none));

  freeink::epdiyLcdSetGrayPatches(set.p, PatchSet::N);
  freeink::epdiyLcdStashBase(fb);
  vp_expect(clean());
  check(freeink::epdiyLcdDrawGray(none, none, freeink::EpdiyLcdRefresh::Half, false), t, "grey push (Half)");
  int bad = patchMisses(&set, 15);
  std::printf("  patches laid: %d px off\n", bad);
  check(bad == 0, t, "even, odd and edge patches on the glass px for px, the page around them as composed");
  save("5-patch-16");

  freeink::epdiyLcdStashBase(fb);
  check(freeink::epdiyLcdDrawGray(none, none, freeink::EpdiyLcdRefresh::Half, false), t, "next grey push, none set");
  check(patchMisses(nullptr, 15) == 0, t, "a push after the one they were set for lays none");

  freeink::epdiyLcdSetGrayPatches(set.p, PatchSet::N);
  freeink::epdiyLcdStashBase(fb);
  vp_expect(a3());
  check(freeink::epdiyLcdDrawGray(none, none, freeink::EpdiyLcdRefresh::TextTurn, false), t, "grey page turn (GL16V)");
  check(patchMisses(nullptr, 15) == 0, t, "a page turn push lays none");
  vp_expect(clean());
  freeink::epdiyLcdStashBase(fb);
  check(freeink::epdiyLcdDrawGray(none, none, freeink::EpdiyLcdRefresh::Half, false), t, "and forgets them");
  check(patchMisses(nullptr, 15) == 0, t, "the push after the page turn lays none either");
}

// The first push of a wake runs the page turn whatever it asks (pushFrame), so a grey page asked as Full lays no patch.
void patchWake() {
  const char* t = "patchWake";
  static PatchSet set;
  static Page sleepScreen, next;
  textPage(sleepScreen, 41);
  textPage(next, 42);
  check(draw(sleepScreen, freeink::EpdiyLcdRefresh::Full, clean()), t, "sleep screen pushed (Full)");
  freeink::epdiyLcdDeepSleep();
  check(freeink::epdiyLcdBegin(plusConfig(), W, H, true), t, "wake: begin");
  check(freeink::epdiyLcdRebuildNext(), t, "rebuild requested");
  check(draw(sleepScreen, freeink::EpdiyLcdRefresh::Full, clean()), t, "the rebuilt sleep screen matches");
  static uint8_t fb[W / 8 * H], none[W / 8 * H];
  toPanel(next, fb);
  memset(none, 0, sizeof(none));
  freeink::epdiyLcdSetGrayPatches(set.p, PatchSet::N);
  freeink::epdiyLcdStashBase(fb);
  vp_expect(a3());
  check(freeink::epdiyLcdDrawGray(none, none, freeink::EpdiyLcdRefresh::Full, false), t, "first grey push of the wake");
  check(vp_last_frames() == a3()->phases, t, "it runs the page turn (GL16V)");
  check(comparePage(next, t) == 0, t, "and lays no patch: the glass is the next page as composed");
}

// The ladder of the glass measurement (16 bands of 76 px, 0..15 left to right on
// the top half, 15..0 on the bottom), pushed through epdiyLcdDraw4bpp over each
// old image the measurement starts from, on each of the door's tables.
int ladderAt(int x, int y) { return y < H / 2 ? x / (W / 16) : 15 - x / (W / 16); }
int checkerAt(int x, int y) { return (x / 76 + y / 171) % 2 ? 15 : 0; }

bool push4(int (*level)(int, int), freeink::EpdiyLcdGray mode, const EpdWaveformPhases* table) {
  static uint8_t fb[W / 2 * H];
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; x += 2) fb[y * W / 2 + x / 2] = static_cast<uint8_t>(level(x, y) | level(x + 1, y) << 4);
  vp_expect(table);
  return freeink::epdiyLcdDraw4bpp(fb, mode, false);
}

int glassMisses(int (*level)(int, int)) {
  int bad = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) bad += vp_level(x, y) != level(x, y);
  return bad;
}

void door4() {
  const char* t = "door4";
  const EpdWaveformPhases* gl = e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GL16);
  const EpdWaveformPhases* gc = e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GC16);
  struct Case {
    const char* name;
    int (*old)(int, int);
    freeink::EpdiyLcdGray mode;
    const EpdWaveformPhases* table;
  } cases[] = {
      {"white -> ladder, GC16", [](int, int) { return 15; }, freeink::EpdiyLcdGray::Gc16, gc},
      {"white -> ladder, GL16", [](int, int) { return 15; }, freeink::EpdiyLcdGray::Gl16, gl},
      {"black -> ladder, GL16", [](int, int) { return 0; }, freeink::EpdiyLcdGray::Gl16, gl},
      {"checkerboard -> ladder, GL16", checkerAt, freeink::EpdiyLcdGray::Gl16, gl},
      {"gray 7 -> ladder, GL16V (the door's TextTurn)", [](int, int) { return 7; }, freeink::EpdiyLcdGray::TextTurn, a3()},
  };
  for (const Case& c : cases) {
    std::printf("  %s\n", c.name);
    check(push4(c.old, freeink::EpdiyLcdGray::Gc16, gc), t, "old image (GC16) reports success");
    check(glassMisses(c.old) == 0, t, "glass holds the old image");
    check(push4(ladderAt, c.mode, c.table), t, "ladder reports success");
    check(vp_last_frames() == c.table->phases, t, "every phase of the table is sent");
    int seen[16] = {}, distinct = 0;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x)
        if (vp_level(x, y) >= 0) seen[vp_level(x, y)] = 1;
    for (int v : seen) distinct += v;
    const int bad = glassMisses(ladderAt);
    std::printf("  %d distinct levels, %d pixels wrong\n", distinct, bad);
    check(distinct == 16 && bad == 0, t, "all 16 levels read back, each in its band");
  }
  check(gl->phases == 48 && gc->phases == 48, t, "GL16 and GC16 are the untrimmed 48-phase tables");
  check(vp_faults() == 0, t, "no bus faults");
  save("6-door-4-bit");
}

// A grey screen of the app (Library): the page tone dithered between 12 and 15, 9 covers of the 16 levels in
// bands that move with g_screen.
int g_screen = 0;
int greyScreenAt(int x, int y) {
  const int c = (x - 40) / 390, r = y / 220;
  if (x >= 40 && c < 3 && (x - 40) % 390 < 320 && y % 220 >= 20 && y % 220 < 180)
    return ((x - 40) % 390 / 20 + g_screen + r * 3 + c) % 16;
  return 12 + ((x & 1) * 2 + (y & 1) * 3) % 4;
}

// Each push is of a screen the glass does not hold, and must be one update: a push the core skipped as
// unchanged cannot pass on the frame count of the push before.
void greydoor() {
  const char* t = "greydoor";
  struct Case {
    const char* name;
    freeink::EpdiyLcdGray mode;
    const EpdWaveformPhases* table;
    bool wholePanel;
  } cases[] = {
      {"turn (TextTurn): GL16V over the pixels that changed", freeink::EpdiyLcdGray::TextTurn, a3(), false},
      {"clean pass (Clean): GC16 over the whole panel", freeink::EpdiyLcdGray::Clean, clean(), true},
  };
  g_screen = 0;
  check(push4(greyScreenAt, freeink::EpdiyLcdGray::TextTurn, a3()) && glassMisses(greyScreenAt) == 0, t,
        "the first grey screen on the glass");
  static int8_t from[H][W];
  for (const Case& c : cases) {
    std::printf("  %s\n", c.name);
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) from[y][x] = static_cast<int8_t>(greyScreenAt(x, y));
    ++g_screen;
    vp_net_reset();
    const int updates = vp_updates();
    check(push4(greyScreenAt, c.mode, c.table), t, "the next screen reports success");
    check(vp_updates() == updates + 1, t, "one update");
    check(vp_last_frames() == c.table->phases, t, "every phase of the table is sent");
    int wrong = 0, off = 0, unchangedDriven = 0, undriven = 0;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        const int a = from[y][x], b = greyScreenAt(x, y);
        wrong += vp_level(x, y) != b;
        off += vp_net(x, y) != (vp_driven(x, y) ? rowNet(c.table, b, a) : 0);
        unchangedDriven += a == b && vp_driven(x, y);
        undriven += !vp_driven(x, y);
      }
    std::printf("  %d phases, %d pixels wrong, %d off their row's net, %d unchanged driven, %d undriven\n",
                vp_last_frames(), wrong, off, unchangedDriven, undriven);
    check(wrong == 0 && off == 0, t, "every pixel at its level and at the net of its row old -> new");
    check(c.wholePanel ? undriven == 0 : unchangedDriven == 0, t,
          c.wholePanel ? "every pixel is driven" : "no unchanged pixel is driven");
  }
  check(vp_faults() == 0, t, "no bus faults");
}

// Pixels whose net since vp_net_reset() is not the net of `table`'s row from -> to (0 for an undriven pixel), the
// pages being portrait B/W.
int offRow(const Page& from, const Page& to, const EpdWaveformPhases* table) {
  int bad = 0;
  for (int y = 0; y < LH; ++y)
    for (int x = 0; x < LW; ++x) {
      const int a = from.px[y][x] ? 15 : 0, b = to.px[y][x] ? 15 : 0;
      const int nx = y, ny = H - 1 - x;  // portrait (x, y) -> native
      bad += vp_net(nx, ny) != (vp_driven(nx, ny) ? rowNet(table, b, a) : 0);
    }
  return bad;
}

// The level each pixel is driven from must be the level on the glass. After a sleep the driver
// knows nothing; the rebuilt sleep screen gives it the levels back, and is taken only when its CRC
// is the recorded one. The next turn must then decode from every pixel's real level and net
// its row old -> new. A driver that assumed white, or took a rebuilt frame that differs from the glass,
// drives some pixels from a level they do not have, and fails here.
void wake() {
  const char* t = "wake";
  static Page sleepScreen, next, offByOne;
  textPage(sleepScreen, 31);
  sleepScreen.rect(150, 300, 380, 500, false);  // a dark cover
  check(draw(sleepScreen, freeink::EpdiyLcdRefresh::Full, clean()), t, "sleep screen pushed (Full)");
  check(comparePage(sleepScreen, t) == 0, t, "the glass holds the sleep screen");
  uint32_t blind0, mismatch0, blind, mismatch;
  freeink::epdiyLcdWakeCounts(&blind0, &mismatch0);
  freeink::epdiyLcdDeepSleep();

  check(freeink::epdiyLcdBegin(plusConfig(), W, H, true), t, "wake: begin");
  int updates = vp_updates();
  check(freeink::epdiyLcdRebuildNext(), t, "rebuild requested");
  check(draw(sleepScreen, freeink::EpdiyLcdRefresh::Full, clean()), t, "the rebuilt sleep screen has the recorded CRC");
  check(vp_updates() == updates, t, "the rebuild drives nothing");
  textPage(next, 32);
  vp_net_reset();
  check(draw(next, freeink::EpdiyLcdRefresh::Full, a3()), t, "first push after the wake (asks for Full)");
  check(vp_last_frames() == a3()->phases, t, "it runs the page turn (GL16V), no clean pass");
  check(comparePage(next, t) == 0, t, "glass shows the new page, every pixel decoded from its real level");
  const int off = offRow(sleepScreen, next, a3());
  std::printf("  %d pixels off their row sleep screen -> new\n", off);
  check(off == 0, t, "every pixel nets its row sleep screen -> new");
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  check(blind == blind0 && mismatch == mismatch0, t, "no blind pass, no rebuild counted as not matching");
  save("8-wake");

  // The sleep screen changes between sleep and wake by one pixel: the driver must not take it.
  check(draw(sleepScreen, freeink::EpdiyLcdRefresh::Full, clean()), t, "sleep screen pushed again");
  freeink::epdiyLcdDeepSleep();
  offByOne = sleepScreen;
  offByOne.px[500][300] = !offByOne.px[500][300];
  check(freeink::epdiyLcdBegin(plusConfig(), W, H, true), t, "wake: begin");
  updates = vp_updates();
  check(freeink::epdiyLcdRebuildNext(), t, "rebuild requested");
  check(!draw(offByOne, freeink::EpdiyLcdRefresh::Full, clean()), t, "a rebuilt frame one pixel off is refused");
  check(vp_updates() == updates, t, "the refused rebuild drives nothing");
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  check(mismatch == mismatch0 + 1, t, "and is counted as a rebuild that did not match");
  check(draw(next, freeink::EpdiyLcdRefresh::Fast, clean()), t, "the next push runs blind");
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  check(blind == blind0 + 1 && vp_updates() > updates + 1, t, "a blind clear ran before it, and is counted");
  check(comparePage(next, t) == 0, t, "glass shows the new page");
}

// The 1 bpp glue never sends levels 1..14 except 3 and 8, so the ladder goes
// through the core directly, on the glue's board after epdiyLcdEnd().
void ladder16() {
  const char* t = "ladder16";
  check(epd_init(epd_current_board(), &E0470_DISPLAY, EPD_OPTIONS_DEFAULT), t, "core re-init on the glue board");
  EpdiyHighlevelState hl = epd_hl_init(&E0470_WAVEFORM);
  epd_poweron();
  vp_expect(nullptr);
  epd_clear();
  uint8_t* fb = epd_hl_get_framebuffer(&hl);
  auto want = [](int x, int y) { return y < H / 2 ? x / (W / 16) : x % 16; };
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; x += 2) fb[y * W / 2 + x / 2] = static_cast<uint8_t>(want(x, y) | want(x + 1, y) << 4);
  }
  vp_expect(gc16());
  check(epd_hl_update_screen_full(&hl, static_cast<EpdDrawMode>(MODE_GC16 | PREVIOUSLY_WHITE), 20) ==
            EPD_DRAW_SUCCESS,
        t, "GC16 full update succeeds");
  epd_poweroff();
  int bad = 0, firstX = -1, firstY = -1, seen[16] = {};
  for (int y = 0; y < H; ++y) {
    for (int x = 0; x < W; ++x) {
      const int got = vp_level(x, y);
      if (got >= 0) seen[got] = 1;
      if (got != want(x, y)) {
        if (firstX < 0) firstX = x, firstY = y;
        ++bad;
      }
    }
  }
  int distinct = 0;
  for (int s : seen) distinct += s;
  std::printf("  %d distinct levels, %d pixels wrong", distinct, bad);
  if (bad) std::printf(" (first native (%d,%d): got %d want %d)", firstX, firstY, vp_level(firstX, firstY),
                       want(firstX, firstY));
  std::printf("\n");
  check(distinct == 16 && bad == 0, t, "all 16 levels, each in its band and in its x % 16 column");
  save("5-ladder-16-levels");
  epd_hl_deinit(&hl);
  epd_deinit();
}

// 16 x 16 grid in the native frame: row band a (42 lines) is the source level, column band
// b (76 px) the target; the 12 lines past the grid stay white.
int gridFrom(int, int y) { return y / 42 < 16 ? y / 42 : 15; }
int gridTo(int x, int y) { return y / 42 < 16 ? x / 76 : 15; }

void fill4(EpdiyHighlevelState& hl, int (*level)(int, int)) {
  uint8_t* fb = epd_hl_get_framebuffer(&hl);
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; x += 2) fb[y * W / 2 + x / 2] = static_cast<uint8_t>(level(x, y) | level(x + 1, y) << 4);
}

// Every source -> target pair of a page-turn table, each pixel read back from the phases it
// received. A row two targets share decodes to VP_UNKNOWN; returns the grid cells that did.
// Cells (from, to) where some pixel does not read back as `to`, or did not net Φ(to) - Φ(from)
// since the last vp_net_reset(), `from` being the level the glass had. Pixels of the 12 lines past
// the 16 x 16 grid count as the cell (15, 15).
int phiOffCells(int (*from)(int, int), int (*to)(int, int), bool off[16][16]) {
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b) off[a][b] = false;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const int a = from(x, y), b = to(x, y);
      const int want = e0470_phi(b, E0470_PHI_K) - e0470_phi(a, E0470_PHI_K);
      if (vp_level(x, y) != b || vp_net(x, y) != want) off[a][b] = true;
    }
  int n = 0;
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b) n += off[a][b];
  return n;
}

// xteink-pokemon: the same against `table`'s row from -> to (0 when undriven) instead of Φ, for the tables the glue
// drives (not run-class tables).
int rowOffCells(int (*from)(int, int), int (*to)(int, int), const EpdWaveformPhases* table, bool off[16][16]) {
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b) off[a][b] = false;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const int a = from(x, y), b = to(x, y);
      const int want = vp_driven(x, y) ? rowNet(table, b, a) : 0;
      if (vp_level(x, y) != b || vp_net(x, y) != want) off[a][b] = true;
    }
  int n = 0;
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b) n += off[a][b];
  return n;
}

void printCells(const char* what, int n, bool off[16][16]) {
  std::printf("  %s: %d/256 cells off", what, n);
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b)
      if (off[a][b]) std::printf(" %d->%d", a, b);
  std::printf("\n");
}

int turnGrid(EpdiyHighlevelState& hl, const EpdWaveform* turn, bool unknownCells[16][16], int* wrong,
             int turnMode = MODE_GL16, bool full = false) {
  fill4(hl, gridFrom);
  epd_hl_waveform(&hl, &E0470_CLEAN_WAVEFORM);
  vp_expect(e0470_waveform_phases(&E0470_CLEAN_WAVEFORM, MODE_GC16));
  const bool clean = epd_hl_update_screen_full(&hl, static_cast<EpdDrawMode>(MODE_GC16 | PREVIOUSLY_WHITE), 20) ==
                     EPD_DRAW_SUCCESS;
  check(clean && glassMisses(gridFrom) == 0, "a3grid", "clean pass puts the 16 source rows on the glass");
  fill4(hl, gridTo);
  epd_hl_waveform(&hl, turn);
  vp_expect(e0470_waveform_phases(turn, turnMode));
  vp_net_reset();
  const EpdDrawMode m = static_cast<EpdDrawMode>(turnMode | PREVIOUSLY_WHITE);
  check((full ? epd_hl_update_screen_full(&hl, m, 20) : epd_hl_update_screen(&hl, m, 20)) == EPD_DRAW_SUCCESS,
        "a3grid", "page turn reports success");
  int unknown = 0;
  *wrong = 0;
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b) unknownCells[a][b] = false;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const int got = vp_level(x, y);
      if (got == VP_UNKNOWN) {
        ++unknown;
        unknownCells[gridFrom(x, y)][gridTo(x, y)] = true;
      } else if (got != gridTo(x, y)) {
        ++*wrong;
      }
    }
  return unknown;
}

// Every source -> target of the page turn the glue runs (the door's TextTurn, the same GL16V as Fast
// and TextTurn), read on the glass from the levels the pixels had.
void phigrid() {
  const char* t = "phigrid";
  bool off[16][16];
  check(push4(gridFrom, freeink::EpdiyLcdGray::TextTurn, a3()) && glassMisses(gridFrom) == 0, t,
        "the 16 source rows on the glass");
  vp_net_reset();
  check(push4(gridTo, freeink::EpdiyLcdGray::TextTurn, a3()), t, "page turn to the 16 targets");
  int n = rowOffCells(gridFrom, gridTo, a3(), off);
  printCells("GL16V through the glue", n, off);
  check(n == 0, t, "0/256 cells off their row, each pixel against the level it had");

  // One more black push in 3 -> 0 of the live table, on its last hold phase: that cell alone is off.
  int hold = a3()->phases - 1;
  while (hold > 0 && e0470_phase_action(a3(), hold, 0, 3) != 0) --hold;
  check(e0470_phase_action(a3(), hold, 0, 3) == 0, t, "3 -> 0 has a hold phase");
  uint8_t* cell = const_cast<uint8_t*>(a3()->luts) + (hold * 16 + 0) * 4 + 3 / 4;
  const uint8_t kept = *cell;
  check(push4(gridFrom, freeink::EpdiyLcdGray::TextTurn, a3()), t, "back to the source rows");
  *cell = static_cast<uint8_t>(kept | 1u << (6 - 2 * (3 % 4)));
  vp_net_reset();
  check(push4(gridTo, freeink::EpdiyLcdGray::TextTurn, a3()), t, "page turn with one pulse added to 3 -> 0");
  *cell = kept;
  n = rowOffCells(gridFrom, gridTo, a3(), off);
  printCells("GL16V with one pulse added", n, off);
  check(n == 1 && off[3][0], t, "one pulse added to 3 -> 0: 1/256, cell 3 -> 0");
  check(push4(gridFrom, freeink::EpdiyLcdGray::TextTurn, a3()), t, "back to the source rows");
}

void a3grid() {
  const char* t = "a3grid";
  check(epd_init(epd_current_board(), &E0470_DISPLAY, EPD_OPTIONS_DEFAULT), t, "core re-init on the glue board");
  EpdiyHighlevelState hl = epd_hl_init(&E0470_CLEAN_WAVEFORM);
  epd_poweron();
  vp_expect(nullptr);
  epd_clear();
  bool cells[16][16];
  int wrong;
  const int unknown = turnGrid(hl, &E0470_A3_WAVEFORM, cells, &wrong);
  std::printf("  A3: %d pixels unknown, %d wrong, %d phases sent\n", unknown, wrong, vp_last_frames());
  check(unknown == 0 && wrong == 0, t, "after one A3 turn every pixel reads back as its target, none unknown");
  check(vp_last_frames() == E0470_A3_FRAMES, t, "every phase of A3 is sent");
  bool off[16][16];
  int n = phiOffCells(gridFrom, gridTo, off);
  printCells("A3 against Φ on the glass", n, off);
  check(n == 0, t, "A3: every pixel nets Φ(to) - Φ(from) of the levels it had, 0/256 cells off");
  save("7-grid-a3");

  // The clean table, over the whole panel as Full drives it: its diagonal is driven too.
  const int cleanUnknown = turnGrid(hl, &E0470_CLEAN_WAVEFORM, cells, &wrong, MODE_GC16, true);
  n = phiOffCells(gridFrom, gridTo, off);
  printCells("clean against Φ on the glass", n, off);
  check(cleanUnknown == 0 && wrong == 0 && n == 0, t, "clean: every pixel reads back, 0/256 cells off Φ");

  // The A+4 draft gives source 0 one row for targets 2 and 3, and one for 7 and 8.
  static uint8_t draft[REF_APLUS4_FRAMES][16][4];
  std::memcpy(draft, ref_aplus4, sizeof(draft));
  static const EpdWaveformPhases draftPhases = {REF_APLUS4_FRAMES, &draft[0][0][0], nullptr};
  static const EpdWaveformPhases* draftRanges[] = {&draftPhases};
  static const EpdWaveformMode draftMode = {5, 1, draftRanges};
  static const EpdWaveformMode* draftModes[] = {&draftMode};
  static const EpdWaveform draftWave = {1, 1, draftModes, E0470_A3_WAVEFORM.temp_intervals};
  const int draftUnknown = turnGrid(hl, &draftWave, cells, &wrong);
  int listed = 0;
  bool onlySource0 = true;
  std::printf("  A+4 draft: %d pixels unknown in cells", draftUnknown);
  for (int a = 0; a < 16; ++a)
    for (int b = 0; b < 16; ++b)
      if (cells[a][b]) {
        std::printf(" %d->%d", a, b);
        ++listed;
        onlySource0 = onlySource0 && a == 0;
      }
  std::printf("\n");
  check(listed == 4 && cells[0][2] && cells[0][3] && cells[0][7] && cells[0][8] && onlySource0, t,
        "the A+4 draft reads VP_UNKNOWN at 0->2, 0->3, 0->7, 0->8 and nowhere else");
  epd_poweroff();
  epd_hl_deinit(&hl);
  epd_deinit();
}

// --- chain: the wiring over a reading session (KE-HOACH-DOT-G 3.5) --------------------------
//
// Native-frame pages as the glue takes them: a 1 bpp base (set = white) and the two selector
// planes of a gray commit (LSB = level 6 on the Plus, MSB alone = level 8). want[] is the level each pixel must
// have after the push.
struct Frame {
  uint8_t base[W / 8 * H], lsb[W / 8 * H], msb[W / 8 * H];
  int8_t want[H][W];
  void clear() {
    std::memset(base, 0xFF, sizeof(base)), std::memset(lsb, 0, sizeof(lsb)), std::memset(msb, 0, sizeof(msb));
    std::memset(want, 15, sizeof(want));
  }
  void set(int x, int y, int level) {  // level 0, 6, 8 or 15
    const int i = y * (W / 8) + x / 8;
    const uint8_t m = static_cast<uint8_t>(0x80 >> (x % 8));
    base[i] = static_cast<uint8_t>(level == 15 ? base[i] | m : base[i] & ~m);
    lsb[i] = static_cast<uint8_t>(level == 6 ? lsb[i] | m : lsb[i] & ~m);
    msb[i] = static_cast<uint8_t>(level == 8 ? msb[i] | m : msb[i] & ~m);
    want[y][x] = static_cast<int8_t>(level);
  }
  void rect(int x, int y, int w, int h, int level) {
    for (int j = y; j < y + h; ++j)
      for (int i = x; i < x + w; ++i) set(i, j, level);
  }
};

unsigned g_seed;
int rnd(int n) { return static_cast<int>((g_seed = g_seed * 1103515245u + 12345u) >> 16) % n; }

// A reading page: lines of black words with an anti-aliased rim of levels 3 and 8.
void readingPage(Frame& f, int k) {
  f.clear();
  g_seed = static_cast<unsigned>(k) * 2654435761u;
  for (int y = 40 + rnd(8); y + 30 < H - 40; y += 40) {
    for (int x = 30; x < W - 60;) {
      const int w = 10 + rnd(70);
      if (x + w > W - 30) break;
      for (int j = y - 1; j <= y + 22; ++j)
        for (int i = x - 1; i <= x + w; ++i)
          f.set(i, j, j == y - 1 || j == y + 22 || i == x - 1 || i == x + w ? (rnd(2) ? 6 : 8) : 0);
      x += w + 10;
    }
  }
}

void menuOver(Frame& f) {  // the action menu: a white box with a black border and 4 items
  f.rect(300, 150, 600, 380, 15);
  f.rect(300, 150, 600, 3, 0), f.rect(300, 527, 600, 3, 0), f.rect(300, 150, 3, 380, 0), f.rect(897, 150, 3, 380, 0);
  for (int i = 0; i < 4; ++i) f.rect(340, 190 + i * 80, 300 + 40 * i, 24, 0);
}

void libraryPage(Frame& f, int k) {  // B/W list
  f.clear();
  for (int i = 0; i < 8; ++i) f.rect(40, 30 + i * 80, 200 + (k * 37 + i * 91) % 700, 30, 0);
}

void sleepPage(Frame& f, int k) {  // B/W cover and title
  f.clear();
  f.rect(300, 80, 600, 420, 0);
  f.rect(320 + (k % 5) * 20, 540, 400, 40, 0);
}

struct ChainStats {
  int passes = 0, badPasses = 0, worstOff = 0, refused = 0, retries = 0, strayRetries = 0, worstResidue = 0;
};

// Charge the phases of an update cut by a scan fault left on each pixel (N058): the glue pushes again at once, blind,
// over the clear, so what the cut update sent before it stopped stays. Real on the glass too; a pass with an injected
// fault is checked on levels only, later passes against their rows on top of it.
int g_residue[H][W];
int g_netBefore[H][W];  // xteink-pokemon: each pixel's net before the pass, and the level it had
int8_t g_levelBefore[H][W];

// One push through the glue, then the glass against want[] and every pixel against the net of the row it ran
// (0 when undriven). underrunRow >= 0 injects a scan
// fault (vp_scan_underrun) in frame `underrunSkip` + 1 of the push: the glue pushes it again blind (the clear, then
// Full, EpdiyLcd.cpp pushWith), so the glass is decoded with the clean table: the clear is uniform and decodes with any.
void pushAndCheck(ChainStats& st, Frame& f, bool gray, freeink::EpdiyLcdRefresh mode, const EpdWaveformPhases* expect,
                  const char* what, int underrunRow = -1, int underrunSkip = 0) {
  const bool inject = underrunRow >= 0;
  if (inject) vp_scan_underrun(underrunSkip, underrunRow);
  vp_expect(inject ? clean() : expect);
  uint32_t f0[3], f1[3];
  freeink::epdiyLcdScanFaults(f0);
  const bool ok = gray ? (freeink::epdiyLcdStashBase(f.base), freeink::epdiyLcdDrawGray(f.lsb, f.msb, mode, false))
                       : freeink::epdiyLcdDraw(f.base, mode, false);
  freeink::epdiyLcdScanFaults(f1);
  const int faults = static_cast<int>(f1[0] + f1[1] + f1[2] - f0[0] - f0[1] - f0[2]);
  if (inject) st.retries += faults == 1 && f1[0] == f0[0] + 1;  // one underrun (kind 0), pushed again
  else st.strayRetries += faults;  // a fault the script did not inject: the fake, or the code, made one
  int wrong = 0, off = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const int b = f.want[y][x];
      wrong += vp_level(x, y) != b;
      const int a = g_levelBefore[y][x];
      int r = vp_net(x, y) - g_netBefore[y][x] - (vp_driven(x, y) ? rowNet(expect, b, a) : 0);
      if (inject) {
        g_residue[y][x] += r;
        if (std::abs(g_residue[y][x]) > st.worstResidue) st.worstResidue = std::abs(g_residue[y][x]);
        r = 0;
      }
      off += r != 0;
      if (std::abs(r) > st.worstOff) st.worstOff = std::abs(r);
      g_netBefore[y][x] = vp_net(x, y);
      g_levelBefore[y][x] = static_cast<int8_t>(b);
    }
  ++st.passes;
  if (!ok || wrong || off || (inject && faults != 1)) {
    if (st.badPasses < 6)
      std::printf("  pass %d (%s): %s, %d pixels not at their level, %d off their row\n", st.passes, what,
                  ok ? "drawn" : "refused", wrong, off);
    ++st.badPasses;
  }
}

int chain() {
  const char* t = "chain";
  static Frame page, other;
  ChainStats st;
  // The glass starts white: the blind clear and a Full white page, then the count starts.
  page.clear();
  vp_expect(clean());
  check(freeink::epdiyLcdDraw(page.base, freeink::EpdiyLcdRefresh::Full, false), t, "first page white (blind)");
  vp_net_reset();
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) g_netBefore[y][x] = 0, g_levelBefore[y][x] = 15;
  int menus = 0, libraries = 0, sleeps = 0, cleans = 0;
  for (int k = 1; k <= 200; ++k) {
    readingPage(page, k);
    const bool cleanPass = k % 15 == 0;
    cleans += cleanPass;
    // N058: a scan fault on a page turn (row 300 of frame 4), and on a clean pass (row 40 of frame 9).
    pushAndCheck(st, page, true, cleanPass ? freeink::EpdiyLcdRefresh::Half : freeink::EpdiyLcdRefresh::TextTurn,
                 cleanPass ? clean() : a3(), cleanPass ? "clean pass" : "page", k == 37 ? 300 : k == 90 ? 40 : -1,
                 k == 37 ? 3 : 8);
    if (k % 10 == 5) {  // open the action menu over the gray page, then close it
      other = page;
      menuOver(other);
      pushAndCheck(st, other, true, freeink::EpdiyLcdRefresh::TextTurn, a3(), "menu open", k == 55 ? 100 : -1, 1);  // N058
      pushAndCheck(st, page, true, freeink::EpdiyLcdRefresh::TextTurn, a3(), "menu close");
      ++menus;
    }
    if (k % 40 == 20) {  // the library and back
      libraryPage(other, k);
      pushAndCheck(st, other, false, freeink::EpdiyLcdRefresh::Fast, a3(), "library", k == 60 ? 600 : -1, 2);  // N058
      pushAndCheck(st, page, true, freeink::EpdiyLcdRefresh::TextTurn, a3(), "back from the library");
      ++libraries;
    }
    if (k % 20 == 0) {  // sleep, wake, rebuild the sleep screen, turn to the page
      sleepPage(other, k);
      pushAndCheck(st, other, false, freeink::EpdiyLcdRefresh::Full, clean(), "sleep screen");
      freeink::epdiyLcdDeepSleep();
      if (!freeink::epdiyLcdBegin(plusConfig(), W, H, true)) return 1;
      const int updates = vp_updates();
      const bool rebuilt = freeink::epdiyLcdRebuildNext() && freeink::epdiyLcdDraw(other.base, freeink::EpdiyLcdRefresh::Full, false);
      if (!rebuilt || vp_updates() != updates) ++st.refused;
      pushAndCheck(st, page, true, freeink::EpdiyLcdRefresh::Full, a3(), "first page after the wake");
      ++sleeps;
    }
  }
  page.clear();
  pushAndCheck(st, page, false, freeink::EpdiyLcdRefresh::Full, clean(), "white page");
  static int hist[4096];
  int nonzero = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const int v = std::abs(vp_net(x, y) - g_residue[y][x]);
      nonzero += v != 0;
      ++hist[v < 4095 ? v : 4095];
    }
  int seen = 0, median = -1, p95 = -1, worst = 0;
  for (int v = 0; v < 4096; ++v) {
    if (!hist[v]) continue;
    seen += hist[v];
    if (median < 0 && seen > W * H / 2) median = v;
    if (p95 < 0 && seen > static_cast<int>(0.95 * (W * H - 1))) p95 = v;
    worst = v;
  }
  uint32_t blind, mismatch;
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  std::printf("  %d pages, %d menus, %d library visits, %d sleeps, %d clean passes: %d passes, %d off; rebuilds "
              "refused %d; blind %u, not matching %u\n",
              200, menus, libraries, sleeps, cleans, st.passes, st.badPasses, st.refused, static_cast<unsigned>(blind),
              static_cast<unsigned>(mismatch));
  std::printf("  closed loop median %d / p95 %d / max %d, %d pixels off 0; largest |R| on the way %d\n", median, p95,
              worst, nonzero, st.worstOff);
  std::printf("  scan faults: %d injected pushed again, %d not injected; largest charge a cut update left %d\n", st.retries,
              st.strayRetries, st.worstResidue);
  check(menus == 20 && libraries == 5 && sleeps == 10 && cleans == 13, t, "the script: 20 menus, 5 library visits, 10 sleeps, 13 clean passes");
  check(st.refused == 0, t, "every wake took the rebuilt sleep screen, driving nothing");
  check(st.retries == 4, t, "4 injected scan faults (page, menu, library, clean pass), each pushed again once");
  check(st.strayRetries == 0, t, "no scan fault the script did not inject");
  check(st.worstResidue > 0, t, "a cut update leaves charge on the glass (the retry cannot know how far it went)");
  check(st.badPasses == 0, t, "after every pass every pixel is at its level and at its row's net");
  // xteink-pokemon: the closed loop above is printed only: GL16V and GC16 48 are not DC-balanced.
  return failures ? 1 : 0;
}

}  // namespace

// xteink-pokemon: the page-turn wipe (epdiyLcdWipeNext) on the real core. The bands start the GL16V turn one after
// another, in the order asked, stepPhases apart; the glass ends on the new page and every pixel nets its own row once,
// as in the plain turn; the turn is longer by the last band's offset.
void wipe() {
  const char* t = "wipe";
  static Page from, to;
  textPage(from, 5);
  check(draw(from, freeink::EpdiyLcdRefresh::Half, clean()), t, "start from a clean page");
  const freeink::EpdiyLcdWipe wipes[] = {
      {freeink::EpdiyLcdWipeAxis::Rows, false, 3, 6},
      {freeink::EpdiyLcdWipeAxis::Rows, true, 3, 6},
      {freeink::EpdiyLcdWipeAxis::Columns, false, 4, 5},
      {freeink::EpdiyLcdWipeAxis::Columns, true, 2, 10},
      // The screen sweep (src/platform/PlusScreenWipe): many narrow bands, a short step apart.
      {freeink::EpdiyLcdWipeAxis::Columns, false, 16, 2},
      {freeink::EpdiyLcdWipeAxis::Rows, true, 12, 3},
      // The diagonal sweep from two corners.
      {freeink::EpdiyLcdWipeAxis::Diagonal, false, 16, 2, false, false},
      {freeink::EpdiyLcdWipeAxis::Diagonal, false, 12, 3, true, true},
      // The default since 2026-12-18: 32 bands 1 phase apart, each direction; 48 diagonal bands (the most).
      {freeink::EpdiyLcdWipeAxis::Columns, true, 32, 1},
      {freeink::EpdiyLcdWipeAxis::Rows, false, 32, 1},
      {freeink::EpdiyLcdWipeAxis::Diagonal, false, 32, 1, true, false},
      {freeink::EpdiyLcdWipeAxis::Diagonal, false, 48, 1, false, true},
      // Back to few bands after the LUT space grew.
      {freeink::EpdiyLcdWipeAxis::Rows, false, 3, 6},
  };
  unsigned seed = 11;
  for (const freeink::EpdiyLcdWipe& w : wipes) {
    textPage(to, seed += 6);
    const bool diagonal = w.axis == freeink::EpdiyLcdWipeAxis::Diagonal;
    const bool columns = diagonal || w.axis == freeink::EpdiyLcdWipeAxis::Columns;
    const int extra = (w.bands - 1) * w.stepPhases;
    char what[96];
    std::snprintf(what, sizeof(what), "%s, %d bands, %d phases apart%s", diagonal ? "diagonal" : columns ? "columns" : "rows",
                  w.bands, w.stepPhases,
                  diagonal ? (w.flipRows ? ", from the last row and column" : ", from row 0 and column 0")
                           : w.fromEnd ? ", last band first" : "");
    vp_net_reset();
    vp_expect_shifted(true);
    freeink::epdiyLcdWipeNext(&w);
    const bool ok = draw(to, freeink::EpdiyLcdRefresh::Fast, a3());
    vp_expect_shifted(false);
    check(ok, t, what);
    check(vp_last_frames() == a3()->phases + extra && freeink::epdiyLcdLastWipePhases() == extra, t,
          "the turn is longer by the last band's offset");
    check(comparePage(to, t) == 0, t, "the glass shows the new page");
    check(offRow(from, to, a3()) == 0, t, "every pixel nets its GL16V row once");
    // The first frame any pixel of a band is driven in: band k (in wipe order) k steps after the first.
    int firstOf[EPD_STAGGER_MAX_BANDS];
    int driven[EPD_STAGGER_MAX_BANDS];  // pixels driven per band
    for (int b = 0; b < w.bands; ++b) firstOf[b] = 1000, driven[b] = 0;
    // A diagonal band's position: the column (flipped) plus the row's shift, as render_lcd.c places it.
    const int span = diagonal ? W + epd_stagger_shift(W, false, H - 1, H) : columns ? W : H;
    for (int y = 0; y < H; ++y)
      for (int x = 0; x < W; ++x) {
        const int f = vp_first_frame(x, y);
        if (f < 0) continue;
        const int pos = diagonal ? (w.flipCols ? W - 1 - x : x) + epd_stagger_shift(W, w.flipRows, y, H) : columns ? x : y;
        int b = 0;
        while (b + 1 < w.bands && pos >= (columns ? span * (b + 1) / w.bands / 16 * 16 : span * (b + 1) / w.bands)) ++b;
        const int order = !diagonal && w.fromEnd ? w.bands - 1 - b : b;
        if (f < firstOf[order]) firstOf[order] = f;
        ++driven[order];
      }
    // No band moves before its start (the turn's first drive, 16 on a text page, plus its offset); a band with plenty
    // of text starts exactly then. A band with little or nothing to change (a margin, a corner) may start later.
    int start = 1000;
    for (int k = 0; k < w.bands; ++k) start = std::min(start, firstOf[k] - k * w.stepPhases);
    bool ordered = start < 1000;
    for (int k = 0; k < w.bands; ++k) {
      ordered = ordered && firstOf[k] >= start + k * w.stepPhases;
      if (driven[k] >= 2000) ordered = ordered && firstOf[k] == start + k * w.stepPhases;
    }
    std::printf("  %s: first driven frame per band in wipe order:", what);
    for (int k = 0; k < w.bands; ++k) std::printf(" %d", firstOf[k]);
    std::printf("\n");
    check(ordered, t, "each band starts its step after the band before it");
    check(vp_faults() == 0, t, "no bus faults");
    from = to;
  }
  check(draw(from, freeink::EpdiyLcdRefresh::Fast, a3()) && freeink::epdiyLcdLastWipePhases() == 0, t,
        "a push without a wipe armed runs plain");
}

int main(int argc, char** argv) {
  const bool chainOnly = argc > 1 && std::strcmp(argv[1], "--chain") == 0;
  if (argc > 1 && !chainOnly) outDir = argv[1];
  vp_reset(kXoe, kMode);
  vp_expect(nullptr);
  if (!freeink::epdiyLcdBegin(plusConfig(), W, H, true)) {
    std::printf("FAIL epdiyLcdBegin\n");
    return 1;
  }
  if (chainOnly) {
    const int r = chain();
    std::printf(r ? "chain: %d check(s) failed\n" : "chain: ok\n", failures);
    return r;
  }
  orientation();
  gl16();
  partial();
  gray4();
  patch();
  door4();
  greydoor();
  wake();
  patchWake();
  phigrid();
  wipe();
  freeink::epdiyLcdEnd();
  ladder16();
  a3grid();
  if (failures) {
    std::printf("virtual panel: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("virtual panel: ok\n");
  return 0;
}
