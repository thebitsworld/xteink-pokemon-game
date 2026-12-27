#pragma once
#include <Arduino.h>
#include <EInkDisplay.h>
#ifndef SIMULATOR
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#endif

class HalDisplay {
 public:
  using GrayscaleMode = freeink::GrayscaleMode;
  using GrayscaleCapabilities = freeink::GrayscaleCapabilities;
  using GrayscaleBase = freeink::GrayscaleBase;
  GrayscaleCapabilities grayscaleCapabilities(GrayscaleMode mode = GrayscaleMode::Overlay) const;
  // Constructor with pin configuration
  HalDisplay();

  // Destructor
  ~HalDisplay();

  // Refresh modes
  enum RefreshMode {
    FULL_REFRESH,  // Full refresh with complete waveform
    HALF_REFRESH,  // Half refresh (1720ms) - balanced quality and speed
    FAST_REFRESH   // Fast refresh using custom LUT
  };

  bool displayGrayscaleBase(GrayscaleMode mode, RefreshMode fallback, bool turnOffScreen = false);

  // Pass seamless=true on any path where the panel already shows the
  // content it should after begin() returns (silent reboot's popup,
  // sleep-wake with a restored buffer). Skips the wakeup-gated
  // requestResync() and defuses the SDK's X3 _x3InitialFullSyncsRemaining
  // counter; otherwise the first two paints get promoted to FULL
  // (~770ms each on X3).
  void begin(bool seamless = false);
  // Starts hardware initialization on SDMMC S3 boards; begin() joins it before
  // applying wake policy. SPI boards keep their existing synchronous path.
  void startBegin();

  // Selected SDK driver identity; nullptr before display initialization.
  const char* getControllerName() const;
  const char* getPanelName() const;

  // Display dimensions
  static constexpr uint16_t DISPLAY_WIDTH = EInkDisplay::DISPLAY_WIDTH;
  static constexpr uint16_t DISPLAY_HEIGHT = EInkDisplay::DISPLAY_HEIGHT;
  static constexpr uint16_t DISPLAY_WIDTH_BYTES = DISPLAY_WIDTH / 8;
  static constexpr uint32_t BUFFER_SIZE = DISPLAY_WIDTH_BYTES * DISPLAY_HEIGHT;
  static constexpr uint32_t X3_BUFFER_SIZE = EInkDisplay::X3_BUFFER_SIZE;

  // Frame buffer operations
  void clearScreen(uint8_t color = 0xFF) const;
  void drawImage(const uint8_t* imageData, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                 bool fromProgmem = false) const;
  void drawImageTransparent(const uint8_t* imageData, uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                            bool fromProgmem = false) const;

  void displayBuffer(RefreshMode mode = RefreshMode::FAST_REFRESH, bool turnOffScreen = false);
  // Persistently invert panel output while leaving framebuffer drawing in its
  // normal logical colors.
  void setInverted(bool inverted);
  // Called under RenderLock around book-page presentation, including its AA pass.
  void setReaderRefresh(bool reading);
  void setOverlayFullTone(bool fullTone);
  bool displayRetainedGrayscaleOverlay(uint16_t x, uint16_t y, uint16_t width, uint16_t height, bool restore);
  // Restore the controller's old-image plane from the saved Quick Resume frame.
  // Returns false when the SDK or panel cannot support a differential first paint.
  bool restoreVisibleFrame();
  // Non-blocking refresh (shadow-free): starts the panel waveform and returns
  // while the panel refreshes on its own. The framebuffer must stay untouched
  // until waitRefreshComplete(), and the caller must rebuild the differential
  // baseline before the next differential update (the tiled grayscale cleanup
  // does). Panels without deferral fall back to a blocking refresh.
  void displayBufferAsync(RefreshMode mode = RefreshMode::FAST_REFRESH);
  // Block until a pending deferred refresh completes (no-op when none is).
  void waitRefreshComplete();
#if FREEINK_DEVICE_PICCO
  void powerOffBetweenFrames();
#endif
  // True when displayBufferAsync() genuinely overlaps (panel driver defers);
  // false where it falls back to a blocking refresh.
  bool supportsAsyncRefresh() const;
  // True when the normal async refresh is equivalent to the panel's grayscale
  // base pass. X3 has a dedicated grayscale waveform and must stay blocking.
  bool supportsAsyncGrayscaleBase() const;
  bool supportsDeferredGrayscaleBase() const;
  bool displayGrayscaleBaseAsync(RefreshMode fallback);
  void refreshDisplay(RefreshMode mode = RefreshMode::FAST_REFRESH, bool turnOffScreen = false);
  bool isInverted() const;

  // Power management
  void deepSleep();
  // The framebuffer into the controller's previous-frame plane, no refresh (after a deep sleep
  // that wiped it, with the panel's picture redrawn into the framebuffer).
  void seedPreviousFrame();
  // Caller holds RenderLock; parks the controller without changing device sleep or frontlight.
  void controllerIdle();

  // Access to frame buffer
  uint8_t* getFrameBuffer() const;

  // Lend the framebuffer's ~48 KB STORAGE to a memory-hungry phase (chapter
  // builds) without freeing it: the allocation never moves, so repeated loans
  // cannot fragment the heap (free+realloc measurably did). No display calls
  // between lend and return; the panel keeps its last refreshed image. The
  // buffer comes back white — redraw fully. Returns nullptr if already lent.
  uint8_t* lendFrameBufferStorage(uint32_t* sizeOut);
  void returnFrameBufferStorage();

