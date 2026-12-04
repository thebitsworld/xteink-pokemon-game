// The page-turn hang of the Metalio Plus (2026-10-30: the third turn of a book, both epd_prep spinning at
// render_lcd.c:238, the task watchdog 20 s later), through the EpdiyLcd glue, the real epdiy core and the
// virtual glass, with the board's prefill.
//
//   same          a push of the frame already on the glass, and one that changes a few rows (the status bar of
//                 the same page): no hang, the identical push drives nothing, every A3 phase starts once
//   stop-early    frame 21 of a page turn ends after 37 of 86 bounces (an early VSYNC): the feeders owe lines
//                 nobody takes, stuck on full queues
//   stop-496      frame 1 ends after 62 bounces with every line claimed, the flash storm of the second session
//                 on the chip (512 / 496 / 62 on its [EPDF] line): 176 lines stay queued
//   stop-608      the same after 76 bounces (624 / 608 / 76)
//   edge          frame 1 ends with every line claimed and the fewest whole bounces left queued that, with the
//                 prefill, overfill the 2 queues of 127 (8 at 250, 224 at 32): the next frame could never
//                 claim its trigger line behind them
//   eof-late      frame 2 of ten turns in a row sends every bounce, its last EOF after VSYNC: the third
//                 session's page turns (688 / 680 / 85), a normal frame
//   eof-late-2    the last two EOFs after VSYNC (688 / 672 / 84): every line left the queues all the same
//   refill-late   the last three: the one that refills the last bounce is lost, which goes out with what the
//                 buffer held (680 / 664 / 83)
//   dma-stall     the DMA of frame 2 (or the first that drives C's strip) waits a bounce for a late EOF mid-frame, then sends the rest one bounce
//                 low: every line leaves the queues, the counts read as an EOF after VSYNC (688 / 680 / 85),
//                 the glass is off. Nothing flags it today, a known blind spot; [EPDF] tells it apart from
//                 eof-late by its EOF times (late_eof=, eof_dt_max_us=, vsync_minus_last_eof_us=)
//   slow-feed     real time, feeders 3 ms a line: a queue read empty, a true underrun, told apart from the short
//                 frames by the error line (the short ones say "frame ended short at phase N", this one "line buffer
//                 underrun occurred!")
//   refill-late-wake  refill-late at a prefill up to 127 with core 1's feeder waking after the short frame: it must
//                 start no frame on the error path (the other feeder started this phase's frame alone)
//
// Built with TENOR_PRESS_PROBE (the bench build) the glue prints an [EPDT] line after [EPDF], with the frame of the
// longest EOF gap; dma-stall checks it.
//
// The fake LCD runs as the S31 driver (virtual_panel.h): lines consumed lead lines scanned by the two bounce
// buffers. A short frame fails its update there: the turn reports failure and stops at that frame, the next
// push is a blind clear of 69 pushes and a Full pass, and the glass shows that page; no frame starts while
// another is out. The [EPDF] line of the failed turn names the short frame and its counters as the chip
// prints them, and the next one says none (short_phase=-1). Each case runs in a child process; a hang (3 s
// of the child's CPU time with no frame started, no line claimed or read) prints the feeder state and exits 3.
// CPU time, as a hang spins (both epd_prep on full queues): on a loaded host at nice 19 the child went 3 s of
// wall clock without the CPU and a wall-clock probe called a starved case a hang (N487). A hang with every thread
// blocked burns none: 300 s of wall clock in which the threads spent under 50 ms of CPU is one too (a starved case
// spends some whenever it runs). test_hang --probe checks the verdict and a case blocked for good.
// Usage: test_hang [prefill]   (default 250, the value of metalioPlusEpdiyConfig())
#include <EpdiyLcd.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <thread>

extern "C" {
#include "e0470/include/e0470_epaper_waveform.h"
#include "epdiy/src/epdiy.h"
#include "virtual_panel.h"
}

