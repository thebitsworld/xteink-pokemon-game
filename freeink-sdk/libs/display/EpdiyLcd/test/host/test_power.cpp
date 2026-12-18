// Panel power policy and refresh profiles of the EpdiyLcd glue, against a fake
// epdiy core: the board's powerOn hook runs only when the rails are down, and
// with powerOffAfterFrame the rails drop after every frame (Metalio Plus), while
// Read Pico keeps them up until the caller asks. Each refresh profile reaches
// epdiy as the mode, waveform and full/differential path in refreshProfiles(),
// and every normal profile reaches a run-class table. wake() covers the glass
// record in NVS: the frame rebuilt after a wake is taken as the old image only
// when its CRC is the one recorded for a complete push.
#include <EpdiyLcd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <nvs.h>

extern "C" {
#include "e0470/include/e0470_epaper_waveform.h"
#include "epdiy/include/epd_lcd.h"
#include "epdiy/src/epd_board.h"
#include "epdiy/src/epd_display.h"
#include "epdiy/src/epd_highlevel.h"
#include "epdiy/src/epdiy.h"
}

// --- fake epdiy core ---------------------------------------------------------
static const EpdBoardDefinition* g_board = nullptr;
static epd_ctrl_state_t g_state;
static int g_drawError = 0;
// N058: the next g_failScans scans fail as a line queue read empty, at row g_underrunRow (-1: the LCD ended short).
static int g_failScans = 0, g_underrunRow = -1;
static int scanError() { return g_failScans > 0 ? (--g_failScans, EPD_DRAW_EMPTY_LINE_QUEUE) : g_drawError; }
static uint8_t g_fb[1216 / 2 * 684];
static uint8_t g_back[1216 / 2 * 684];
static int g_clears = 0;
extern "C" {
int esp_rom_printf(const char* format, ...) {
  (void)format;
  return 0;
}
const EpdDisplay_t E0470_DISPLAY = {1216, 684, 8, 20, nullptr};
const EpdWaveform E0470_A3_WAVEFORM = {};
const EpdWaveform E0470_CLEAN_WAVEFORM = {};
const EpdWaveform E0470_GL16V_WAVEFORM = {};
const EpdWaveform E0470_FULL_WAVEFORM = {};
static bool g_waveformOk = true;
bool e0470_waveform_init(void) { return g_waveformOk; }
int e0470_a3_probe_black_extra(int) { return 0; }
int e0470_clean_probe_black_extra(int) { return 0; }
void epd_set_board(const EpdBoardDefinition* b) { g_board = b; }
bool epd_init(const EpdBoardDefinition* b, const EpdDisplay_t*, enum EpdInitOptions) {
  g_board = b;
  return b->init(1216);
}
void epd_deinit() {}
int epd_width() { return 1216; }
int epd_height() { return 684; }
void epd_poweron() { g_board->poweron(&g_state); }
void epd_poweroff() { g_board->poweroff(&g_state); }
void epd_clear() { ++g_clears; }
bool epd_pixel_order_selftest(void) { return true; }
EpdiyHighlevelState epd_hl_init(const EpdWaveform* w) {
  EpdiyHighlevelState s = {};
  s.front_fb = g_fb;
  s.back_fb = g_back;
  s.waveform = w;
  return s;
}
uint8_t* epd_hl_get_framebuffer(EpdiyHighlevelState* s) { return s->front_fb; }
void epd_hl_deinit(EpdiyHighlevelState* s) { memset(s, 0, sizeof(*s)); }
void epd_hl_waveform(EpdiyHighlevelState* s, const EpdWaveform* w) { s->waveform = w; }
static int g_lastMode = -1;
static const EpdWaveform* g_lastWaveform = nullptr;
static bool g_lastFull = false;
static int g_pushes = 0;
// The tail cut (bench door TextCut): set while a scan runs, and seen at the last scan.
static bool g_tailCut = false, g_cutAtScan = false;
void epd_set_tail_cut(bool enable) { g_tailCut = enable; }
// Whether a scan ever started while the NVS record still claimed the glass (GlassRecord in
// EpdiyLcd.cpp: 5 words, complete last).
static bool g_claimDuringScan = false;
// Set to fail the first record write after the next scan, the one that names the new frame.
static bool g_failWriteAfterScan = false;
// xteink-pokemon: the stagger (page-turn wipe) set for the core, and the one the last scan ran with.
static EpdStagger g_stagger = {}, g_staggerAtScan = {};
bool epd_set_stagger(const EpdStagger* s) {
  g_stagger = s != nullptr ? *s : EpdStagger{};
  return true;
}
int epd_stagger_span(const EpdStagger* s) {  // as render.c
  if (!s->columns) return epd_height();
  if (s->shear <= 0) return epd_width();
  return epd_width() + epd_stagger_shift(s->shear, false, epd_height() - 1, epd_height());
}
int epd_last_stagger_frames(void) {
  int extra = 0;
  for (int b = 0; b < g_staggerAtScan.bands; ++b) extra = g_staggerAtScan.offset[b] > extra ? g_staggerAtScan.offset[b] : extra;
  return extra;
}
static void noteScan() {
  ++g_pushes;
  g_staggerAtScan = g_stagger;
  g_cutAtScan = g_tailCut;
  if (g_failWriteAfterScan) nvs_stub()->fail_writes = 1, g_failWriteAfterScan = false;
  const nvs_stub_t* nv = nvs_stub();
  uint32_t rec[5] = {};
  if (nv->present && nv->len == sizeof(rec)) memcpy(rec, nv->data, sizeof(rec));
  if (rec[4] != 0) g_claimDuringScan = true;
}
static int nvsCommits() { return nvs_stub()->commits; }
enum EpdDrawError epd_hl_update_screen(EpdiyHighlevelState* s, enum EpdDrawMode m, int) {
  noteScan();
  const int e = scanError();
  if (e == 0) memcpy(s->back_fb, s->front_fb, sizeof(g_back));
  g_lastMode = m & 0x3F;
  g_lastWaveform = s->waveform;
  g_lastFull = false;
  return static_cast<EpdDrawError>(e);
}
enum EpdDrawError epd_hl_update_screen_full(EpdiyHighlevelState* s, enum EpdDrawMode m, int) {
  noteScan();
  const int e = scanError();
  if (e == 0) memcpy(s->back_fb, s->front_fb, sizeof(g_back));
  g_lastMode = m & 0x3F;
  g_lastWaveform = s->waveform;
  g_lastFull = true;
  return static_cast<EpdDrawError>(e);
}
void epd_hl_last_timing(int* a, int* b, int* c) { *a = *b = *c = 0; }
void epd_feed_stats(int* row, uint32_t* a, uint32_t* b) { *row = g_underrunRow, *a = *b = 0; }
void epd_short_frame(EpdShortFrame* o) { *o = EpdShortFrame{}, o->phase = g_underrunRow >= 0 ? -1 : 3; }
esp_err_t epd_lcd_init(const LcdEpdConfig_t*, int, int) { return ESP_OK; }
void epd_lcd_deinit(void) {}
void epd_lcd_set_prefill_lines(int) {}
void gpio_set_level(gpio_num_t, int) {}
void gpio_set_direction(gpio_num_t, int) {}
}

