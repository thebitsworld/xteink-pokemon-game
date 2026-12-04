// Run-class tables of the E0470 (A3 page turn, clean pass), built from one potential Φ:
//
//   reference  the boot tables equal the reference model byte for byte
//   phi        0/256 cells off Φ on every run-class table; one pulse added, the white tick put
//              back, one cell removed, the wrong k, a domain short of 15 -> 15: each is caught
//   unique     a different row for every target in the domain, whole and active run; the earlier
//              A+4 draft is caught at source 0, targets (2, 3) and (7, 8), and a shared row inside a
//              partial domain is caught too
//   init       the builders refuse a table longer than its declared phases, Φ refuses a level
//              outside 0..15; built with -DNDEBUG -DG1_INIT_MUST_FAIL and either -DE0470_PHI_K=6 (A3 needs
//              36 phases) or -DE0470_CLEAN_FRAMES=49 (clean needs 50), init fails
//   rails      the clean pass flashes as GC16 does: every from -> to cell, the diagonal included, drives the pixel
//              to the black rail and to the white rail on the way (P clamped to 0..P(0), the start counted), as a
//              Kobo full refresh does; A3, a turn, does not
//   stops      where the clean pass could stop with every cell on a level (back_fb takes it, Φ stays whole): only
//              after its first 2 phases (stopped later, white staying white is on none)
//   ledger     the measurement tables are not Φ tables, and say where
//   chain      200 pages of 16 levels, a clean pass every 15 pages, back to white: every pixel
//              nets 0 and never drifts more than k from P; text-turn or the trimmed GC16 in the
//              chain, or a clean pass built for another k, leave pixels off 0
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "e0470_epaper_waveform.h"
#include "epdiy.h"
#include "g1_ref_tables.h"

static int failures = 0;

static void check(int ok, const char* test, const char* what) {
    printf("%s %s: %s\n", ok ? "  ok  " : "  FAIL", test, what);
    if (!ok) ++failures;
}

static const e0470_table_t* run_table(const char* name) {
    for (int i = 0; i < e0470_run_table_count; i++)
        if (strcmp(e0470_run_tables[i].name, name) == 0) return &e0470_run_tables[i];
    return NULL;
}

static int byte_misses(const uint8_t* a, const uint8_t* b, int phases) {
    int n = 0;
    for (int i = 0; i < phases * 64; i++) n += a[i] != b[i];
    return n;
}

static void set_action(uint8_t (*d)[16][4], int f, int to, int from, int v) {
    const int s = 6 - 2 * (from % 4);
    d[f][to][from / 4] = (uint8_t)((d[f][to][from / 4] & ~(3 << s)) | (v << s));
}

static const uint16_t every[16] = {0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF,
                                   0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF};

static uint8_t work[E0470_FULL_GL16_FRAMES][16][4];
static EpdWaveformPhases work_phases = {.phases = 0, .phase_times = NULL, .luts = (const uint8_t*)work};

static const EpdWaveformPhases* copy_of(const EpdWaveformPhases* t) {
    memcpy(work, t->luts, (size_t)t->phases * 64);
    work_phases.phases = t->phases;
    return &work_phases;
}

static void reference(void) {
    const char* t = "reference";
    const EpdWaveformPhases* a3 = run_table("A3")->phases;
    const EpdWaveformPhases* clean = run_table("clean")->phases;
    check(a3->phases == REF_A3_FRAMES && clean->phases == REF_CLEAN_FRAMES, t, "A3 34 phases, clean 50");
    check(a3->phases <= 36, t, "the page turn stays within 36 phases");
    check(byte_misses(a3->luts, &ref_a3[0][0][0], REF_A3_FRAMES) == 0, t, "A3 equals the reference byte for byte");
    check(byte_misses(clean->luts, &ref_clean[0][0][0], REF_CLEAN_FRAMES) == 0, t,
          "clean equals the reference byte for byte");
    static uint8_t ref[REF_A3_FRAMES][16][4];
    memcpy(ref, ref_a3, sizeof(ref));
    ref[17][3][1] ^= 0x10;
    check(byte_misses(a3->luts, &ref[0][0][0], REF_A3_FRAMES) == 1, t, "one reference byte changed: 1 byte differs");
}