namespace {
std::string g_epdf;  // the last [EPDF] line of the glue (built with FREEINK_READPICO_DIAGNOSTICS)
std::string g_epdt;  // the last [EPDT] line (TENOR_PRESS_PROBE)
std::string g_epdh;  // the last [EPDH] line (TENOR_PRESS_PROBE)
std::string g_epdfFirst;  // the first [EPDF] line of the last draw (draw clears it): the scan a retry follows
std::string g_epde;  // the last [EPDE] line: a failed scan, counted in every build (N058)
}

extern "C" int esp_rom_printf(const char* format, ...) {
  char line[512];
  va_list ap;
  va_start(ap, format);
  vsnprintf(line, sizeof line, format, ap);
  va_end(ap);
  if (std::strncmp(line, "[EPDF]", 6) == 0) {
    g_epdf = line;
    if (g_epdfFirst.empty()) g_epdfFirst = line;
  }
  if (std::strncmp(line, "[EPDE]", 6) == 0) g_epde = line;
  if (std::strncmp(line, "[EPDT]", 6) == 0) g_epdt = line;
  if (std::strncmp(line, "[EPDH]", 6) == 0) g_epdh = line;
  return 0;
}

namespace {

constexpr int W = VP_W, H = VP_H, LW = H, LH = W;
constexpr int kXoe = 18, kMode = 19;
constexpr int kLines = (H + 7) / 8 * 8;    // lines of an LCD frame
constexpr int kBounce = 8;                 // lines of a bounce buffer
constexpr int kBounceUs = 128;             // the virtual time of one on the glass (virtual_panel.h)
constexpr int kBlindUpdates = 3 * 23 + 1;  // epd_clear (3 cycles of 10 + 10 + 3 pushes), then the Full pass
int g_prefill = 250;
int failures = 0;
bool g_padDriven = false;  // the case drives the padding rows past 683 on purpose

bool railsOk() { return true; }
void railsOff() {}

// metalioPlusEpdiyConfig() with the bus of test_virtual_panel.cpp; the prefill is the knob.
freeink::EpdiyLcdConfig config() {
  freeink::EpdiyLcdConfig c = {{8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1},
                               16, 40, 4, 17, 35, 8, 20, {9, 4, 10, 60}, 250,
                               {&railsOk, &railsOk, &railsOff, nullptr}, kXoe, kMode, true, 3};
  c.prefillLines = static_cast<uint8_t>(g_prefill);
  return c;
}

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

void toPanel(const Page& p, uint8_t* fb) {
  memset(fb, 0, W / 8 * H);
  for (int y = 0; y < LH; ++y)
    for (int x = 0; x < LW; ++x)
      if (p.px[y][x]) fb[(H - 1 - x) * (W / 8) + y / 8] |= static_cast<uint8_t>(0x80 >> (y % 8));
}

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

int mismatches(const Page& p) {
  int miss = 0;
  for (int y = 0; y < LH; ++y)
    for (int x = 0; x < LW; ++x) miss += vp_level_portrait(x, y) != (p.px[y][x] ? 15 : 0);
  return miss;
}

void check(bool ok, const char* what) {
  std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++failures;
}

// xteink-pokemon: what the glue drives (EpdiyLcd.cpp waveformFor): GC16 48 for a clean or full push, GL16V for a
// page turn. The names stay from the self-built tables they stood for.
const EpdWaveformPhases* clean() { return e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GC16); }
const EpdWaveformPhases* a3() { return e0470_waveform_phases(&E0470_GL16V_WAVEFORM, MODE_GL16); }

std::atomic<int> g_push{0};
bool g_lastOk = false;
bool g_railsOnly = false;  // decode with the rail model only: a draw that is pushed again changes table mid-draw (N058)