// --- board hooks that record the rails -----------------------------------------
static int g_onCalls = 0, g_offCalls = 0;
static bool g_railsUp = false;
static bool prepare() { return true; }
static bool g_powerOnFails = false;
static bool powerOn() {
  ++g_onCalls;
  g_railsUp = !g_powerOnFails;
  return !g_powerOnFails;
}
static void powerOff() {
  ++g_offCalls;
  g_railsUp = false;
}

namespace freeink {
void epdiyLcdHostColdStart();
void epdiyLcdHostRtcFlip();
}

static int failures = 0;
#define CHECK(expr)                                              \
  do {                                                           \
    if (!(expr)) {                                               \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #expr); \
      ++failures;                                                \
    }                                                            \
  } while (0)

static freeink::EpdiyLcdConfig config(bool offAfterFrame) {
  freeink::EpdiyLcdConfig c = {{8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1},
                               16, 40, 4, 17, 35, 8, 20, {9, 4, 10, 60}, 32,
                               {&prepare, &powerOn, &powerOff, nullptr}};
  c.powerOffAfterFrame = offAfterFrame;
  return c;
}

static uint8_t fb4[1216 / 2 * 684];  // a 4 bpp frame for epdiyLcdDraw4bpp

// The app asks for Fast on a page turn and Half every N pages (the reader's
// refresh cadence). Every normal profile runs a run-class table: page turns run
// GL16 on A3 (diagonal held, so unchanged pixels are not driven), the periodic
// clean and Full run GC16 on the clean table over the whole panel.
static void refreshProfiles(const uint8_t* page) {
  static freeink::EpdiyLcdConfig plus = config(true);
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  struct Want {
    freeink::EpdiyLcdRefresh profile;
    int mode;
    const EpdWaveform* waveform;
    bool full;
  };
  const Want table[] = {
      {freeink::EpdiyLcdRefresh::Fast, MODE_GL16, &E0470_GL16V_WAVEFORM, false},
      {freeink::EpdiyLcdRefresh::TextTurn, MODE_GL16, &E0470_GL16V_WAVEFORM, false},
      // xteink-pokemon: Half cleans the whole panel too (it used to cover only the changed lines and left ghosts).
      {freeink::EpdiyLcdRefresh::Half, MODE_GC16, &E0470_FULL_WAVEFORM, true},
      {freeink::EpdiyLcdRefresh::Full, MODE_GC16, &E0470_FULL_WAVEFORM, true},
  };
  // The first push after begin is blind (nothing names the glass): it clears, then runs Full.
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_lastWaveform == &E0470_FULL_WAVEFORM && g_lastFull);
  for (const Want& w : table) {
    CHECK(freeink::epdiyLcdDraw(page, w.profile, false));
    CHECK(g_lastMode == w.mode);
    CHECK(g_lastWaveform == w.waveform);
    CHECK(g_lastFull == w.full);
    // The gray commit goes through the same profiles.
    CHECK(freeink::epdiyLcdDrawGray(page, page, w.profile, false));
    CHECK(g_lastMode == w.mode && g_lastWaveform == w.waveform && g_lastFull == w.full);
  }
  // The 4 bpp door: the grey screens' TextTurn and Clean on the tables of TextTurn and Full, GL16 and GC16
  // on the untrimmed tables for measuring the glass, the frame copied as given, rails down after each push
  // like any other frame. TextCut is TextTurn with the tail cut on for its scan alone.
  struct Want4 {
    freeink::EpdiyLcdGray gray;
    int mode;
    const EpdWaveform* waveform;
    bool full;
    bool cut;
  };
  const Want4 table4[] = {
      {freeink::EpdiyLcdGray::Gl16, MODE_GL16, &E0470_FULL_WAVEFORM, false, false},
      {freeink::EpdiyLcdGray::Gc16, MODE_GC16, &E0470_FULL_WAVEFORM, true, false},
      {freeink::EpdiyLcdGray::TextTurn, MODE_GL16, &E0470_GL16V_WAVEFORM, false, false},
      {freeink::EpdiyLcdGray::Clean, MODE_GC16, &E0470_FULL_WAVEFORM, true, false},
      {freeink::EpdiyLcdGray::TextCut, MODE_GL16, &E0470_GL16V_WAVEFORM, false, true},
  };
  for (size_t i = 0; i < sizeof(fb4); ++i) fb4[i] = static_cast<uint8_t>(i * 7);
  for (const Want4& w : table4) {
    const int on = g_onCalls;
    CHECK(freeink::epdiyLcdDraw4bpp(fb4, w.gray, false));
    CHECK(g_lastMode == w.mode);
    CHECK(g_lastWaveform == w.waveform);
    CHECK(g_lastFull == w.full);
    CHECK(memcmp(g_fb, fb4, sizeof(fb4)) == 0);
    CHECK(g_onCalls == on + 1 && !g_railsUp);
    CHECK(g_cutAtScan == w.cut && !g_tailCut);
  }
  // Bench probe hold: a held push says yes and drives nothing; released, pushes drive again.
  const int scans = g_pushes;
  freeink::epdiyLcdProbeHold(true);
  CHECK(freeink::epdiyLcdDraw4bpp(fb4, freeink::EpdiyLcdGray::Clean, false) && g_pushes == scans);
  freeink::epdiyLcdProbeHold(false);
  CHECK(freeink::epdiyLcdDraw4bpp(fb4, freeink::EpdiyLcdGray::Clean, false) && g_pushes == scans + 1);
  freeink::epdiyLcdEnd();
}