static void phi(void) {
    const char* t = "phi";
    for (int i = 0; i < e0470_run_table_count; i++) {
        const e0470_table_t* r = &e0470_run_tables[i];
        const int bad = e0470_gate_phi(r->phases, r->domain, E0470_PHI_K);
        printf("  %s: %d/256 cells off Φ\n", r->name, bad);
        check(bad == 0, t, "run-class table nets Φ(to) - Φ(from) on every cell");
    }
    const EpdWaveformPhases* a3 = run_table("A3")->phases;
    const EpdWaveformPhases* w = copy_of(a3);
    set_action(work, 30, 0, 3, 1);  // one more black push in 3 -> 0, on a hold phase
    check(e0470_gate_phi(w, every, E0470_PHI_K) == 1, t, "one pulse added to 3 -> 0: 1/256");
    w = copy_of(a3);
    set_action(work, 0, 15, 15, 2);  // the white tick on 15 -> 15
    check(e0470_gate_phi(w, every, E0470_PHI_K) == 1, t, "white tick put back on 15 -> 15: 1/256");
    w = copy_of(a3);
    for (int f = 0; f < w->phases; f++) set_action(work, f, 7, 3, 0);  // cell 3 -> 7 removed
    check(e0470_gate_phi(w, every, E0470_PHI_K) == 1, t, "cell 3 -> 7 removed: 1/256");
    const int wrong_k = e0470_gate_phi(a3, every, 2);
    printf("  A3 against Φ for k = 2: %d/256\n", wrong_k);
    check(wrong_k == 30, t, "the wrong potential (k = 2) is off on every cell into or out of 15");
    uint16_t short_domain[16];
    memcpy(short_domain, every, sizeof(short_domain));
    short_domain[15] &= (uint16_t)~(1u << 15);
    check(e0470_gate_phi(run_table("clean")->phases, short_domain, E0470_PHI_K) == 1, t,
          "clean with a domain short of 15 -> 15 (it drives that cell): 1/256");
    check(e0470_phi(0, 4) == 18 && e0470_phi(14, 4) == 8 && e0470_phi(15, 4) == -4, t, "Φ(0) 18, Φ(14) 8, Φ(15) -k");
}

static void unique(void) {
    const char* t = "unique";
    for (int i = 0; i < e0470_run_table_count; i++) {
        const e0470_table_t* r = &e0470_run_tables[i];
        check(e0470_gate_unique(r->phases, r->domain, NULL, 0) == 0, t, r->name);
    }
    static uint8_t ap[REF_APLUS4_FRAMES][16][4];
    memcpy(ap, ref_aplus4, sizeof(ap));
    const EpdWaveformPhases aplus = {.phases = REF_APLUS4_FRAMES, .phase_times = NULL, .luts = &ap[0][0][0]};
    uint8_t bad[8][3];
    const int n = e0470_gate_unique(&aplus, every, bad, 8);
    printf("  A+4 draft:");
    for (int i = 0; i < n && i < 8; i++) printf(" source %d targets (%d, %d)", bad[i][0], bad[i][1], bad[i][2]);
    printf("\n");
    check(n == 2 && bad[0][0] == 0 && bad[0][1] == 2 && bad[0][2] == 3 && bad[1][0] == 0 && bad[1][1] == 7 &&
              bad[1][2] == 8,
          t, "A+4 draft caught at source 0, targets (2, 3) and (7, 8)");
    // A row shifted by one phase is a different row but the same active run.
    const EpdWaveformPhases* w = copy_of(run_table("A3")->phases);
    for (int f = 0; f < w->phases; f++) set_action(work, f, 9, 5, 0);
    for (int f = 0; f + 1 < w->phases; f++) set_action(work, f + 1, 9, 5, e0470_phase_action(w, f, 10, 5));
    check(e0470_gate_unique(w, every, NULL, 0) == 1, t, "5 -> 9 set to 5 -> 10 one phase late: caught on the run");
    // A partial domain (as the care pass of G7 will have): source 3 drives only 3 -> 2 and 3 -> 5.
    w = copy_of(run_table("A3")->phases);
    for (int f = 0; f < w->phases; f++) set_action(work, f, 5, 3, e0470_phase_action(w, f, 2, 3));
    uint16_t part[16] = {0};
    part[3] = (1u << 2) | (1u << 5);
    const int np = e0470_gate_unique(w, part, bad, 8);
    check(np == 1 && bad[0][0] == 3 && bad[0][1] == 2 && bad[0][2] == 5, t,
          "partial domain {3 -> 2, 3 -> 5} with one row for both: caught");
    part[3] = (1u << 2) | (1u << 7);
    check(e0470_gate_unique(w, part, NULL, 0) == 0, t, "the same table with 3 -> 5 off the domain: passes");
}