// After a failed push the glue's next push is blind: a clear, then the clean table (EpdiyLcd.cpp pushWith). A failed scan
// is pushed again at once, blind (N058): that draw runs 2 updates, so the one-update check below skips it.
bool draw(const Page& p, freeink::EpdiyLcdRefresh mode) {
  static uint8_t fb[W / 8 * H];
  toPanel(p, fb);
  vp_expect(g_railsOnly ? nullptr : mode == freeink::EpdiyLcdRefresh::Fast && g_lastOk ? a3() : clean());
  ++g_push;
  const int started = vp_frames_started(), updates = vp_updates();
  uint32_t f0[3], f1[3];
  freeink::epdiyLcdScanFaults(f0);
  g_epdfFirst.clear();
  g_lastOk = freeink::epdiyLcdDraw(fb, mode, false);
  freeink::epdiyLcdScanFaults(f1);
  const bool retried = f1[0] + f1[1] + f1[2] != f0[0] + f0[1] + f0[2];
  if (!retried && vp_updates() != updates && vp_frames_started() - started != vp_last_frames()) {
    std::printf("  .... push %d: %d frames started, %d latched\n", g_push.load(), vp_frames_started() - started,
                vp_last_frames());
    check(false, "every frame of the update starts once");
  }
  return g_lastOk;
}

Page g_a, g_b, g_c, g_b2;

// Page A on a blind glass (clear, then Full), page B as a page turn. C has a bar on the panel's last rows
// (portrait x 0 to 7), in the last bounce, where B is white.
void opening() {
  textPage(g_a, 1), textPage(g_b, 7), textPage(g_c, 99);
  g_c.rect(0, 0, 8, LH, false);
  check(draw(g_a, freeink::EpdiyLcdRefresh::Full), "page A (blind clear, Full)");
  check(draw(g_b, freeink::EpdiyLcdRefresh::Fast), "page B (Fast)");
  check(mismatches(g_b) == 0, "glass shows B");
}

// The value of `key=` in the last [EPDF] line (or `line`), or -2 when absent.
int epdf(const char* key, const std::string& line = g_epdf) {
  const size_t at = line.find(std::string(" ") + key + "=");
  return at == std::string::npos ? -2 : std::atoi(line.c_str() + at + std::strlen(key) + 2);
}

bool logged(const char* text) { return std::strstr(vp_errors(), text) != nullptr; }

// The last [EPDF] line from `key` on, or a note when it lacks the key.
std::string epdfFrom(const char* key) {
  const size_t at = g_epdf.find(key);
  return at == std::string::npos ? std::string("(no ") + key + ")\n" : g_epdf.substr(at);
}

// The fault knob of a case: the frame of the turn, bounces it sends, EOFs of them after VSYNC.
struct Knob {
  int phase, eofs, late;
};

void samePage(const Knob&) {
  opening();
  g_b2 = g_b;
  for (int round = 0; round < 10; ++round) {
    const int updates = vp_updates();
    check(draw(g_b, freeink::EpdiyLcdRefresh::Fast), "B again (identical frame) reports success");
    check(vp_updates() == updates, "the identical frame drives nothing (diff empty, highlevel.c)");
    g_b2.rect(40 + 10 * round, LH - 40, 8, 20, false);
    check(draw(g_b2, freeink::EpdiyLcdRefresh::Fast), "B with a few rows changed (status bar)");
    check(vp_last_frames() == a3()->phases && mismatches(g_b2) == 0, "every A3 phase, glass shows it");
    g_b = g_b2;
  }
  check(draw(g_c, freeink::EpdiyLcdRefresh::Fast), "turn to C");
  check(mismatches(g_c) == 0, "glass shows C");
  std::printf("  .... %s", epdfFrom("late_eof=").c_str());
  check(epdf("late_eof") == 0 && epdf("eof_dt_max_us") == kBounceUs && epdf("vsync_minus_last_eof_us") == 0,
        "[EPDF] late_eof=0, EOFs a bounce apart, the last one on VSYNC");
#ifdef TENOR_PRESS_PROBE
  std::printf("  .... %s", g_epdh.c_str());
  unsigned bins[8] = {}, binned = 0;
  const size_t at = g_epdh.find(" cyc_hist=");
  if (at != std::string::npos)
    std::sscanf(g_epdh.c_str() + at, " cyc_hist=%u,%u,%u,%u,%u,%u,%u,%u", &bins[0], &bins[1], &bins[2], &bins[3],
                &bins[4], &bins[5], &bins[6], &bins[7]);
  for (const unsigned n : bins) binned += n;
  check(binned > 0 && static_cast<int>(binned) == epdf("lines", g_epdh),
        "[EPDH] every line converted in the turn to C is in one bin");
  check(epdf("slack_min_phase", g_epdh) >= 0 && epdf("slack_min_phase", g_epdh) < a3()->phases &&
            epdf("slack_min_us", g_epdh) >= 0 && epdf("prefill_max_us", g_epdh) >= 0,
        "[EPDH] the least slack of a frame of the turn, and its prefill, read");
#endif
}

