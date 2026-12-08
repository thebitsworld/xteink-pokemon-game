// A3 cut at its tail, the bench door EpdiyLcdGray::TextCut (TENOR_PRESS_PROBE), through the glue, the real epdiy core
// and the virtual glass. The push ends 2 phases after the last phase any pair (to << 4 | from) present in the frame
// drives (the end of its row: first phase + length), never past A3's 34; a row of holds (the diagonal) counts 0.
//
//   ladder -> X  the 16-level ladder by the clean pass, then X over the whole panel cut: 24 phases to 0 and to 15,
//                27 to 3, 29 to 8, 33 to 11; every pixel nets Φ(X) - Φ(k); [EPDT] says phases= the same. The glass
//                does not read levels back here: its decoder aligns a short push to the table's end (the leading
//                skip), and against A3's first n phases alone 15 -> 0 and 15 -> 1 share a row
//   0 -> 8       a frame with that pair alone: 7 (its row starts at phase 1-2, so length + 2 would give 6)
//   skip         the leading skip stays off: epd_last_leading_skip() 0 in every case
//   uncut        TextTurn, ladder -> 8: 34, as before
//   hard 24      A3 cut at 24 for every frame, on one with 15 -> 8: gate_phi refuses it (why the cut reads the pairs)
//
// xteink-pokemon: TextCut runs the glue's page turn, GL16V now (EpdiyLcd.cpp waveformFor), not A3, whose rows end at the
// table's last phases (black drives at the end): the cut lengths and nets above were A3's. Each case now checks the
// push against GL16V's own rows - the last phase a present pair drives, + 2, never past the table - and every pixel
// against the net of its row; the decoder still reads no levels. "hard 24" stays on the self-built A3.
#include <EpdiyLcd.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

extern "C" {
#include "e0470/include/e0470_epaper_waveform.h"
#include "epdiy/src/epdiy.h"
#include "virtual_panel.h"
}

namespace {
std::string g_epdt;  // the last [EPDT] line of the glue
}

extern "C" int esp_rom_printf(const char* format, ...) {
  char line[512];
  va_list ap;
  va_start(ap, format);
  vsnprintf(line, sizeof line, format, ap);
  va_end(ap);
  if (std::strncmp(line, "[EPDT]", 6) == 0) g_epdt = line;
  return 0;
}

namespace {

constexpr int W = VP_W, H = VP_H;
constexpr int kXoe = 18, kMode = 19;
constexpr int kLadder = -1;
int failures = 0;

bool railsOk() { return true; }
void railsOff() {}

void check(bool ok, const char* what) {
  std::printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) ++failures;
}

// The ladder of CMD:PLUS_LADDER (src/platform/PlusTestPattern.h): 16 bands, 0..15 on the top half, 15..0 below.
int level(int x, int y, int field) {
  if (field >= 0) return field;
  const int band = x / (W / 16);
  return y < H / 2 ? band : 15 - band;
}

uint8_t g_fb[W / 2 * H];

bool push(int field, freeink::EpdiyLcdGray mode, const EpdWaveformPhases* table) {
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; x += 2)
      g_fb[y * W / 2 + x / 2] = static_cast<uint8_t>(level(x, y, field) | level(x + 1, y, field) << 4);
  vp_expect(table);
  return freeink::epdiyLcdDraw4bpp(g_fb, mode, false);
}

int epdtPhases() {
  const size_t at = g_epdt.find(" phases=");
  return at == std::string::npos ? -2 : std::atoi(g_epdt.c_str() + at + 8);
}

// xteink-pokemon: the page turn the glue runs, and a row's end (last driving phase + 1) and net (+1 black, -1 white).
const EpdWaveformPhases* turnTable() { return e0470_waveform_phases(&E0470_GL16V_WAVEFORM, MODE_GL16); }

int rowEnd(int to, int from) {
  int end = 0;
  for (int f = 0; f < turnTable()->phases; ++f)
    if (e0470_phase_action(turnTable(), f, to, from) != 0) end = f + 1;
  return end;
}

int rowNet(int to, int from) {
  int net = 0;
  for (int f = 0; f < turnTable()->phases; ++f) {
    const int a = e0470_phase_action(turnTable(), f, to, from);
    net += a == 1 ? 1 : a == 2 ? -1 : 0;
  }
  return net;
}

