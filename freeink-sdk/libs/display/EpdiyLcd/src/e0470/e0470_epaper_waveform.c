/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 *
 * E0470A01 波形装配：裁剪默认表、8 灰阶、跟随 DU。
 * 自行调整屏幕波形会使设备失去保修。
 *
 * E0470A01 waveform assembly: trimmed default, 8-gray, follow DU.
 * Changing panel waveforms voids the warranty.
 */

#include "e0470_epaper_waveform.h"

#include <assert.h>
#include <string.h>

#include "e0470_waveform_trim.h"
#include "du.h"
#include "gc16.h"
#include "gl16.h"
#include "gray8_gc16.h"
#include "gray8_gl16.h"

// 温度档 0-50°C。在此固件中没有温度分档的演示。
// / One 0–50°C temp range. This firmware has no multi-range demo.
static const EpdWaveformTempInterval e0470_intervals[] = {
    { .min = 0, .max = 50 },
};

// 把 (from, to) 的一个 2bit 动作写进 epdiy 的表：data[frame][to][from/4]，高位是 from0。
// / Write one 2-bit (from, to) action into the epdiy table: data[frame][to][from/4], MSB is from0.
static inline void lut_or(uint8_t (*data)[16][4], int f, int to, int from, int action) {
    data[f][to][from / 4] |= (uint8_t)(action << (6 - 2 * (from % 4)));
}

static inline int lut_get(const uint8_t (*data)[16][4], int f, int to, int from) {
    return (data[f][to][from / 4] >> (6 - 2 * (from % 4))) & 3;
}

void e0470_follow_lut_build(int frames, uint8_t (*dst)[16][4]) {
    memset(dst, 0, (size_t)frames * 16 * 4);
    // 两个方向各有自己的满推次数；短表（连续 DU 单帧、连调 dufr n）按表长封顶。
    // / Each direction has its own full-push count; short tables (1-frame
    // continuous DU, live-tune dufr n) cap at the table length.
    const int black_max = frames < E0470_FOLLOW_BLACK_FRAMES ? frames : E0470_FOLLOW_BLACK_FRAMES;
    const int white_max = frames < E0470_FOLLOW_WHITE_FRAMES ? frames : E0470_FOLLOW_WHITE_FRAMES;
    for (int to = 0; to < 16; to++) {
        for (int from = 0; from < 16; from++) {
            if (to == from) continue;
            const int diff = to > from ? to - from : from - to;
            const int action = to > from ? 2 : 1;  // 往白推 0b10，往黑推 0b01 / 0b10 erase, 0b01 darken
            const int budget = action == 2 ? white_max : black_max;
            // 推动次数 = ceil(diff · 满推 / 15)，至少 1：差得远多推，差得近少推。
            // / Push count = ceil(diff · full / 15), at least 1: far travels more, near travels less.
            const int pushes = (diff * budget + 14) / 15;
            for (int f = 0; f < pushes; f++) lut_or(dst, f, to, from, action);
        }
    }
}

/* ---- 跟随 DU：开机按公式生成 / Follow DU: built at boot ---- */
static uint8_t e0470_follow_data[E0470_FOLLOW_FRAMES][16][4];
static const EpdWaveformPhases e0470_follow_phases = {
    .phases = E0470_FOLLOW_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_follow_data[0],
};
static const EpdWaveformPhases* e0470_follow_ranges[] = { &e0470_follow_phases };
static const EpdWaveformMode e0470_follow_mode = {
    .type = 1,  // MODE_DU / MODE_DU
    .temp_ranges = 1,
    .range_data = &e0470_follow_ranges[0],
};
static const EpdWaveformMode* e0470_follow_modes[] = { &e0470_follow_mode };

const EpdWaveform E0470_FOLLOW_WAVEFORM = {
    .num_modes = 1,
    .num_temp_ranges = 1,
    .mode_data = e0470_follow_modes,
    .temp_intervals = e0470_intervals,
};

/* ---- 阈值 DU / Threshold DU ---- */
// 源表只认目标 0/15。中间灰按 50/50 切开，暗的走整段到黑、亮的走整段到白。
// from 不切片，沿用源表对真实起点的时间序列，上一帧残留的浅墨也会被推到黑或白。
// / Source tables only drive dest 0/15. Mid grays split 50/50: dark runs
// the full path to black, light the full path to white. from is not sliced;
// the source time series for the real start is reused, so leftover ink
// from the last frame is also pushed to black or white.
static uint8_t e0470_complete_du_data[E0470_FULL_DU_FRAMES][16][4];
static const EpdWaveformPhases e0470_complete_du_phases = {
    .phases = E0470_FULL_DU_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_complete_du_data[0],
};
static const EpdWaveformPhases* e0470_complete_du_ranges[] = {
    &e0470_complete_du_phases,
};
static const EpdWaveformMode e0470_complete_du_mode = {
    .type = 1,
    .temp_ranges = 1,
    .range_data = &e0470_complete_du_ranges[0],
};

static void e0470_complete_du_build(void) {
    memset(e0470_complete_du_data, 0, sizeof(e0470_complete_du_data));
    for (int to = 0; to < 16; to++) {
        const int to_bin = to < 8 ? 0 : 15;
        for (int from = 0; from < 16; from++) {
            for (int f = 0; f < E0470_FULL_DU_FRAMES; f++) {
                const int action = lut_get(e0470_full_du_data, f, to_bin, from);
                if (action != 0) lut_or(e0470_complete_du_data, f, to, from, action);
            }
        }
    }
}