bool g_lateFeeder = false;  // stale(): core 1's feeder wakes after the short frame (vp_late_feeder)

// One frame of the turn to C ends short, then B and C again.
void stale(const Knob& k) {
  opening();
  vp_short_frame(k.phase, k.eofs, k.late);
  if (g_lateFeeder) vp_late_feeder(k.phase);
  const int eofs = k.eofs - k.late, scanned = kBounce * eofs, consumed = std::min(kLines, 2 * kBounce + scanned);
  vp_errors_clear();
  const int updates0 = vp_updates();
  g_railsOnly = true;
  const bool r1 = draw(g_c, freeink::EpdiyLcdRefresh::Fast);
  g_railsOnly = false;
  const std::string sh = g_epdfFirst;
  std::printf("  .... turn to C with frame %d ending after %d bounces: %s, %d updates, glass %d px off C\n", k.phase + 1,
              k.eofs, r1 ? "success" : "failure", vp_updates() - updates0, mismatches(g_c));
  // N058: the short frame is pushed again at once, blind (the clear, then Full): the turn succeeds and shows C.
  check(r1 && mismatches(g_c) == 0, "the turn with a short frame is pushed again at once and shows C");
  check(vp_updates() - updates0 == 1 + kBlindUpdates, "the short update, then the blind clear 69 times and Full");
  std::printf("  .... %s", sh.substr(sh.find("result=") == std::string::npos ? 0 : sh.find("result=")).c_str());
  check(epdf("short_phase", sh) == k.phase && epdf("short_consumed", sh) == consumed &&
            epdf("short_scanned", sh) == scanned && epdf("short_eof", sh) == eofs,
        "[EPDF] short_phase names the short frame, short_consumed / scanned / eof its counters");
  std::printf("  .... %s", g_epde.c_str());
  check(epdf("kind", g_epde) == 1 && epdf("phase", g_epde) == k.phase && epdf("retry", g_epde) == 0,
        "[EPDE] counts the short frame (kind=1), its phase, before the retry");
  const std::string named = "epdiy: frame ended short at phase " + std::to_string(k.phase) + "\n";
  std::printf("  .... error lines: %s", vp_errors());
  check(logged(named.c_str()) && !logged("underrun"), "the error line names the short frame, not an underrun");
  // The feeders finish when the queues hold every line the frame did not take; the chip's storm frames did.
  if (consumed + 2 * 127 >= kLines) check(epdf("short_prepared", sh) >= kLines, "[EPDF] short_prepared: every line claimed");
  const int updates = vp_updates();
  const bool r2 = draw(g_b, freeink::EpdiyLcdRefresh::Fast);
  std::printf("  .... next push: %d updates, last %d phases, glass %d px off B\n", vp_updates() - updates,
              vp_last_frames(), mismatches(g_b));
  check(r2, "the next turn (to B) reports success");
  check(epdf("short_phase") == -1, "[EPDF] of the next turn: short_phase=-1");
  check(vp_updates() - updates == 1 && vp_last_frames() == a3()->phases, "the glass is known again: one A3 turn");
  check(mismatches(g_b) == 0, "glass shows B");
  check(draw(g_c, freeink::EpdiyLcdRefresh::Fast) && mismatches(g_c) == 0, "and C after it");
  if (g_lateFeeder) check(vp_late_fired() == 1, "core 1's feeder woke once, after the short frame");
}