// The glass record across a wake. The fake core copies front to back on a good push, as epdiy does.
static void wake(const uint8_t* page) {
  memset(nvs_stub(), 0, sizeof(*nvs_stub()));
  static freeink::EpdiyLcdConfig plus = config(true);
  static uint8_t sleepScreen[1216 / 8 * 684], other[1216 / 8 * 684];
  for (size_t i = 0; i < sizeof(sleepScreen); ++i) sleepScreen[i] = static_cast<uint8_t>(i * 13);
  uint32_t blind = 0, mismatch = 0;
  g_claimDuringScan = false;

  // First boot, no record: the rebuild finds nothing to match, the first push is blind and counted.
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  int pushes = g_pushes, clears = g_clears;
  CHECK(freeink::epdiyLcdRebuildNext());
  CHECK(!freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_pushes == pushes && g_clears == clears);
  CHECK(freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(g_clears == clears + 1 && blind == 1 && mismatch == 0);
  CHECK(!freeink::epdiyLcdRebuildNext());  // a push has run: the driver knows the glass
  freeink::epdiyLcdDeepSleep();

  // Wake, the rebuilt frame matches: nothing is driven, and the next push turns from it with A3
  // although it asks for Full.
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  pushes = g_pushes, clears = g_clears;
  CHECK(freeink::epdiyLcdRebuildNext());
  CHECK(freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_pushes == pushes && g_clears == clears);
  CHECK(memcmp(g_back, g_fb, sizeof(g_back)) == 0);  // the rebuilt frame is the old image
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_lastWaveform == &E0470_GL16V_WAVEFORM && g_lastMode == MODE_GL16 && !g_lastFull && g_clears == clears);
  CHECK(freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_lastWaveform == &E0470_FULL_WAVEFORM && g_lastFull);  // only the first push
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(blind == 1 && mismatch == 0);
  // Every push writes the record twice: the claim dropped before the scan, the new CRC after.
  const int commits = nvsCommits();
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(nvsCommits() == commits + 2);
  CHECK(freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  freeink::epdiyLcdDeepSleep();

  // Wake, the rebuilt frame is one pixel off: nothing is driven, the rebuild is counted, the next
  // push is blind.
  memcpy(other, sleepScreen, sizeof(other));
  other[1000] ^= 0x10;
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  pushes = g_pushes, clears = g_clears;
  CHECK(freeink::epdiyLcdRebuildNext());
  CHECK(!freeink::epdiyLcdDraw(other, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_pushes == pushes);
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(mismatch == 1 && blind == 1);
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(g_clears == clears + 1 && blind == 2 && g_lastWaveform == &E0470_FULL_WAVEFORM && g_lastFull);

  // A push that fails leaves no claim: after it, even the right frame is not taken, and it is not
  // counted as a rebuild that did not match (nothing was recorded to match).
  CHECK(freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  g_drawError = EPD_DRAW_EMPTY_LINE_QUEUE;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = 0;
  freeink::epdiyLcdDeepSleep();
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(freeink::epdiyLcdRebuildNext());
  CHECK(!freeink::epdiyLcdDraw(sleepScreen, freeink::EpdiyLcdRefresh::Full, false));
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(mismatch == 1);
  // And no scan ever ran while the record still claimed the glass.
  CHECK(!g_claimDuringScan);
  freeink::epdiyLcdEnd();
  memset(nvs_stub(), 0, sizeof(*nvs_stub()));
}

// Record writes that fail (NVS full or broken): at the next wake the record must never claim a
// frame the glass does not show. S is on the glass and recorded when each case starts; P is pushed.
static bool wakeTakes(const freeink::EpdiyLcdConfig& cfg, const uint8_t* frame) {
  freeink::epdiyLcdDeepSleep();
  CHECK(freeink::epdiyLcdBegin(cfg, 1216, 684, true));
  CHECK(freeink::epdiyLcdRebuildNext());
  return freeink::epdiyLcdDraw(frame, freeink::EpdiyLcdRefresh::Full, false);
}

static void failedWrites() {
  nvs_stub_t* nv = nvs_stub();
  memset(nv, 0, sizeof(*nv));
  static freeink::EpdiyLcdConfig plus = config(true);
  static uint8_t S[1216 / 8 * 684], P[1216 / 8 * 684];
  for (size_t i = 0; i < sizeof(S); ++i) S[i] = static_cast<uint8_t>(i * 13), P[i] = static_cast<uint8_t>(i * 7 + 1);
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));

  // 1. The claim cannot be dropped before P is driven, the record after it goes through: the
  //    record names P again, and the wake takes P.
  nv->fail_writes = 1;
  CHECK(freeink::epdiyLcdDraw(P, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(wakeTakes(plus, P));
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));  // the wake turn, to S

  // 2. The claim is dropped, the record after P fails: nothing is claimed, so S is not taken even
  //    after a cold start, which forgets the doubt the failed write left.
  g_failWriteAfterScan = true;
  CHECK(freeink::epdiyLcdDraw(P, freeink::EpdiyLcdRefresh::Fast, false));
  freeink::epdiyLcdHostColdStart();
  CHECK(!wakeTakes(plus, S));
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));  // blind, back to S

  // 3. Both fail: flash still claims S while the glass shows P. The wake does not take S.
  nv->fail_writes = 1, g_failWriteAfterScan = true;
  CHECK(freeink::epdiyLcdDraw(P, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(!wakeTakes(plus, S));
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));

  // 4. Both fail, and so does the write at the wake that withdraws the claim: S is still not taken.
  nv->fail_writes = 1, g_failWriteAfterScan = true;
  CHECK(freeink::epdiyLcdDraw(P, freeink::EpdiyLcdRefresh::Fast, false));
  nv->fail_writes = 1;
  CHECK(!wakeTakes(plus, S));
  // The doubt holds until a write goes through; after a good push the wake takes the frame again.
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(wakeTakes(plus, S));
  freeink::epdiyLcdEnd();
  memset(nv, 0, sizeof(*nv));
}

