/*
 * SPDX-FileCopyrightText: 2026 mindreset
 * SPDX-License-Identifier: Apache-2.0
 */

// Board power hooks, 1 bpp/overlay-mask conversion and refresh transactions.
// Vendored epdiy retains its LGPL licence; local resource/baseline fixes are
// exercised by test/host/test_transactions.py.

#include <EpdiyLcd.h>
#include <driver/gpio.h>
#include <esp_attr.h>
#include <esp_heap_caps.h>
#include <esp_rom_crc.h>
#include <nvs.h>
#if FREEINK_READPICO_DIAGNOSTICS
#include <esp_timer.h>
#endif
// Bench builds of the Plus put the times of the push next to its [EPDF] line ([EPDT]).
#if FREEINK_READPICO_DIAGNOSTICS && defined(TENOR_PRESS_PROBE)
#define EPDIYLCD_TIME_MARKS 1
#endif
// rom console rather than ESP_LOGI: on this build ESP_LOG does not reach the serial
// port. The header is ESP-IDF-only, so the host tests get a declaration and supply
// the definition.
#if defined(ESP_PLATFORM)
#include <esp_rom_sys.h>
#else
extern "C" int esp_rom_printf(const char* format, ...);
#endif
#include <esp_log.h>

#include <atomic>
#include <cstring>
#include <initializer_list>

extern "C" {
// 未带 extern "C" 守卫的 epdiy 头（见本库 README 的清单）在这里统一包住；
// 已带守卫的再包一层是合法的。
// / epdiy headers without extern "C" guards are wrapped here; re-wrapping the
// guarded ones is harmless.
#include "e0470/include/e0470_epaper_waveform.h"
#include "epdiy/include/epd_lcd.h"
#include "epdiy/include/epd_waveform.h"
#include "epdiy/src/epd_board.h"
#include "epdiy/src/epd_display.h"
#include "epdiy/src/epd_highlevel.h"
#include "epdiy/src/epdiy.h"
#include "epdiy/src/output_common/lut.h"
// xteink-pokemon: output_lcd/lcd_driver.h (the pixel-clock backoff changes the clock between scans only).
void epd_scan_lock(void);
void epd_scan_unlock(void);
}

#include "EpdiyPclkBackoff.h"

// xteink-pokemon: a slower pixel clock after a scan fault, back up after a cooldown (EpdiyPclkBackoff.h). Off unless
// the build sets FREEINK_EPDIY_PCLK_BACKOFF=1: a frame then runs longer per phase, which the waveform was not timed for.
#ifndef FREEINK_EPDIY_PCLK_BACKOFF
#define FREEINK_EPDIY_PCLK_BACKOFF 0
#endif