// Frame 2 of ten turns in a row ends with its last EOFs after VSYNC, every line out of the queues: each
// turn succeeds and shows its page, nothing clears blind.
void lateEof(const Knob& k) {
  opening();
  int failed = 0, blind = 0, wrong = 0;
  std::string first;
  for (int round = 0; round < 10; ++round) {
    const Page& p = round % 2 ? g_b : g_c;
    vp_short_frame(k.phase, k.eofs, k.late);
    const int updates = vp_updates();
    failed += !draw(p, freeink::EpdiyLcdRefresh::Fast);
    blind += vp_updates() - updates > 1;
    wrong += vp_last_frames() != a3()->phases || mismatches(p) != 0;
    if (round == 0) first = epdfFrom("short_phase=");
  }
  std::printf("  .... 10 turns: %d failed, %d blind clears, %d not every A3 phase or glass off; first %s", failed,
              blind, wrong, first.c_str());
  check(failed == 0, "the turns with a late EOF report success");
  check(blind == 0, "no blind clear");
  check(wrong == 0, "every A3 phase, glass shows the page");
  check(epdf("short_phase") == -1, "[EPDF] short_phase=-1");
  check(epdf("late_eof") == 1 && epdf("eof_dt_max_us") == kBounceUs &&
            epdf("vsync_minus_last_eof_us") == k.late * kBounceUs,
        "[EPDF] late_eof=1, EOFs a bounce apart, the last one handled `late` bounces before VSYNC");
}

// xteink-pokemon: the first phase from `phase` on where the page turn drives white -> black, the row of C's strip
// over the last native rows. GL16V puts its black drives at the end of the row: a frame sent one bounce low where the
// strip holds changes nothing on the glass and drives no padding row, so the stall goes to one that drives it.
int firstDrivenPhase(int phase) {
  const EpdWaveformPhases* t = a3();
  for (int f = phase; f < t->phases; ++f)
    if (e0470_phase_action(t, f, 0, 15) != 0) return f;
  return phase;
}

// The DMA of frame 2 (or the first after it that drives the strip) waits a bounce before bounce `eofs` (virtual_panel.h
// vp_dma_stall).
void dmaStall(const Knob& knob) {
  opening();
  const Knob k = {firstDrivenPhase(knob.phase), knob.eofs, knob.late};
  vp_dma_stall(k.phase, k.eofs);
  const bool ok = draw(g_c, freeink::EpdiyLcdRefresh::Fast);
  std::printf("  .... turn to C with the DMA waiting before bounce %d of frame %d: %s, %d frames, glass %d px off C\n",
              k.eofs, k.phase + 1, ok ? "success" : "failure", vp_last_frames(), mismatches(g_c));
  std::printf("  .... %s", epdfFrom("short_phase=").c_str());
  check(ok && epdf("short_phase") == -1, "the turn reports success, nothing flagged (the known blind spot)");
  check(mismatches(g_c) > 0, "the glass is off C");
  check(epdf("late_eof") == 1, "[EPDF] late_eof=1, as a frame with its last EOF after VSYNC");
  check(epdf("eof_dt_max_us") == 3 * kBounceUs && epdf("vsync_minus_last_eof_us") == 0,
        "[EPDF] 3 bounces between two EOFs, the last one on VSYNC: the DMA waited, the last EOF was in time");
  g_padDriven = true;
  check(vp_faults() > 0, "bounce 84 one bounce low drives the padding rows");
#ifdef TENOR_PRESS_PROBE
  std::printf("  .... %s", g_epdt.c_str());
  check(epdf("eof_dt_max_us", g_epdt) == 3 * kBounceUs && epdf("eof_dt_max_phase", g_epdt) == k.phase &&
            epdf("eof_dt_max_at_us", g_epdt) > 0,
        "[EPDT] the longest EOF gap, the frame it was in and when it ended");
#endif
}