static void init_checks(void) {
    const char* t = "init";
    static uint8_t buf[E0470_CLEAN_FRAMES][16][4];
    check(e0470_a3_build(6, buf) == 0, t, "A3 for k = 6 would need 36 phases: refused, not cut to 34");
    check(e0470_clean_build(5, buf) == E0470_CLEAN_FRAMES, t, "clean stays 50 up to k = 5 (white to white, 2 x (18 + 1 + k))");
    check(e0470_clean_build(6, buf) == 0, t, "clean for k = 6 would need 52 phases: refused, not cut to 50");
    check(e0470_a3_build(E0470_PHI_K, buf) == E0470_A3_FRAMES, t, "A3 for k = 4 is built at 34 phases");
    check(e0470_phi(16, 4) == E0470_PHI_INVALID && e0470_phi(-1, 4) == E0470_PHI_INVALID, t,
          "Φ of a level outside 0..15 is E0470_PHI_INVALID");
}

// Whether from -> to reaches both rails: the pixel's place on P (from P(from), white P(15) = 0, black P(0)), a push a
// phase, held at the rails as the particles are.
static int both_rails(const EpdWaveformPhases* t, int from, int to) {
    const int black = e0470_phi(0, 0);
    int p = e0470_phi(from, 0), b = p >= black, w = p <= 0;
    for (int f = 0; f < t->phases; f++) {
        const int a = e0470_phase_action(t, f, to, from);
        if (a == 1 && p < black) p++;
        if (a == 2 && p > 0) p--;
        b |= p >= black;
        w |= p <= 0;
    }
    return b && w;
}

static int off_rails(const EpdWaveformPhases* t, const char* name) {
    int n = 0;
    printf("  %s off a rail:", name);
    for (int from = 0; from < 16; from++)
        for (int to = 0; to < 16; to++)
            if (!both_rails(t, from, to) && n++ < 12) printf(" %d->%d", from, to);
    printf("%s %d/256\n", n > 12 ? " ..." : "", n);
    return n;
}

static void rails(void) {
    const char* t = "rails";
    check(off_rails(run_table("clean")->phases, "clean") == 0, t,
          "every cell of the clean pass reaches the black rail and the white rail");
    check(off_rails(run_table("A3")->phases, "A3") > 0, t, "A3, a turn, leaves cells off a rail: the check sees it");
}

// Cells of t that, stopped after its first `phases` phases, stand on no level: net pushed so far != Φ(s) - Φ(from)
// for every s (a cell not yet started nets 0, s = from). A stop where every cell stands on a level lets back_fb take
// s and the next pass go on from it with Φ still whole.
static int off_level_after(const EpdWaveformPhases* t, int phases) {
    int n = 0;
    for (int from = 0; from < 16; from++)
        for (int to = 0; to < 16; to++) {
            int net = 0, on = 0;
            for (int f = 0; f < phases; f++) {
                const int a = e0470_phase_action(t, f, to, from);
                net += a == 1 ? 1 : a == 2 ? -1 : 0;
            }
            for (int s = 0; s < 16; s++) on |= net == e0470_phi(s, E0470_PHI_K) - e0470_phi(from, E0470_PHI_K);
            n += !on;
        }
    return n;
}