// 白底 15→15 源表全保持。挂在已经「往白推」的那一相上再推 1 帧，不增加相数。
// 差分会跳过未变白像素，GL16 必须走全像素这帧才打到白底。
// / Source 15→15 is all-hold. Hang one extra white push on an already-white
// phase without adding phases. Diff skips unchanged white; GL16 must be
// full-pixel for this tick to hit the white background.
static void e0470_gl16_white_tick(uint8_t (*data)[16][4], int frames) {
    int tick = -1;
    for (int f = frames - 1; f >= 0; f--) {
        for (int from = 0; from < 15; from++) {
            if (lut_get(data, f, 15, from) == 2) {
                tick = f;
                break;
            }
        }
        if (tick >= 0) break;
    }
    if (tick < 0) tick = frames > 2 ? frames - 3 : 0;
    lut_or(data, tick, 15, 15, 2);
}

// 把每条 (to, from) 的活跃段搬到从第 0 相开始，即左对齐。e0470_waveform_trim() 交出来的
// 是右对齐的（序列都贴到保持相之前），所以不等长的方向起拍时间不同；左对齐让它们同起拍。
// / Move each (to, from) active run to start at phase 0, i.e. left-align it.
// e0470_waveform_trim() hands back right-aligned sequences pinned to the hold phases, so
// directions of unequal length start on different beats; left-aligning puts them together.
static void e0470_left_align(const uint8_t (*src)[16][4], int frames, uint8_t (*dst)[16][4]) {
    memset(dst, 0, (size_t)frames * 16 * 4);
    for (int to = 0; to < 16; to++) {
        for (int from = 0; from < 16; from++) {
            uint8_t seq[64];
            for (int f = 0; f < frames; f++) seq[f] = (uint8_t)lut_get(src, f, to, from);
            int a = 0;
            while (a < frames && seq[a] == 0) a++;
            int z = frames;
            while (z > a && seq[z - 1] == 0) z--;
            for (int f = a; f < z; f++) lut_or(dst, f - a, to, from, seq[f]);
        }
    }
}

/* ---- 完整表 / Full tables ---- */
// DU 20 相，GC16 48 相；GL16 用 RAM 副本以便白底补 1 帧。
// / DU 20, GC16 48; GL16 uses a RAM copy so the white-bg tick can be added.
static uint8_t e0470_full_gl16_live[E0470_FULL_GL16_FRAMES][16][4];
static const EpdWaveformPhases e0470_full_gl16_live_phases = {
    .phases = E0470_FULL_GL16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_full_gl16_live[0],
};
static const EpdWaveformPhases* e0470_full_gl16_live_ranges[] = {
    &e0470_full_gl16_live_phases,
};
static const EpdWaveformMode e0470_full_gl16_live_mode = {
    .type = 5, .temp_ranges = 1, .range_data = &e0470_full_gl16_live_ranges[0],
};
static const EpdWaveformMode* e0470_full_modes[] = {
    &e0470_full_du_mode,
    &e0470_full_gc16_mode,
    &e0470_full_gl16_live_mode,
};

const EpdWaveform E0470_FULL_WAVEFORM = {
    .num_modes = 3,
    .num_temp_ranges = 1,
    .mode_data = e0470_full_modes,
    .temp_intervals = e0470_intervals,
};

/* ---- 8 灰阶表 / 8-gray tables ---- */
// GC16 / GL16 各 30 相，拿灰阶档数换速度。
// / GC16 / GL16 30 phases each; trade gray steps for speed.
static const EpdWaveformMode* e0470_gray8_modes[] = {
    &e0470_complete_du_mode,
    &e0470_gray8_gc16_mode,
    &e0470_gray8_gl16_mode,
};

const EpdWaveform E0470_GRAY8_WAVEFORM = {
    .num_modes = 3,
    .num_temp_ranges = 1,
    .mode_data = e0470_gray8_modes,
    .temp_intervals = e0470_intervals,
};

/* ---- 默认表 / Default tables ---- */
// 完整灰阶表裁掉余量，开机算进 RAM。
// / Trim slack from the full gray tables into RAM at boot.
static uint8_t e0470_gc16_data[E0470_FULL_GC16_FRAMES][16][4];
static uint8_t e0470_gl16_data[E0470_FULL_GL16_FRAMES][16][4];
static const EpdWaveformPhases e0470_gc16_phases = {
    .phases = E0470_GC16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_gc16_data[0],
};
static const EpdWaveformPhases e0470_gl16_phases = {
    .phases = E0470_GL16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_gl16_data[0],
};
static const EpdWaveformPhases* e0470_gc16_ranges[] = { &e0470_gc16_phases };
static const EpdWaveformPhases* e0470_gl16_ranges[] = { &e0470_gl16_phases };
static const EpdWaveformMode e0470_gc16_mode = {
    .type = 2, .temp_ranges = 1, .range_data = &e0470_gc16_ranges[0],
};
static const EpdWaveformMode e0470_gl16_mode = {
    .type = 5, .temp_ranges = 1, .range_data = &e0470_gl16_ranges[0],
};
static const EpdWaveformMode* e0470_modes[] = {
    &e0470_complete_du_mode,
    &e0470_gc16_mode,
    &e0470_gl16_mode,
};