// A first push after the wake through the 4 bpp door ends the wake turn: the clean pass after it
// stays a clean pass. The door's Clean is the Full push: the first after a rebuild that matched turns
// from it with A3, as a grey screen opened right after the wake asks for a clean pass.
static void doorAfterWake(const uint8_t* page) {
  memset(nvs_stub(), 0, sizeof(*nvs_stub()));
  static freeink::EpdiyLcdConfig plus = config(true);
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(wakeTakes(plus, page));
  CHECK(freeink::epdiyLcdDraw4bpp(fb4, freeink::EpdiyLcdGray::Gl16, false));
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_lastWaveform == &E0470_FULL_WAVEFORM && g_lastFull);
  CHECK(wakeTakes(plus, page));
  CHECK(freeink::epdiyLcdDraw4bpp(fb4, freeink::EpdiyLcdGray::Clean, false));
  CHECK(g_lastWaveform == &E0470_GL16V_WAVEFORM && g_lastMode == MODE_GL16 && !g_lastFull);
  CHECK(freeink::epdiyLcdDraw4bpp(fb4, freeink::EpdiyLcdGray::Clean, false));
  CHECK(g_lastWaveform == &E0470_FULL_WAVEFORM && g_lastFull);
  freeink::epdiyLcdEnd();
  memset(nvs_stub(), 0, sizeof(*nvs_stub()));
}

