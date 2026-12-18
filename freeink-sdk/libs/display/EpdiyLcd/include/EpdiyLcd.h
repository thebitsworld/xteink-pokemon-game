/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

// Board glue for the vendor epdiy LCD fork (LGPL-3.0-or-later).
// Local highlevel changes retain the baseline on draw failure, check allocations,
// and release owned buffers; see test/host/test_transactions.py.
// Linked only on raw parallel targets. epdiy's set_vcom callback never writes
// VCOM; a board whose PMIC needs VCOM loaded at each power-up (Metalio Plus's
// TPS65185) does it inside its own powerOn hook.

#include <Arduino.h>

#include "EpdiyLcdPatch.h"

namespace freeink {

/// 板级电源钩子。与 LgfxEpdPowerHooks 同形，但定义在这里，避免本库反向依赖
/// FreeInkDisplay（那会成环）。任一可为 nullptr。
/// / Board power hooks. Same shape as LgfxEpdPowerHooks but defined here so this
/// library does not depend back on FreeInkDisplay. powerOn must report successful rail bring-up.
struct EpdiyLcdPowerHooks {
  bool (*prepare)();   ///< 上电前：引脚归安全电平，轨全部关。/ Park pins, rails down.
  bool (*powerOn)();   ///< VCOM 校验通过后才升轨。/ Raise rails after the VCOM check.
  void (*powerOff)();  ///< 掉轨。/ Drop rails.
  /// 面板温度，用来选波形的温度档。nullptr 或返回值不在 0..50 时按 20 °C 处理。
  /// 本板波形只有一个 0–50 °C 档，所以这个值不改变选表结果。
  /// / Panel temperature, used to pick the waveform's temp range. nullptr, or a
  /// value outside 0..50, falls back to 20 °C — this board's table has a single
  /// 0–50 °C range, so the value does not change which phases run.
  float (*getTemperature)();
};

/// 一行四段 + CKV，单位是像素钟个数（ckv 是 0.1µs）。对应 epdiy 的
/// LcdLineTiming_t。行长 = leHighTime + lineFrontPorch + lineData + lineEnd，
/// lineData 由面板宽度和总线宽度推出，不在配置里。
/// / One scan line in four segments plus CKV, in pixel clocks (CKV in 0.1 µs).
/// `lineData` is derived from the panel width / bus width, so it is not here.
struct EpdiyLcdLineTiming {
  int leHighTime;
  int lineFrontPorch;
  int lineEnd;
  int ckvHighTime01us;
};

/// 面板总线接线与扫描参数。几何尺寸不在这里，来自 ACTIVE BoardProfile。
/// / Panel bus wiring and scan parameters. Geometry is not here; it comes from
/// the ACTIVE BoardProfile, like every other driver.
struct EpdiyLcdConfig {
  int8_t dataPins[16];   ///< D0..D15。-1 = 未接（BoardConfig::PIN_UNASSIGNED）。
  int8_t pinClock;       ///< XCL，外部像素钟（LCD_CAM pclk 输出）。
  int8_t pinCkv;         ///< CKV，栅极钟（RMT 产生）。
  int8_t pinStartPulse;  ///< XSTL，接 LCD 的 DE 信号。
  int8_t pinLeh;         ///< XLE，接 LCD 的 HSYNC 信号。
  int8_t pinStv;         ///< SPV，帧起始脉冲。
  uint8_t busWidth;      ///< 8 或 16。
  int pclkMhz;           ///< 像素钟 MHz（本板 18）。
  EpdiyLcdLineTiming line;
  uint16_t prefillLines;  ///< 每相开扫前的预填行数，决定帧间隙。
  EpdiyLcdPowerHooks power;
  /// XOE and MODE when they are plain GPIOs (Metalio Plus: 18 / 19); epdiy drives
  /// them through set_ctrl during a scan. -1 = sequenced by the power hooks
  /// instead (Read Pico keeps both on its expander).
  int8_t pinOutputEnable = -1;
  int8_t pinMode = -1;
  /// Drop the panel rails after every frame, not only when the caller asks.
  /// Metalio Plus: the vendor never leaves VPOS/VNEG and VCOM up between frames
  /// (main/display/epd_refresh.cc), so pages that sit for hours are not held
  /// under bias. false keeps Read Pico's behaviour.
  bool powerOffAfterFrame = false;
  /// Failed frames in a row after which the panel is left off until the next
  /// boot: every later draw returns false without raising the rails (Metalio
  /// Plus: 3, so a scan that keeps failing does not keep the glass under bias).
  /// A frame whose rails would not come up counts as failed. 0 = never.
  uint8_t maxFailedFrames = 0;
};

/// 刷新档位，映射到 epdiy 的 MODE_*。/ Refresh profile, mapped onto epdiy MODE_*.
///
/// Metalio Plus: every profile runs a run-class table built from the one potential Φ
/// (e0470_epaper_waveform.h). Fast (the app's page turn) and TextTurn run the A3 page
/// turn, GL16 type, over the pixels that changed; A3 holds its diagonal, so an unchanged
/// pixel is not driven at all. Half (the reader's clean pass every N pages) and Full run the
/// clean table over the whole panel (xteink-pokemon: Half covered only the changed lines). No
/// profile runs DU.
enum class EpdiyLcdRefresh : uint8_t { Full, Half, Fast, TextTurn };

/// 初始化总线并挂上波形。width/height 是面板扫描尺寸（本板 1216x684）。
///
/// `blackIsOne` 在这里给定一次，说明调用方的 1bpp 帧缓冲里 1 代表黑还是白；内部
/// 需要同一个约定去建开机白场，所以不再每次推帧重复传。
///
/// 失败返回 false（例如 PSRAM 里的 4bpp 帧缓冲分配不出来）。
/// / Bring up the bus and attach the waveform. Returns false on failure (e.g. the
/// 4 bpp framebuffer could not be allocated in PSRAM). `blackIsOne` fixes the
/// caller's 1 bpp bit convention once, because the internal boot-time white field
/// must be built with that same convention.
bool epdiyLcdBegin(const EpdiyLcdConfig& cfg, uint16_t width, uint16_t height, bool blackIsOne);

/// 释放总线与帧缓冲。/ Release the bus and the framebuffer.
void epdiyLcdEnd();

/// 推一帧。`fb` 是 1bpp、MSB 在前、每行 width/8 字节、height 行；位约定由
/// epdiyLcdBegin 的 `blackIsOne` 给定。
/// / Push one frame. `fb` is 1 bpp MSB-first, width/8 bytes per row, height rows;
/// the bit convention is the one handed to epdiyLcdBegin.
bool epdiyLcdDraw(const uint8_t* fb, EpdiyLcdRefresh mode, bool turnOff);

/// 只把这一页留作底图，不推屏。给「底图与灰阶合并成一次波形」的宿主用：宿主随后调用
/// epdiyLcdDrawGray()，由它用这张底图合成整页并只推一次。
/// / Stash this page as the base WITHOUT presenting it. For hosts that combine the
/// base and the grey planes into one waveform: they then call epdiyLcdDrawGray(),
/// which composes the whole page from this base and presents it once.
void epdiyLcdStashBase(const uint8_t* fb);

/// 推一帧中间灰：以最近一次 epdiyLcdDraw() 的黑白页为底，再用 LSB/MSB 选择平面对
/// 被选中的像素做中间灰覆盖。
///
/// 注意 `fb` 不在这里：anti-aliasing 提交时，调用方手里那个缓冲装的是**最后写入的
/// 选择平面**，不是页面（平面背景 0、灰标记 1，与页面互补），把它当页面推上去得到
/// 的是负片。LgfxEpdDriver.cpp:187-201 为同一个坑留过注释，这里照它的结论保存底图。
///
/// English: Push a mid-gray frame: start from the B/W page of the last
/// epdiyLcdDraw() and overlay the pixels the LSB/MSB selector planes pick. `fb` is
/// deliberately absent — at anti-aliasing commit time the caller's buffer holds the
/// LAST SELECTOR PLANE, not the page (plane background 0, gray marks 1, i.e. the
/// complement of the page), so pushing it yields a negative. LgfxEpdDriver.cpp:187-201
/// documents the same trap; this keeps a base image for the same reason.
bool epdiyLcdDrawGray(const uint8_t* lsb, const uint8_t* msb, EpdiyLcdRefresh mode, bool turnOff);

/// The 4 bpp levels epdiyLcdDrawGray gives the 2-bit values 0 (black), 1, 2 and 3 (white) on this panel.
uint8_t epdiyLcdToneOf2Bit(uint8_t code);

/// The patches the next epdiyLcdDrawGray lays over the page it composed, before its one push, and then forgets.
/// Laid only when that push runs the clean table (Full or Half, and not the A3 turn of the first push after a wake),
/// the table 16-level px are measured under; on any other push the page goes up as composed. `patches` must live
/// until that push; nullptr, 0 drops them.
void epdiyLcdSetGrayPatches(const EpdiyLcdPatch* patches, int count);

/// xteink-pokemon: the image levels the next epdiyLcdDrawGray lays over the page it composed, then forgets.
/// `overlay` is one byte a pixel over the scan frame (width bytes a row): 0 for no image there, else
/// 0x40 | code << 4 | level, `code` the 2-bit value (0 black .. 3 white) the image drew into the planes at that
/// pixel and `level` its own 16-level value (0 black .. 15 white). A level is laid only where the composed page
/// still has the tone of its code, so whatever was drawn over the image afterwards stays. Only rows y0..y1 - 1
/// and columns x0..x1 - 1 are read. When a laid level is not the one on the glass, a page turn becomes the clean
/// pass (Full): the 16 levels are true only from the rails. `overlay` must live until that push; nullptr drops it.
/// epdiyLcdDraw drops it too.
void epdiyLcdSetGrayOverlay(const uint8_t* overlay, uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);

/// Table set for epdiyLcdDraw4bpp. TextTurn is EpdiyLcdRefresh::TextTurn (A3 over the
/// pixels that changed) and Clean is EpdiyLcdRefresh::Full (the clean table over the whole
/// panel), under the same rules: the first push after a rebuild that matched turns with A3,
/// a blind push clears first. Gl16 and Gc16 run the untrimmed 48-phase vendor tables
/// (E0470_FULL_WAVEFORM, measurement class) and exist only in TENOR_PRESS_PROBE builds;
/// Gc16 drives every pixel, Gl16 only the pixels that changed.
enum class EpdiyLcdGray : uint8_t {
#ifdef TENOR_PRESS_PROBE
  Gl16 = 0,
  Gc16 = 1,
#endif
  TextTurn = 2,
  Clean = 3,
#ifdef TENOR_PRESS_PROBE
  /// TextTurn cut at its tail: ends 2 phases after the last phase any pair present in the frame drives (epdiy.h
  /// epd_set_tail_cut), so 24 to the rails instead of 34. Diagnostics name it 8.
  TextCut = 4,
#endif
};

#ifdef TENOR_PRESS_PROBE
/// Bench probe: while held, every push returns true without driving the glass (a photo of a frame stays as it is).
/// The frame each skipped push brings is still copied in; the next push diffs from the glass as it really is.
void epdiyLcdProbeHold(bool hold);
/// Bench probe: forget the glass, so the next push is blind (epd_clear, then the clean pass from white).
void epdiyLcdProbeForget();
/// Bench probe: rebuild A3 with j extra black pushes past the black rail on rows to 0 (0 puts the real table back).
/// Returns the phase count, 0 when refused.
int epdiyLcdProbeBlackExtra(int j);
/// Bench probe: the same for the clean pass (rows to 0; refused when the table would pass its 50 phases).
int epdiyLcdProbeCleanBlackExtra(int j);
#endif

/// Push one 4 bpp frame as given, no conversion, for measuring the glass. `fb4` is
/// in epdiy's own layout: the panel scan frame of epdiyLcdBegin (1216x684), width/2
/// bytes a row, even column in the low nibble, level 0 black .. 15 white. Same
/// power and failed-frame rules as epdiyLcdDraw. The base epdiyLcdDrawGray composes
/// from is left as it was.
bool epdiyLcdDraw4bpp(const uint8_t* fb4, EpdiyLcdGray mode, bool turnOff);

/// The 4 bpp frame epdiyLcdDraw4bpp pushes from, in the layout above, nullptr before epdiyLcdBegin. A caller that draws
/// straight into it and hands it back to epdiyLcdDraw4bpp skips the copy and a second 415.872 B frame. After a push it
/// holds the frame on the glass.
uint8_t* epdiyLcdFrame4bpp();
/// What the glass holds: the old image of the next differential push, same layout as epdiyLcdFrame4bpp(); nullptr before begin.
const uint8_t* epdiyLcdGlass4bpp();

/// 进入低功耗：掉轨并释放 LCD_CAM/GDMA/RMT。
/// / Enter low power: drop the rails and release LCD_CAM/GDMA/RMT.
void epdiyLcdDeepSleep();

/// Scan timing of the last frame in ms: difference, panel drive, buffer copy.
void epdiyLcdLastTiming(int* diffMs, int* drawMs, int* copyMs);

/// 上一帧是否真的推到了面板（调试/对账用）。
/// / Whether the last frame actually reached the panel (diagnostics).
bool epdiyLcdReady();

/// True once maxFailedFrames failed frames in a row stopped the panel. It stays
/// off until the next boot; epdiyLcdBegin() does not clear it.
bool epdiyLcdHalted();

/// Frames that reached the panel (epdiy result 0) since boot.
uint32_t epdiyLcdGoodFrames();

/// Scans that failed since boot, by kind: [0] a line queue read empty (underrun), [1] the LCD ended the frame short,
/// [2] any other draw error. Each is printed as an [EPDE] line, in every build.
void epdiyLcdScanFaults(uint32_t out[3]);

/// xteink-pokemon: automatic clean pass. Every push weighs what it moves against the glass: the sum of |to - from| over
/// the panel, in per-mille of the whole panel going black <-> white once. A Fast / TextTurn push becomes the clean pass
/// over the whole panel when the residue since the last clean (the weights of the A3 pushes since) reaches
/// `budgetPermille`, or when the push alone weighs `bigPermille` or more (a screen change). 0 turns either off (the
/// default). Suspended (an app drawing fast, a game) it only keeps counting.
void epdiyLcdSetAutoClean(uint16_t budgetPermille, uint16_t bigPermille);
void epdiyLcdSuspendAutoClean(bool suspended);
/// The one-push rule (`bigPermille`) applies only while `gate` returns true (nullptr: always). The Plus app gates it
/// off inside a book, where a dense page weighs as much as a screen change.
void epdiyLcdSetBigCleanGate(bool (*gate)());
/// The next Fast / TextTurn push runs the clean pass over the whole panel instead (xteink-pokemon: a menu over the book
/// just closed). A Half / Full push meanwhile also takes it.
void epdiyLcdCleanNext();
/// xteink-pokemon: the next clean pass (Half / Full push) clears the panel to white first (epd_clear, as a blind push)
/// and draws its frame from white: the sleep screen, which stays on the glass for hours.
void epdiyLcdWhiteFirstNext();
/// The weight of the last push, the residue since the last clean pass and how many pushes the rule above turned clean.
void epdiyLcdDirt(uint32_t* lastWeightPermille, uint32_t* dirtPermille, uint32_t* autoCleans);

/// xteink-pokemon: page-turn wipe and screen sweep. The panel's bands (`bands` equal bands of rows or of columns, in the panel's own
/// frame) start the push's waveform one after another, `stepPhases` phases apart, from the first band (or from the
/// last, `fromEnd`). Every pixel still runs its table row once, so the page reached, the glass record and the clean
/// budget are those of the plain push; the push takes (bands - 1) x stepPhases phases more.
/// Diagonal: column bands leaning corner to corner (epdiy EpdStagger::shear = the panel's width), the corner they start
/// from picked by flipRows / flipCols (false, false: row 0, column 0); fromEnd is ignored there.
enum class EpdiyLcdWipeAxis : uint8_t { Rows, Columns, Diagonal };
struct EpdiyLcdWipe {
  EpdiyLcdWipeAxis axis;
  bool fromEnd;
  uint8_t bands;       ///< 2..16 (EPD_STAGGER_MAX_BANDS); (bands - 1) x stepPhases at most 60
  uint8_t stepPhases;  ///< 1..20
  bool flipRows = false;  ///< Diagonal only: start from the last row
  bool flipCols = false;  ///< Diagonal only: start from the last column
};
/// The next epdiyLcdDraw / epdiyLcdDrawGray push runs as `wipe` says, if it runs GL16V (Fast / TextTurn, not turned
/// into the clean pass, not blind); otherwise it runs plain. Taken by that push either way; nullptr withdraws it.
void epdiyLcdWipeNext(const EpdiyLcdWipe* wipe);
/// Phases the last push added for its wipe (0: it ran plain).
int epdiyLcdLastWipePhases();

/// For measuring the panel (xteink-pokemon: the TPS65185 kick-back): `on` brings the rails up through the board's
/// powerOn hook and keeps them up across epdiyLcdPushNull() calls; false drops them. The caller must keep every other
/// push out meanwhile (the app's render lock). False when the rails did not come up.
bool epdiyLcdHoldPower(bool on);
/// One scan of the whole panel with "no change" on every source (epdiy push_pixels, null data): the glass keeps its
/// image. Only while epdiyLcdHoldPower(true) holds the rails.
bool epdiyLcdPushNull();

/// The last draw that went through ran the clean table over the whole panel: a Full or Clean push, a blind one, or the push again after
/// a scan fault; false for a Full turned to A3 by the wake turn, and after a failed draw. What was asked is not what ran.
bool epdiyLcdLastClean();

/// epdiyLcdBegin() leaves the glass as it is. Every push that goes through records the
/// CRC32 of its 4 bpp frame in NVS (namespace "epdiylcd", key "glass"), and the record is
/// dropped before anything drives the glass. To start from the frame still on the glass
/// after a wake, call this once after epdiyLcdBegin(), then draw the sleep screen again
/// exactly as it was drawn before sleep (same calls, same mode). That draw drives nothing:
/// when its frame has the recorded CRC it becomes the old image and returns true, and the
/// next push runs the A3 page turn from it, whatever mode it asks for. Otherwise the draw
/// returns false (counted as a rebuild not matching when a record was there) and the next
/// push runs the blind clear. Returns false, and does nothing, once a push has run.
bool epdiyLcdRebuildNext();

/// Builds without the NVS record keep it in RTC memory, which deep sleep keeps and a cold start loses. There a push leaves
/// the record unsealed: the app seals it as the last thing before deep sleep, once the glass holds the frame it saved for
/// the wake (epdiyLcdGlass4bpp()), and only a sealed record is matched. Any push after the seal withdraws it. False when no
/// push has left the glass known.
bool epdiyLcdSealGlass();

/// Counters kept in the glass record (NVS, or RTC memory) and printed at epdiyLcdBegin(): blind passes
/// (epd_clear over an image nobody could name) and rebuilt frames whose CRC did not match.
void epdiyLcdWakeCounts(uint32_t* blind, uint32_t* mismatch);

}  // namespace freeink