const EpdWaveform E0470_WAVEFORM = {
    .num_modes = 3,
    .num_temp_ranges = 1,
    .mode_data = e0470_modes,
    .temp_intervals = e0470_intervals,
};

/* ---- 文字转页表 / Text-turn table ---- */
// 取裁剪后的 GL16（37 相，快），但把每条 (to, from) 序列**左对齐**，让所有方向同一起拍。
// e0470_waveform_trim() 是右对齐的：它把不等长的序列都贴到保持相之前，于是「新文字推黑」
// 13 相比「旧文字擦白」18 相晚 5 相开始，中间那几相整页是白的 —— 翻页可见的白闪。
// 左对齐后两者同时开始，是交叉淡化，没有白场；相数仍是 37，不比裁剪表慢。
// 对角线再清零：未变化的像素完全不驱动（原地重推一个黑像素会先擦白再推黑）。
// / Take the trimmed GL16 (37 phases, fast) but **left-align** every (to, from) sequence so
// all directions start on the same beat. e0470_waveform_trim() right-aligns instead, pinning
// unequal sequences to the hold phases, so the 13-phase write of the new text starts 5 phases
// after the 18-phase erase of the old one and the page is blank white in between -- the flash
// a turn shows. Left-aligned they begin together, a cross-fade with no white field, still 37
// phases. The diagonal is then cleared so unchanged pixels are not driven at all.
static uint8_t e0470_textturn_gl16_data[E0470_GL16_FRAMES][16][4];
static const EpdWaveformPhases e0470_textturn_gl16_phases = {
    .phases = E0470_GL16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_textturn_gl16_data[0],
};
static const EpdWaveformPhases* e0470_textturn_gl16_ranges[] = { &e0470_textturn_gl16_phases };
static const EpdWaveformMode e0470_textturn_gl16_mode = {
    .type = 5, .temp_ranges = 1, .range_data = &e0470_textturn_gl16_ranges[0],
};
static const EpdWaveformMode* e0470_textturn_modes[] = {
    &e0470_textturn_gl16_mode,
};

const EpdWaveform E0470_TEXTTURN_WAVEFORM = {
    .num_modes = 1,
    .num_temp_ranges = 1,
    .mode_data = e0470_textturn_modes,
    .temp_intervals = e0470_intervals,
};

/* ---- xteink-pokemon: the vendor's page turn ("GL16V") ---- */
// The trimmed manufacturer GL16 (37 phases, right-aligned) with the edits the vendor firmware (CloudZao
// Metalio-E-INK4-Plus, MIT: lut.c gl16_changed_phase, my_waveform.c) and Mikeung/metalio-4plus-firmware (MIT:
// metalio_waveform.c wf_gl16_clean_diff) both make, so text stays evenly black page after page:
//   to black (0): black drives only, as many as the full 48-phase GL16 row gives, right-aligned; black -> black gets
//                 E0470_GL16V_BLACK_HOLD black ticks at the end, so a stroke landing on last page's black is driven
//                 again instead of fading (the self-built A3 holds the diagonal and lets it fade);
//   grey held at the same level (1..14): not driven, so covers do not flash;
//   white -> white: the extra white tick e0470_gl16_white_tick already hung;
//   every other transition: the trimmed GL16 as it is.
// epdiy looks every pixel of a dirty row and column up in the table, unchanged ones included, which is what lets
// the black -> black ticks reach the old strokes.
static uint8_t e0470_gl16v_data[E0470_GL16_FRAMES][16][4];
static const EpdWaveformPhases e0470_gl16v_phases = {
    .phases = E0470_GL16_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_gl16v_data[0],
};
static const EpdWaveformPhases* e0470_gl16v_ranges[] = { &e0470_gl16v_phases };
static const EpdWaveformMode e0470_gl16v_mode = {
    .type = 5, .temp_ranges = 1, .range_data = &e0470_gl16v_ranges[0],
};
static const EpdWaveformMode* e0470_gl16v_modes[] = { &e0470_gl16v_mode };
const EpdWaveform E0470_GL16V_WAVEFORM = {
    .num_modes = 1,
    .num_temp_ranges = 1,
    .mode_data = e0470_gl16v_modes,
    .temp_intervals = e0470_intervals,
};

static void e0470_gl16v_build(void) {
    memcpy(e0470_gl16v_data, e0470_gl16_data, sizeof(e0470_gl16v_data));  // trimmed, white tick already on
    for (int from = 0; from < 16; from++) {
        // To black: count the full table's black drives, drop everything else, put them back at the end.
        int blacks = 0;
        for (int f = 0; f < E0470_FULL_GL16_FRAMES; f++)
            if (lut_get(e0470_full_gl16_data, f, 0, from) == 1) blacks++;
        if (from == 0 && blacks < E0470_GL16V_BLACK_HOLD) blacks = E0470_GL16V_BLACK_HOLD;
        if (blacks > E0470_GL16_FRAMES) blacks = E0470_GL16_FRAMES;
        for (int f = 0; f < E0470_GL16_FRAMES; f++)
            e0470_gl16v_data[f][0][from / 4] &= (uint8_t)~(3u << (6 - 2 * (from % 4)));
        for (int f = E0470_GL16_FRAMES - blacks; f < E0470_GL16_FRAMES; f++) lut_or(e0470_gl16v_data, f, 0, from, 1);
    }
    for (int v = 1; v < 15; v++)  // grey held: not driven
        for (int f = 0; f < E0470_GL16_FRAMES; f++)
            e0470_gl16v_data[f][v][v / 4] &= (uint8_t)~(3u << (6 - 2 * (v % 4)));
}