  // X3 grayscale preconditioning (OEM "AA-pre-BW(mid)" settle pass), windowed
  // to the gray region in physical panel coordinates (no-arg = full frame).
  // Call after the BW base frame is displayed and before the grayscale planes
  // are written; no-op on X4. See EInkDisplay::preconditionGrayscale.
  void preconditionGrayscale();
  void preconditionGrayscale(uint16_t x, uint16_t y, uint16_t w, uint16_t h);

  // Display the framebuffer as the base frame for a grayscale overlay that
  // follows. X3 uses the OEM differential base waveform ("AA-pre-BW(mid)");
  // other panels display normally with `fallback` mode (previous behavior).
  // Forces the same X3 resync that displayBuffer(HALF)/displayBuffer(FULL) do
  // whenever `fallback` isn't FAST_REFRESH, so a HALF/FULL caller gets a clean
  // base instead of ghosting through the differential waveform.
  void displayGrayscaleBase(RefreshMode fallback = HALF_REFRESH, bool turnOffScreen = false);

  void copyGrayscaleBuffers(const uint8_t* lsbBuffer, const uint8_t* msbBuffer);
  void copyGrayscaleLsbBuffers(const uint8_t* lsbBuffer);
  void copyGrayscaleMsbBuffers(const uint8_t* msbBuffer);
  void cleanupGrayscaleBuffers(const uint8_t* bwBuffer);

  void displayGrayBuffer(bool turnOffScreen = false);

  // Tiled grayscale: stream one band of a plane (lsbPlane selects LSB/MSB RAM)
  // straight to the controller; supportsStripGrayscale() gates the path. See
  // EInkDisplay::writeGrayscalePlaneStrip.
  void writeGrayscalePlaneStrip(bool lsbPlane, const uint8_t* rows, uint16_t yStart, uint16_t numRows);
  // Firmware policy for the reader's extra white-image refresh.
  bool shouldSkipImageBlanking() const;
  bool supportsStripGrayscale() const;

  // Game-mode tuning of Fast refreshes: forced temperature and frame rate
  // (0, 0 = stock). See FreeInkDisplay::setFastRefreshTuning.
  void setFastRefreshTuning(uint8_t tsset, uint8_t pll) { einkDisplay.setFastRefreshTuning(tsset, pll); }
  // Game-mode Fast refreshes on a host-loaded DU waveform scaled to `percent`
  // of its frames (0 = the panel's own). See FreeInkDisplay::setFastRefreshDuScale.
  void setFastRefreshDuScale(uint8_t percent) { einkDisplay.setFastRefreshDuScale(percent); }
  // Game-mode Fast refreshes that send and drive only the changed rectangle and
  // skip an unchanged frame. See FreeInkDisplay::setFastRefreshDiffWindow.
  void setFastRefreshDiffWindow(bool on) { einkDisplay.setFastRefreshDiffWindow(on); }
  // Untried waveform choices, off without their bits. See PanelDriver::Trial.
  void setPanelTrials(uint8_t bits) { einkDisplay.setPanelTrials(bits); }
  // The last completed refresh's phases in microseconds (copy, new plane,
  // setup, waveform, old plane), the bytes sent per plane, and the running
  // counts of completed and skipped (unchanged) refreshes; false where the
  // driver does not measure them.
  bool lastRefreshTimings(uint32_t out[8]) const { return einkDisplay.lastRefreshTimings(out); }
  // The waveform the last B/W refresh ran: 0 Full, 1 Half, 2 Fast, -1 unknown.
  int8_t lastRefreshMode() const { return einkDisplay.lastRefreshMode(); }
  // A game's overlapped refresh: finishes the one still running, then starts
  // this one and returns while its waveform runs, holding the SPI bus (shared
  // with the SD card) only while it talks to the panel. Only for a driver whose
  // finish does not read the framebuffer again (setFastRefreshDiffWindow on);
  // falls back to a blocking refresh where the panel cannot defer.
  void displayBufferOverlapped(RefreshMode mode);
  // Waits out an overlapped refresh (no-op when none is running).
  void finishOverlapped();
  // Pulse drive (UC8279 X4 Pro): one scan drives the pixels set in `drive` for
  // `frames` waveform frames toward `target` (framebuffer layout, 1 white)
  // and holds the rest, over framebuffer rows row0..row1 and bytes
  // byte0..byte1; false where the panel cannot. With `wait` it returns once
  // done; without, while the waveform runs (pulseFinish() waits it out). See
  // FreeInkDisplay::pulseScan. endPulseDrive() makes the next refresh a full one.
  bool pulseScan(const uint8_t* target, const uint8_t* drive, uint16_t row0, uint16_t row1, uint16_t byte0,
                 uint16_t byte1, uint8_t frames, bool wait = true);
  void pulseFinish();
  void endPulseDrive();
  // The display SPI clock for a game (0 = the driver default); no refresh may run.
  void setDisplaySpiHz(uint32_t hz) { einkDisplay.setDisplaySpiHz(hz); }

  // Runtime geometry passthrough
  uint16_t getDisplayWidth() const;
  uint16_t getDisplayHeight() const;
  uint16_t getDisplayWidthBytes() const;
  uint32_t getBufferSize() const;

 private:
  void beginHardware();
  bool hardwareReady = false;
#ifndef SIMULATOR
  StaticSemaphore_t beginDoneStorage{};
  SemaphoreHandle_t beginDone = nullptr;
#endif
  EInkDisplay einkDisplay;
};

extern HalDisplay display;