static void stops(void) {
    const char* t = "stops";
    const EpdWaveformPhases* clean = run_table("clean")->phases;
    int safe = 0, safe_last = -1, least = 256, at = -1, first = clean->phases, last = 0;
    for (int f = 0; f < clean->phases; f++)
        for (int from = 0; from < 16; from++)
            for (int to = 0; to < 16; to++)
                if (e0470_phase_action(clean, f, to, from)) {
                    if (f < first) first = f;
                    if (f + 1 > last) last = f + 1;
                }
    printf("  clean drives phases %d..%d of %d; cells on no level after each phase:", first, last - 1, clean->phases);
    for (int k = first + 1; k < last; k++) {
        const int n = off_level_after(clean, k);
        printf(" %d", n);
        if (n == 0) safe++, safe_last = k;
        if (k > 2 && n < least) least = n, at = k;
    }
    printf("\n  stops on a level inside the pass: %d, the last after %d phases; past that, fewest %d/256 after %d\n",
           safe, safe_last, least, at);
    check(off_level_after(clean, first) == 0 && off_level_after(clean, clean->phases) == 0, t,
          "before its first drive and at its end the clean pass stands every cell on a level");
    // Right-aligned rows start apart and run through pushes no level nets (between Φ(14) = 8 and Φ(15) = -k, past
    // the black rail): only the first 2 phases, 0 -> 14 and 3 more cells one or 2 pushes in, stand on levels. From
    // the 3rd, 15 -> 15 (white staying white) has started its black run from -k and is on none.
    check(safe == 2 && safe_last == 2, t,
          "inside the clean pass only phases 1 and 2 stand every cell on a level: from the 3rd to its end it cannot "
          "stop");
}

static void ledger(void) {
    const char* t = "ledger";
    check(e0470_measure_table_count == 2, t, "two measurement tables, Gl16 and Gc16");
    for (int i = 0; i < e0470_measure_table_count; i++) {
        const e0470_table_t* m = &e0470_measure_tables[i];
        for (int j = 0; j < e0470_run_table_count; j++)
            check(m->phases != e0470_run_tables[j].phases, t, "a measurement table is not in the run class");
    }
    // Against P itself (k = 0): GL16 48 is P on row 15 by definition, off at 4 -> 15, 14 -> 15 and the tick.
    int8_t led[16][16];
    e0470_phi_ledger(e0470_measure_tables[0].phases, 0, led);
    int off = 0;
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 16; b++) off += led[a][b] != 0;
    printf("  Gl16 against P: %d cells off; 4->15 %+d, 14->15 %+d, 15->15 %+d\n", off, led[4][15], led[14][15],
           led[15][15]);
    int row15 = 1;
    for (int b = 0; b < 15; b++) row15 &= led[15][b] == 0;
    check(row15, t, "P is the net of GL16 48 row 15 -> x");
    check(off == 3 && led[15][15] == -1, t, "Gl16 is off P on 3 cells, the white tick -1 among them");
    e0470_phi_ledger(e0470_measure_tables[1].phases, E0470_PHI_K, led);
    off = 0;
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 16; b++) off += led[a][b] != 0;
    printf("  Gc16 against Φ: %d cells off\n", off);
    check(off > 0, t, "Gc16 is not a Φ table");
}

// --- chain ---------------------------------------------------------------------

enum { W = 684, H = 1216, PAGES = 200, IMAGE_EVERY = 20, CLEAN_EVERY = 15 };

static int8_t net_of[2][16][16];  // [turn, clean][from][to]
static int16_t* acc;
static uint8_t* level;

static void nets(const EpdWaveformPhases* t, int8_t out[16][16]) {
    for (int a = 0; a < 16; a++)
        for (int b = 0; b < 16; b++) {
            int n = 0;
            for (int f = 0; f < t->phases; f++) {
                const int v = e0470_phase_action(t, f, b, a);
                n += v == 1 ? 1 : v == 2 ? -1 : 0;
            }
            out[a][b] = (int8_t)n;
        }
}

static unsigned seed;
static unsigned rnd(void) { return (seed = seed * 1103515245u + 12345u) >> 16; }

// A 16-level text page: white, rows of black words with a 1 px antialiased rim, the page
// number; or, every IMAGE_EVERY pages, a vertical ramp dithered over all 16 levels.
static void page(int k, uint8_t* p) {
    if (k % IMAGE_EVERY == 0) {
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) p[y * W + x] = (uint8_t)((15 * (H - 1 - y) + ((x * 7 + y * 13) % 16) * (H - 1) / 16) / (H - 1));
        return;
    }
    memset(p, 15, (size_t)W * H);
    for (int y = 40 + (int)(rnd() % 8); y + 30 < H - 80; y += 50) {
        for (int x = 40; x < W - 60;) {
            const int w = 10 + (int)(rnd() % 80);
            if (x + w > W - 40) break;
            for (int j = y - 1; j <= y + 26; j++)
                for (int i = x - 1; i <= x + w; i++)
                    p[j * W + i] = (j == y - 1 || j == y + 26 || i == x - 1 || i == x + w) ? (uint8_t)(1 + rnd() % 14) : 0;
            x += w + 12;
        }
    }
    for (int j = H - 60; j < H - 40; j++)
        for (int i = W / 2 - 10 * (k > 9) - 10; i < W / 2 + 10; i++) p[j * W + i] = (uint8_t)(rnd() % 16);
}