/* ---- One potential for the glass / One potential for the glass ---- */
// P(x) is the net push of the vendor GL16 48 row 15 -> x (action 1 counts +1, action 2 counts -1).
// Φ = P with Φ(15) = -k: every run-class table drives from -> to with a net push of exactly
// Φ(to) - Φ(from), so any sequence of passes over those tables nets Φ(last) - Φ(first) on every
// pixel, and 0 once a pixel is back where it started.
static const int8_t e0470_p[16] = { 18, 17, 16, 16, 15, 15, 15, 14, 14, 13, 13, 12, 11, 10, 8, 0 };

// xteink-pokemon: pushes past the black rail (e0470_set_black_depth), the black counterpart of k. Φ(0) grows by it, so
// every table that drives to 0 pushes that much more black and every table that leaves 0 that much more white: still
// net Φ(to) - Φ(from) on every cell (DC-balanced), the black only deeper. 0 = the vendor's P(0).
static int e0470_black_depth = 0;

int e0470_phi(int level, int k) {
    if (level < 0 || level > 15) return E0470_PHI_INVALID;
    return level == 15 ? -k : level == 0 ? e0470_p[0] + e0470_black_depth : e0470_p[level];
}

// Holds after the longest row of a Φ table.
#define E0470_PHI_HOLD 2

// Active run (first to last non-hold phase) of (from, to) copied into seq; returns its length.
static int active_row(const uint8_t (*data)[16][4], int frames, int to, int from, uint8_t* seq) {
    int a = 0, z = frames;
    while (a < z && lut_get(data, a, to, from) == 0) a++;
    while (z > a && lut_get(data, z - 1, to, from) == 0) z--;
    for (int f = a; f < z; f++) seq[f - a] = (uint8_t)lut_get(data, f, to, from);
    return z - a;
}

// Bench only (e0470_a3_probe_black_extra, e0470_clean_probe_black_extra): extra black pushes past the black rail on every
// row to 0, and the A3 length a bench build may grow to; the real values outside a bench.
static int e0470_a3_black_extra = 0, e0470_clean_black_extra = 0, e0470_a3_limit = E0470_A3_FRAMES;
// xteink-pokemon experiment (e0470_a3_set_black_topup): pushes white then black on the 0 -> 0 cell of A3, 0 = held.
static int e0470_a3_black_topup = 0;
// xteink-pokemon: the clean table may grow to E0470_CLEAN_CAPACITY phases only with a black depth (e0470_set_black_depth).
#define E0470_CLEAN_CAPACITY 64
static int e0470_clean_limit = E0470_CLEAN_FRAMES;

int e0470_a3_build(int k, uint8_t (*dst)[16][4]) {
    if (k < 0 || k > 8) return 0;
    memset(dst, 0, (size_t)E0470_FULL_GL16_FRAMES * 16 * 4);
    int longest = 0;
    for (int to = 0; to < 16; to++) {
        // Row 15 -> to of GL16 48 = sat black pushes, then the tail (kicks and rests) kept as is.
        uint8_t tail[E0470_FULL_GL16_FRAMES];
        int sat = 0, ntail = 0;
        if (to != 15) {
            ntail = active_row(e0470_full_gl16_data, E0470_FULL_GL16_FRAMES, to, 15, tail);
            while (sat < ntail && tail[sat] == 1) sat++;
        }
        for (int from = 0; from < 16; from++) {
            if (from == to) {
                // xteink-pokemon: black that stays black may be re-pressed (white then black, net 0); every other
                // unchanged pixel is held: not driven.
                if (to == 0 && e0470_a3_black_topup > 0) {
                    const int n = 2 * e0470_a3_black_topup;
                    if (n + E0470_PHI_HOLD > e0470_a3_limit) return 0;
                    int f = 0;
                    for (int i = 0; i < e0470_a3_black_topup; i++) lut_or(dst, f++, to, from, 2);
                    for (int i = 0; i < e0470_a3_black_topup; i++) lut_or(dst, f++, to, from, 1);
                    if (n > longest) longest = n;
                }
                continue;
            }
            const int phi = e0470_phi(from, k);
            // To white: Φ(from) + k white pushes, past the white rail. Elsewhere: meet the sat
            // black run of 15 -> to from where Φ(from) already stands (black when short of it,
            // white when past it), then the tail. From 15 that is sat + k black, past the black rail.
            // xteink-pokemon: P(to) is the vendor row's net, so a row to 0 adds the black depth itself (rows from 0 get
            // their extra white through Φ(from) above).
            const int black =
                (to == 15 ? 0 : sat > phi ? sat - phi : 0) + (to == 0 ? e0470_a3_black_extra + e0470_black_depth : 0);
            const int white = to == 15 ? phi - e0470_phi(15, k) : phi > sat ? phi - sat : 0;
            const int n = black + white + ntail - sat;
            if (n + E0470_PHI_HOLD > e0470_a3_limit) return 0;
            int f = 0;
            for (int i = 0; i < black; i++) lut_or(dst, f++, to, from, 1);
            for (int i = 0; i < white; i++) lut_or(dst, f++, to, from, 2);
            for (int i = sat; i < ntail; i++) lut_or(dst, f++, to, from, tail[i]);
            if (n > longest) longest = n;
        }
    }
    return longest + E0470_PHI_HOLD;
}