// The phases a cut push from field `from` to field `to` sends: 2 past the last phase any present pair drives, the
// whole table when that is past its end or nothing drives (render.c tail_cut_frames).
int cutPhases(int from, int to) {
  bool present[16][16] = {};
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) present[level(x, y, to)][level(x, y, from)] = true;
  int end = 0;
  for (int b = 0; b < 16; ++b)
    for (int a = 0; a < 16; ++a)
      if (present[b][a] && rowEnd(b, a) > end) end = rowEnd(b, a);
  const int all = turnTable()->phases;
  return end == 0 || end + 2 > all ? all : end + 2;
}

// Old image by the clean pass, then the target; checks the phases and every pixel against its row's net.
void turn(int from, int to, freeink::EpdiyLcdGray mode, int want, const char* what) {
  check(push(from, freeink::EpdiyLcdGray::Clean, e0470_waveform_phases(&E0470_FULL_WAVEFORM, MODE_GC16)),
        "old image by the clean pass");
  vp_net_reset();
  g_epdt.clear();
  const bool ok = push(to, mode, nullptr);
  int off = 0;
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      const int a = level(x, y, from), b = level(x, y, to);
      off += vp_net(x, y) != (vp_driven(x, y) ? rowNet(b, a) : 0);
    }
  std::printf("  .... %s: %d phases, [EPDT] phases=%d, leading skip %d, %d pixels off\n", what, vp_last_frames(),
              epdtPhases(), epd_last_leading_skip(), off);
  char line[160];
  std::snprintf(line, sizeof line, "%s: %d phases, every pixel at its row's net", what, want);
  check(ok && vp_last_frames() == want && epdtPhases() == want && epd_last_leading_skip() == 0 && off == 0, line);
}

}  // namespace

int main() {
  setvbuf(stdout, nullptr, _IOLBF, 0);
  vp_reset(kXoe, kMode);
  vp_expect(nullptr);
  freeink::EpdiyLcdConfig c = {{8, 9, 10, 11, 12, 13, 14, 15, -1, -1, -1, -1, -1, -1, -1, -1},
                               16, 40, 4, 17, 35, 8, 20, {9, 4, 10, 60}, 250,
                               {&railsOk, &railsOk, &railsOff, nullptr}, kXoe, kMode, true, 3};
  if (!freeink::epdiyLcdBegin(c, W, H, true)) {
    std::printf("FAIL epdiyLcdBegin\n");
    return 1;
  }
  using G = freeink::EpdiyLcdGray;
  turn(kLadder, 0, G::TextCut, cutPhases(kLadder, 0), "ladder -> 0 cut");
  turn(kLadder, 15, G::TextCut, cutPhases(kLadder, 15), "ladder -> 15 cut");
  turn(kLadder, 3, G::TextCut, cutPhases(kLadder, 3), "ladder -> 3 cut");
  turn(kLadder, 8, G::TextCut, cutPhases(kLadder, 8), "ladder -> 8 cut");
  turn(kLadder, 11, G::TextCut, cutPhases(kLadder, 11), "ladder -> 11 cut");
  turn(0, 8, G::TextCut, cutPhases(0, 8), "0 -> 8 alone, cut");
  turn(kLadder, 8, G::TextTurn, turnTable()->phases, "ladder -> 8 uncut");
  check(vp_faults() == 0, "no bus fault");
  freeink::epdiyLcdEnd();

  // A3 cut at 24 whatever the frame holds: 15 -> 8 does not net Φ(8) - Φ(15).
  const EpdWaveformPhases* a3 = e0470_waveform_phases(&E0470_A3_WAVEFORM, MODE_GL16);
  const EpdWaveformPhases hard = {.phases = 24, .luts = a3->luts, .phase_times = nullptr};
  uint16_t only[16] = {};
  only[15] = 1u << 8;
  const int bad = e0470_gate_phi(&hard, only, E0470_PHI_K);
  std::printf("  .... A3 cut at 24, 15 -> 8: gate_phi %d\n", bad);
  check(bad != 0, "A3 cut at 24 on a frame with 15 -> 8: gate_phi refuses it");

  std::printf(failures ? "test_a3_cut: %d check(s) failed\n" : "test_a3_cut: ok\n", failures);
  return failures ? 1 : 0;
}