#if !FREEINK_EPDIY_GLASS_NVS
// The glass record in RTC memory (no NVS): it survives deep sleep and names the glass only once the app seals it, the last
// thing before deep sleep; a cold start leaves RTC memory as garbage, which the record's check turns away.
static void wakeRtc(const uint8_t* page) {
  static freeink::EpdiyLcdConfig plus = config(true);
  static uint8_t S[1216 / 8 * 684], other[1216 / 8 * 684];
  for (size_t i = 0; i < sizeof(S); ++i) S[i] = static_cast<uint8_t>(i * 13);
  uint32_t blind0, blind, mismatch0, mismatch;
  freeink::epdiyLcdHostColdStart();
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(!freeink::epdiyLcdSealGlass());  // nothing on the glass is known yet
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));
  freeink::epdiyLcdWakeCounts(&blind0, &mismatch0);

  // Not sealed: the frame is not taken, and nothing was recorded to match.
  CHECK(!wakeTakes(plus, S));
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(mismatch == mismatch0);
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));  // blind
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(blind == blind0 + 1);  // the counts live in RTC memory across the wake

  // Sealed: the wake takes the frame, drives nothing, and the next push turns from it with A3.
  CHECK(freeink::epdiyLcdSealGlass());
  int pushes = g_pushes, clears = g_clears;
  CHECK(wakeTakes(plus, S));
  CHECK(g_pushes == pushes && g_clears == clears);
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(g_lastWaveform == &E0470_GL16V_WAVEFORM && g_lastMode == MODE_GL16 && !g_lastFull && g_clears == clears);

  // A push after the seal withdraws it.
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(freeink::epdiyLcdSealGlass());
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(!wakeTakes(plus, page));
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));

  // Sealed, then a rebuilt frame one pixel off (a stale or broken file): not taken, counted.
  CHECK(freeink::epdiyLcdSealGlass());
  memcpy(other, S, sizeof(other));
  other[1000] ^= 0x10;
  freeink::epdiyLcdWakeCounts(&blind0, &mismatch0);
  CHECK(!wakeTakes(plus, other));
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(mismatch == mismatch0 + 1);
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));

  // Sealed, then one bit of the record flips in RTC memory with the mark still right: the check turns it away.
  CHECK(freeink::epdiyLcdSealGlass());
  freeink::epdiyLcdHostRtcFlip();
  CHECK(!wakeTakes(plus, S));
  CHECK(freeink::epdiyLcdDraw(S, freeink::EpdiyLcdRefresh::Full, false));

  // Sealed, then power lost: RTC memory comes back as garbage, the record is turned away.
  CHECK(freeink::epdiyLcdSealGlass());
  freeink::epdiyLcdHostColdStart();
  CHECK(!wakeTakes(plus, S));
  freeink::epdiyLcdWakeCounts(&blind, &mismatch);
  CHECK(blind == 0 && mismatch == 0);
  freeink::epdiyLcdEnd();
}
#endif