// One row of the clean table, the vendor GC16 48 as the frame, as a Kobo full refresh runs GC16: every pixel, the
// unchanged ones too, is erased to the white rail, driven to the black rail, then set by GC16's own ladder of 15 -> to
// (its tail after the black run). The erase and the black run each go E0470_CLEAN_PAST pushes past their rail (a white
// pixel, at Φ(15) = -k, is k past it already and is not erased), their lengths set so the row nets Φ(to) - Φ(from).
// To white: black past the black rail, then white to Φ(15).
static int clean_row(int k, int to, int from, uint8_t* seq) {
    int n = 0;
    if (to == 15) {
        const int black = e0470_phi(0, k) + E0470_CLEAN_PAST - e0470_phi(from, k);
        const int white = e0470_phi(0, k) + E0470_CLEAN_PAST - e0470_phi(15, k);
        for (int i = 0; i < black; i++) seq[n++] = 1;
        for (int i = 0; i < white; i++) seq[n++] = 2;
        return n;
    }
    uint8_t ladder[E0470_FULL_GC16_FRAMES];
    const int len = active_row(e0470_full_gc16_data, E0470_FULL_GC16_FRAMES, to, 15, ladder);
    int sat = 0, net = 0;
    while (sat < len && ladder[sat] == 1) sat++;
    for (int i = sat; i < len; i++) net += ladder[i] == 1 ? 1 : ladder[i] == 2 ? -1 : 0;
    const int past = from == 15 ? k : E0470_CLEAN_PAST;
    const int erase = e0470_phi(from, k) + past;
    const int black = e0470_phi(to, k) - net + past + (to == 0 ? e0470_clean_black_extra : 0);
    for (int i = 0; i < erase; i++) seq[n++] = 2;
    for (int i = 0; i < black; i++) seq[n++] = 1;
    for (int i = sat; i < len; i++) seq[n++] = ladder[i];
    return n;
}

int e0470_clean_build(int k, uint8_t (*dst)[16][4]) {
    if (k < 0 || k > 8) return 0;
    uint8_t seq[2 * E0470_FULL_GC16_FRAMES];
    int longest = 0;
    for (int to = 0; to < 16; to++)
        for (int from = 0; from < 16; from++) {
            const int n = clean_row(k, to, from, seq);
            if (n > longest) longest = n;
        }
    const int phases = longest + E0470_PHI_HOLD;
    if (phases > e0470_clean_limit) return 0;
    memset(dst, 0, (size_t)phases * 16 * 4);  // the rows are right-aligned within these phases
    for (int to = 0; to < 16; to++)
        for (int from = 0; from < 16; from++) {
            const int n = clean_row(k, to, from, seq);
            for (int i = 0; i < n; i++) lut_or(dst, longest - n + i, to, from, seq[i]);  // right-aligned
        }
    return phases;
}

// xteink-pokemon: the page turn that resets history ("A3R"): every pixel that changes runs its row of the clean pass
// (through the far rail, then to its level), every unchanged pixel is held. A turn by A3 takes a pixel straight to
// its new level, and the black it reaches depends on what the pixel went through before (the owner's photos,
// 2026-12-04: after 12-13 A3 turns the text came out in darker and fainter patches, every clean page was even). A
// pixel already at the rail its row starts toward does not move during that run, so plain text on white shows no
// flash; a grey edge or an old glyph under a new one blinks. As long as the clean pass, right-aligned like it.
int e0470_a3r_build(int k, uint8_t (*dst)[16][4]) {
    if (k < 0 || k > 8) return 0;
    uint8_t seq[2 * E0470_FULL_GC16_FRAMES];
    int longest = 0;
    for (int to = 0; to < 16; to++)
        for (int from = 0; from < 16; from++) {
            const int n = clean_row(k, to, from, seq);
            if (n > longest) longest = n;
        }
    const int phases = longest + E0470_PHI_HOLD;
    if (phases > e0470_clean_limit) return 0;
    memset(dst, 0, (size_t)phases * 16 * 4);
    for (int to = 0; to < 16; to++)
        for (int from = 0; from < 16; from++) {
            if (from == to) continue;  // held: an unchanged pixel is not driven
            const int n = clean_row(k, to, from, seq);
            for (int i = 0; i < n; i++) lut_or(dst, longest - n + i, to, from, seq[i]);
        }
    return phases;
}