namespace freeink {
namespace {

#if FREEINK_EPDIY_PCLK_BACKOFF
PclkBackoff g_pclk;
uint8_t g_pclkApplied = 0;
uint32_t nowMs32() { return static_cast<uint32_t>(esp_timer_get_time() / 1000); }
// Between updates only (the scan lock keeps a push out); logs on the ROM console like the other [EPD*] lines.
void applyPclk(const uint8_t mhz) {
  if (mhz == 0 || mhz == g_pclkApplied) return;
  epd_scan_lock();
  epd_set_lcd_pixel_clock_MHz(mhz);
  epd_scan_unlock();
  esp_rom_printf("[EPDE] pclk %u -> %u MHz (backoff level %u, cooldown %u s)\r\n", static_cast<unsigned>(g_pclkApplied),
                 static_cast<unsigned>(mhz), static_cast<unsigned>(g_pclk.level()),
                 static_cast<unsigned>(g_pclk.cooldownMs() / 1000));
  g_pclkApplied = mhz;
}
#endif

const EpdiyLcdConfig* g_cfg = nullptr;
EpdiyHighlevelState g_hl = {};
uint8_t* g_fb4 = nullptr;
// 最近一次推上去的黑白页（1bpp）。AA 的灰度提交需要它当底图，因为那时调用方的缓冲
// 装的是选择平面而不是页面。/ The last B/W page pushed (1 bpp). The AA gray commit
// needs it as a base because the caller's buffer then holds a selector plane.
uint8_t* g_base = nullptr;
bool g_started = false;
bool g_initialized = false;
bool g_powerReady = false;
bool g_baselineKnown = false;
// Failed frames in a row, and the stop they lead to (EpdiyLcdConfig::maxFailedFrames). Never cleared: the panel
// stays off until the next boot.
uint8_t g_failedFrames = 0;
bool g_halted = false;
uint32_t g_goodFrames = 0;
uint32_t g_scanFaults[3] = {};  // epdiyLcdScanFaults
bool g_retrying = false;  // pushWith is the push again after a scan fault (N058)
bool g_lastClean = false;  // epdiyLcdLastClean
// 调用方的 1bpp 位约定，由 epdiyLcdBegin 给定一次。
// / The caller's 1 bpp bit convention, fixed once by epdiyLcdBegin.
bool g_blackIsOne = false;

// What the glass holds, kept in NVS across sleep and reset. crc names the 4 bpp frame of the
// last push while complete is set. The flag is written down before anything drives the glass
// and set again only after a push went through, so a push cut short by an error or by power
// loss leaves no claim.
struct GlassRecord {
  uint32_t seq;       // pushes recorded
  uint32_t crc;       // CRC32 of the 4 bpp frame on the glass
  uint32_t blind;     // blind passes: epd_clear over an image nobody could name
  uint32_t mismatch;  // rebuilt frames whose CRC was not the recorded one
  uint32_t complete;  // crc names the glass
};
GlassRecord g_rec = {};
// The next draw rebuilds the frame on the glass instead of pushing it (epdiyLcdRebuildNext).
bool g_rebuild = false;
// The next normal push follows a rebuild that matched: it runs the page turn whatever mode is
// asked, from the frame on the glass, with no clean pass.
bool g_wakeTurn = false;
// The patches the next grey push lays over its page (epdiyLcdSetGrayPatches).
const EpdiyLcdPatch* g_patches = nullptr;
int g_patchCount = 0;
// xteink-pokemon: the image levels the next grey push lays over its page (epdiyLcdSetGrayOverlay).
const uint8_t* g_overlay = nullptr;
uint16_t g_ovX0 = 0, g_ovY0 = 0, g_ovX1 = 0, g_ovY1 = 0;

size_t frameBytes() { return static_cast<size_t>(epd_width()) / 2 * static_cast<size_t>(epd_height()); }

// The glass record lives in the NVS partition, which on the Metalio Plus also holds the vendor's VCOM and calibration.
// tenor/reader writes nothing there, so by default the record lives in RTC memory instead (RtcRecord below).
// xteink-pokemon: the S31 pixel-pair lookup (64 KB of internal RAM), see epdiyLcdBegin.
#ifndef FREEINK_EPDIY_S31_PAIR_LUT
#define FREEINK_EPDIY_S31_PAIR_LUT 0
#endif

#ifndef FREEINK_EPDIY_GLASS_NVS
#define FREEINK_EPDIY_GLASS_NVS 0
#endif

// Without NVS the record lives in RTC memory (epdiyLcdSealGlass): deep sleep keeps it, a cold start leaves garbage that the
// check turns away. A write there cannot fail, so it never leaves the record in doubt.
struct RtcRecord {
  uint32_t magic;
  GlassRecord rec;
  uint32_t check;
};
constexpr uint32_t kRtcRecord = 0x474C5352;
#if defined(ESP_PLATFORM)
RTC_NOINIT_ATTR RtcRecord g_rtcRec;
#else
RtcRecord g_rtcRec;
#endif
uint32_t rtcCheck() { return esp_rom_crc32_le(kRtcRecord, reinterpret_cast<const uint8_t*>(&g_rtcRec.rec), sizeof(GlassRecord)); }

void loadRecord() {
  g_rec = {};
  if (!FREEINK_EPDIY_GLASS_NVS) {
    if (g_rtcRec.magic == kRtcRecord && g_rtcRec.check == rtcCheck()) g_rec = g_rtcRec.rec;
    return;
  }
  nvs_handle_t h;
  if (nvs_open("epdiylcd", NVS_READONLY, &h) != ESP_OK) return;
  size_t len = sizeof(g_rec);
  if (nvs_get_blob(h, "glass", &g_rec, &len) != ESP_OK || len != sizeof(g_rec)) g_rec = {};
  nvs_close(h);
}

// Set while NVS may hold a record the glass no longer matches: a write failed, so the last
// record standing can still claim a frame that was driven over. Every write that goes through
// carries g_rec, which is always true of the glass, and clears it. RTC memory keeps it across
// deep sleep, the way every wake starts; a cold start forgets it.
constexpr uint32_t kRecordInDoubt = 0x44554254;
#if defined(ESP_PLATFORM)
RTC_NOINIT_ATTR uint32_t g_recordDoubt;
#else
uint32_t g_recordDoubt;
#endif

#if EPDIYLCD_TIME_MARKS
// esp_timer start and end of the last saveRecord: an NVS write turns the cache off on both cores.
uint32_t g_saveUs[2];
#endif

void saveRecord() {
#if EPDIYLCD_TIME_MARKS
  g_saveUs[0] = static_cast<uint32_t>(esp_timer_get_time());
#endif
  if (!FREEINK_EPDIY_GLASS_NVS) {
    g_rtcRec.magic = kRtcRecord, g_rtcRec.rec = g_rec, g_rtcRec.check = rtcCheck();
    return;
  }
  nvs_handle_t h;
  bool ok = nvs_open("epdiylcd", NVS_READWRITE, &h) == ESP_OK;
  if (ok) {
    ok = nvs_set_blob(h, "glass", &g_rec, sizeof(g_rec)) == ESP_OK && nvs_commit(h) == ESP_OK;
    nvs_close(h);
  }
  g_recordDoubt = ok ? 0 : kRecordInDoubt;
#if EPDIYLCD_TIME_MARKS
  g_saveUs[1] = static_cast<uint32_t>(esp_timer_get_time());
#endif
  if (!ok) ESP_LOGE("EpdiyLcd", "glass record not written");
}

// 1bpp 行 → 4bpp 行的展开表：一个输入字节出 4 个输出字节。
// epdiy 是每字节两个像素，偶数列在低半字节、奇数列在高半字节，15 = 白。
// / Expansion table: one 1 bpp input byte becomes four 4 bpp bytes. epdiy packs
// two pixels per byte, even column in the low nibble, odd in the high, 15 = white.
uint32_t g_expand[2][256];

void buildExpandTable() {
  // index 0: 置位 = 黑 (level 0)，清零 = 白 (level 15)
  // index 1: 置位 = 白 (level 15)，清零 = 黑 (level 0)
  for (int oneIsBlack = 0; oneIsBlack < 2; ++oneIsBlack) {
    for (int b = 0; b < 256; ++b) {
      uint8_t out[4];
      for (int pair = 0; pair < 4; ++pair) {
        uint8_t lvl[2];
        for (int k = 0; k < 2; ++k) {
          const int bit = (b >> (7 - (pair * 2 + k))) & 1;
          const int black = oneIsBlack ? bit : (bit ^ 1);
          lvl[k] = static_cast<uint8_t>(black ? 0 : 15);
        }
        out[pair] = static_cast<uint8_t>(lvl[0] | (lvl[1] << 4));
      }
      g_expand[oneIsBlack][b] = static_cast<uint32_t>(out[0]) | (static_cast<uint32_t>(out[1]) << 8) |
                                (static_cast<uint32_t>(out[2]) << 16) | (static_cast<uint32_t>(out[3]) << 24);
    }
  }
}

float panelTemperature() {
  if (g_cfg != nullptr && g_cfg->power.getTemperature != nullptr) {
    const float t = g_cfg->power.getTemperature();
    if (t >= 0.0f && t <= 50.0f) return t;
  }
  // 波形只有一个 0–50 °C 档，所以选表结果与具体值无关。
  // / The table has a single 0–50 °C range, so the exact value is irrelevant.
  return 20.0f;
}

// --- EpdBoardDefinition -----------------------------------------------------

bool boardInit(uint32_t epdRowWidth) {
  (void)epdRowWidth;  // 行宽由 lcd_bus_config_t + 面板宽度决定 / from the bus config
  if (g_cfg == nullptr) return false;

  // 引脚先归到安全电平（厂商 board_init 的顺序：pinMode 全部先做，再让 LCD 外设接管）。
  // / Park the pins first, exactly like the reference board_init(), then hand them
  // to the LCD peripheral.
  if (g_cfg->power.prepare != nullptr && !g_cfg->power.prepare()) return false;
  for (const int8_t pin : {g_cfg->pinOutputEnable, g_cfg->pinMode}) {
    if (pin < 0) continue;
    gpio_set_level(static_cast<gpio_num_t>(pin), 0);
    gpio_set_direction(static_cast<gpio_num_t>(pin), GPIO_MODE_OUTPUT);
  }

  LcdEpdConfig_t c = {};
  c.pixel_clock = static_cast<size_t>(g_cfg->pclkMhz) * 1000u * 1000u;
  c.line.le_high_time = g_cfg->line.leHighTime;
  c.line.line_front_porch = g_cfg->line.lineFrontPorch;
  c.line.line_end = g_cfg->line.lineEnd;
  c.line.ckv_high_time = g_cfg->line.ckvHighTime01us;
  c.bus_width = g_cfg->busWidth;
  for (int i = 0; i < 16; ++i) c.bus.data[i] = static_cast<gpio_num_t>(g_cfg->dataPins[i]);
  c.bus.clock = static_cast<gpio_num_t>(g_cfg->pinClock);
  c.bus.ckv = static_cast<gpio_num_t>(g_cfg->pinCkv);
  c.bus.start_pulse = static_cast<gpio_num_t>(g_cfg->pinStartPulse);
  c.bus.leh = static_cast<gpio_num_t>(g_cfg->pinLeh);
  c.bus.stv = static_cast<gpio_num_t>(g_cfg->pinStv);

  if (epd_lcd_init(&c, static_cast<int>(epd_width()), static_cast<int>(epd_height())) != ESP_OK) return false;
  epd_lcd_set_prefill_lines(g_cfg->prefillLines);
  return true;
}

void boardDeinit() { epd_lcd_deinit(); }

// Read Pico keeps XOE and MODE on its FCA9555, sequenced by powerOn/powerOff, so
// both pins are -1 there and this does nothing. On Metalio Plus they are GPIOs and
// epdiy toggles MODE around every scan through this callback.
void boardSetCtrl(epd_ctrl_state_t* state, const epd_ctrl_state_t* const mask) {
  if (g_cfg == nullptr) return;
  if (mask->ep_output_enable && g_cfg->pinOutputEnable >= 0) {
    gpio_set_level(static_cast<gpio_num_t>(g_cfg->pinOutputEnable), state->ep_output_enable ? 1 : 0);
  }
  if (mask->ep_mode && g_cfg->pinMode >= 0) {
    gpio_set_level(static_cast<gpio_num_t>(g_cfg->pinMode), state->ep_mode ? 1 : 0);
  }
}

void boardPowerOn(epd_ctrl_state_t* state) {
  (void)state;
  g_powerReady = g_cfg != nullptr && g_cfg->power.powerOn != nullptr && g_cfg->power.powerOn();
}

void boardPowerOff(epd_ctrl_state_t* state) {
  (void)state;
  if (g_cfg != nullptr && g_cfg->power.powerOff != nullptr) g_cfg->power.powerOff();
  g_powerReady = false;
}

void boardMeasureVcom(epd_ctrl_state_t* state) { (void)state; }

// epdiy never writes VCOM through this callback. Read Pico's PMU keeps the
// factory value; Metalio Plus loads it into the TPS65185 runtime register from
// the board's powerOn hook. A wrong value damages the glass, so no other path
// may write it.
void boardSetVcom(int vcomMv) { (void)vcomMv; }

float boardGetTemperature() { return panelTemperature(); }

const EpdBoardDefinition kBoard = {
    /* init            */ boardInit,
    /* deinit          */ boardDeinit,
    /* set_ctrl        */ boardSetCtrl,
    /* poweron         */ boardPowerOn,
    /* measure_vcom    */ boardMeasureVcom,
    /* poweroff        */ boardPowerOff,
    /* set_vcom        */ boardSetVcom,
    /* get_temperature */ boardGetTemperature,
    /* gpio_set_direction */ nullptr,
    /* gpio_read          */ nullptr,
    /* gpio_write         */ nullptr,
};

}  // namespace

bool epdiyLcdBegin(const EpdiyLcdConfig& cfg, uint16_t width, uint16_t height, bool blackIsOne) {
  if (g_halted) return false;  // a stopped panel stays off until the next boot
  if (g_started) return g_fb4 != nullptr;
  g_cfg = &cfg;
  g_blackIsOne = blackIsOne;

  // The S31 packs the 4-pixel group in reverse; the fast lookup and the scalar
  // one must agree or every frame scrambles its columns.
  if (!epd_pixel_order_selftest()) {
    ESP_LOGE("EpdiyLcd", "pixel order selftest failed");
    return false;
  }

  // 波形必须在 epd_hl_init 之前建好：各表的相位数据由它填。
  // / The waveform must be built before epd_hl_init(): it fills the phase data of every table.
  // A run-class table that fails its build or a gate keeps the panel off.
  if (!e0470_waveform_init()) {
    ESP_LOGE("EpdiyLcd", "waveform tables failed their gates");
    return false;
  }

  epd_set_board(&kBoard);
  // xteink-pokemon: FREEINK_EPDIY_S31_PAIR_LUT=1 takes the S31 pixel-pair lookup (FreeInk SDK PR #166, lut.c): about
  // half the conversion time per row for a 64 KB table in internal RAM. Off by default: the line queues in PSRAM already
  // cover the feeders' lag, and the page-turn wipe (epd_set_stagger) only runs on the 1K table.
  if (!epd_init(&kBoard, &E0470_DISPLAY, FREEINK_EPDIY_S31_PAIR_LUT ? EPD_LUT_64K : EPD_OPTIONS_DEFAULT)) {
    ESP_LOGE("EpdiyLcd", "LCD renderer initialization failed");
    return false;
  }
  g_initialized = true;

  // 几何校验必须在 epd_init 之后：epd_width()/epd_height() 读的是 epd_init 里
  // `display = disp` 设进去的那张表，在此之前 esp_get_display() 还是 NULL。
  // epdiy 用它自己的 epd_width()/epd_height()（E0470_DISPLAY = 1216x684）扫描，
  // 与 BoardProfile 的几何必须一致，否则扫描与帧缓冲会错位。
  // / The geometry check MUST come after epd_init: epd_width()/epd_height() read the
  // display table that epd_init assigns, and before it epd_get_display() is NULL.
  // epdiy scans using its own epd_width()/epd_height() (E0470_DISPLAY is 1216x684);
  // it must agree with the BoardProfile geometry or scan and framebuffer disagree.
  if (epd_width() != width || epd_height() != height) {
    epdiyLcdEnd();
    return false;
  }

  g_hl = epd_hl_init(&E0470_FULL_WAVEFORM);  // xteink-pokemon: the manufacturer tables (waveformFor)
  g_fb4 = epd_hl_get_framebuffer(&g_hl);
  if (g_fb4 == nullptr) {
    epdiyLcdEnd();
    return false;
  }

  // 1bpp 底图，宽/8 字节每行。/ 1 bpp base image, width/8 bytes per row.
  const size_t baseBytes = static_cast<size_t>(width) / 8 * static_cast<size_t>(height);
  g_base = static_cast<uint8_t*>(heap_caps_malloc(baseBytes, MALLOC_CAP_SPIRAM));
  if (g_base == nullptr) {
    ESP_LOGE("EpdiyLcd", "Base allocation failed (%u bytes)", static_cast<unsigned>(baseBytes));
    epdiyLcdEnd();
    return false;
  }
  memset(g_base, 0xFF, baseBytes);  // 起始为白纸 / starts as white paper

#if FREEINK_EPDIY_PCLK_BACKOFF
  {
    // The line in pixel clocks as lcd_driver.c rebuild_line_geometry counts it (4 px a byte on an 8-bit bus).
    const int data = static_cast<int>(width) / 4 / (g_cfg->busWidth / 8);
    const int lineCycles = data + g_cfg->line.leHighTime + g_cfg->line.lineFrontPorch +
                           (g_cfg->line.lineEnd > 0 ? g_cfg->line.lineEnd : 4);
    const int slow = slowerPclkMhz(lineCycles, g_cfg->pclkMhz);
    g_pclk.reset(static_cast<uint8_t>(g_cfg->pclkMhz), static_cast<uint8_t>(slow));
    g_pclkApplied = static_cast<uint8_t>(g_cfg->pclkMhz);
    esp_rom_printf("[EPD] pclk backoff: %d MHz on a scan fault (line %d clocks)\r\n", slow, lineCycles);
  }
#endif

  buildExpandTable();

  // No boot clear: e-ink keeps its image across sleep and reset, and the record names it. A
  // rebuilt copy of that frame (epdiyLcdRebuildNext) becomes the old image of the first push;
  // without one the first push runs the blind clear, and counts it.
  g_baselineKnown = false;
  loadRecord();
  // A write failed before this wake: the stored claim is not taken, and is withdrawn on flash
  // when the write goes through now.
  const bool doubted = g_recordDoubt == kRecordInDoubt;
  if (doubted) {
    g_rec.complete = 0;
    saveRecord();
  }
  esp_rom_printf("[EPD] glass: last push %s, crc %08x, seq %u; blind passes %u, rebuilds not matching %u\r\n",
                 doubted ? "in doubt" : g_rec.complete ? "complete" : "not complete", static_cast<unsigned>(g_rec.crc),
                 static_cast<unsigned>(g_rec.seq), static_cast<unsigned>(g_rec.blind),
                 static_cast<unsigned>(g_rec.mismatch));

  const size_t bufBytes = static_cast<size_t>(width) / 2 * static_cast<size_t>(height);
  // 白场按调用方的位约定展开，极性翻转时不会写错。
  // / The white field is expanded with the caller's bit convention, so it stays
  // correct if the polarity is ever flipped.
  const uint32_t whiteWord = g_expand[blackIsOne ? 0 : 1][0xFF];
  uint32_t* words = reinterpret_cast<uint32_t*>(g_fb4);
  for (size_t i = 0; i < bufBytes / 4; ++i) words[i] = whiteWord;
  memset(g_base, 0xFF, baseBytes);  // facade 约定：置位 = 白 / facade: a set bit is white

  g_started = true;
  return true;
}

void epdiyLcdEnd() {
  if (!g_initialized) return;
  epd_deinit();
  epd_hl_deinit(&g_hl);
  heap_caps_free(g_base);
  g_base = nullptr;
  g_fb4 = nullptr;
  g_started = false;
  g_initialized = false;
  g_baselineKnown = false;
  g_rebuild = false;
  g_wakeTurn = false;
}

namespace {

// xteink-pokemon: Fast and TextTurn are the push of every screen (page turns, menus, tab switches): GL16 type on GL16V,
// the manufacturer GL16 with black reinforced (e0470_gl16v_build). Half (the clean pass) and Full run GC16 type on the
// manufacturer GC16 48 over the whole panel (Half used to cover only the changed lines; pushFrame). The self-built
// run-class tables (A3, clean, from the potential Φ) are no longer driven: text faded unevenly under them (owner,
// 2026-12-04); they stay in e0470 for its host tests and the bench door.
enum EpdDrawMode drawModeFor(EpdiyLcdRefresh mode) {
  switch (mode) {
    case EpdiyLcdRefresh::Full:
    case EpdiyLcdRefresh::Half:
      return static_cast<enum EpdDrawMode>(MODE_GC16 | PREVIOUSLY_WHITE);
    case EpdiyLcdRefresh::Fast:
    case EpdiyLcdRefresh::TextTurn:
    default:
      return static_cast<enum EpdDrawMode>(MODE_GL16 | PREVIOUSLY_WHITE);
  }
}

// GL16V leaves little residue, so the app no longer cleans on a screen change (PlusClean's big push is off): only the
// residue budget and explicit Half / Full pushes (Home after a book) do.
const EpdWaveform* waveformFor(EpdiyLcdRefresh mode) {
  if (mode == EpdiyLcdRefresh::TextTurn || mode == EpdiyLcdRefresh::Fast) return &E0470_GL16V_WAVEFORM;
  return &E0470_FULL_WAVEFORM;
}

// 1bpp 页 -> epdiy 4bpp。展开表把调用方的位约定翻成 epdiy 的灰度级；本玻璃实测
// level 0 呈黑、15 呈白，所以 blackIsOne 的语义见 EpdiyLcd.h 的说明。
// / 1 bpp page -> epdiy 4 bpp. The table translates the caller's bit convention into
// epdiy gray levels. On this glass level 0 renders black and 15 renders white; see
// EpdiyLcd.h for what blackIsOne means.
void fillFrom1bpp(const uint8_t* fb) {
  const uint16_t w = static_cast<uint16_t>(epd_width());
  const uint16_t h = static_cast<uint16_t>(epd_height());
  const size_t srcStride = w / 8;
  const size_t dstStride = w / 2;
  const uint32_t* table = g_expand[g_blackIsOne ? 0 : 1];
  for (uint16_t y = 0; y < h; ++y) {
    const uint8_t* src = fb + static_cast<size_t>(y) * srcStride;
    uint32_t* dst = reinterpret_cast<uint32_t*>(g_fb4 + static_cast<size_t>(y) * dstStride);
    for (size_t i = 0; i < srcStride; ++i) dst[i] = table[src[i]];
  }
}

#if FREEINK_READPICO_DIAGNOSTICS
struct FrameTimingStats {
  uint32_t frames = 0, convertUs = 0, maxConvertUs = 0;
};
FrameTimingStats g_frameTiming;
void recordConversion(int64_t startedUs) {
  g_frameTiming.convertUs = esp_timer_get_time() - startedUs;
  if (g_frameTiming.convertUs > g_frameTiming.maxConvertUs) g_frameTiming.maxConvertUs = g_frameTiming.convertUs;
}
#endif

// One more failed frame; at the cap the panel is left off until the next boot.
void countFailedFrame() {
  if (g_failedFrames < 255) ++g_failedFrames;
  if (g_cfg->maxFailedFrames == 0 || g_failedFrames < g_cfg->maxFailedFrames) return;
  g_halted = true;
  ESP_LOGE("EpdiyLcd", "%u failed frames in a row: panel off until the next boot", static_cast<unsigned>(g_failedFrames));
}

// A failed scan, by kind (epdiyLcdScanFaults); true when it was the scan (underrun or short frame), worth one push again.
bool noteScanFault(EpdDrawError err) {
  int row;
  uint32_t lineMax, lineAvg;
  epd_feed_stats(&row, &lineMax, &lineAvg);
  EpdShortFrame s;
  epd_short_frame(&s);
  const int k = !(err & EPD_DRAW_EMPTY_LINE_QUEUE) ? 2 : row >= 0 ? 0 : 1;
  ++g_scanFaults[k];
  esp_rom_printf("[EPDE] err=%u kind=%d row=%d phase=%d retry=%d n=%u,%u,%u\r\n", static_cast<unsigned>(err), k, row, s.phase,
                 g_retrying ? 1 : 0, static_cast<unsigned>(g_scanFaults[0]), static_cast<unsigned>(g_scanFaults[1]),
                 static_cast<unsigned>(g_scanFaults[2]));
  return k < 2;
}

// The draw after epdiyLcdRebuildNext: the frame just composed is the app's copy of the sleep
// screen. If its CRC is the one recorded for a complete push, it is what the glass holds and
// becomes the old image of the next push; otherwise the next push stays blind. Nothing is driven.
bool adoptRebuilt() {
  g_rebuild = false;
  const uint32_t crc = esp_rom_crc32_le(0, g_fb4, frameBytes());
  if (g_rec.complete && crc == g_rec.crc) {
    memcpy(g_hl.back_fb, g_fb4, frameBytes());
    g_baselineKnown = true;
    g_wakeTurn = true;
    return true;
  }
  if (g_rec.complete) {
    ++g_rec.mismatch;
    saveRecord();
  }
  return false;
}

// xteink-pokemon: page-turn wipe (epdiyLcdWipeNext). Armed by the app, taken by the next pushFrame, which hands it to
// its pushWith only when that push runs GL16V; pushWith staggers a differential update with it.
bool g_wipeArmed = false;
// xteink-pokemon: epdiyLcdWhiteFirstNext - the next clean pass clears the panel to white first (the sleep screen).
std::atomic<bool> g_whiteFirst{false};
EpdiyLcdWipe g_wipe{};
const EpdiyLcdWipe* g_wipeThisPush = nullptr;
int g_lastWipePhases = 0;

// The wipe as epdiy's stagger: equal bands along the axis (column edges on multiples of 16 px, as the lookup wants),
// band b starting b steps after the first, or the last band first when fromEnd.
bool staggerFor(const EpdiyLcdWipe& wipe, EpdStagger* out) {
  const int n = wipe.bands;
  if (n < 2 || n > EPD_STAGGER_MAX_BANDS || wipe.stepPhases < 1 || wipe.stepPhases > 20) return false;
  if ((n - 1) * wipe.stepPhases > EPD_STAGGER_MAX_OFFSET) return false;
  const bool diagonal = wipe.axis == EpdiyLcdWipeAxis::Diagonal;
  const bool columns = diagonal || wipe.axis == EpdiyLcdWipeAxis::Columns;
  *out = EpdStagger{};
  out->bands = n;
  out->columns = columns;
  if (diagonal) {
    out->shear = epd_width();
    out->flip_rows = wipe.flipRows;
    out->flip_cols = wipe.flipCols;
  }
  const int span = epd_stagger_span(out);
  for (int b = 0; b <= n; ++b) {
    int edge = span * b / n;
    if (columns) edge = edge / 16 * 16;
    out->edge[b] = b == n ? span : edge;
  }
  const bool fromEnd = !diagonal && wipe.fromEnd;
  for (int b = 0; b < n; ++b) out->offset[b] = (fromEnd ? n - 1 - b : b) * wipe.stepPhases;
  return true;
}

// `logMode` only names the push in the diagnostics line.
#ifdef TENOR_PRESS_PROBE
bool g_probeHold = false;
#endif
bool pushWith(const EpdWaveform* waveform, enum EpdDrawMode drawMode, bool full, unsigned logMode, bool turnOff) {
#if CROSSINK_SERIAL_INPUT
  // xteink-pokemon: voice timing diagnostics (test builds) - when the panel refreshes.
  esp_rom_printf("[VDIAG %lu] panel refresh start mode=%u\n", (unsigned long)(esp_timer_get_time() / 1000), logMode);
  struct RefreshEnd {
    ~RefreshEnd() { esp_rom_printf("[VDIAG %lu] panel refresh end\n", (unsigned long)(esp_timer_get_time() / 1000)); }
  } refreshEnd;
#endif
  if (g_halted) return false;
#ifdef TENOR_PRESS_PROBE
  if (g_probeHold) return true;
#endif
  if (g_rebuild) return adoptRebuilt();
  g_wakeTurn = false;  // pushFrame has read it; any push, the door's included, ends the wake turn
#if FREEINK_EPDIY_PCLK_BACKOFF
  applyPclk(g_pclk.beforePush(nowMs32()));
#endif
  // Rails already up (a caller holding power between frames): never sequence
  // the PMIC a second time.
  if (!g_powerReady) epd_poweron();
  if (!g_powerReady) {
    g_baselineKnown = false;
    ESP_LOGE("EpdiyLcd", "Panel power-on failed; frame skipped");
    epd_poweroff();
    countFailedFrame();
    return false;
  }
#if EPDIYLCD_TIME_MARKS
  // The last write before this push (the record of the one before it), then this push's own.
  const uint32_t prevSave[2] = {g_saveUs[0], g_saveUs[1]};
  uint32_t save[2] = {};
#endif
  // The glass is about to change: the record stops naming it before anything is driven.
  // The push again after a scan fault (N058) is blind too, but it is not a wake: the record already says incomplete since the scan that
  // failed, so neither the blind count nor another write.
  const bool blind = !g_baselineKnown;
  if (blind && !g_retrying) ++g_rec.blind;
  if ((blind && !g_retrying) || g_rec.complete || g_recordDoubt == kRecordInDoubt) {
    g_rec.complete = 0;
    saveRecord();
#if EPDIYLCD_TIME_MARKS
    save[0] = g_saveUs[0], save[1] = g_saveUs[1];
#endif
  }
  // xteink-pokemon: a clean pass asked to start from white (the sleep screen) clears the panel as a blind push does,
  // then draws the frame from white, so nothing of the screen before it stays under a picture left for hours.
  const bool whiteFirst = full && g_whiteFirst.exchange(false);
  if (blind || whiteFirst) {
    epd_clear();
    memset(g_hl.back_fb, 0xFF, static_cast<size_t>(epd_width()) / 2 * epd_height());
  }
  if (blind) {
    waveform = waveformFor(EpdiyLcdRefresh::Full);
    drawMode = drawModeFor(EpdiyLcdRefresh::Full);
    full = true;
    logMode = static_cast<unsigned>(EpdiyLcdRefresh::Full);
  }
  const int temperature = static_cast<int>(panelTemperature());
  // 文字转页表只在这次推送期间挂上，推完还原，避免影响后续档位的历史与差分基准。
  // / The text-turn table is attached only for this push; it is swapped back afterwards
  // so later profiles keep the waveform the rest of the code expects.
  const bool swapWaveform = waveform != g_hl.waveform;
  if (swapWaveform) epd_hl_waveform(&g_hl, waveform);
  // Full 档要走"所有行列都脏"的整帧路径；其余档位按差分推送——只有差分推送配合
  // 全保持的对角线，未变化的像素才真的不被驱动。
  // / Full takes the all-lines-and-columns-dirty path; every other profile is pushed
  // differentially, and it is only a differential push that lets the held diagonal
  // actually skip a pixel.
#if EPDIYLCD_TIME_MARKS
  const uint32_t updateStartUs = static_cast<uint32_t>(esp_timer_get_time());
#endif
  // xteink-pokemon: the page-turn wipe, on a differential push only (a blind push above is the clean pass).
  EpdStagger stagger;
  const bool wipe = !full && g_wipeThisPush != nullptr && staggerFor(*g_wipeThisPush, &stagger) && epd_set_stagger(&stagger);
  const auto err = full ? epd_hl_update_screen_full(&g_hl, drawMode, temperature)
                        : epd_hl_update_screen(&g_hl, drawMode, temperature);
  if (wipe) {
    g_lastWipePhases = epd_last_stagger_frames();
    epd_set_stagger(nullptr);
  }
#if EPDIYLCD_TIME_MARKS
  const uint32_t updateEndUs = static_cast<uint32_t>(esp_timer_get_time());
#endif
  if (swapWaveform) epd_hl_waveform(&g_hl, &E0470_FULL_WAVEFORM);
#if FREEINK_READPICO_DIAGNOSTICS
  int diffMs, drawMs, copyMs;
  epd_hl_last_timing(&diffMs, &drawMs, &copyMs);
  int underrunRow;
  uint32_t lineMax, lineAvg;
  epd_feed_stats(&underrunRow, &lineMax, &lineAvg);
  EpdShortFrame shortFrame;
  epd_short_frame(&shortFrame);
  ++g_frameTiming.frames;
  // 走 ROM 控制台，而不是 ESP_LOGI：这个构建里 ESP_LOG 不到串口，板级日志用
  // esp_rom_vprintf 才出得来。诊断只在开发构建里开。
  // / Print through the ROM console rather than ESP_LOGI: ESP_LOG does not reach the
  // serial port in this build, while the board libraries' esp_rom_vprintf does. Only
  // compiled in development builds.
  esp_rom_printf(
      "[EPDF] frame #%u mode=%u result=%u convert=%uus max_convert=%uus diff=%dms scan=%dms copy=%dms queued_min=%d "
      "underrun_row=%d line_cycles_max=%u line_cycles_avg=%u short_phase=%d short_prepared=%d short_consumed=%d "
      "short_batches=%d short_scanned=%d short_eof=%d late_eof=%d eof_dt_max_us=%d "
      "vsync_minus_last_eof_us=%d\r\n",
      static_cast<unsigned>(g_frameTiming.frames), logMode, static_cast<unsigned>(err),
      static_cast<unsigned>(g_frameTiming.convertUs), static_cast<unsigned>(g_frameTiming.maxConvertUs), diffMs, drawMs,
      copyMs, epd_min_queued_lines(), underrunRow, static_cast<unsigned>(lineMax), static_cast<unsigned>(lineAvg),
      shortFrame.phase, shortFrame.lines_prepared, shortFrame.lines_consumed, shortFrame.batches,
      shortFrame.lines_scanned, shortFrame.eofs, shortFrame.late_eofs, shortFrame.eof_dt_max_us,
      shortFrame.vsync_gap_us);
#if EPDIYLCD_TIME_MARKS
  // esp_timer, low 32 bits (us): the update (diff, scan, copy), the end of its longest EOF gap and its frame, the
  // record writes; the [MEMT] line of the main loop has its heap walks on the same clock.
  int64_t eofMaxAtUs;
  int eofMaxPhase;
  epd_eof_dt_max_mark(&eofMaxAtUs, &eofMaxPhase);
  esp_rom_printf(
      "[EPDT] frame #%u update_us=%u-%u eof_dt_max_us=%d eof_dt_max_at_us=%u eof_dt_max_phase=%d save_us=%u-%u "
      "prev_save_us=%u-%u phases=%d\r\n",
      static_cast<unsigned>(g_frameTiming.frames), static_cast<unsigned>(updateStartUs),
      static_cast<unsigned>(updateEndUs), shortFrame.eof_dt_max_us, static_cast<unsigned>(eofMaxAtUs), eofMaxPhase,
      static_cast<unsigned>(save[0]), static_cast<unsigned>(save[1]), static_cast<unsigned>(prevSave[0]),
      static_cast<unsigned>(prevSave[1]), epd_last_cycle_frames());
  // The lines by cycles to convert (bins in epdiy.h) and the least time left at a frame's end against the longest
  // prefill: overlapping the next frame's prefill with this end (step 4) needs slack_min_us >= 1.2 x prefill_max_us
  // on every pass, with underrun_row=-1.
  EpdFeedProfile feed;
  epd_feed_profile(&feed);
  esp_rom_printf("[EPDH] frame #%u mode=%u cyc_hist=%u,%u,%u,%u,%u,%u,%u,%u lines=%u slack_min_us=%d "
                 "slack_min_phase=%d prefill_max_us=%d\r\n",
                 static_cast<unsigned>(g_frameTiming.frames), logMode, static_cast<unsigned>(feed.hist[0]),
                 static_cast<unsigned>(feed.hist[1]), static_cast<unsigned>(feed.hist[2]),
                 static_cast<unsigned>(feed.hist[3]), static_cast<unsigned>(feed.hist[4]),
                 static_cast<unsigned>(feed.hist[5]), static_cast<unsigned>(feed.hist[6]),
                 static_cast<unsigned>(feed.hist[7]), static_cast<unsigned>(feed.lines), feed.slack_min_us,
                 feed.slack_min_phase, feed.prefill_max_us);
#endif
#endif
  const bool scanFault = err != EPD_DRAW_SUCCESS && noteScanFault(err);
#if FREEINK_EPDIY_PCLK_BACKOFF
  // xteink-pokemon: every scan fault (the push again's too) slows the clock or restarts its cooldown; the push again
  // below then runs at the slower clock (its beforePush applies it).
  if (scanFault) g_pclk.onScanFault(nowMs32());
#endif
  g_lastClean = err == EPD_DRAW_SUCCESS && full && waveform == &E0470_FULL_WAVEFORM;  // the push again below sets it for itself
  g_baselineKnown = err == EPD_DRAW_SUCCESS;
  if (!g_baselineKnown) ESP_LOGE("EpdiyLcd", "Frame failed (%u); clean retry required", static_cast<unsigned>(err));
  if (turnOff || !g_baselineKnown || g_cfg->powerOffAfterFrame) epd_poweroff();
  if (g_baselineKnown) {
    g_failedFrames = 0;
    ++g_goodFrames;
#if FREEINK_EPDIY_PCLK_BACKOFF
    g_pclk.onGoodPush();
#endif
    // The CRC is a pass over the whole frame in PSRAM. In RTC memory the record names the glass only once the app seals
    // it (epdiyLcdSealGlass), so the pass is made there, once a sleep.
    if (FREEINK_EPDIY_GLASS_NVS) g_rec.crc = esp_rom_crc32_le(0, g_hl.back_fb, frameBytes());
    g_rec.complete = FREEINK_EPDIY_GLASS_NVS;
    ++g_rec.seq;
    saveRecord();
  } else if (scanFault && !g_retrying) {
    // N058: a scan short of lines leaves stripes until the next push, which waits for the reader. Push once more now: the
    // record is blind, so it is a clean pass over the panel. The draw counts once for the cap, retried or not.
    g_retrying = true;
    const bool ok = pushWith(waveform, drawMode, full, logMode, turnOff);
    g_retrying = false;
    return ok;
  } else
    countFailedFrame();
  return g_baselineKnown;
}

// xteink-pokemon: how much an A3 push leaves behind. A3 drives only the pixels that change and takes them straight to
// their new level, so every transition leaves a little residue; the residue grows with how far each pixel moved. The
// weight of a push is the sum of |to - from| over the panel, in per-mille of the panel moving black <-> white once.
uint32_t changeWeightPermille(const uint8_t* to, const uint8_t* from) {
  const size_t bytes = frameBytes();
  const uint32_t* t32 = reinterpret_cast<const uint32_t*>(to);
  const uint32_t* f32 = reinterpret_cast<const uint32_t*>(from);
  uint64_t sum = 0;
  for (size_t w = 0; w < bytes / 4; ++w) {
    if (t32[w] == f32[w]) continue;  // most of a page turn
    const uint8_t* t = reinterpret_cast<const uint8_t*>(t32 + w);
    const uint8_t* f = reinterpret_cast<const uint8_t*>(f32 + w);
    for (int i = 0; i < 4; ++i) {
      if (t[i] == f[i]) continue;
      const int lo = (t[i] & 0x0F) - (f[i] & 0x0F), hi = (t[i] >> 4) - (f[i] >> 4);
      sum += static_cast<uint32_t>(lo < 0 ? -lo : lo) + static_cast<uint32_t>(hi < 0 ? -hi : hi);
    }
  }
  const uint64_t full = static_cast<uint64_t>(bytes) * 2 * 15;  // every pixel through one full swing
  return static_cast<uint32_t>(sum * 1000 / full);
}

// xteink-pokemon: residue since the last clean pass (per-mille, see changeWeightPermille) and what turns an A3 push
// into a clean one (epdiyLcdSetAutoClean). 0 = off.
uint32_t g_dirtPermille = 0;
uint32_t g_lastWeightPermille = 0;
uint16_t g_cleanBudgetPermille = 0;
uint16_t g_cleanBigPermille = 0;
bool g_autoCleanSuspended = false;
uint32_t g_autoCleans = 0;
bool (*g_bigCleanGate)() = nullptr;  // epdiyLcdSetBigCleanGate
std::atomic<bool> g_cleanNext{false};  // epdiyLcdCleanNext: set by the app task, taken by the render task

bool pushFrame(EpdiyLcdRefresh mode, bool turnOff) {
  // The first push after a rebuild that matched turns from the sleep screen with A3, whatever
  // was asked: A3 is balanced from any known image, and a clean pass would add a full flash.
  if (g_wakeTurn) mode = EpdiyLcdRefresh::TextTurn;
  // xteink-pokemon: weigh what this push moves against the glass, and run the clean pass instead of A3 once the residue
  // reaches the budget, or when one push moves a big share of the panel (a screen change: book <-> Home, covers).
  const bool turn = mode == EpdiyLcdRefresh::Fast || mode == EpdiyLcdRefresh::TextTurn;
  bool autoClean = false;
  if (g_baselineKnown && !g_rebuild) {
    g_lastWeightPermille = changeWeightPermille(g_fb4, g_hl.back_fb);
    if (turn && !g_wakeTurn && !g_autoCleanSuspended) {
      const uint32_t after = g_dirtPermille + g_lastWeightPermille;
      autoClean = (g_cleanBudgetPermille != 0 && after >= g_cleanBudgetPermille) ||
                  (g_cleanBigPermille != 0 && g_lastWeightPermille >= g_cleanBigPermille &&
                   (g_bigCleanGate == nullptr || g_bigCleanGate()));
    }
  } else {
    g_lastWeightPermille = 0;
  }
  // A clean asked for (epdiyLcdCleanNext) is taken by this push whatever it is: a Half or Full is that clean already.
  if (g_cleanNext.exchange(false) && turn && !g_wakeTurn) autoClean = true;
  if (autoClean) mode = EpdiyLcdRefresh::Full;
  // xteink-pokemon: Half is the clean pass over the whole panel, as Full. Over the changed lines only (epdiy's
  // differential update) it left every ghost in a row the new frame did not touch - blank rows, margins, the gaps
  // between paragraphs - and drew the clean flash over the text rows alone.
  const bool clean = mode == EpdiyLcdRefresh::Full || mode == EpdiyLcdRefresh::Half;
  // xteink-pokemon: an armed wipe is taken by this push, and runs only if the push is a GL16V turn.
  const bool wipeArmed = g_wipeArmed;
  g_wipeArmed = false;
  g_lastWipePhases = 0;
  g_wipeThisPush = wipeArmed && !clean ? &g_wipe : nullptr;
  const bool ok = pushWith(waveformFor(mode), drawModeFor(mode), clean, static_cast<unsigned>(mode), turnOff);
  g_wipeThisPush = nullptr;
  if (ok && g_lastClean) {
    g_dirtPermille = 0;
    if (autoClean) ++g_autoCleans;
  } else if (ok) {
    g_dirtPermille += g_lastWeightPermille;
  }
#if CROSSINK_SERIAL_INPUT
  // temp: the board's reading (from the power-off of the push before this one), -100 when it has none.
  const int boardTemp =
      g_cfg != nullptr && g_cfg->power.getTemperature != nullptr ? static_cast<int>(g_cfg->power.getTemperature()) : -100;
  esp_rom_printf("[EPDD] mode=%u weight=%u dirt=%u clean=%d auto=%d budget=%u big=%u temp=%d wipe=%d\r\n",
                 static_cast<unsigned>(mode), static_cast<unsigned>(g_lastWeightPermille),
                 static_cast<unsigned>(g_dirtPermille), g_lastClean ? 1 : 0, autoClean ? 1 : 0,
                 static_cast<unsigned>(g_cleanBudgetPermille), static_cast<unsigned>(g_cleanBigPermille), boardTemp,
                 g_lastWipePhases);
#endif
  return ok;
}

}  // namespace

bool epdiyLcdDraw(const uint8_t* fb, EpdiyLcdRefresh mode, bool turnOff) {
  if (!g_started || fb == nullptr || g_fb4 == nullptr || g_cfg == nullptr) return false;

#if FREEINK_READPICO_DIAGNOSTICS
  const int64_t conversionStartedUs = esp_timer_get_time();
#endif
  // 留一份底图：AA 的 displayGray() 提交时调用方的缓冲已经变成选择平面了。
  // / Keep a base copy: by the time the AA displayGray() commit runs, the caller's
  // buffer has become a selector plane.
  const size_t bytes = static_cast<size_t>(epd_width()) / 8 * static_cast<size_t>(epd_height());
  if (g_base != nullptr) memcpy(g_base, fb, bytes);
  g_overlay = nullptr;  // a B/W page has no image levels

  fillFrom1bpp(fb);
#if FREEINK_READPICO_DIAGNOSTICS
  recordConversion(conversionStartedUs);
#endif
  return pushFrame(mode, turnOff);
}

void epdiyLcdStashBase(const uint8_t* fb) {
  if (!g_started || fb == nullptr || g_base == nullptr || g_cfg == nullptr) return;
  // 只留底图：不展开、不推帧。灰阶提交会用它合成整页，所以整帧只被一种波形驱动一次。
  // / Stash only: no expansion, no frame push. The grey commit composes the whole page
  // from it, so the frame is driven once by a single profile.
  const size_t bytes = static_cast<size_t>(epd_width()) / 8 * static_cast<size_t>(epd_height());
  memcpy(g_base, fb, bytes);
}

namespace {
// The 2-bit values' tones, as epdiyLcdDrawGray composes them.
#if FREEINK_DEVICE_METALIO_PLUS
// 深灰取 6：按 G1 实测 L*，6 级约等于 59% 墨量（3 级是 91%），最接近 2-bit 中「2/3 墨」的目标。
// / Dark grey 6 on the Plus: by the L* measured on its glass (G1), level 6 is about 59% ink and level 3 91%; 6
// is the nearer to the two-thirds the 2-bit value stands for (tenor note 261101, crisp text on white).
constexpr uint8_t kDarkGray = 6;
#else
constexpr uint8_t kDarkGray = 3;   // 2-bit 值 1（深灰）/ 2-bit value 1 (dark)
#endif
constexpr uint8_t kLightGray = 8;  // 2-bit 值 2（浅灰）/ 2-bit value 2 (light)
constexpr uint8_t kInkLevel = 0;   // 墨 = 黑 / ink is black
constexpr uint8_t kPaperLevel = 15;  // 纸 = 白 / paper is white
constexpr uint8_t kCodeTone[4] = {kInkLevel, kDarkGray, kLightGray, kPaperLevel};

// xteink-pokemon: lay the overlay's image levels where the page still has the tone their code drew; true when one
// of them is not what the glass holds.
bool layOverlay(const int w) {
  bool fresh = false;
  for (int y = g_ovY0; y < g_ovY1; ++y) {
    const uint8_t* orow = g_overlay + static_cast<size_t>(y) * w;
    uint8_t* drow = g_fb4 + static_cast<size_t>(y) * (w / 2);
    const uint8_t* grow = g_hl.back_fb + static_cast<size_t>(y) * (w / 2);
    for (int x = g_ovX0; x < g_ovX1; ++x) {
      const uint8_t o = orow[x];
      if ((o & 0x40) == 0) continue;
      const int shift = (x & 1) ? 4 : 0;
      uint8_t& b = drow[x >> 1];
      if (((b >> shift) & 0x0F) != kCodeTone[(o >> 4) & 0x03]) continue;
      const uint8_t level = o & 0x0F;
      b = static_cast<uint8_t>((b & ~(0x0F << shift)) | (level << shift));
      if (((grow[x >> 1] >> shift) & 0x0F) != level) fresh = true;
    }
  }
  return fresh;
}
}  // namespace

uint8_t epdiyLcdToneOf2Bit(const uint8_t code) { return kCodeTone[code & 0x03]; }

bool epdiyLcdDrawGray(const uint8_t* lsb, const uint8_t* msb, EpdiyLcdRefresh mode, bool turnOff) {
  if (!g_started || g_fb4 == nullptr || g_cfg == nullptr) return false;
  if (g_base == nullptr || lsb == nullptr || msb == nullptr) return false;

#if FREEINK_READPICO_DIAGNOSTICS
  const int64_t conversionStartedUs = esp_timer_get_time();
#endif
  // The existing 2-bit coverage maps directly to four panel tones. A set base
  // bit is white (15); selector masks choose the two calibrated mid tones (kCodeTone).

  const int w = static_cast<int>(epd_width());
  const int h = static_cast<int>(epd_height());
  const int stride = w / 8;

  for (int y = 0; y < h; ++y) {
    const uint8_t* lrow = lsb + static_cast<size_t>(y) * stride;
    const uint8_t* mrow = msb + static_cast<size_t>(y) * stride;
    uint8_t* drow = g_fb4 + static_cast<size_t>(y) * (w / 2);

    const auto toneFor = [](bool baseInk, bool lb, bool mb) -> uint8_t {
      if (mb && !lb) return kLightGray;
      if (lb) return kDarkGray;
      return baseInk ? kInkLevel : kPaperLevel;
    };
    for (int x = 0; x < w; x += 2) {
      const uint8_t mask = static_cast<uint8_t>(0x80u >> (x & 7));
      const uint8_t base = g_base[static_cast<size_t>(y) * stride + (x >> 3)];
      const uint8_t l = lrow[x >> 3], m = mrow[x >> 3];
      const uint8_t low = toneFor((base & mask) == 0, (l & mask) != 0, (m & mask) != 0);
      const uint8_t high = toneFor((base & (mask >> 1)) == 0, (l & (mask >> 1)) != 0, (m & (mask >> 1)) != 0);
      // Both nibbles are known: one PSRAM store, without reading the old byte.
      // 这个逐字节的写法实测比「按源字节拼 32 位字」的写法快 66%，不要再改回去。
      // / Both nibbles are known: one store, without reading the old byte. Measured 66%
      // faster than assembling a 32-bit word per source byte; do not "optimize" it back.
      drow[x >> 1] = static_cast<uint8_t>(low | (high << 4));
    }
  }

  // The table this push will run, as pushFrame turns it: 16-level px only under the clean table.
  if (!g_wakeTurn && (mode == EpdiyLcdRefresh::Full || mode == EpdiyLcdRefresh::Half))
    for (int i = 0; i < g_patchCount; ++i) epdiyLcdLayPatch(g_fb4, w, h, g_patches[i]);
  g_patches = nullptr;
  g_patchCount = 0;

  // xteink-pokemon: the image levels. New ones on the glass need the clean table: the page turn moves a pixel from
  // where the glass is, and only the rails give the 16 levels their true tone.
  if (g_overlay != nullptr && g_ovX0 < g_ovX1 && g_ovY0 < g_ovY1) {
    const bool fresh = layOverlay(w);
    if (fresh && g_baselineKnown && !g_wakeTurn &&
        (mode == EpdiyLcdRefresh::Fast || mode == EpdiyLcdRefresh::TextTurn))
      mode = EpdiyLcdRefresh::Full;
  }
  g_overlay = nullptr;

#if FREEINK_READPICO_DIAGNOSTICS
  recordConversion(conversionStartedUs);
#endif
  return pushFrame(mode, turnOff);
}

void epdiyLcdSetGrayOverlay(const uint8_t* overlay, const uint16_t x0, const uint16_t y0, const uint16_t x1,
                            const uint16_t y1) {
  if (!g_started || overlay == nullptr) {
    g_overlay = nullptr;
    return;
  }
  const uint16_t w = static_cast<uint16_t>(epd_width());
  const uint16_t h = static_cast<uint16_t>(epd_height());
  g_overlay = overlay;
  g_ovX0 = x0;
  g_ovY0 = y0;
  g_ovX1 = x1 < w ? x1 : w;
  g_ovY1 = y1 < h ? y1 : h;
}

void epdiyLcdSetGrayPatches(const EpdiyLcdPatch* patches, const int count) {
  g_patches = count > 0 ? patches : nullptr;
  g_patchCount = g_patches ? count : 0;
}

uint8_t* epdiyLcdFrame4bpp() { return g_started ? g_fb4 : nullptr; }
const uint8_t* epdiyLcdGlass4bpp() { return g_started ? g_hl.back_fb : nullptr; }

bool epdiyLcdDraw4bpp(const uint8_t* fb4, EpdiyLcdGray mode, bool turnOff) {
  if (!g_started || fb4 == nullptr || g_fb4 == nullptr || g_cfg == nullptr) return false;
  if (fb4 != g_fb4) memcpy(g_fb4, fb4, frameBytes());
  // Diagnostics name these pushes 4 (Gl16), 5 (Gc16) and 6 (TextTurn), after the EpdiyLcdRefresh values; Clean
  // is the Full push and is named as one.
  const unsigned logMode = 4u + static_cast<unsigned>(mode);
  switch (mode) {
    case EpdiyLcdGray::TextTurn:
      return pushWith(waveformFor(EpdiyLcdRefresh::TextTurn), drawModeFor(EpdiyLcdRefresh::TextTurn), false, logMode,
                      turnOff);
    case EpdiyLcdGray::Clean:
      // Through pushFrame: the first push after a rebuild that matched turns from it with A3, as Full does.
      return pushFrame(EpdiyLcdRefresh::Full, turnOff);
#ifdef TENOR_PRESS_PROBE
    case EpdiyLcdGray::Gc16:
      return pushWith(&E0470_FULL_WAVEFORM, static_cast<enum EpdDrawMode>(MODE_GC16 | PREVIOUSLY_WHITE), true, logMode,
                      turnOff);
    case EpdiyLcdGray::Gl16:
      return pushWith(&E0470_FULL_WAVEFORM, static_cast<enum EpdDrawMode>(MODE_GL16 | PREVIOUSLY_WHITE), false, logMode,
                      turnOff);
    case EpdiyLcdGray::TextCut: {
      epd_set_tail_cut(true);
      const bool ok = pushWith(waveformFor(EpdiyLcdRefresh::TextTurn), drawModeFor(EpdiyLcdRefresh::TextTurn), false,
                               logMode, turnOff);
      epd_set_tail_cut(false);
      return ok;
    }
#endif
  }
  return false;
}

#ifdef TENOR_PRESS_PROBE
void epdiyLcdProbeHold(const bool hold) { g_probeHold = hold; }
void epdiyLcdProbeForget() { g_baselineKnown = false; }
int epdiyLcdProbeBlackExtra(const int j) { return e0470_a3_probe_black_extra(j); }
int epdiyLcdProbeCleanBlackExtra(const int j) { return e0470_clean_probe_black_extra(j); }
#endif

void epdiyLcdDeepSleep() {
  if (!g_started) return;
  (void)epd_poweroff();
  epdiyLcdEnd();
}

void epdiyLcdLastTiming(int* diffMs, int* drawMs, int* copyMs) { epd_hl_last_timing(diffMs, drawMs, copyMs); }

bool epdiyLcdReady() { return g_started && g_fb4 != nullptr; }

bool epdiyLcdHalted() { return g_halted; }

bool epdiyLcdRebuildNext() {
  if (!g_started || g_baselineKnown) return false;
  g_rebuild = true;
  return true;
}

bool epdiyLcdSealGlass() {
  if (!g_started || !g_baselineKnown) return false;
  g_rec.crc = esp_rom_crc32_le(0, g_hl.back_fb, frameBytes());
  g_rec.complete = 1;
  saveRecord();
  return true;
}

bool epdiyLcdLastClean() { return g_lastClean; }

void epdiyLcdScanFaults(uint32_t out[3]) { memcpy(out, g_scanFaults, sizeof(g_scanFaults)); }

void epdiyLcdWakeCounts(uint32_t* blind, uint32_t* mismatch) {
  if (blind != nullptr) *blind = g_rec.blind;
  if (mismatch != nullptr) *mismatch = g_rec.mismatch;
}

uint32_t epdiyLcdGoodFrames() { return g_goodFrames; }

void epdiyLcdSetAutoClean(const uint16_t budgetPermille, const uint16_t bigPermille) {
  g_cleanBudgetPermille = budgetPermille;
  g_cleanBigPermille = bigPermille;
}

void epdiyLcdSuspendAutoClean(const bool suspended) { g_autoCleanSuspended = suspended; }

void epdiyLcdSetBigCleanGate(bool (*gate)()) { g_bigCleanGate = gate; }

void epdiyLcdCleanNext() { g_cleanNext.store(true); }

void epdiyLcdWhiteFirstNext() { g_whiteFirst.store(true); }

void epdiyLcdDirt(uint32_t* lastWeightPermille, uint32_t* dirtPermille, uint32_t* autoCleans) {
  if (lastWeightPermille) *lastWeightPermille = g_lastWeightPermille;
  if (dirtPermille) *dirtPermille = g_dirtPermille;
  if (autoCleans) *autoCleans = g_autoCleans;
}

void epdiyLcdWipeNext(const EpdiyLcdWipe* wipe) {
  g_wipeArmed = wipe != nullptr;
  if (wipe != nullptr) g_wipe = *wipe;
}

int epdiyLcdLastWipePhases() { return g_lastWipePhases; }

bool epdiyLcdHoldPower(const bool on) {
  if (!g_started || g_halted) return false;
  if (on) {
    if (!g_powerReady) epd_poweron();
    if (!g_powerReady) epd_poweroff();
    return g_powerReady;
  }
  epd_poweroff();
  return true;
}

bool epdiyLcdPushNull() {
  if (!g_started || g_halted || !g_powerReady) return false;
#if defined(ESP_PLATFORM)
  // epdiy's push_pixels with a colour other than 0 / 1 fills every line with 0x00: each source does nothing while the
  // gates scan the panel once. The glass keeps its image, so the baseline stays valid.
  epd_push_pixels(epd_full_screen(), 20, 2);
  return true;
#else
  return false;  // host tests: no scan
#endif
}

#if !defined(ESP_PLATFORM)
// Host tests only: a cold start, which loses the RTC memory that keeps the doubt.
void epdiyLcdHostColdStart() {
  g_recordDoubt = 0;
  memset(&g_rtcRec, 0xA5, sizeof(g_rtcRec));
}
// Host tests only: one byte of the stored record flipped, the mark left right; seq flipped: the match never reads it, so only the check refuses the record.
void epdiyLcdHostRtcFlip() { reinterpret_cast<uint8_t*>(&g_rtcRec.rec)[0] ^= 0x01; }
#endif

}  // namespace freeink