// N058: a scan that runs short of lines leaves stripes and a blind record. The driver pushes once more at once (blind, so
// a clean pass over the panel) and counts the fault by kind; the draw counts once for the cap; a power failure is not retried.
static void scanRetry(const uint8_t* page) {
  static freeink::EpdiyLcdConfig plus = config(true);
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Full, false));
  uint32_t n[3], m[3], blind0, blind1, mis;
  CHECK(freeink::epdiyLcdLastClean());  // Full: the clean table over the whole panel (N297)
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false) && !freeink::epdiyLcdLastClean());  // A3
  // Half: the clean table over the whole panel, as Full (xteink-pokemon).
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Half, false) && freeink::epdiyLcdLastClean());
  freeink::epdiyLcdScanFaults(n);
  freeink::epdiyLcdWakeCounts(&blind0, &mis);
  int p = g_pushes;
  g_failScans = 1, g_underrunRow = 7;
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_pushes == p + 2 && g_lastWaveform == &E0470_FULL_WAVEFORM && g_lastFull && !g_railsUp);
  CHECK(freeink::epdiyLcdLastClean());  // the push retried after a short scan runs the real clean table: the layer
                                       // above knows (N297)
  freeink::epdiyLcdWakeCounts(&blind1, &mis);
  CHECK(blind1 == blind0);  // a push retried mid-session is not a blind wake
  freeink::epdiyLcdScanFaults(m);
  CHECK(m[0] == n[0] + 1 && m[1] == n[1] && m[2] == n[2]);
  g_failScans = 1, g_underrunRow = -1;  // ended short
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  freeink::epdiyLcdScanFaults(n);
  CHECK(n[1] == m[1] + 1);
  p = g_pushes;
  g_failScans = 2;  // the retry fails too: 2 scans, the draw fails
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_pushes == p + 2 && !g_railsUp && !freeink::epdiyLcdLastClean());  // the retry fails too: not clean
  p = g_pushes;
  g_powerOnFails = true;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_pushes == p);
  g_powerOnFails = false;
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  freeink::epdiyLcdEnd();
}