static uint8_t e0470_a3_data[E0470_FULL_GL16_FRAMES][16][4];
static uint8_t e0470_a3r_data[E0470_CLEAN_CAPACITY][16][4];
static EpdWaveformPhases e0470_a3r_phases = {
    .phases = E0470_CLEAN_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_a3r_data[0],
};
static uint8_t e0470_clean_data[E0470_CLEAN_CAPACITY][16][4];  // xteink-pokemon: room for a black depth
static EpdWaveformPhases e0470_a3_phases = {
    .phases = E0470_A3_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_a3_data[0],
};
static EpdWaveformPhases e0470_clean_phases = {  // xteink-pokemon: phases follow the black depth
    .phases = E0470_CLEAN_FRAMES,
    .phase_times = NULL,
    .luts = (const uint8_t*)&e0470_clean_data[0],
};
// Only the bench door calls these (EpdiyLcd, TENOR_PRESS_PROBE); a release build never references them. The A3 table may grow
// to E0470_FULL_GL16_FRAMES phases here (its array holds that many); j = 0 puts back the real table and its 34 phases.
int e0470_a3_probe_black_extra(int j) {
    e0470_a3_black_extra = j;
    e0470_a3_limit = j ? E0470_FULL_GL16_FRAMES : E0470_A3_FRAMES;
    int n = e0470_a3_build(E0470_PHI_K, e0470_a3_data);
    if (n <= 0) {
        e0470_a3_black_extra = 0, e0470_a3_limit = E0470_A3_FRAMES;
        (void)e0470_a3_build(E0470_PHI_K, e0470_a3_data);
        n = 0;
    }
    e0470_a3_phases.phases = n > E0470_A3_FRAMES ? n : E0470_A3_FRAMES;
    return n;
}
// xteink-pokemon: rebuild both run-class tables with the current black depth and top-up, set their phase counts and
// run both gates on both. False when a table is refused or a gate fails (the caller puts the previous values back).
static int rebuild_run_tables(int* a3_out, int* clean_out) {
    e0470_a3_limit = e0470_black_depth || e0470_a3_black_extra ? E0470_FULL_GL16_FRAMES : E0470_A3_FRAMES;
    e0470_clean_limit = e0470_black_depth ? E0470_CLEAN_CAPACITY : E0470_CLEAN_FRAMES;
    const int a = e0470_a3_build(E0470_PHI_K, e0470_a3_data);
    const int c = e0470_clean_build(E0470_PHI_K, e0470_clean_data);
    const int r = e0470_a3r_build(E0470_PHI_K, e0470_a3r_data);
    if (a <= 0 || c <= 0 || r <= 0) return 0;
    e0470_a3_phases.phases = a > E0470_A3_FRAMES ? a : E0470_A3_FRAMES;
    e0470_clean_phases.phases = c > E0470_CLEAN_FRAMES ? c : E0470_CLEAN_FRAMES;
    e0470_a3r_phases.phases = r > E0470_CLEAN_FRAMES ? r : E0470_CLEAN_FRAMES;
    uint16_t every[16];
    for (int i = 0; i < 16; i++) every[i] = 0xFFFF;
    const EpdWaveformPhases* tables[] = {&e0470_a3_phases, &e0470_clean_phases, &e0470_a3r_phases};
    for (int i = 0; i < 3; i++)
        if (e0470_gate_phi(tables[i], every, E0470_PHI_K) != 0 || e0470_gate_unique(tables[i], every, NULL, 0) != 0)
            return 0;
    if (a3_out) *a3_out = e0470_a3_phases.phases;
    if (clean_out) *clean_out = e0470_clean_phases.phases;
    return 1;
}

int e0470_a3_set_black_topup(int pushes) {
    if (pushes < 0 || pushes > 6) return 0;
    const int before = e0470_a3_black_topup;
    e0470_a3_black_topup = pushes;
    int a3 = 0;
    if (!rebuild_run_tables(&a3, NULL)) {
        e0470_a3_black_topup = before;
        (void)rebuild_run_tables(NULL, NULL);
        return 0;
    }
    return a3;
}

int e0470_set_black_depth(int pushes, int* a3_phases, int* clean_phases) {
    if (pushes < 0 || pushes > 8) return 0;
    const int before = e0470_black_depth;
    e0470_black_depth = pushes;
    if (!rebuild_run_tables(a3_phases, clean_phases)) {
        e0470_black_depth = before;
        (void)rebuild_run_tables(NULL, NULL);
        return 0;
    }
    return 1;
}
int e0470_clean_probe_black_extra(int j) {
    e0470_clean_black_extra = j;
    const int n = e0470_clean_build(E0470_PHI_K, e0470_clean_data);
    if (n == E0470_CLEAN_FRAMES) return n;
    e0470_clean_black_extra = 0;
    (void)e0470_clean_build(E0470_PHI_K, e0470_clean_data);
    return 0;
}
static const EpdWaveformPhases* e0470_a3_ranges[] = { &e0470_a3_phases };
static const EpdWaveformPhases* e0470_clean_ranges[] = { &e0470_clean_phases };
static const EpdWaveformMode e0470_a3_mode = {
    .type = 5, .temp_ranges = 1, .range_data = &e0470_a3_ranges[0],
};
static const EpdWaveformMode e0470_clean_mode = {
    .type = 2, .temp_ranges = 1, .range_data = &e0470_clean_ranges[0],
};
static const EpdWaveformMode* e0470_a3_modes[] = { &e0470_a3_mode };
static const EpdWaveformMode* e0470_clean_modes[] = { &e0470_clean_mode };

const EpdWaveform E0470_A3_WAVEFORM = {
    .num_modes = 1,
    .num_temp_ranges = 1,
    .mode_data = e0470_a3_modes,
    .temp_intervals = e0470_intervals,
};