// Real time, one bounce a millisecond, feeders `k.eofs` us a line: the LCD reads a queue empty.
void slowFeed(const Knob& k) {
  opening();
  vp_realtime(1000);
  vp_feed_delay(k.eofs);
  vp_errors_clear();
  const bool ok = draw(g_c, freeink::EpdiyLcdRefresh::Fast);
  vp_realtime(0);
  vp_feed_delay(0);
  std::printf("  .... turn to C in real time, feeders %d us a line: %s\n  .... %s  .... error lines: %s", k.eofs,
              ok ? "success" : "failure", epdfFrom("underrun_row=").c_str(), vp_errors());
  check(!ok, "the turn fails");
  check(epdf("underrun_row") >= 0 && epdf("short_phase") == -1, "[EPDF] underrun_row>=0, short_phase=-1");
  check(logged("epdiy: line buffer underrun occurred!\n") && !logged("frame ended short"),
        "the error line says underrun, not a short frame");
  // Black stripes (#15, 261102, a bug of the old build): a missing row leaves the old image on the glass, so the next
  // pass must clear the whole panel.
  const int updates = vp_updates();
  check(draw(g_b, freeink::EpdiyLcdRefresh::Fast), "the next turn (to B) after the underrun reports success");
  check(vp_updates() - updates == kBlindUpdates, "it runs blind: the clear pushes 69 times, then Full");
  check(mismatches(g_b) == 0, "glass shows B, no stripe left from the underrun");
}

double clockSeconds(clockid_t c) {
  timespec ts;
  clock_gettime(c, &ts);
  return ts.tv_sec + ts.tv_nsec * 1e-9;
}

double g_wallCap = 300;  // s; --probe shortens it to see a blocked case reported
enum class Hang { None, Spin, Blocked };

// No progress since then: `cpu` s of the threads' CPU; the current window, `wall` s long, holds `cpuWindow` of it.
Hang hangVerdict(double cpu, double wall, double cpuWindow) {
  if (cpu >= 3.0) return Hang::Spin;
  if (wall >= g_wallCap && cpuWindow < 0.05) return Hang::Blocked;
  return Hang::None;
}