// Runs the chain; returns pixels whose closed-loop total is not 0. *drift = max over t of
// |net so far - (P(level now) - P(level at start))|.
static int chain(const EpdWaveformPhases* turn, const EpdWaveformPhases* clean, int* median, int* p95, int* worst,
                 int* drift) {
    nets(turn, net_of[0]);
    nets(clean, net_of[1]);
    static uint8_t next[W * H];
    memset(acc, 0, sizeof(int16_t) * W * H);
    memset(level, 15, (size_t)W * H);
    seed = 1;
    *drift = 0;
    for (int k = 1; k <= PAGES + 1; k++) {
        if (k <= PAGES) page(k, next);
        else memset(next, 15, sizeof(next));  // back to white to close the loop
        const int c = k <= PAGES && k % CLEAN_EVERY == 0;
        for (int i = 0; i < W * H; i++) {
            acc[i] += net_of[c][level[i]][next[i]];
            level[i] = next[i];
            const int d = abs(acc[i] - e0470_phi(level[i], 0));
            if (d > *drift) *drift = d;
        }
    }
    static int hist[4096];
    memset(hist, 0, sizeof(hist));
    int nonzero = 0;
    for (int i = 0; i < W * H; i++) {
        const int v = abs(acc[i]);
        nonzero += v != 0;
        hist[v < 4095 ? v : 4095]++;
    }
    int seen = 0;
    *median = *p95 = *worst = -1;
    for (int v = 0; v < 4096; v++) {
        if (!hist[v]) continue;
        seen += hist[v];
        if (*median < 0 && seen > W * H / 2) *median = v;
        if (*p95 < 0 && seen > (int)(0.95 * (W * H - 1))) *p95 = v;
        *worst = v;
    }
    return nonzero;
}

static void chains(void) {
    const char* t = "chain";
    acc = malloc(sizeof(int16_t) * W * H);
    level = malloc((size_t)W * H);
    const EpdWaveformPhases* a3 = run_table("A3")->phases;
    const EpdWaveformPhases* clean = run_table("clean")->phases;
    static uint8_t clean2[E0470_CLEAN_FRAMES][16][4];
    const EpdWaveformPhases clean_k2 = {
        .phases = e0470_clean_build(2, clean2), .phase_times = NULL, .luts = &clean2[0][0][0]};
    struct {
        const char* name;
        const EpdWaveformPhases *turn, *clean;
        int want_zero;
    } cases[] = {
        {"A3 + clean", a3, clean, 1},
        {"text-turn + clean", e0470_waveform_phases(&E0470_TEXTTURN_WAVEFORM, MODE_GL16), clean, 0},
        {"A3 + trimmed GC16 (GC36)", a3, e0470_waveform_phases(&E0470_WAVEFORM, MODE_GC16), 0},
        {"A3 (k = 4) + clean built for k = 2", a3, &clean_k2, 0},
    };
    for (unsigned i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        int med, p95, worst, drift;
        const int nz = chain(cases[i].turn, cases[i].clean, &med, &p95, &worst, &drift);
        printf("  %s: closed loop median %d / p95 %d / max %d, %d pixels off 0, drift from P max %d\n", cases[i].name,
               med, p95, worst, nz, drift);
        if (cases[i].want_zero) {
            check(nz == 0, t, "every pixel nets 0 after 200 pages and the white page");
            check(drift <= E0470_PHI_K, t, "no pixel drifts more than k from P on the way");
        } else {
            check(nz > 0, t, "a table off Φ in the chain leaves pixels off 0");
        }
    }
    free(acc);
    free(level);
}