const EpdWaveform E0470_CLEAN_WAVEFORM = {
    .num_modes = 1,
    .num_temp_ranges = 1,
    .mode_data = e0470_clean_modes,
    .temp_intervals = e0470_intervals,
};

// xteink-pokemon: A3R, run as GL16 type like A3 (EpdiyLcd asks MODE_GL16 for page turns).
static const EpdWaveformPhases* e0470_a3r_ranges[] = { &e0470_a3r_phases };
static const EpdWaveformMode e0470_a3r_mode = {
    .type = 5, .temp_ranges = 1, .range_data = &e0470_a3r_ranges[0],
};
static const EpdWaveformMode* e0470_a3r_modes[] = { &e0470_a3r_mode };
const EpdWaveform E0470_A3R_WAVEFORM = {
    .num_modes = 1,
    .num_temp_ranges = 1,
    .mode_data = e0470_a3r_modes,
    .temp_intervals = e0470_intervals,
};

#define E0470_EVERY { 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, \
                      0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF, 0xFFFF }

const e0470_table_t e0470_run_tables[] = {
    { "A3", &e0470_a3_phases, E0470_EVERY },
    { "clean", &e0470_clean_phases, E0470_EVERY },
    { "A3R", &e0470_a3r_phases, E0470_EVERY },
};
const int e0470_run_table_count = (int)(sizeof(e0470_run_tables) / sizeof(e0470_run_tables[0]));

const e0470_table_t e0470_measure_tables[] = {
    { "Gl16", &e0470_full_gl16_live_phases, E0470_EVERY },
    { "Gc16", &e0470_full_gc16_phases, E0470_EVERY },
};
const int e0470_measure_table_count = (int)(sizeof(e0470_measure_tables) / sizeof(e0470_measure_tables[0]));

static int cell_net(const EpdWaveformPhases* t, int to, int from, int* driven) {
    int net = 0;
    *driven = 0;
    for (int f = 0; f < t->phases; f++) {
        const int a = e0470_phase_action(t, f, to, from);
        net += a == 1 ? 1 : a == 2 ? -1 : 0;
        *driven |= a;
    }
    return net;
}

void e0470_phi_ledger(const EpdWaveformPhases* t, int k, int8_t out[16][16]) {
    int driven;
    for (int from = 0; from < 16; from++)
        for (int to = 0; to < 16; to++)
            out[from][to] = (int8_t)(cell_net(t, to, from, &driven) - (e0470_phi(to, k) - e0470_phi(from, k)));
}

int e0470_gate_phi(const EpdWaveformPhases* t, const uint16_t domain[16], int k) {
    int bad = 0, driven;
    for (int from = 0; from < 16; from++)
        for (int to = 0; to < 16; to++) {
            const int net = cell_net(t, to, from, &driven);
            if ((domain[from] >> to) & 1) bad += net != e0470_phi(to, k) - e0470_phi(from, k);
            else bad += driven != 0;
        }
    return bad;
}

static void row_span(const EpdWaveformPhases* t, int to, int from, int* a, int* z) {
    *a = 0, *z = t->phases;
    while (*a < *z && e0470_phase_action(t, *a, to, from) == 0) ++*a;
    while (*z > *a && e0470_phase_action(t, *z - 1, to, from) == 0) --*z;
}

// Same row for from -> b1 and from -> b2, over all phases or over the active runs only.
static int same_row(const EpdWaveformPhases* t, int from, int b1, int b2, int core) {
    int a1 = 0, z1 = t->phases, a2 = 0, z2 = t->phases;
    if (core) {
        row_span(t, b1, from, &a1, &z1);
        row_span(t, b2, from, &a2, &z2);
        if (z1 - a1 != z2 - a2) return 0;
    }
    for (int i = 0; i < z1 - a1; i++)
        if (e0470_phase_action(t, a1 + i, b1, from) != e0470_phase_action(t, a2 + i, b2, from)) return 0;
    return 1;
}

int e0470_gate_unique(const EpdWaveformPhases* t, const uint16_t domain[16], uint8_t (*bad)[3], int max_bad) {
    int n = 0;
    for (int from = 0; from < 16; from++) {
        for (int b1 = 0; b1 < 16; b1++)
            for (int b2 = b1 + 1; b2 < 16; b2++) {
                if (!((domain[from] >> b1) & 1) || !((domain[from] >> b2) & 1)) continue;
                if (!same_row(t, from, b1, b2, 0) && !same_row(t, from, b1, b2, 1)) continue;
                if (bad != NULL && n < max_bad) bad[n][0] = (uint8_t)from, bad[n][1] = (uint8_t)b1, bad[n][2] = (uint8_t)b2;
                n++;
            }
    }
    return n;
}

const EpdWaveformPhases* e0470_waveform_phases(const EpdWaveform* waveform, int mode) {
    if (waveform == NULL) return NULL;
    const int type = mode & 0x3F;
    for (int i = 0; i < waveform->num_modes; i++) {
        if (waveform->mode_data[i]->type == type) return waveform->mode_data[i]->range_data[0];
    }
    return NULL;
}

int e0470_phase_action(const EpdWaveformPhases* phases, int phase, int to, int from) {
    if (phases == NULL || phases->luts == NULL) return 0;
    if (phase < 0 || phase >= phases->phases) return 0;
    if ((unsigned)to > 15 || (unsigned)from > 15) return 0;
    const uint8_t* cell = phases->luts + ((size_t)phase * 16 + to) * 4 + from / 4;
    return (*cell >> (6 - 2 * (from % 4))) & 3;
}