// xteink-pokemon: the page-turn wipe reaches the core as a stagger on a GL16V differential push only, once per arm, and
// leaves the push's weight (the clean budget) as it is.
static void pageWipe() {
  static freeink::EpdiyLcdConfig plus = config(true);
  static uint8_t a[1216 / 8 * 684], b[1216 / 8 * 684];
  memset(a, 0xFF, sizeof(a));
  for (size_t i = 0; i < sizeof(b); ++i) b[i] = static_cast<uint8_t>(i * 29);
  const freeink::EpdiyLcdWipe rows{freeink::EpdiyLcdWipeAxis::Rows, false, 3, 6};
  const freeink::EpdiyLcdWipe cols{freeink::EpdiyLcdWipeAxis::Columns, true, 3, 6};
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  // Blind first push: the clean pass, no wipe; the arm is spent.
  freeink::epdiyLcdWipeNext(&rows);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_lastFull && g_staggerAtScan.bands == 0 && freeink::epdiyLcdLastWipePhases() == 0);
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 0);
  // Rows, first band first: 3 equal bands, 6 phases apart; the core's stagger is cleared after the push.
  freeink::epdiyLcdWipeNext(&rows);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_lastWaveform == &E0470_GL16V_WAVEFORM && !g_lastFull);
  CHECK(g_staggerAtScan.bands == 3 && !g_staggerAtScan.columns);
  CHECK(g_staggerAtScan.edge[0] == 0 && g_staggerAtScan.edge[1] == 228 && g_staggerAtScan.edge[2] == 456 &&
        g_staggerAtScan.edge[3] == 684);
  CHECK(g_staggerAtScan.offset[0] == 0 && g_staggerAtScan.offset[1] == 6 && g_staggerAtScan.offset[2] == 12);
  CHECK(freeink::epdiyLcdLastWipePhases() == 12 && g_stagger.bands == 0);
  uint32_t wipedWeight = 0, plainWeight = 0;
  freeink::epdiyLcdDirt(&wipedWeight, nullptr, nullptr);
  // Taken once: the next push runs plain.
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 0 && freeink::epdiyLcdLastWipePhases() == 0);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  freeink::epdiyLcdDirt(&plainWeight, nullptr, nullptr);
  CHECK(wipedWeight == plainWeight && plainWeight > 0);
  // Columns from the last band: edges on multiples of 16, the last band starts first.
  freeink::epdiyLcdWipeNext(&cols);
  CHECK(freeink::epdiyLcdDrawGray(b, b, freeink::EpdiyLcdRefresh::TextTurn, false));
  CHECK(g_staggerAtScan.bands == 3 && g_staggerAtScan.columns);
  CHECK(g_staggerAtScan.edge[1] == 400 && g_staggerAtScan.edge[2] == 800 && g_staggerAtScan.edge[3] == 1216);
  CHECK(g_staggerAtScan.offset[0] == 12 && g_staggerAtScan.offset[1] == 6 && g_staggerAtScan.offset[2] == 0);
  // The screen sweep: 16 column bands 2 phases apart, every edge on 16 px, the last band 30 phases in.
  const freeink::EpdiyLcdWipe sweep{freeink::EpdiyLcdWipeAxis::Columns, false, 16, 2};
  freeink::epdiyLcdWipeNext(&sweep);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 16 && g_staggerAtScan.columns && g_staggerAtScan.edge[16] == 1216);
  for (int k = 0; k < 16; ++k) {
    CHECK(g_staggerAtScan.edge[k] % 16 == 0 && g_staggerAtScan.edge[k] < g_staggerAtScan.edge[k + 1]);
    CHECK(g_staggerAtScan.offset[k] == 2 * k);
  }
  CHECK(freeink::epdiyLcdLastWipePhases() == 30);
  // The diagonal sweep: column bands over the width plus the largest row shift (1216 + 1200), leaning the whole width
  // over the height, from the corner of row 683 and column 1215 here; offsets in order, fromEnd ignored.
  const freeink::EpdiyLcdWipe diag{freeink::EpdiyLcdWipeAxis::Diagonal, true, 16, 2, true, true};
  freeink::epdiyLcdWipeNext(&diag);
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 16 && g_staggerAtScan.columns && g_staggerAtScan.shear == 1216);
  CHECK(g_staggerAtScan.flip_rows && g_staggerAtScan.flip_cols);
  CHECK(g_staggerAtScan.edge[16] == 1216 + 1200 && g_staggerAtScan.offset[0] == 0 && g_staggerAtScan.offset[15] == 30);
  for (int k = 0; k < 16; ++k) CHECK(g_staggerAtScan.edge[k] % 16 == 0);
  // The default sweep since 2026-12-18: 32 bands 1 phase apart; rows from the first (Right to left in portrait), and 48
  // diagonal bands (the most) over 2416 columns.
  const freeink::EpdiyLcdWipe fine{freeink::EpdiyLcdWipeAxis::Rows, false, 32, 1};
  freeink::epdiyLcdWipeNext(&fine);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 32 && !g_staggerAtScan.columns && g_staggerAtScan.edge[32] == 684);
  for (int k = 0; k < 32; ++k) {
    CHECK(g_staggerAtScan.edge[k] < g_staggerAtScan.edge[k + 1] && g_staggerAtScan.offset[k] == k);
  }
  CHECK(freeink::epdiyLcdLastWipePhases() == 31);
  const freeink::EpdiyLcdWipe most{freeink::EpdiyLcdWipeAxis::Diagonal, false, 48, 1};
  freeink::epdiyLcdWipeNext(&most);
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 48 && g_staggerAtScan.edge[48] == 2416 && g_staggerAtScan.offset[47] == 47);
  for (int k = 0; k < 48; ++k) CHECK(g_staggerAtScan.edge[k] % 16 == 0 && g_staggerAtScan.edge[k] < g_staggerAtScan.edge[k + 1]);
  // More than 48 bands is refused.
  const freeink::EpdiyLcdWipe tooMany{freeink::EpdiyLcdWipeAxis::Columns, false, 49, 1};
  freeink::epdiyLcdWipeNext(&tooMany);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 0 && freeink::epdiyLcdLastWipePhases() == 0);
  // More than 60 phases of offsets is refused: the push runs plain.
  const freeink::EpdiyLcdWipe tooLong{freeink::EpdiyLcdWipeAxis::Rows, false, 16, 5};
  freeink::epdiyLcdWipeNext(&tooLong);
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 0 && freeink::epdiyLcdLastWipePhases() == 0);
  // A clean push (asked for, or turned into one by the budget) runs plain and spends the arm.
  freeink::epdiyLcdWipeNext(&rows);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Half, false));
  CHECK(g_lastFull && g_staggerAtScan.bands == 0);
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 0);
  freeink::epdiyLcdSetAutoClean(1, 0);
  freeink::epdiyLcdWipeNext(&rows);
  CHECK(freeink::epdiyLcdDraw(a, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_lastFull && g_staggerAtScan.bands == 0 && freeink::epdiyLcdLastClean());
  freeink::epdiyLcdSetAutoClean(0, 0);
  // Withdrawn before the push: plain.
  freeink::epdiyLcdWipeNext(&rows);
  freeink::epdiyLcdWipeNext(nullptr);
  CHECK(freeink::epdiyLcdDraw(b, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_staggerAtScan.bands == 0);
  freeink::epdiyLcdEnd();
}

int main() {
  static uint8_t page[1216 / 8 * 684];
  memset(page, 0xFF, sizeof(page));
  CHECK(freeink::epdiyLcdGoodFrames() == 0);
  refreshProfiles(page);
  CHECK(freeink::epdiyLcdGoodFrames() == 15);  // 13, the TextCut door, 1 after its hold
#if FREEINK_EPDIY_GLASS_NVS
  wake(page);
  failedWrites();
  doorAfterWake(page);
#else
  wakeRtc(page);
#endif
  scanRetry(page);
  pageWipe();
  g_onCalls = g_offCalls = 0;

  // Metalio Plus: rails down after every frame, turnOff or not.
  static freeink::EpdiyLcdConfig plus = config(true);
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(!g_railsUp);  // begin raises nothing
  for (int i = 0; i < 3; ++i) {
    const int on = g_onCalls;
    CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Half, false));
    CHECK(!g_railsUp);
    CHECK(g_onCalls == on + 1);
  }
  freeink::epdiyLcdEnd();

  // Read Pico: rails stay up between frames until turnOff, and a frame drawn
  // while they are up never runs the power-on sequence a second time.
  g_onCalls = g_offCalls = 0;
  static freeink::EpdiyLcdConfig pico = config(false);
  CHECK(freeink::epdiyLcdBegin(pico, 1216, 684, true));
  const int onAfterBegin = g_onCalls;
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_railsUp && g_onCalls == onAfterBegin + 1);
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(g_railsUp && g_onCalls == onAfterBegin + 1);
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, true));
  CHECK(!g_railsUp);

  // A failed frame always drops the rails.
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = EPD_DRAW_EMPTY_LINE_QUEUE;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(!g_railsUp);
  g_drawError = 0;
  freeink::epdiyLcdEnd();

  // Read Pico (no cap): failed frames never stop the panel.
  CHECK(freeink::epdiyLcdBegin(pico, 1216, 684, true));
  g_drawError = EPD_DRAW_EMPTY_LINE_QUEUE;
  for (int i = 0; i < 5; ++i) CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = 0;
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, true));
  CHECK(!freeink::epdiyLcdHalted());
  freeink::epdiyLcdEnd();

  // Tables that fail their gates: begin fails before the rails ever come up.
  g_onCalls = g_offCalls = 0;
  g_waveformOk = false;
  CHECK(!freeink::epdiyLcdBegin(plus, 1216, 684, true));
  CHECK(g_onCalls == 0 && !g_railsUp);
  g_waveformOk = true;
  CHECK(freeink::epdiyLcdBegin(plus, 1216, 684, true));
  freeink::epdiyLcdEnd();

  // Last, since the stop holds until the next boot (this process). Metalio Plus: 3 failed frames in a row stop
  // the panel; a good frame between failures starts the count again, and a frame whose rails would not come up
  // counts as failed.
  static freeink::EpdiyLcdConfig capped = config(true);
  capped.maxFailedFrames = 3;
  CHECK(freeink::epdiyLcdBegin(capped, 1216, 684, true));
  g_drawError = EPD_DRAW_EMPTY_LINE_QUEUE;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = 0;
  CHECK(freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = EPD_DRAW_EMPTY_LINE_QUEUE;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = 0;
  g_powerOnFails = true;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_powerOnFails = false;
  CHECK(!freeink::epdiyLcdHalted());
  g_drawError = EPD_DRAW_EMPTY_LINE_QUEUE;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Fast, false));
  g_drawError = 0;
  CHECK(freeink::epdiyLcdHalted());
  CHECK(!g_railsUp);
  const uint32_t good = freeink::epdiyLcdGoodFrames();
  // Stopped: no draw raises the rails again, gray or not, and a new begin does not clear it.
  const int onWhenStopped = g_onCalls;
  CHECK(!freeink::epdiyLcdDraw(page, freeink::EpdiyLcdRefresh::Full, false));
  CHECK(!freeink::epdiyLcdDrawGray(page, page, freeink::EpdiyLcdRefresh::Fast, false));
  CHECK(!freeink::epdiyLcdDraw4bpp(fb4, freeink::EpdiyLcdGray::Gl16, false));
  freeink::epdiyLcdEnd();
  CHECK(!freeink::epdiyLcdBegin(capped, 1216, 684, true));
  CHECK(freeink::epdiyLcdHalted());
  CHECK(g_onCalls == onWhenStopped && !g_railsUp);
  CHECK(freeink::epdiyLcdGoodFrames() == good);

  if (failures) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("panel power policy and refresh profiles: ok\n");
  return 0;
}