// Bench hook (MAN den): j extra black pushes on every row to 0 of the live A3 table, refused past its length, then the
// real table back.
static int table_black(const char* name, int to, int from) {
    const EpdWaveformPhases* t = run_table(name)->phases;
    int n = 0;
    for (int f = 0; f < t->phases; f++) n += e0470_phase_action(t, f, to, from) == 1;
    return n;
}
static int a3_black(int to, int from) { return table_black("A3", to, from); }
static void bench_black_extra(void) {
    const int base = a3_black(0, 15), gray = a3_black(0, 7), other = a3_black(5, 15);
    const int ok3 = e0470_a3_probe_black_extra(3) > 0;
    const int plus3 = a3_black(0, 15) == base + 3 && a3_black(0, 7) == gray + 3 && a3_black(5, 15) == other;
    const int refused = e0470_a3_probe_black_extra(40) == 0 && a3_black(0, 15) == base;
    const int back = e0470_a3_probe_black_extra(0) > 0 && a3_black(0, 15) == base;
    check(ok3 && plus3 && refused && back, "bench black extra",
          "j = 3 adds 3 black pushes to rows to 0 only; j = 40 is refused and the real table is back");
    const int grown = e0470_a3_probe_black_extra(12) == E0470_A3_FRAMES + 2 && run_table("A3")->phases->phases == E0470_A3_FRAMES + 2 &&
                      a3_black(0, 15) == base + 12;
    const int shrunk = e0470_a3_probe_black_extra(0) == E0470_A3_FRAMES && run_table("A3")->phases->phases == E0470_A3_FRAMES;
    check(grown && shrunk, "bench black extra", "j = 12 grows A3 to 36 phases; j = 0 puts back 34");
    const int c0 = table_black("clean", 0, 0), c15 = table_black("clean", 0, 15), cw = table_black("clean", 15, 0);
    const int c3 = e0470_clean_probe_black_extra(3) == E0470_CLEAN_FRAMES && table_black("clean", 0, 0) == c0 + 3 &&
                   table_black("clean", 0, 15) == c15 + 3 && table_black("clean", 15, 0) == cw;
    const int c40 = e0470_clean_probe_black_extra(40) == 0 && table_black("clean", 0, 0) == c0;
    check(c3 && c40, "bench black extra", "clean j = 3 adds 3 black pushes to rows to 0 only; j = 40 is refused, real table back");
    check(e0470_gate_phi(run_table("A3")->phases, run_table("A3")->domain, E0470_PHI_K) == 0 &&
          e0470_gate_phi(run_table("clean")->phases, run_table("clean")->domain, E0470_PHI_K) == 0, "bench black extra",
          "the real A3 and clean pass gate_phi again after the bench");
}

// xteink-pokemon experiment: A3 re-presses black that stays black (n white, then n black, net 0) and touches no other
// cell; 0 puts the held diagonal back; a count past the table is refused.
static int table_white(const char* name, int to, int from) {
    const EpdWaveformPhases* t = run_table(name)->phases;
    int n = 0;
    for (int f = 0; f < t->phases; f++) n += e0470_phase_action(t, f, to, from) == 2;
    return n;
}
static void black_topup(void) {
    const int b15 = a3_black(0, 15), w07 = table_white("A3", 15, 7);
    const int held = a3_black(0, 0) == 0 && table_white("A3", 0, 0) == 0;
    const int on = e0470_a3_set_black_topup(2) == E0470_A3_FRAMES;
    // White first: the last push on the cell is black.
    const EpdWaveformPhases* t = run_table("A3")->phases;
    const int order = e0470_phase_action(t, 0, 0, 0) == 2 && e0470_phase_action(t, 1, 0, 0) == 2 &&
                      e0470_phase_action(t, 2, 0, 0) == 1 && e0470_phase_action(t, 3, 0, 0) == 1;
    const int cell = a3_black(0, 0) == 2 && table_white("A3", 0, 0) == 2;
    const int others = a3_black(0, 15) == b15 && table_white("A3", 15, 7) == w07 && a3_black(7, 7) == 0 &&
                       table_white("A3", 15, 15) == 0;
    const int gates = e0470_gate_phi(t, run_table("A3")->domain, E0470_PHI_K) == 0 &&
                      e0470_gate_unique(t, run_table("A3")->domain, NULL, 0) == 0;
    const int refused = e0470_a3_set_black_topup(40) == 0 && a3_black(0, 0) == 2;  // the previous table stays
    const int back = e0470_a3_set_black_topup(0) == E0470_A3_FRAMES && a3_black(0, 0) == 0 && table_white("A3", 0, 0) == 0;
    check(held && on && order && cell && others && gates && refused && back, "black top-up",
          "n = 2 puts 2 white then 2 black on 0 -> 0 only, the gates still pass; 40 is refused; 0 holds the cell again");
}