bool e0470_waveform_init(void) {
    e0470_follow_lut_build(E0470_FOLLOW_FRAMES, e0470_follow_data);
    e0470_complete_du_build();

    const e0470_trim_t trim = {
        .erase_max = E0470_TRIM_ERASE_MAX,
        .sat_cut = E0470_TRIM_SAT_CUT,
        .white_sat_cut = E0470_TRIM_WHITE_SAT_CUT,
        .hold = E0470_TRIM_HOLD,
    };
    const int gc = e0470_waveform_trim(&e0470_full_gc16_phases, &trim, e0470_gc16_data);
    const int gl = e0470_waveform_trim(&e0470_full_gl16_phases, &trim, e0470_gl16_data);
    assert(gc == E0470_GC16_FRAMES);
    assert(gl == E0470_GL16_FRAMES);

    memcpy(e0470_full_gl16_live, e0470_full_gl16_data, sizeof(e0470_full_gl16_live));
    e0470_gl16_white_tick(e0470_full_gl16_live, E0470_FULL_GL16_FRAMES);
    e0470_gl16_white_tick(e0470_gl16_data, E0470_GL16_FRAMES);

    // 文字转页表 = 裁剪后的 GL16 左对齐（各方向同起拍，擦白与推黑重叠、无白场）。
    //
    // 这里**不能**再清 to == from 的对角线。GL16 是"整帧重写"波形：每个像素都会被
    // 擦到白再推到目标色，所以一帧结束后屏上的真实状态就是这张 1 bit 图。一旦把
    // to == from 跳过，它就从整帧重写退化成局部更新，而"未变化"只是相对上一帧的
    // 1 bit 图而言——上一帧是抗锯齿帧，屏上真实留着的是灰度，于是这些像素得不到
    // 任何驱动，上一页字形的灰度残影就留了下来，看起来像字被挪了位。残影还会让
    // 屏的真实基线与控制器以为的基线越差越远，后面的差分帧（本页或别的界面）都
    // 按错误的基线算，整屏就散了。左对齐本身已经消掉了白场，不需要靠清对角线。
    // / Text-turn table = the trimmed GL16, left-aligned so every direction starts on the
    // same beat and the erase overlaps the write with no white field, then with every
    // to == from action cleared. An unchanged pixel is therefore not driven at all, which
    // is what removes the erase-to-white step that reads as a white flash on every turn.
    e0470_left_align(e0470_gl16_data, E0470_GL16_FRAMES, e0470_textturn_gl16_data);
    for (int f = 0; f < E0470_GL16_FRAMES; f++) {
        for (int v = 0; v < 16; v++) {
            e0470_textturn_gl16_data[f][v][v / 4] &= (uint8_t)~(3u << (6 - 2 * (v % 4)));
        }
    }

    // 目标为黑的像素不再先擦白，直接把黑压上去；目标为白的像素保留擦白驱动。
    // 新文字进来时是"白 → 黑"，源表给的是先擦白再压黑，那 18 相擦白就是字形先闪一下白
    // 的来源。删掉这段只留压黑，新字直接叠上去。反过来，目标为白的像素必须留着擦白，
    // 那是把旧字真正清掉的那一段，删了会糊成一片。
    // / A pixel whose target is black no longer erases to white first: it is driven
    // straight to black, so a glyph arriving as white-to-black stops flashing white on
    // its way in. A pixel whose target is white keeps its erase, because that erase is
    // what actually clears the old glyph; dropping it would smear the page.
    //
    // to == 15 is white and to != 15 is black (see sat_cut, the black-saturation head cut
    // that applies to to != 15 in e0470_waveform_trim.h). Action 2 is the erase-to-white
    // action, 1 is darken, 0 is hold.
    for (int to = 0; to < 15; to++) {
        for (int from = 0; from < 16; from++) {
            int f = 0;
            while (f < E0470_GL16_FRAMES && lut_get(e0470_textturn_gl16_data, f, to, from) == 2) {
                e0470_textturn_gl16_data[f][to][from / 4] &= (uint8_t)~(3u << (6 - 2 * (from % 4)));
                ++f;
            }
        }
    }

    e0470_gl16v_build();  // xteink-pokemon

    // Run-class tables: built from Φ, and through both gates before any push can use them. These
    // run in every build (no assert) and a failure is returned, so the caller keeps the panel off.
    if (e0470_a3_build(E0470_PHI_K, e0470_a3_data) != E0470_A3_FRAMES) return false;
    if (e0470_clean_build(E0470_PHI_K, e0470_clean_data) != E0470_CLEAN_FRAMES) return false;
    if (e0470_a3r_build(E0470_PHI_K, e0470_a3r_data) != E0470_CLEAN_FRAMES) return false;  // xteink-pokemon
    for (int i = 0; i < e0470_run_table_count; i++) {
        const e0470_table_t* t = &e0470_run_tables[i];
        if (e0470_gate_phi(t->phases, t->domain, E0470_PHI_K) != 0) return false;
        if (e0470_gate_unique(t->phases, t->domain, NULL, 0) != 0) return false;
    }
    return true;
}