int run(const char* name, void (*fn)(const Knob&), Knob k = {-1, 0, 0}) {
  if (k.phase < 0) std::printf("%s (prefill %d):\n", name, g_prefill);
  else std::printf("%s (prefill %d, frame %d, knob %d / %d):\n", name, g_prefill, k.phase + 1, k.eofs, k.late);
  std::fflush(stdout);
  const pid_t pid = fork();
  if (pid == 0) {
    failures = 0;
    std::atomic<bool> done{false};
    std::thread probe([&] {
      vp_feed_state_t s;
      long last = -1;
      // The threads' CPU leaves out this probe's own.
      const auto cpu = [] { return clockSeconds(CLOCK_PROCESS_CPUTIME_ID) - clockSeconds(CLOCK_THREAD_CPUTIME_ID); };
      double since = cpu(), win = since, winAt = clockSeconds(CLOCK_MONOTONIC);
      Hang h = Hang::None;
      while (!done && h == Hang::None) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        vp_feed_state(&s);
        const long now = vp_frames_started() * 4096L * 4096L + s.lines_prepared * 4096L + s.lines_consumed;
        const double c = cpu(), t = clockSeconds(CLOCK_MONOTONIC);
        if (now != last) since = win = c, winAt = t;
        last = now;
        h = hangVerdict(c - since, t - winAt, c - win);
        if (t - winAt >= g_wallCap) win = c, winAt = t;
      }
      if (done) return;
      std::printf("  HANG at push %d: frames started %d, LCD %s, frame %d, lines claimed %d / %d, read %d, "
                  "queued %d + %d, error 0x%x, %s\n",
                  g_push.load(), vp_frames_started(), s.frame_out ? "running" : "stopped", s.current_frame,
                  s.lines_prepared, s.lines_total, s.lines_consumed, s.queued[0], s.queued[1], s.error,
                  h == Hang::Spin ? "3 s of CPU" : "every thread blocked");
      std::fflush(stdout);
      _exit(3);
    });
    vp_reset(kXoe, kMode);
    vp_expect(nullptr);
    static const freeink::EpdiyLcdConfig cfg = config();
    if (!freeink::epdiyLcdBegin(cfg, W, H, true)) _exit(4);
    fn(k);
    check(vp_double_starts() == 0, "no second start while a frame is out");
    check(vp_error_starts() == 0, "no frame started on the error path");
    if (!g_padDriven) check(vp_faults() == 0, "no bus fault");
    done = true;
    probe.join();
    std::fflush(stdout);
    _exit(failures ? 1 : 0);
  }
  int status = 0;
  waitpid(pid, &status, 0);
  const int code = WIFEXITED(status) ? WEXITSTATUS(status) : 100 + WTERMSIG(status);
  std::printf("  => %s\n", code == 0 ? "pass" : code == 3 ? "HANG" : "FAIL");
  if (code != 0) ++failures;
  return code;
}

void blockForever(const Knob&) {
  for (;;) pause();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1) g_prefill = std::atoi(argv[1]);
  setvbuf(stdout, nullptr, _IOLBF, 0);
  if (argc > 1 && std::strcmp(argv[1], "--probe") == 0) {
    check(hangVerdict(3.0, 1, 3.0) == Hang::Spin, "3 s of CPU with no progress: a spin");
    check(hangVerdict(0.01, 300, 0.01) == Hang::Blocked, "a 300 s window under 50 ms of CPU: blocked");
    check(hangVerdict(0.2, 300, 0.2) == Hang::None, "starved, 200 ms of CPU in the window: no verdict");
    check(hangVerdict(0.01, 299, 0.01) == Hang::None, "the window not over yet: no verdict");
    g_wallCap = 2;
    const int before = failures;
    const int code = run("blocked for good", blockForever);
    failures = before;
    check(code == 3, "a case blocked for good is reported as a hang");
    std::printf(failures ? "test_hang --probe: %d check(s) failed\n" : "test_hang --probe: ok\n", failures);
    return failures ? 1 : 0;
  }
  run("same", samePage);
  run("stop-early", stale, {20, 37, 0});
  run("stop-496", stale, {0, 62, 0});
  run("stop-608", stale, {0, 76, 0});
  const int left = (2 * 127 - g_prefill) / kBounce * kBounce + kBounce;
  run("edge", stale, {0, (kLines - 2 * kBounce - left) / kBounce, 0});
  run("eof-late", lateEof, {1, 86, 1});
  run("eof-late-2", lateEof, {1, 86, 2});
  run("refill-late", stale, {1, 86, 3});
  run("dma-stall", dmaStall, {1, 40, 0});
  run("slow-feed", slowFeed, {-1, 3000, 0});
  // A prefill up to one queue's room: one feeder starts the frame alone, the other wakes after it ended short.
  if (g_prefill <= 127) {
    g_lateFeeder = true;
    run("refill-late-wake", stale, {1, 86, 3});
    g_lateFeeder = false;
  }
  std::printf(failures ? "test_hang: %d case(s) failed\n" : "test_hang: ok\n", failures);
  return failures ? 1 : 0;
}