// xteink-pokemon: a black depth deepens Φ(0) and keeps both run-class tables on Φ (both gates), A3 at 34 phases;
// depth 0 gives back the tables init built.
static void black_depth(void) {
    int a = 0, c = 0;
    const int phi0 = e0470_phi(0, E0470_PHI_K);
    const int ok4 = e0470_set_black_depth(4, &a, &c) && e0470_phi(0, E0470_PHI_K) == phi0 + 4 && a == E0470_A3_FRAMES &&
                    c > E0470_CLEAN_FRAMES && c <= 64;
    const e0470_table_t* tables[] = {run_table("A3"), run_table("clean")};
    int gates = 1;
    for (int i = 0; i < 2; i++)
        gates &= e0470_gate_phi(tables[i]->phases, tables[i]->domain, E0470_PHI_K) == 0 &&
                 e0470_gate_unique(tables[i]->phases, tables[i]->domain, NULL, 0) == 0;
    const int deeper = a3_black(0, 15) > 0 && table_black("clean", 0, 15) > 0;
    const int refused = !e0470_set_black_depth(20, NULL, NULL) && e0470_phi(0, E0470_PHI_K) == phi0 + 4;
    const int back = e0470_set_black_depth(0, &a, &c) && e0470_phi(0, E0470_PHI_K) == phi0 && a == E0470_A3_FRAMES &&
                     c == E0470_CLEAN_FRAMES;
    check(ok4 && gates && deeper && refused && back, "black depth",
          "depth 4: Φ(0) + 4, A3 still 34 phases, clean longer, both gates pass; 20 refused; 0 gives back 34 / 50");
}

// xteink-pokemon: A3R holds every unchanged pixel, runs the clean pass's row on every changed one, and is as long as it.
static void a3r(void) {
    const EpdWaveformPhases* r = run_table("A3R")->phases;
    const EpdWaveformPhases* c = run_table("clean")->phases;
    int diag = 0, rows = 0;
    for (int f = 0; f < r->phases; f++)
        for (int v = 0; v < 16; v++) diag |= e0470_phase_action(r, f, v, v);
    for (int to = 0; to < 16; to++)
        for (int from = 0; from < 16; from++) {
            if (from == to) continue;
            for (int f = 0; f < r->phases; f++)
                rows += e0470_phase_action(r, f, to, from) != e0470_phase_action(c, f, to, from);
        }
    check(r->phases == c->phases && diag == 0 && rows == 0, "A3R",
          "same length as the clean pass, unchanged pixels held, every changed pixel on the clean pass's row");
}

int main(void) {
#ifdef G1_INIT_MUST_FAIL
    // A table longer than its declared phases; with asserts off init must still say no.
    static uint8_t buf[E0470_CLEAN_FRAMES][16][4];
    // The builder itself refuses the longer table (it would otherwise be cut to the declared length).
    const int ok = !e0470_waveform_init() && (E0470_CLEAN_FRAMES >= 50 || e0470_clean_build(E0470_PHI_K, buf) == 0);
    printf("%s init: k = %d, clean declared %d, NDEBUG: init returns false\n", ok ? "  ok  " : "  FAIL", E0470_PHI_K,
           E0470_CLEAN_FRAMES);
    return ok ? 0 : 1;
#endif
    check(e0470_waveform_init(), "init", "init builds both run-class tables and passes both gates");
    init_checks();
    reference();
    phi();
    unique();
    rails();
    stops();
    ledger();
    chains();
    bench_black_extra();
    black_topup();
    black_depth();
    a3r();
    if (failures) {
        printf("run-class tables: %d check(s) failed\n", failures);
        return 1;
    }
    printf("run-class tables: ok\n");
    return 0;
}
