#include <Arduino.h>
#include <BoardConfig.h>
#include <CrossInkHalFrontlight.h>
#include <Epub/blocks/ImageBlock.h>
#include <FilePublication.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <FreeInkUIGfxRenderer.h>
#include <FreeInkUIIcon.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalDisplay.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <HalScreenCalibration.h>
#include <HalStorage.h>
#include <HalSystem.h>
#include <HalTiltSensor.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <LibraryIndexFile.h>
#include <LibraryScanSleepToken.h>
#include <Logging.h>
#include <Memory.h>
#include <SPI.h>
#include <ScalableFontConfig.h>
#include <ResidentFont.h>
#include <TrustedTime.h>

#include <cstdlib>

#include "sync/ProgressBookIterator.h"
#include "util/PowerWakeLog.h"
#include "util/PluginEvents.h"
#if !defined(SIMULATOR) && !FREEINK_MCU_C3
#include <XteinkDetect.h>
#endif
#include <builtinFonts/all.h>
#include <uzlib.h>

#include "AppCapabilities.h"
#if FREEINK_DEVICE_PICCO
#include "util/SlideSwitchToggle.h"
#endif
#include "util/ChargingLayout.h"
#include "util/UsbSleepWakeToken.h"

#ifdef SIMULATOR
using esp_reset_reason_t = int;
using esp_sleep_wakeup_cause_t = int;
enum : int {
  ESP_RST_UNKNOWN = 0,
  ESP_RST_POWERON,
  ESP_RST_EXT,
  ESP_RST_SW,
  ESP_RST_PANIC,
  ESP_RST_INT_WDT,
  ESP_RST_TASK_WDT,
  ESP_RST_WDT,
  ESP_RST_DEEPSLEEP,
  ESP_RST_BROWNOUT,
  ESP_RST_SDIO,
  ESP_RST_USB,
  ESP_RST_JTAG,
  ESP_RST_EFUSE,
  ESP_RST_PWR_GLITCH,
  ESP_RST_CPU_LOCKUP
};
enum : int {
  ESP_SLEEP_WAKEUP_UNDEFINED = 0,
  ESP_SLEEP_WAKEUP_ALL,
  ESP_SLEEP_WAKEUP_EXT0,
  ESP_SLEEP_WAKEUP_EXT1,
  ESP_SLEEP_WAKEUP_TIMER,
  ESP_SLEEP_WAKEUP_TOUCHPAD,
  ESP_SLEEP_WAKEUP_ULP,
  ESP_SLEEP_WAKEUP_GPIO,
  ESP_SLEEP_WAKEUP_UART,
  ESP_SLEEP_WAKEUP_WIFI,
  ESP_SLEEP_WAKEUP_COCPU,
  ESP_SLEEP_WAKEUP_COCPU_TRAP_TRIG,
  ESP_SLEEP_WAKEUP_BT
};
inline esp_reset_reason_t esp_reset_reason() { return ESP_RST_UNKNOWN; }
inline esp_sleep_wakeup_cause_t esp_sleep_get_wakeup_cause() { return ESP_SLEEP_WAKEUP_UNDEFINED; }
#else
#include <esp_sleep.h>
#include <esp_system.h>
#endif

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#ifndef SIMULATOR
#include <nvs.h>
#endif

#if FREEINK_MCU_C3 && !defined(SIMULATOR)
// FreeInkUI's weak 16 KB default is for apps that render on the loop task; here
// the render task does. On the C3 those 6 KB are what the radio needs in a book.
SET_LOOP_TASK_STACK_SIZE(10 * 1024);
#endif

#include "AppVersion.h"
#include "BluetoothInput.h"
#include "activities/reader/ComicBackground.h"
#include "activities/RenderLock.h"
#include "CrossPointSettings.h"
#include "WifiControl.h"
#include "CrossPointState.h"
#include "DarkModeScheduler.h"
#include "DeviceCapabilities.h"
#include "FeatureToggles.h"
#include "FilenameFontSystem.h"
#include "GlobalActions.h"
#include "KOReaderCredentialStore.h"
#include "MappedInputManager.h"
#include "OpdsServerStore.h"
#if defined(CROSSINK_ENABLE_POKEMON)
#include "pokemon/PokemonService.h"
#endif
#include "RecentBooksStore.h"
#include "SdCardFontSystem.h"
#include "HyphenationPackStore.h"
#include "LanguageBundle.h"
#include "LanguageFontStore.h"
#include "UiFontSystem.h"
#ifndef SIMULATOR
#include <esp_heap_caps.h>
#endif
#include "SilentRestart.h"
#include "platform/PlusClean.h"
#include "platform/PlusFrontKeys.h"
#include "platform/PlusHaptics.h"
#include "platform/PlusBatteryHistory.h"
#include "platform/PlusGlass.h"
#include "platform/PlusGray16.h"
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
#include "platform/PlusAudio.h"
#endif
#include "platform/PlusVcom.h"
#include "platform/PlusUsbAudio.h"
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookPower.h"
#endif
#if CROSSINK_VOICE_RECORDER
#include "activities/recorder/RecorderPower.h"
#endif
#if CROSSINK_TTS
#include "activities/reader/ReadAloudPower.h"
#include "audio/ReadAloudService.h"
#endif
#include "activities/settings/LanguageBundleDownloadActivity.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "activities/boot_sleep/ImageFolderIndex.h"
#include "activities/home/BookActions.h"
#include "comic/ComicConversion.h"
#include "library/LibraryScan.h"
#include "sync/AutoSync.h"
#include "util/CoverWorker.h"
#include "activities/reader/KOReaderSyncActivity.h"
#include "activities/reader/ReaderUtils.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "activities/reader/StatsBackup.h"
#include "activities/settings/ContentDownloadActivity.h"
#include "activities/settings/FontDownloadActivity.h"
#include "activities/settings/KOReaderAuthActivity.h"
#include "activities/settings/KOReaderSettingsActivity.h"
#include "activities/settings/OtaUpdateActivity.h"
#include "activities/settings/SdFirmwareUpdateActivity.h"
#include "components/InkTheme.h"
#include "components/UITheme.h"
#include "components/icons/tablerFilledIcons.h"
#include "fontIds.h"
#include "network/UsbSerialFileTransfer.h"
#include "platform/UsbSerialJtagHandoff.h"
#include "util/PluginBundle.h"
#ifdef SIMULATOR
#include <SimulatorLifecycle.h>

#include "simulator/SimulatorHomeKeyInput.h"
#include "simulator/SimulatorSmokeTest.h"
#endif
#include "util/BatteryDiagnosticLog.h"
#include "util/BluetoothTyping.h"
#include "util/BookListFacts.h"
#include "util/ButtonNavigator.h"
#include "util/ButtonShortcutController.h"
#include "util/Dictionary.h"
#include "util/DictionaryRegistry.h"
#include "util/FrontlightSchedule.h"
#include "util/ScreenshotUtil.h"
#include "util/SleepWakePolicy.h"

GfxRenderer renderer(display);
MappedInputManager mappedInputManager(gpio, renderer);
ActivityManager activityManager(renderer, mappedInputManager);

// A CBZ conversion is queued, the Library scans in the background or covers are being made (X4 Pro / Plus): the CPU
// clock stays up (a clock switch under such work crashed the Plus, 2026-12-12; covers at the idle 80 MHz were slow).
static bool backgroundHoldsClock() {
  // Each one asked every pass: cover_worker::holdsFullClock() also notes when the clock went up, and its covers wait
  // for that (a short-circuit past it during a scan left the covers, and the scan waiting for them, stuck for good).
  const bool comics = comic_convert::holdsFullClock();
  const bool scan = library_scan::running();
  const bool covers = cover_worker::holdsFullClock();
  return comics || scan || covers || autosync::running();
}

// The Library's background scan runs under the tabs and the Library's own screens.
static bool libraryScanScreen() { return library_scan::screenAllowsScan(activityManager.currentActivityName()); }

FontDecompressor fontDecompressor;
SdCardFontSystem sdFontSystem;
DictionaryRegistry dictionaryRegistry;
#if defined(CROSSINK_EXTMEM_MALLOC_BYTES) && !defined(SIMULATOR)
// In PSRAM on readers that have it (~2.2 KB of internal RAM), like the singletons behind extmemSingleton().
FontCacheManager& fontCacheManager = *[] {
  void* memory = heap_caps_malloc(sizeof(FontCacheManager), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (memory == nullptr) memory = heap_caps_malloc(sizeof(FontCacheManager), MALLOC_CAP_8BIT);
  if (memory == nullptr) abort();
  return new (memory) FontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts());
}();
#else
FontCacheManager fontCacheManager(renderer.getFontMap(), renderer.getSdCardFonts());
#endif
static unsigned long allowSleepAt = 0;
static ButtonShortcutController buttonShortcutController;
static unsigned long lastX4ProHomeKeyTapAt = 0;
static bool x4ProHomeKeyTapPending = false;
// A held power button can span deep-sleep wake and the first main-loop frame.
// Do not treat that wake gesture as an in-session shortcut until it has been released.
static bool powerButtonReleasedSinceWake = false;
// Wake can continue once its hold has been verified. Swallow the release that
// ends that wake gesture so it cannot become an in-session button action.
static bool wakePowerReleasePending = false;

namespace {
struct QuickLockBadgeBackdrop {
  static constexpr int SIZE = 40;
  // A 40 px square can straddle at most six 1-bit framebuffer bytes per row.
  static constexpr size_t MAX_BYTES = 6 * SIZE;

  std::array<uint8_t, MAX_BYTES> pixels{};
  int x = 0;
  int y = 0;
  size_t size = 0;
  GfxRenderer::Orientation orientation = GfxRenderer::Portrait;
  bool valid = false;

  void save(GfxRenderer& renderer, const int savedX, const int savedY) {
    x = savedX;
    y = savedY;
    orientation = renderer.getOrientation();
    size = renderer.getRegionByteSize(x, y, SIZE, SIZE);
    valid = size > 0 && size <= pixels.size() && renderer.copyRegionToBuffer(x, y, SIZE, SIZE, pixels.data(), size);
  }

  bool restore(GfxRenderer& renderer) {
    if (!valid || renderer.getOrientation() != orientation) return false;
    valid = false;
    return renderer.copyBufferToRegion(x, y, SIZE, SIZE, pixels.data(), size);
  }
};

QuickLockBadgeBackdrop quickLockBadgeBackdrop;
}  // namespace

static void logBootHeap(const char* stage) {
  LOG_DBG("BOOTMEM", "%s: free=%u maxAlloc=%u", stage, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
}

// Fonts
// The UI symbols (power, ♂ ♀ ★ ...) every Noto size falls back to: the new UI draws at 14 and 16 too.
const EpdFont uiSymbols10Font(&ui_symbols_10);

#if !CROSSINK_SCALABLE_BUILTINS
// Noto Sans, the reading font and the UI's typeface. A saved BITTER family reads with it (CrossPointSettings.cpp).
// Regular and Bold only: italics draw upright unless the book is read in a font from the SD card. The Plus has none
// of them: it reads with its 1-bit UI faces (setupDisplayAndFonts, PLAN 185).
#if !CROSSINK_INK_LARGE_FONTS
EpdFont notosans10RegularFont(&notosans_10_regular);
EpdFont notosans10BoldFont(&notosans_10_bold);
EpdFontFamily notosans10FontFamily(&notosans10RegularFont, &notosans10BoldFont, nullptr, nullptr, &uiSymbols10Font);
EpdFont notosans12RegularFont(&notosans_12_regular);
EpdFont notosans12BoldFont(&notosans_12_bold);
EpdFontFamily notosans12FontFamily(&notosans12RegularFont, &notosans12BoldFont, nullptr, nullptr, &uiSymbols10Font);
EpdFont notosans14RegularFont(&notosans_14_regular);
EpdFont notosans14BoldFont(&notosans_14_bold);
EpdFontFamily notosans14FontFamily(&notosans14RegularFont, &notosans14BoldFont, nullptr, nullptr, &uiSymbols10Font);
EpdFont notosans16RegularFont(&notosans_16_regular);
EpdFont notosans16BoldFont(&notosans_16_bold);
EpdFontFamily notosans16FontFamily(&notosans16RegularFont, &notosans16BoldFont, nullptr, nullptr, &uiSymbols10Font);
#endif
#endif
#if CROSSINK_INK_LARGE_FONTS
// The new UI on the Metalio Plus (297 PPI): Noto Sans in 1-bit, see InkTheme.h.
#include <builtinFonts/notoui_10_bold.h>
#include <builtinFonts/notoui_10_regular.h>
#include <builtinFonts/notoui_12_bold.h>
#include <builtinFonts/notoui_12_regular.h>
#include <builtinFonts/notoui_14_bold.h>
#include <builtinFonts/notoui_14_regular.h>
#include <builtinFonts/notoui_16_bold.h>
#include <builtinFonts/notoui_16_regular.h>
#include <builtinFonts/notoui_18_bold.h>
// No 22 pt (screen titles take 18 pt bold) and no 8 pt (Lua's small font takes 10): owner, 2026-12-17 (PLAN 185).
EpdFont notoUi10Regular(&notoui_10_regular), notoUi10Bold(&notoui_10_bold);
EpdFont notoUi12Regular(&notoui_12_regular), notoUi12Bold(&notoui_12_bold);
EpdFont notoUi14Regular(&notoui_14_regular), notoUi14Bold(&notoui_14_bold);
EpdFont notoUi16Regular(&notoui_16_regular), notoUi16Bold(&notoui_16_bold);
EpdFont notoUi18Bold(&notoui_18_bold);
#else
EpdFont smallFont(&notosans_8_regular);
EpdFontFamily smallFontFamily(&smallFont);

// UI_10/UI_12: Noto Sans 10 and 12 with the UI symbols as fallback.
EpdFontFamily ui10FontFamily(&notosans10RegularFont, &notosans10BoldFont, nullptr, nullptr, &uiSymbols10Font);
EpdFontFamily ui12FontFamily(&notosans12RegularFont, &notosans12BoldFont, nullptr, nullptr, &uiSymbols10Font);
#endif

#if CROSSINK_DESK_PROBE
#include "activities/desk/DeskProbeActivity.h"
#endif
#if CROSSINK_DESK
#include <builtinFonts/desk_clock_72.h>
#include <builtinFonts/desk_digits_28.h>

#include "activities/desk/DeskActivity.h"
#include "activities/desk/DeskFonts.h"
#include "activities/desk/DeskPower.h"
#if CROSSINK_REMINDERS
#include "activities/desk/ReminderAlertActivity.h"
#include "activities/desk/ReminderService.h"
#endif
EpdFont deskClockFont(&desk_clock_72);
EpdFontFamily deskClockFontFamily(&deskClockFont);
EpdFont deskDigitsFont(&desk_digits_28);
EpdFontFamily deskDigitsFontFamily(&deskDigitsFont);
#endif

const char* resetReasonName(const esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
      return "POWERON";
    case ESP_RST_EXT:
      return "EXT";
    case ESP_RST_SW:
      return "SW";
    case ESP_RST_PANIC:
      return "PANIC";
    case ESP_RST_INT_WDT:
      return "INT_WDT";
    case ESP_RST_TASK_WDT:
      return "TASK_WDT";
    case ESP_RST_WDT:
      return "WDT";
    case ESP_RST_DEEPSLEEP:
      return "DEEPSLEEP";
    case ESP_RST_BROWNOUT:
      return "BROWNOUT";
    case ESP_RST_SDIO:
      return "SDIO";
    case ESP_RST_USB:
      return "USB";
    case ESP_RST_JTAG:
      return "JTAG";
    case ESP_RST_EFUSE:
      return "EFUSE";
    case ESP_RST_PWR_GLITCH:
      return "PWR_GLITCH";
    case ESP_RST_CPU_LOCKUP:
      return "CPU_LOCKUP";
    case ESP_RST_UNKNOWN:
    default:
      return "UNKNOWN";
  }
}

const char* wakeupCauseName(const esp_sleep_wakeup_cause_t cause) {
  switch (cause) {
    case ESP_SLEEP_WAKEUP_UNDEFINED:
      return "UNDEFINED";
    case ESP_SLEEP_WAKEUP_ALL:
      return "ALL";
    case ESP_SLEEP_WAKEUP_EXT0:
      return "EXT0";
    case ESP_SLEEP_WAKEUP_EXT1:
      return "EXT1";
    case ESP_SLEEP_WAKEUP_TIMER:
      return "TIMER";
    case ESP_SLEEP_WAKEUP_TOUCHPAD:
      return "TOUCHPAD";
    case ESP_SLEEP_WAKEUP_ULP:
      return "ULP";
    case ESP_SLEEP_WAKEUP_GPIO:
      return "GPIO";
    case ESP_SLEEP_WAKEUP_UART:
      return "UART";
    case ESP_SLEEP_WAKEUP_WIFI:
      return "WIFI";
    case ESP_SLEEP_WAKEUP_COCPU:
      return "COCPU";
    case ESP_SLEEP_WAKEUP_COCPU_TRAP_TRIG:
      return "COCPU_TRAP";
    case ESP_SLEEP_WAKEUP_BT:
      return "BT";
    default:
      return "UNKNOWN";
  }
}

const char* wakeupRouteName(const HalGPIO::WakeupReason reason) {
  switch (reason) {
    case HalGPIO::WakeupReason::PowerButton:
      return "PowerButton";
    case HalGPIO::WakeupReason::AfterFlash:
      return "AfterFlash";
    case HalGPIO::WakeupReason::AfterUSBPower:
      return "AfterUSBPower";
    case HalGPIO::WakeupReason::Other:
    default:
      return "Other";
  }
}

void logMemoryStats(const char* phase) {
#if defined(BOARD_HAS_PSRAM)
  LOG_INF("MEM", "%s: heap free=%u total=%u min=%u maxAlloc=%u psram free=%u total=%u min=%u maxAlloc=%u", phase,
          ESP.getFreeHeap(), ESP.getHeapSize(), ESP.getMinFreeHeap(), ESP.getMaxAllocHeap(), ESP.getFreePsram(),
          ESP.getPsramSize(), ESP.getMinFreePsram(), ESP.getMaxAllocPsram());
#else
  LOG_INF("MEM", "%s: heap free=%u total=%u min=%u maxAlloc=%u", phase, ESP.getFreeHeap(), ESP.getHeapSize(),
          ESP.getMinFreeHeap(), ESP.getMaxAllocHeap());
#endif
}

// Retain only a successfully reconciled Library across real deep-sleep wakes.
// Consume the pair on every boot, including resets that preserve RTC memory.
RTC_NOINIT_ATTR library::ScanSleepToken libraryScanSleepToken;

// Definitions for SilentRestart.h. RTC_NOINIT survives ESP.restart() but not power loss.
RTC_NOINIT_ATTR uint32_t silentRebootMagic;
RTC_NOINIT_ATTR uint32_t silentRebootTarget;
RTC_NOINIT_ATTR uint32_t silentRebootPayload;
RTC_NOINIT_ATTR uint32_t silentReaderPageBuildMagic;
RTC_NOINIT_ATTR uint32_t silentReaderPageBuildBookHash;
RTC_NOINIT_ATTR uint32_t silentReaderPageBuildPackedTarget;
RTC_NOINIT_ATTR uint32_t silentReaderPageBuildFlags;
// xteink-pokemon: every reader, not the Picco only: Power pressed while ChargingLayout ran restarts as a wake.
RTC_NOINIT_ATTR UsbSleepWakeToken usbSleepWakeToken;
// xteink-pokemon: a boot that lays books out because a charger was plugged in (runChargeBoot) and has not ended.
RTC_NOINIT_ATTR charging_layout::RunMark chargeRunMark;
#if FREEINK_DEVICE_PICCO
static SlideSwitchToggle piccoSlideSwitch;
#endif
constexpr uint32_t SILENT_REBOOT_MAGIC = 0xC1EAB007;
constexpr uint32_t SILENT_REBOOT_TARGET_HOME = 0;
constexpr uint32_t SILENT_REBOOT_TARGET_READER = 1;
// Common restart flags share the target word so destination payloads stay intact.
constexpr uint32_t SILENT_REBOOT_FRONTLIGHT_VALID = 1U << 31;
constexpr uint32_t SILENT_REBOOT_FRONTLIGHT_ON = 1U << 30;
constexpr uint32_t SILENT_REBOOT_READER_CLEAN_IMAGE_BASE = 1U << 0;
constexpr uint32_t SILENT_READER_PAGE_BUILD_MAGIC = 0xC1EAB017;
constexpr uint32_t SILENT_READER_PAGE_BUILD_AUTO_TURN = 1U << 0;
constexpr uint32_t NETWORK_RENDER_TASK_STACK_BYTES = 8192;
// The simulator's board header predates the Metalio Plus port.
#ifndef FREEINK_MCU_S31
#define FREEINK_MCU_S31 0
#endif
// FreeType's anti-aliased rasterizer reserves a 16 KiB scratch pool on its
// caller's stack. Scalable fonts are S3-only, so leave C3's constrained reader
// stack unchanged and give S3 reader renders room for their normal call frames.
constexpr uint32_t READER_RENDER_TASK_STACK_BYTES = (FREEINK_MCU_S3 || FREEINK_MCU_S31) ? 24576 : 16384;

// How the device is coming back to life, resolved once at boot. Both resume
// flows suppress the splash and leave the panel holding its pre-boot frame; a
// plain boot shows the splash. See setup() for the resolution.
using BootResume = SleepWakePolicy::Resume;

// Latched true once enterDeepSleep() commits to sleeping, before it tears down
// the current activity. WiFi activities call silentRestart() in onExit() to
// clear heap fragmentation on the way out, but deep sleep is a full chip reset
// on wake and already clears the heap, so rebooting here would just power the
// device back up against the user's sleep gesture. Cleared only if a failed
// storage shutdown cancels sleep before peripheral power is cut.
static bool deepSleepInProgress = false;
#if CROSSINK_DESK
// Desk's battery loop left on a long press: sleep for real once the fresh boot is up.
static bool deskSleepAfterBoot = false;
#endif

static void clearSilentRestartReaderPageBuild();
static std::atomic<bool> storageTransitionAborted{false};
// xteink-pokemon: no card at boot. setup() stops before settings, fonts and the rest are loaded, so the loop must
// not go on to Today or the sleep screen (on the X3 that looped: sleep, wake, the error again). It only waits for a
// card - then restarts - or a held Power, which turns the reader off.
static bool sdStartFailed = false;

static void queueStorageSaveAlert() {
  LOG_ERR("MAIN", "SD save failed; automatic storage transition cancelled");
  snprintf(APP_STATE.pendingAlertTitle, sizeof(APP_STATE.pendingAlertTitle), "%s", tr(STR_SD_CARD));
  snprintf(APP_STATE.pendingAlertBody, sizeof(APP_STATE.pendingAlertBody), "%s", tr(STR_SD_CARD_LOST));
  APP_STATE.pendingAlertGoHomeOnBack.store(false, std::memory_order_relaxed);
  APP_STATE.hasPendingAlert.store(true, std::memory_order_release);
  storageTransitionAborted.store(true, std::memory_order_relaxed);
}

// xteink-pokemon: flushes the card before a sleep or restart. A flush that keeps failing gets the card mounted again
// (its unsaved cache is lost either way); a card that no longer answers holds nothing more to save, so the
// transition goes on - the next boot waits for a card (noCardLoop). Only a card that mounts again but still takes no
// write stops the transition. Before, any failed flush cancelled every sleep, and the X3 showed the same alert each
// time it tried to sleep, never sleeping, until it was turned off.
static bool syncStorageBeforeTransition() {
#ifdef SIMULATOR
  // The simulator uses its own POSIX HAL, without the SDK volume API. Fault-injection seams for the real UI:
  // CROSSINK_FAIL_STORAGE_SYNC=1 fails every flush (a mounted card that takes no write), and with
  // CROSSINK_SIM_CARD_LOST=1 as well the remount finds no card.
  const char* failure = std::getenv("CROSSINK_FAIL_STORAGE_SYNC");
  if (!failure || strcmp(failure, "1") != 0) return true;
  const char* lost = std::getenv("CROSSINK_SIM_CARD_LOST");
  if (lost && strcmp(lost, "1") == 0) {
    LOG_ERR("MAIN", "SD flush failed and the card is gone; going on");
    return true;
  }
  return false;
#else
  if (!Storage.ready()) return true;
  for (int attempt = 0; attempt < 3; ++attempt) {
    if (Storage.syncFilesystem()) return true;
    delay(100);
  }
  LOG_ERR("MAIN", "SD flush failed three times; mounting the card again");
  if (!Storage.remount()) {
    LOG_ERR("MAIN", "SD card does not answer; nothing more to save, going on");
    return true;
  }
  // The last saves may not have reached the card: the lists read every book from it again.
  tab_screens::bookChanged({});
  tab_screens::invalidate();
  return Storage.syncFilesystem();
#endif
}

static bool restartWithSilentToken(const uint32_t target, const uint32_t payload, const bool restoreUsbSerial = false) {
  if (deepSleepInProgress) return false;
  std::optional<RenderLock> lock;
  if (!RenderLock::heldByCurrentTask()) lock.emplace();
  if (target == static_cast<uint32_t>(NetworkBootTarget::KOREADER_SYNC)) renderer.clearScreen();
  GUI.drawPopup(renderer, tr(STR_LOADING));
  delay(50);
  // The last popup can read SD fonts. Flush after it, while rendering is
  // quiescent; a successfully detached USB volume must never be reopened here.
  if (!syncStorageBeforeTransition()) {
    silentRebootMagic = 0;
    silentRebootTarget = 0;
    silentRebootPayload = 0;
    clearSilentRestartReaderPageBuild();
    queueStorageSaveAlert();
    return false;
  }
#ifdef SIMULATOR
  if (isNetworkBootTargetValue(target) && simulatorInterceptNetworkRestart(target, payload)) return true;
#endif
  silentRebootTarget = target | SILENT_REBOOT_FRONTLIGHT_VALID;
  if (Frontlight.isOn()) silentRebootTarget |= SILENT_REBOOT_FRONTLIGHT_ON;
  silentRebootPayload = payload;
  silentRebootMagic = SILENT_REBOOT_MAGIC;
#ifdef SIMULATOR
  SimulatorLifecycle::setSilentRebootToken(silentRebootMagic, silentRebootTarget, silentRebootPayload);
#endif
  if (restoreUsbSerial) handoffUsbOtgToSerialJtag();
  ESP.restart();
  return true;
}

static uint32_t silentRestartBookHash(const std::string& bookPath) {
  return uzlib_crc32(bookPath.data(), static_cast<unsigned int>(bookPath.size()), 0);
}

static void clearSilentRestartReaderPageBuild() {
  silentReaderPageBuildMagic = 0;
  silentReaderPageBuildBookHash = 0;
  silentReaderPageBuildPackedTarget = 0;
  silentReaderPageBuildFlags = 0;
}

static bool silentRestartToHome(const uint32_t payload, const char* const description,
                                const bool restoreUsbSerial = false) {
  if (deepSleepInProgress) return false;
  clearSilentRestartReaderPageBuild();
  LOG_DBG("MAIN", "Silent restart (%s)", description);
  return restartWithSilentToken(SILENT_REBOOT_TARGET_HOME, payload, restoreUsbSerial);
}

bool silentRestart() { return silentRestartToHome(0, "target=home"); }

bool restartToHomeAfterStorageHandoff() { return silentRestartToHome(0, "target=home after storage handoff", true); }

void armSilentRestartReaderPageBuild(const std::string& bookPath, const uint16_t spineIndex, const uint16_t targetPage,
                                     const bool autoPageTurnActive) {
  silentReaderPageBuildBookHash = silentRestartBookHash(bookPath);
  silentReaderPageBuildPackedTarget = (static_cast<uint32_t>(spineIndex) << 16) | targetPage;
  silentReaderPageBuildFlags = autoPageTurnActive ? SILENT_READER_PAGE_BUILD_AUTO_TURN : 0;
  silentReaderPageBuildMagic = SILENT_READER_PAGE_BUILD_MAGIC;
}

bool consumeSilentRestartReaderPageBuild(const std::string& bookPath, uint16_t& spineIndex, uint16_t& targetPage,
                                         bool& autoPageTurnActive) {
  const bool matches = silentReaderPageBuildMagic == SILENT_READER_PAGE_BUILD_MAGIC &&
                       silentReaderPageBuildBookHash == silentRestartBookHash(bookPath);
  const uint32_t packedTarget = silentReaderPageBuildPackedTarget;
  const uint32_t flags = silentReaderPageBuildFlags;
  clearSilentRestartReaderPageBuild();
  if (!matches) {
    autoPageTurnActive = false;
    return false;
  }

  spineIndex = static_cast<uint16_t>(packedTarget >> 16);
  targetPage = static_cast<uint16_t>(packedTarget & 0xFFFFU);
  autoPageTurnActive = (flags & SILENT_READER_PAGE_BUILD_AUTO_TURN) != 0;
  return true;
}

bool silentRestartToReader(const bool cleanImageBaseOnEntry) {
  LOG_DBG("MAIN", "Silent restart (target=reader cleanImageBase=%d)", cleanImageBaseOnEntry ? 1 : 0);
  return restartWithSilentToken(SILENT_REBOOT_TARGET_READER,
                                cleanImageBaseOnEntry ? SILENT_REBOOT_READER_CLEAN_IMAGE_BASE : 0);
}

bool silentRestartToNetwork(const NetworkBootTarget target, const uint32_t payload) {
  if (deepSleepInProgress) return false;
  clearSilentRestartReaderPageBuild();
  LOG_DBG("MAIN", "Silent restart (target=network/%lu payload=%lu)", static_cast<unsigned long>(target),
          static_cast<unsigned long>(payload));
  return restartWithSilentToken(static_cast<uint32_t>(target), payload);
}

bool silentRestartToManageFonts() { return silentRestartToNetwork(NetworkBootTarget::MANAGE_FONTS); }

static uint32_t encodeKOReaderSyncOrientation(const uint8_t orientation) {
  return orientation < CrossPointSettings::ORIENTATION_COUNT ? static_cast<uint32_t>(orientation) + 1 : 0;
}

static uint8_t decodeKOReaderSyncOrientation(const uint32_t payload) {
  return payload > 0 && payload <= CrossPointSettings::ORIENTATION_COUNT ? static_cast<uint8_t>(payload - 1)
                                                                         : CrossPointSettings::ORIENTATION_COUNT;
}

bool isGlobalPowerButtonAction(const CrossPointSettings::SHORT_PWRBTN action) {
  return isPowerButtonActionAvailableOutsideReader(action);
}

bool startGlobalSyncProgress(const bool networkBootReady, const uint8_t readerOrientation) {
  if (activityManager.hasActivityNamed(KOReaderSyncActivity::NAME)) {
    LOG_DBG("MAIN", "Ignoring KOReader sync shortcut while sync is already active");
    return true;
  }

  if (!KOREADER_STORE.hasCredentials()) {
    if (networkBootReady) return false;
    activityManager.pushActivity(std::make_unique<KOReaderSettingsActivity>(renderer, mappedInputManager));
    return true;
  }

  std::string epubPath = APP_STATE.openEpubPath;
  if (epubPath.empty() || !FsHelpers::hasEpubExtension(epubPath) || !Storage.exists(epubPath.c_str())) {
    if (networkBootReady) return false;
    LOG_DBG("MAIN", "No syncable EPUB open, opening KOReader settings instead");
    activityManager.pushActivity(std::make_unique<KOReaderSettingsActivity>(renderer, mappedInputManager));
    return true;
  }

  if (!networkBootReady) {
    return silentRestartToNetwork(NetworkBootTarget::KOREADER_SYNC, encodeKOReaderSyncOrientation(readerOrientation));
  }

  const DocumentMatchMethod matchMethod = KOREADER_STORE.getMatchMethod();
  auto syncActivity = makeUniqueNoThrow<KOReaderSyncActivity>(renderer, mappedInputManager, std::move(epubPath),
                                                              matchMethod, readerOrientation);
  if (!syncActivity) {
    LOG_ERR("MAIN", "OOM: KOReader sync activity (free=%u maxAlloc=%u)", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    return false;
  }
  activityManager.replaceActivity(std::move(syncActivity));
  return true;
}

CrossPointSettings::SHORT_PWRBTN getPowerButtonAction() {
  static bool longPowerButtonHandled = false;

  if (mappedInputManager.wasReleased(MappedInputManager::Button::Power)) {
    if (longPowerButtonHandled) {
      longPowerButtonHandled = false;
      return CrossPointSettings::SHORT_PWRBTN::IGNORE;
    }

    return mappedInputManager.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration()
               ? static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.shortPwrBtn)
               : static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.longPwrBtn);
  }

  if (longPowerButtonHandled || !mappedInputManager.isPressed(MappedInputManager::Button::Power) ||
      mappedInputManager.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration()) {
    return CrossPointSettings::SHORT_PWRBTN::IGNORE;
  }

  const auto action = static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.longPwrBtn);
  if (!isGlobalPowerButtonAction(action)) {
    return CrossPointSettings::SHORT_PWRBTN::IGNORE;
  }

  longPowerButtonHandled = true;
  return action;
}

void notifyQuickLockChanged() {
  const bool locked = buttonShortcutController.isQuickLocked();
  x4ProHomeKeyTapPending = false;
  mappedInputManager.clearInjectedReleases();
  LOG_DBG("MAIN", "Quick Lock %s", locked ? "enabled" : "disabled");
  if (locked) {
    APP_STATE.quickLockRestoreFrontlight = Frontlight.isOn();
    Frontlight.setOn(false);
    activityManager.notifyInputLockChanged(true);
    int top = 0;
    int right = 0;
    int bottom = 0;
    int left = 0;
    renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
    const int x = std::max(left, renderer.getScreenWidth() - right - QuickLockBadgeBackdrop::SIZE);
    const int y = std::max(top, renderer.getScreenHeight() - bottom - QuickLockBadgeBackdrop::SIZE);
    // ActivityManager applies Night Mode at the display boundary, so direct
    // framebuffer writes retain the normal palette.
    constexpr bool background = false;
    constexpr bool foreground = true;
    RenderLock lock;
    quickLockBadgeBackdrop.save(renderer, x, y);
    renderer.fillRect(x, y, QuickLockBadgeBackdrop::SIZE, QuickLockBadgeBackdrop::SIZE, background);
    freeink::ui::GfxRendererTarget target(renderer);
    target.bitmap(freeink::ui::Rect{x + (QuickLockBadgeBackdrop::SIZE - icon_tabler_lock_28.w) / 2,
                                    y + (QuickLockBadgeBackdrop::SIZE - icon_tabler_lock_28.h) / 2,
                                    icon_tabler_lock_28.w, icon_tabler_lock_28.h},
                  freeink::ui::bitmapFromIcon(icon_tabler_lock_28), freeink::ui::BitmapMode::Center,
                  freeink::ui::Paint::solid(foreground ? freeink::ui::Color::Black : freeink::ui::Color::White));
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  } else {
    bool restoredBadgeBackdrop = false;
    {
      RenderLock lock;
      restoredBadgeBackdrop = quickLockBadgeBackdrop.restore(renderer);
      if (restoredBadgeBackdrop) renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    }
    if (APP_STATE.quickLockRestoreFrontlight) {
      Frontlight.setOn(true);
      APP_STATE.quickLockRestoreFrontlight = false;
    }
    if (!restoredBadgeBackdrop) (void)activityManager.requestUpdateAndWait();
    activityManager.notifyInputLockChanged(false);
  }
}

// "Sleep opens Desk" (Settings > System, X3 Lite): a sleep from the power button or the idle
// timeout opens Desk instead, which goes to its battery loop at once when on battery. A low
// battery still sleeps for real. Returns true when it took over the sleep.
bool deskTakesSleep() {
#if CROSSINK_DESK
  if (!SETTINGS.deskOnSleep || !halClock.isAvailable()) return false;  // no Desk without an RTC (the X4)
  // A press right after Desk opened is the impatient repeat of the one that woke it: keep Desk.
  if (DeskActivity::justOpened()) return true;
  if (!deskpower::externalPower() && powerManager.getBatteryPercentage() < 10) return false;
  // On battery Desk takes the sleep only where its battery loop runs (the X3).
  // With "Light keeps Desk awake" and the light on, Desk takes it on any reader and stays awake.
  if (!deskpower::externalPower() && !deskpower::batteryLoopSupported() && !DeskActivity::lightKeepsAwake()) {
    return false;
  }
  DeskActivity::requestBatteryNow();
  if (!DeskActivity::isOpen()) {
#if CROSSINK_TTS
    readaloud::endScreenOffForDesk();  // else closing the book gives the light back
#endif
    activityManager.replaceActivity(std::make_unique<DeskActivity>(renderer, mappedInputManager));
  }
  return true;
#else
  return false;
#endif
}

bool handleGlobalPowerButtonAction(const CrossPointSettings::SHORT_PWRBTN action,
                                   const QuickLockTrigger quickLockTrigger) {
  switch (action) {
    case CrossPointSettings::SHORT_PWRBTN::SLEEP:
    case CrossPointSettings::SHORT_PWRBTN::SLEEP_ONLY:
#if CROSSINK_AUDIOBOOK
      // A playing audiobook: the "Now playing" lock screen instead, the sound goes on (AudiobookPower.h).
      if (audiobook::claimPowerPress(action)) return true;
#endif
#if CROSSINK_TTS
      // Read aloud speaking in a book: only the screen goes off (ReadAloudPower.h).
      if (readaloud::claimPowerPress(action)) return true;
#endif
      // A long press acts while the button is still down (a short one on its release, the idle
      // timeout with it up): with "Sleep opens Desk", the short press opens Desk and the long
      // one still sleeps for real, which also gives back the RAM a long Desk run has split up.
      if (!mappedInputManager.isPressed(MappedInputManager::Button::Power) && deskTakesSleep()) return true;
      enterDeepSleep();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::WAKE_ONLY:
      return true;
    case CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK:
      if (quickLockTrigger == QuickLockTrigger::None) {
        LOG_ERR("MAIN", "Quick Lock requested without an input trigger");
        return false;
      }
      buttonShortcutController.toggleQuickLock(mappedInputManager.buttonSampleTime(), quickLockTrigger,
                                               quickLockTrigger == QuickLockTrigger::LongPower);
      notifyQuickLockChanged();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH: {
      // Reader redraws must replace overlays before the panel refreshes.
      if (activityManager.requestManualReaderRefresh()) {
        return true;
      }
      RenderLock lock;
      renderer.displayBuffer(manualScreenRefreshMode());
      return true;
    }
    case CrossPointSettings::SHORT_PWRBTN::SCREENSHOT: {
      if (activityManager.canSnapshotForSleepOverlay()) {
        return false;
      }
      RenderLock lock;
      ScreenshotUtil::takeScreenshot(renderer);
      return true;
    }
    case CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS:
      if (activityManager.canSnapshotForSleepOverlay()) {
        return false;
      }
      return startGlobalSyncProgress();
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
      if (activityManager.canSnapshotForSleepOverlay()) {
        return false;
      }
      activityManager.goToFileTransfer();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
      if (activityManager.canSnapshotForSleepOverlay()) {
        return false;
      }
      activityManager.goToCalibreWireless();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
      if (activityManager.canSnapshotForSleepOverlay()) {
        return false;
      }
      activityManager.goToJoinNetworkFileTransfer();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
      if (activityManager.canSnapshotForSleepOverlay()) {
        return false;
      }
      activityManager.goToHotspotFileTransfer();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
      activityManager.goToLibrary();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT: {
      if (!Frontlight.present()) return false;
      const bool lightOn = !Frontlight.isOn();
      Frontlight.setOn(lightOn);
      SETTINGS.frontlightOn = lightOn ? 1 : 0;
      activityManager.persistGlobalSettings();
      LOG_INF("LIGHT", "Frontlight toggled %s by shortcut", lightOn ? "on" : "off");
      return true;
    }
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_PAGE_TURN_GESTURES:
      if (!gpio.hasTouch()) return false;
      SETTINGS.disablePageTurnGestures = !SETTINGS.disablePageTurnGestures;
      activityManager.persistGlobalSettings();
      activityManager.requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN:
      if (!gpio.hasTouch()) return false;
      SETTINGS.disableReaderTouchscreen = SETTINGS.disableReaderTouchscreen ? 0 : 1;
      activityManager.persistGlobalSettings();
      LOG_INF("TOUCH", "Touchscreen %s by shortcut", SETTINGS.disableReaderTouchscreen ? "disabled" : "enabled");
      BookActions::showTouchscreenToast(renderer, activityManager.isReaderActivity(),
                                        BookActions::TouchscreenToggleSource::Button);
      activityManager.requestUpdate();
      return true;
    default:
      return false;
  }
  return false;
}

bool dispatchShortcutAction(const CrossPointSettings::SHORT_PWRBTN action) {
  if (action == CrossPointSettings::SHORT_PWRBTN::READING_STATS && !SETTINGS.shouldTrackReadingStats()) return false;
  // An EPUB reader may have a per-book orientation that is restored during
  // teardown. Let it hand off Sync Progress before the global restart drops
  // that transient setting.
  if (action == CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS && activityManager.handleShortcutAction(action)) {
    return true;
  }
  return handleGlobalPowerButtonAction(action) || activityManager.handleShortcutAction(action);
}

ButtonShortcutController::ChordAction configuredChordAction() {
  const auto rawAction = SETTINGS.powerChordAction;
  if (rawAction >= CrossPointSettings::POWER_CHORD_ACTION_COUNT) {
    return ButtonShortcutController::ChordAction::Disabled;
  }
  return static_cast<ButtonShortcutController::ChordAction>(rawAction);
}

ButtonShortcutController::ChordAction configuredSideButtonChordAction() {
  const auto rawAction = SETTINGS.sideButtonChordAction;
  if (rawAction >= CrossPointSettings::POWER_CHORD_ACTION_COUNT) {
    return ButtonShortcutController::ChordAction::Disabled;
  }
  return static_cast<ButtonShortcutController::ChordAction>(rawAction);
}

CrossPointSettings::SHORT_PWRBTN chordPowerAction(const ButtonShortcutController::ChordAction action) {
  using Chord = ButtonShortcutController::ChordAction;
  using Power = CrossPointSettings::SHORT_PWRBTN;
  switch (action) {
    case Chord::Sleep:
      return Power::SLEEP;
    case Chord::PageTurn:
      return Power::PAGE_TURN;
    case Chord::PreviousPage:
      return Power::PREVIOUS_PAGE;
    case Chord::ToggleBookmark:
      return Power::TOGGLE_BOOKMARK;
    case Chord::ReadingStats:
      return Power::READING_STATS;
    case Chord::MarkFinished:
      return Power::MARK_FINISHED;
    case Chord::ForceRefresh:
      return Power::FORCE_REFRESH;
    case Chord::ToggleFont:
      return Power::TOGGLE_FONT;
    case Chord::ToggleGuideDots:
      return Power::TOGGLE_GUIDE_DOTS;
    case Chord::ToggleFocusReading:
      return Power::TOGGLE_FOCUS_READING;
    case Chord::CyclePageTurn:
      return Power::CYCLE_PAGE_TURN;
    case Chord::SyncProgress:
      return Power::SYNC_PROGRESS;
    case Chord::NearbyPositionSync:
      return Power::NEARBY_POSITION_SYNC;
    case Chord::Library:
      return Power::LIBRARY;
    case Chord::HomeReader:
      return Power::HOME_READER;
    case Chord::BackHome:
      return Power::BACK_HOME;
    case Chord::SelectChapter:
      return Power::SELECT_CHAPTER;
    case Chord::RotateFlip:
      return Power::ROTATE_FLIP;
    case Chord::FileTransfer:
      return Power::FILE_TRANSFER;
    case Chord::CalibreWireless:
      return Power::CALIBRE_WIRELESS;
    case Chord::JoinNetwork:
      return Power::JOIN_NETWORK;
    case Chord::CreateHotspot:
      return Power::CREATE_HOTSPOT;
    case Chord::ToggleDarkMode:
      return Power::TOGGLE_DARK_MODE;
    case Chord::Footnotes:
      return Power::FOOTNOTES;
    case Chord::FileBrowser:
      return Power::FILE_BROWSER;
    case Chord::CreateClipping:
      return Power::CREATE_CLIPPING;
    case Chord::LookupWord:
      return Power::LOOKUP_WORD;
    case Chord::ToggleHomeButton:
      return Power::TOGGLE_HOME_BUTTON_IN_READER;
    case Chord::QuickActions:
      return Power::QUICK_ACTIONS;
    case Chord::ToggleFrontlight:
      return Power::TOGGLE_FRONTLIGHT;
    case Chord::TogglePageTurnGestures:
      return Power::TOGGLE_PAGE_TURN_GESTURES;
    case Chord::ToggleTouchscreen:
      return Power::TOGGLE_TOUCHSCREEN;
    default:
      return Power::IGNORE;
  }
}

bool dispatchButtonShortcut(const ButtonShortcutController::Result& result) {
  switch (result.event) {
    case ButtonShortcutController::Event::None:
      return false;
    case ButtonShortcutController::Event::QuickLockChanged:
      notifyQuickLockChanged();
      return true;
    case ButtonShortcutController::Event::Screenshot: {
      RenderLock lock;
      ScreenshotUtil::takeScreenshot(renderer);
      return true;
    }
    case ButtonShortcutController::Event::PageTurn:
      mappedInputManager.injectRelease(MappedInputManager::Button::Right);
      break;
    case ButtonShortcutController::Event::ConfiguredAction:
      return dispatchShortcutAction(chordPowerAction(result.action));
    case ButtonShortcutController::Event::TouchscreenEscapeHatch:
      if (activityManager.openReaderSettingsForTouchscreenEscapeHatch()) return true;
      return deviceUsesGlobalTouchscreenLock() && SETTINGS.disableReaderTouchscreen &&
             dispatchShortcutAction(CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN);
  }

  activityManager.loop();
  mappedInputManager.clearInjectedReleases();
  return true;
}

namespace {
constexpr uint8_t TILT_SLEEP_MAX_ATTEMPTS = 3;
constexpr uint16_t TILT_SLEEP_RETRY_DELAY_MS = 10;

void putTiltSensorToSleepForDeepSleep() {
  if (!halTiltSensor.isAvailable()) {
    return;
  }

  for (uint8_t attempt = 0; attempt < TILT_SLEEP_MAX_ATTEMPTS; ++attempt) {
    if (halTiltSensor.deepSleep()) {
      return;
    }
    delay(TILT_SLEEP_RETRY_DELAY_MS);
  }
  LOG_ERR("MAIN", "Tilt sensor did not confirm sleep before deep sleep");
}

bool executeX4ProHomeButtonAction(const uint8_t action,
                                  const QuickLockTrigger quickLockTrigger = QuickLockTrigger::None) {
  switch (action) {
    case CrossPointSettings::HOME_BUTTON_BACK_HOME:
      return activityManager.handleHomeButtonBackOrHome();
    case CrossPointSettings::HOME_BUTTON_TOGGLE_FRONTLIGHT: {
      const bool lightOn = !Frontlight.isOn();
      Frontlight.setOn(lightOn);
      SETTINGS.frontlightOn = lightOn ? 1 : 0;
      activityManager.persistGlobalSettings();
      LOG_INF("LIGHT", "Frontlight toggled %s by Home key", lightOn ? "on" : "off");
      return true;
    }
    case CrossPointSettings::HOME_BUTTON_READER_MENU:
      return activityManager.openReaderMenuFromShortcut();
    default:
      break;
  }

  if (action >= CrossPointSettings::SHORT_PWRBTN_COUNT) {
    return false;
  }

  const auto powerAction = static_cast<CrossPointSettings::SHORT_PWRBTN>(action);
  if (powerAction == CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS) {
    dispatchShortcutAction(powerAction);
    return true;
  }
  if (handleGlobalPowerButtonAction(powerAction, quickLockTrigger)) {
    return true;
  }
  activityManager.handleShortcutAction(powerAction);
  return true;
}

bool wasX4ProHomeKeyTapped() {
#ifdef SIMULATOR
  return simulatorHomeKeyInput.wasTapped();
#else
  return gpio.wasHomeKeyTapped();
#endif
}

bool wasX4ProHomeKeyLongPressed() {
#ifdef SIMULATOR
  return simulatorHomeKeyInput.wasLongPressed();
#else
  return gpio.wasHomeKeyLongPressed();
#endif
}

bool unlockX4ProHomeQuickLock(const QuickLockTrigger trigger) {
  if (!buttonShortcutController.tryUnlockWithTrigger(mappedInputManager.buttonSampleTime(), trigger)) {
    return false;
  }
  notifyQuickLockChanged();
  return true;
}

bool handleX4ProHomeKeyQuickLockUnlock() {
  if (!mappedInputManager.hasHomeKey()) {
    return false;
  }

  const QuickLockTrigger trigger = buttonShortcutController.quickLockTrigger();
  if (trigger == QuickLockTrigger::HomeTap) {
    return wasX4ProHomeKeyTapped() && unlockX4ProHomeQuickLock(trigger);
  }
  if (trigger == QuickLockTrigger::HomeLongPress) {
    return wasX4ProHomeKeyLongPressed() && unlockX4ProHomeQuickLock(trigger);
  }
  if (trigger != QuickLockTrigger::HomeDoubleTap) {
    return false;
  }

  const unsigned long now = millis();
  if (x4ProHomeKeyTapPending && now - lastX4ProHomeKeyTapAt > SETTINGS.getHomeKeyDoubleTapDuration()) {
    x4ProHomeKeyTapPending = false;
  }
  if (!wasX4ProHomeKeyTapped()) {
    return false;
  }
  if (!x4ProHomeKeyTapPending) {
    lastX4ProHomeKeyTapAt = now;
    x4ProHomeKeyTapPending = true;
    return true;
  }

  x4ProHomeKeyTapPending = false;
  return unlockX4ProHomeQuickLock(trigger);
}

bool handleX4ProHomeKeyShortcuts() {
  if (!mappedInputManager.hasHomeKey()) {
    return false;
  }

  // A modal owns Home too. Clear a pending single tap so a gesture started
  // while Quick Actions is open cannot fire after the popup closes.
  if (activityManager.blocksGlobalInput()) {
    const bool hadPendingTap = x4ProHomeKeyTapPending;
    x4ProHomeKeyTapPending = false;
    mappedInputManager.clearDeferredHomeGesture();
    return hadPendingTap || wasX4ProHomeKeyTapped() || wasX4ProHomeKeyLongPressed();
  }

  // Reader menus set the touchscreen override while they are active, which
  // intentionally lets Home work there. On a page, consume every Home edge
  // and discard a deferred single tap so nothing fires after it is re-enabled.
  if (mappedInputManager.isHomeButtonLockedInReader()) {
    const bool hadPendingTap = x4ProHomeKeyTapPending;
    x4ProHomeKeyTapPending = false;
    mappedInputManager.clearDeferredHomeGesture();
    return hadPendingTap || wasX4ProHomeKeyTapped() || wasX4ProHomeKeyLongPressed();
  }

  // A lower-bezel swipe can report a capacitive Home tap as well. Let the
  // screen gesture win and cancel any delayed single-tap interpretation so it
  // cannot navigate Home after the list has already handled the swipe.
  if (mappedInputManager.wasSwipe() != MappedInputManager::SwipeDir::None) {
    x4ProHomeKeyTapPending = false;
    mappedInputManager.clearDeferredHomeGesture();
    return false;
  }

  const unsigned long now = millis();
  bool completedPendingTap = false;
  if (x4ProHomeKeyTapPending && now - lastX4ProHomeKeyTapAt > SETTINGS.getHomeKeyDoubleTapDuration()) {
    // A single-tap action must wait briefly so the reader does not navigate
    // away before a second capacitive-key tap can be recognized.
    x4ProHomeKeyTapPending = false;
    if (SETTINGS.homeButtonTapAction == CrossPointSettings::HOME_BUTTON_BACK_HOME) {
      // Keep reader menus and other overlays on their existing local Home route.
      mappedInputManager.queueDeferredHomeGesture();
    } else {
      executeX4ProHomeButtonAction(SETTINGS.homeButtonTapAction, QuickLockTrigger::HomeTap);
      completedPendingTap = true;
    }
  }

  if (wasX4ProHomeKeyLongPressed()) {
    // A hold is a separate gesture, not the second half of a double tap.
    x4ProHomeKeyTapPending = false;
    if (SETTINGS.homeButtonLongPressAction == CrossPointSettings::HOME_BUTTON_READER_MENU) {
      return completedPendingTap;
    }
    executeX4ProHomeButtonAction(SETTINGS.homeButtonLongPressAction, QuickLockTrigger::HomeLongPress);
    return true;
  }

  if (!wasX4ProHomeKeyTapped()) return completedPendingTap;

  if (!x4ProHomeKeyTapPending) {
    lastX4ProHomeKeyTapAt = now;
    x4ProHomeKeyTapPending = true;
    return true;
  }

  x4ProHomeKeyTapPending = false;
  executeX4ProHomeButtonAction(SETTINGS.homeButtonDoubleTapAction, QuickLockTrigger::HomeDoubleTap);
  return true;
}
}  // namespace
constexpr char SLEEP_FRAME_FILE[] = "/.crosspoint/sleep_frame.bin";

static void saveSleepFrameBuffer() {
  HalFile file;
  if (!Storage.openFileForWrite("SLP", SLEEP_FRAME_FILE, file)) return;
  file.write(renderer.getFrameBuffer(), renderer.getBufferSize());
  file.close();
}

static bool loadSleepFrameBuffer() {
  HalFile file;
  if (!Storage.openFileForRead("SLP", SLEEP_FRAME_FILE, file)) return false;
  const size_t bufferSize = display.getBufferSize();
  const size_t bytesRead = file.read(display.getFrameBuffer(), bufferSize);
  file.close();
  if (bytesRead != bufferSize) {
    Storage.remove(SLEEP_FRAME_FILE);
    return false;
  }
  Storage.remove(SLEEP_FRAME_FILE);
  return true;
}

static bool preflightSleepFrameBuffer() {
  if (!Storage.exists(SLEEP_FRAME_FILE)) return false;

  HalFile file;
  if (!Storage.openFileForRead("SLP", SLEEP_FRAME_FILE, file)) {
    LOG_ERR("SLP", "Failed to open Quick Resume frame for preflight");
    Storage.remove(SLEEP_FRAME_FILE);
    return false;
  }

#ifdef SIMULATOR
  // The simulator's legacy display stub has no X3 runtime geometry. This path
  // is unreachable there because it cannot identify a UC8279 X3 profile.
  const size_t expectedSize = HalDisplay::BUFFER_SIZE;
#else
  const size_t expectedSize = EInkDisplay::X3_BUFFER_SIZE;
#endif
  const size_t actualSize = file.fileSize();
  file.close();
  if (SleepWakePolicy::hasValidSavedFrame(true, actualSize, expectedSize)) return true;

  LOG_ERR("SLP", "Invalid Quick Resume frame: expected=%u actual=%u", static_cast<unsigned>(expectedSize),
          static_cast<unsigned>(actualSize));
  Storage.remove(SLEEP_FRAME_FILE);
  return false;
}

bool shouldClearX4WakeGhosting() {
#if FREEINK_DEVICE_X4
  return gpio.deviceIsX4();
#else
  return false;
#endif
}

// Wake validation runs before the SD card and its settings file are available.
// Mirror the settings that change its behavior while entering sleep, so a
// permitted short wake press can pass verification even after the button has
// been released during boot. The write is skipped when the value is unchanged.
constexpr char WAKE_NVS_NAMESPACE[] = "crosspoint";
constexpr char WAKE_SHORT_PRESS_KEY[] = "wakeShortPr";
constexpr char WAKE_CHARGE_LAYOUT_KEY[] = "wakeChargeLay";  // layOutWhileCharging: a charger may start the reader

bool readWakeFlagFromNvs(const char* key) {
#ifdef SIMULATOR
  (void)key;
  return false;
#else
  nvs_handle_t handle;
  if (nvs_open(WAKE_NVS_NAMESPACE, NVS_READONLY, &handle) != ESP_OK) return false;
  uint8_t value = 0;
  const esp_err_t result = nvs_get_u8(handle, key, &value);
  nvs_close(handle);
  return result == ESP_OK && value != 0;
#endif
}

void mirrorWakeSettingsToNvs() {
#ifndef SIMULATOR
  nvs_handle_t handle;
  if (nvs_open(WAKE_NVS_NAMESPACE, NVS_READWRITE, &handle) != ESP_OK) return;
  const auto mirror = [&](const char* key, const uint8_t expected) {
    uint8_t current = 0;
    const bool hasCurrent = nvs_get_u8(handle, key, &current) == ESP_OK;
    if (hasCurrent && current == expected) return;
    nvs_set_u8(handle, key, expected);
    nvs_commit(handle);
  };
  mirror(WAKE_SHORT_PRESS_KEY, SETTINGS.shortPowerPressWakes() ? 1 : 0);
  mirror(WAKE_CHARGE_LAYOUT_KEY, SETTINGS.layOutWhileCharging ? 1 : 0);
  nvs_close(handle);
#endif
}

// Whether a charger plugged in during the next sleep starts the reader (PLAN 260).
static void setChargeWake([[maybe_unused]] const bool on, [[maybe_unused]] const uint64_t reminderWakeMs = 0) {
#ifndef SIMULATOR
#if FREEINK_DEVICE_METALIO_PLUS
  // Not beside a reminder: the boot for the books may take hours, in which nothing rings.
  HalPowerManager::setChargeWake(
      on && !charging_layout::standbyRingsFor(reminderWakeMs, SETTINGS.plusStandbyPowerOffSeconds()));
#else
  HalPowerManager::setChargeWake(on);
#endif
#endif
}

// How long the Plus's standby lasts, its kind, and the reminder it wakes for. The settings must be loaded.
static void preparePlusStandby([[maybe_unused]] const uint64_t reminderWakeMs) {
#if FREEINK_DEVICE_METALIO_PLUS
  static_assert(CrossPointSettings::PLUS_STANDBY_OFF_NOW_S == HalPowerManager::PLUS_POWER_OFF_NOW);
  HalPowerManager::setPlusStandbyPowerOffSeconds(SETTINGS.plusStandbyPowerOffSeconds());
#if CROSSINK_DESK && CROSSINK_REMINDERS
  HalPowerManager::setPlusStandbyAlarmMs(reminderWakeMs);
#endif
  HalPowerManager::setPlusDeepStandby(SETTINGS.plusStandbyDeep == 1);
#endif
}

// How long until the next reminder, read while the card is up: the Plus wakes for it (PLAN 40). 0 = none. One that came
// due on the way to sleep, when nothing rings any more, wakes it at once.
static uint64_t msToNextReminder() {
#if CROSSINK_DESK && CROSSINK_REMINDERS
  return reminders::sleepMsToNext(deskpower::msToNextMinute());
#else
  return 0;
#endif
}

// Enter deep sleep mode
#if FREEINK_DEVICE_PICCO
struct SleepChargeOverlay {
  HeapByteBuffer frame;
  Rect strip;
  bool monochrome = false;
  int paintedPercent = -1;

#if CROSSINK_BATTERY_DIAG_LOG
  static void pollChargeComplete(void* context, const HalPowerManager::ChargerStatus& status) {
    auto* overlay = static_cast<SleepChargeOverlay*>(context);
    const int percent = overlay ? overlay->paintedPercent : -1;
    BatteryDiagnosticLog::pollChargeComplete(BoardConfig::ACTIVE.name, &percent, &status);
  }
#endif

  static void draw(void* context, bool charging, uint16_t percent) {
    auto& overlay = *static_cast<SleepChargeOverlay*>(context);
    std::optional<RenderLock> lock;
    if (!RenderLock::heldByCurrentTask()) lock.emplace();
    memcpy(renderer.getFrameBuffer(), overlay.frame.get(), renderer.getBufferSize());
    const auto& metrics = UITheme::getInstance().getMetrics();
    renderer.fillRect(overlay.strip.x, overlay.strip.y, overlay.strip.width, overlay.strip.height, false);
    char text[24];
    snprintf(text, sizeof(text), "%u%%", static_cast<unsigned>(percent));
    const int x = overlay.strip.x + (overlay.strip.width - metrics.batteryWidth -
                                     renderer.getTextWidth(SMALL_FONT_ID, text) - BaseTheme::batteryPercentSpacing) /
                                        2;
    const int textY = overlay.strip.y + 6;
    const int iconY = textY + 5;
    // The shared status-bar icon uses USB presence. This strip must distinguish
    // a plugged-in battery from one that is actively charging.
    BaseTheme::drawBatteryOutline(renderer, x, iconY, metrics.batteryWidth, metrics.batteryHeight);
    if (charging) {
      BaseTheme::drawBatteryLightningBolt(renderer, x + 4, iconY + 2, true);
    } else {
      renderer.fillRect(x + 2, iconY + 2, (metrics.batteryWidth - 5) * percent / 100, metrics.batteryHeight - 4, true);
    }
    renderer.drawText(SMALL_FONT_ID, x + metrics.batteryWidth + BaseTheme::batteryPercentSpacing, textY, text);
    if (overlay.monochrome) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      overlay.paintedPercent = percent;
    } else {
      // Do not flatten grayscale frames when the retained overlay is unavailable.
      if (renderer.displayRetainedGrayscaleOverlay(overlay.strip.x, overlay.strip.y, overlay.strip.width,
                                                   overlay.strip.height)) {
        overlay.paintedPercent = percent;
      }
    }
    memcpy(renderer.getFrameBuffer(), overlay.frame.get(), renderer.getBufferSize());
  }
};

static bool holdPiccoUsbSleep(SleepChargeOverlay* overlay = nullptr) {
  auto draw = overlay ? SleepChargeOverlay::draw : nullptr;
#if CROSSINK_BATTERY_DIAG_LOG
  return powerManager.holdWhileUsbPowered(gpio, draw, overlay,
                                          Storage.ready() ? SleepChargeOverlay::pollChargeComplete : nullptr);
#else
  return powerManager.holdWhileUsbPowered(gpio, draw, overlay);
#endif
}

static bool holdSleepWhileUsbPowered(bool monochrome = false) {
  if (!gpio.isUsbConnected()) return false;
  // One runtime-sized snapshot in PSRAM, only during USB sleep. It restores
  // the draw buffer after each strip; it is never needed on constrained C3s.
  int top, right, bottom, left;
  renderer.getOrientedViewableTRBL(&top, &right, &bottom, &left);
  const int height =
      std::max(renderer.getLineHeight(SMALL_FONT_ID), UITheme::getInstance().getMetrics().batteryHeight) + 16;
  SleepChargeOverlay overlay{
      makePsramByteBufferNoThrow(renderer.getBufferSize()),
      Rect{left, renderer.getScreenHeight() - bottom - height, renderer.getScreenWidth() - left - right, height},
      monochrome};
  if (!overlay.frame) {
    LOG_ERR("MAIN", "No PSRAM for sleep charge strip; retaining sleep image");
    return holdPiccoUsbSleep();
  }
  memcpy(overlay.frame.get(), renderer.getFrameBuffer(), renderer.getBufferSize());
  const bool buttonPressed = holdPiccoUsbSleep(&overlay);
  if (!buttonPressed && overlay.paintedPercent >= 0) {
    std::optional<RenderLock> lock;
    if (!RenderLock::heldByCurrentTask()) lock.emplace();
    if (overlay.monochrome) {
      renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    } else if (!renderer.displayRetainedGrayscaleOverlay(overlay.strip.x, overlay.strip.y, overlay.strip.width,
                                                         overlay.strip.height, true)) {
      LOG_ERR("MAIN", "Could not restore retained sleep image after USB hold");
    }
  }
  return buttonPressed;
}
#endif

void enterDeepSleep(bool fromTimeout) {
#ifndef SIMULATOR
  gpio.stopButtonCapture();
#endif
  comic_convert::suspendForSleep();  // the page in progress stops and lets go of the card
  library_scan::suspendForSleep();   // a background Library scan stops (it starts over after the wake)
  cover_worker::suspendForSleep();   // so does a cover in progress
  autosync::stop();                  // and a sync that a book started
  HalPowerManager::Lock powerLock;  // Ensure we are at normal CPU frequency for sleep preparation
  APP_STATE.lastSleepFromReader = activityManager.isReaderActivity();
  // Read by the Game Boy activity's onExit() (run by goToSleep() below), which
  // then saves the game for the next wake.
  APP_STATE.lastSleepFromGameBoy = activityManager.isGameBoyActivity();

  const bool isQuickResumeSleep = SETTINGS.usesQuickResumeSleep(fromTimeout);
  // Every sleep mode leaves a complete retained frame on the e-ink panel. Keep
  // it visible until the first useful reader or Home paint replaces it.
  APP_STATE.showBootScreen = false;

  // Commit to sleeping before goToSleep() runs the outgoing activity's onExit():
  // a WiFi activity would otherwise silentRestart() here and reboot instead.
  deepSleepInProgress = true;
#if CROSSINK_TTS
  READ_ALOUD.stop();  // before the speaker and the card go
  readaloud::endScreenOffForSleep(isQuickResumeSleep);
#endif
#if CROSSINK_AUDIOBOOK
  audiobook::stopForSleep();  // saves the place, closes the speaker
#endif
#if CROSSINK_VOICE_RECORDER
  voicerec::stopForSleep();  // a running recording is saved
#endif
  // USB-C earbuds: host down, the cable back to the serial port, the charger's boost off (the standby must not see
  // our own 5 V as a cable).
  plus_usb_audio::stopNow();
  bt::stopForSleep();
  [[maybe_unused]] const bool monochromeSleepFrame = activityManager.goToSleep(fromTimeout);
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  // The push is synchronous and its rails are already down, but the owner asked for a margin before the standby or the
  // power-off cuts anything (the card work below takes a while too).
  delay(1000);
#endif
  trustedtime::note();
  // Reader exit may already have saved this state. Save after the sleep screen
  // appears, skipping an unchanged snapshot while still retrying failed saves.
  APP_STATE.saveToFile();

  // Refreshes are synchronous; display.deepSleep() also finishes pending
  // display work and power-off, so an extra settle delay serves no purpose.
  if (isQuickResumeSleep) {
    saveSleepFrameBuffer();
  } else {
    if (Storage.exists(SLEEP_FRAME_FILE)) {
      // A stale Quick Resume frame must not replace the selected sleep screen during wake.
      Storage.remove(SLEEP_FRAME_FILE);
    }
  }

  autosync::syncBeforeSleep();  // Sync On Sleep, off by default; at most 30 s, Power stops it

  if (halClock.isAvailable() && SETTINGS.shouldTrackReadingStats() && SETTINGS.autoBackupStats != 0) {
    ReadingStatsDateTime now;
    if (getCurrentLocalReadingStatsDateTime(now) && !backupGlobalStats(false)) {
      LOG_ERR("MAIN", "Automatic reading-stats backup failed before deep sleep");
    }
  }

  // Last chance to sample: startDeepSleep() cuts the SD rail on X3, so nothing
  // can be written again until the next wake.
  BatteryDiagnosticLog::record(BatteryDiagnosticLog::Event::Sleep, BoardConfig::ACTIVE.name);
  std::optional<RenderLock> storageSleepLock;
  if (!RenderLock::heldByCurrentTask()) storageSleepLock.emplace();
  libraryScanSleepToken.save(!library::libraryIndexNeedsRefresh());
  // Metalio Plus: the frame on the glass for the standby wake's A3 turn (src/platform/PlusGlass.h). Last before
  // the card goes down; nothing pushes to the panel after the sleep screen.
  plus_glass::saveBeforeSleep();
#if FREEINK_DEVICE_METALIO_PLUS
  plus_battery_history::onSleep();  // the battery page's history: the level as the screen goes off
#endif
  // Counted from here on, so not before what may take long (the sync on sleep); the layout below stops for it.
  [[maybe_unused]] uint64_t reminderWakeMs = msToNextReminder();
#if !FREEINK_DEVICE_PICCO
  // On a charger: lay out the books being read before the card goes down (PLAN 212, off by default). Nothing needs the
  // frame buffer from here on.
  bool wokenWhileCharging = false;
  if (SETTINGS.layOutWhileCharging) {
    Frontlight.setOn(false);  // the saved preference stays
    storageSleepLock.reset();
    charging_layout::forgetTries();
    const auto layoutEnd = charging_layout::run(renderer, READER_RENDER_TASK_STACK_BYTES,
                                                charging_layout::Trigger::GoingToSleep, reminderWakeMs);
    wokenWhileCharging = layoutEnd == charging_layout::End::Woken;
#ifndef SIMULATOR
    if (layoutEnd == charging_layout::End::Stuck || layoutEnd == charging_layout::End::StuckWoken) {
      usbSleepWakeToken.arm();
      ESP.restart();
    }
#endif
    reminderWakeMs = msToNextReminder();
    setChargeWake(charging_layout::watchAgain(layoutEnd), reminderWakeMs);
    if (!RenderLock::heldByCurrentTask()) storageSleepLock.emplace();
  }
#endif
  // Flush and stop SDMMC before cutting rails or isolating the bus pads.
#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
  // Preserve writes before a potentially hours-long USB hold, then leave the
  // card mounted for a charge-complete row until unplug or button wake.
  const bool storageSynced = !Storage.ready() || !gpio.isUsbConnected() || Storage.syncFilesystem();
  bool usbWakeRequested = false;
  if (storageSynced) {
    Frontlight.setOn(false);
    usbWakeRequested = holdSleepWhileUsbPowered(monochromeSleepFrame);
  }
  const bool storageStopped = storageSynced && Storage.shutdown();
#else
  // xteink-pokemon: flush (mounting the card again once if needed), then sleep even when that failed. What did not
  // reach the card is lost either way; cancelling only brought the same alert back at every sleep attempt (the X3
  // never slept and kept its battery draining until turned off).
  if (!syncStorageBeforeTransition()) LOG_ERR("MAIN", "SD card could not be saved; sleeping anyway");
  Storage.shutdown();
  const bool storageStopped = true;
#endif
  if (!storageStopped) {
    deepSleepInProgress = false;
    APP_STATE.quickLockResumePending = false;
    APP_STATE.quickLockRestoreFrontlight = false;
    if (buttonShortcutController.isQuickLocked()) {
      buttonShortcutController.toggleQuickLock(millis(), buttonShortcutController.quickLockTrigger());
    }
#ifndef SIMULATOR
    gpio.startButtonCapture();
#endif
    queueStorageSaveAlert();
    activityManager.goHome();
    return;
  }

#if FREEINK_DEVICE_PICCO && !CROSSINK_BATTERY_DIAG_LOG
  // The I2C light retains its state through sleep. Keep the saved preference.
  Frontlight.setOn(false);
  const bool usbWakeRequested = holdSleepWhileUsbPowered(monochromeSleepFrame);
#endif
  putTiltSensorToSleepForDeepSleep();
  display.deepSleep();
  mirrorWakeSettingsToNvs();
  LOG_DBG("MAIN", "Entering deep sleep");

#if !FREEINK_DEVICE_PICCO
  if (wokenWhileCharging) {
    // The press may be over by now: the token takes the wake through the restart.
    LOG_INF("MAIN", "Woken while laying books out: restarting");
#ifdef SIMULATOR
    SimulatorLifecycle::rebootAsPowerWake();
#else
    usbSleepWakeToken.arm();
    ESP.restart();
#endif
    return;
  }
#endif
#if FREEINK_DEVICE_PICCO
  if (usbWakeRequested) {
    // A short press may already be released after display shutdown. Preserve
    // the accepted wake through reset instead of depending on its GPIO level.
    usbSleepWakeToken.arm();
    ESP.restart();
    return;
  }
#endif
  wifictl::forgetStayConnected();
  preparePlusStandby(reminderWakeMs);
  powerManager.startDeepSleep(gpio);
}

void setupDisplayAndFonts(const bool seamless, const bool loadReaderResources, const bool useReaderRenderStack) {
#ifdef SIMULATOR
  (void)seamless;
  display.begin();
#else
  plus_vcom::loadCached();  // Metalio Plus: the BLE chip's VCOM cached by an earlier boot, before the first power-up
  display.begin(seamless);
  plus_clean::begin();  // Metalio Plus: the automatic clean pass (src/platform/PlusClean.h)
  plus_glass::restoreAfterWake();  // Metalio Plus standby wake: start from the frame on the glass
#endif
  renderer.begin();
  // The first paint comes before loop() sets this each round.
  renderer.setFadingFix(SETTINGS.fadingFix && CrossPointSettings::fadingFixSupported());
#if FREEINK_DEVICE_METALIO_PLUS || defined(SIMULATOR_DEVICE_METALIO_PLUS)
  // Metalio Plus: images at 16 levels (GfxRenderer::enableGray16); book images cache their levels too.
  ImageBlock::setLevelCache(renderer.enableGray16(plus_gray16::sink));
#endif
  renderer.setViewableInsets(HalScreenCalibration::load());
  display.setInverted(SETTINGS.screenInverted != 0);
#ifndef SIMULATOR
  display.setPanelTrials(SETTINGS.panelTrials);  // src/util/PanelTrials.h
#endif
#if FREEINK_MCU_C3 && defined(CROSSINK_ENABLE_POKEMON)
  // The C3's heap is split in hardware at 0x3FCC0000, and the framebuffer only
  // leaves the upper region's ~115 KB block whole if it fits below that line.
  // The Pokemon stores are then taken here, before anything can scatter what is
  // left of the lower region, rather than from the upper block at first use.
  if (features::pokemonGame()) pokemon::devicePokemonService();
#endif
  // FreeInkUI headers need more than 4 KB once the render loop and nested
  // screen builders share the task stack. Some S3 network flows can render a
  // parent screen before their deferred Wi-Fi child is promoted, so their
  // caller selects the reader-sized stack. Lightweight network targets use
  // 8 KB; reader rendering retains its 16 KB budget.
  activityManager.begin(useReaderRenderStack ? READER_RENDER_TASK_STACK_BYTES : NETWORK_RENDER_TASK_STACK_BYTES);

  // Initialize font decompressor for compressed reader fonts
  if (!fontDecompressor.init()) {
    LOG_ERR("MAIN", "Font decompressor init failed");
  }
  fontCacheManager.setFontDecompressor(&fontDecompressor);
  renderer.setFontCacheManager(&fontCacheManager);

  // Built-in fonts inflated once into PSRAM and drawn from there like uncompressed fonts (PLAN 185; ResidentFont.h).
  // The Plus's 1-bit faces are stored compressed whole and draw only this way; on the X3 (no PSRAM) the 2-bit faces
  // stay compressed in flash for FontDecompressor.
  {
    const auto resident = [](EpdFont& font, const char* name) { font.data = ResidentFont::inflate(font.data, name); };
#if !CROSSINK_INK_LARGE_FONTS
#if !CROSSINK_SCALABLE_BUILTINS
    resident(notosans10RegularFont, "notosans_10_regular");
    resident(notosans10BoldFont, "notosans_10_bold");
    resident(notosans12RegularFont, "notosans_12_regular");
    resident(notosans12BoldFont, "notosans_12_bold");
    resident(notosans14RegularFont, "notosans_14_regular");
    resident(notosans14BoldFont, "notosans_14_bold");
    resident(notosans16RegularFont, "notosans_16_regular");
    resident(notosans16BoldFont, "notosans_16_bold");
#endif
    resident(smallFont, "notosans_8_regular");
#else
    resident(notoUi10Regular, "notoui_10_regular");
    resident(notoUi10Bold, "notoui_10_bold");
    resident(notoUi12Regular, "notoui_12_regular");
    resident(notoUi12Bold, "notoui_12_bold");
    resident(notoUi14Regular, "notoui_14_regular");
    resident(notoUi14Bold, "notoui_14_bold");
    resident(notoUi16Regular, "notoui_16_regular");
    resident(notoUi16Bold, "notoui_16_bold");
    resident(notoUi18Bold, "notoui_18_bold");
#endif
    const auto totals = ResidentFont::totals();
    if (totals.fonts) {
      LOG_INF("FONT", "%u built-in fonts resident: %u KB in %u ms", unsigned(totals.fonts),
              unsigned(totals.bytes / 1024), unsigned(totals.millis));
    }
  }

#if !CROSSINK_SCALABLE_BUILTINS
#if !CROSSINK_INK_LARGE_FONTS
  renderer.insertFont(NOTOSANS_10_FONT_ID, notosans10FontFamily.withSize(NOTOSANS_10_FONT_ID, 10));
  renderer.insertFont(NOTOSANS_12_FONT_ID, notosans12FontFamily.withSize(NOTOSANS_10_FONT_ID, 12));
  renderer.insertFont(NOTOSANS_14_FONT_ID, notosans14FontFamily.withSize(NOTOSANS_10_FONT_ID, 14));
  renderer.insertFont(NOTOSANS_16_FONT_ID, notosans16FontFamily.withSize(NOTOSANS_10_FONT_ID, 16));
#endif
#endif
#if CROSSINK_INK_LARGE_FONTS
  // The new UI's fonts, also registered under the UI ids older screens still name (at 297 PPI the regular sizes
  // are unreadably small). Symbols fall back to uiSymbols10.
  static EpdFontFamily inkUi12(&notoUi12Regular, &notoUi12Bold, nullptr, nullptr, &uiSymbols10Font);
  static EpdFontFamily inkUi14(&notoUi14Regular, &notoUi14Bold, nullptr, nullptr, &uiSymbols10Font);
  static EpdFontFamily inkUi16(&notoUi16Regular, &notoUi16Bold, nullptr, nullptr, &uiSymbols10Font);
  static EpdFontFamily inkUi18(&notoUi18Bold, &notoUi18Bold, nullptr, nullptr, &uiSymbols10Font);
  // Lua apps lay out in X3/X4 pixels: they get that panel's 10/12 pt sizes (LuaRunner's resolveFont).
  static EpdFontFamily inkUi10(&notoUi10Regular, &notoUi10Bold, nullptr, nullptr, &uiSymbols10Font);
  renderer.insertFont(INK_UI_10_FONT_ID, inkUi10);
  renderer.insertFont(INK_UI_12_FONT_ID, inkUi12);
  renderer.insertFont(INK_UI_14_FONT_ID, inkUi14);
  renderer.insertFont(INK_UI_16_FONT_ID, inkUi16);
  renderer.insertFont(INK_UI_18_FONT_ID, inkUi18);
  renderer.insertFont(UI_10_FONT_ID, inkUi14);
  renderer.insertFont(UI_12_FONT_ID, inkUi16);
  renderer.insertFont(SMALL_FONT_ID, inkUi12);
  // Books read with the same 1-bit faces, under the reading ids (PLAN 185: no 2-bit Noto Sans on the Plus). Section
  // caches built with the old faces rebuild once (Section.cpp wordLayoutIdentity).
  renderer.insertFont(NOTOSANS_14_FONT_ID, inkUi14.withSize(NOTOSANS_10_FONT_ID, 14));
  renderer.insertFont(NOTOSANS_16_FONT_ID, inkUi16.withSize(NOTOSANS_10_FONT_ID, 16));
#else
  renderer.insertFont(UI_10_FONT_ID, ui10FontFamily);
  renderer.insertFont(UI_12_FONT_ID, ui12FontFamily);
  renderer.insertFont(SMALL_FONT_ID, smallFontFamily);
#endif
#if CROSSINK_DESK
  renderer.insertFont(DESK_CLOCK_FONT_ID, deskClockFontFamily);
  renderer.insertFont(DESK_DIGITS_FONT_ID, deskDigitsFontFamily);
#endif
  // Network screens can return Home without another reboot. Keep the lookup
  // callback available for the next reader, without loading font data here.
  sdFontSystem.begin(renderer, loadReaderResources);
  if (!loadReaderResources) {
    LOG_DBG("MAIN", "Deferring SD reader fonts for minimal network boot");
  }
  // The UI language's script font (Cyrillic, Hebrew, Arabic; PLAN 200), before the filename fallback copies the
  // families into its composites.
  LanguageFontStore::attach(renderer, I18N.getCode());
  // Startup notices and minimal-network screens use translated UI text too.
  filenameFontSystem.ensureLoaded(renderer);
  // Settings > Display > UI font: its prepared copy, over the faces registered above.
  uiFontSystem.begin(renderer);
  // The UI's sizes for this panel, ready before the first screen draws.
  inkTheme(renderer);
}

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
// xteink-pokemon: one line per boot with the reset reason and how the last standby ended (result 2 = its
// power-off deadline: a boot after that one means the power-off did not hold).
static void notePlusBoot(const esp_reset_reason_t resetReason) {
  HalPowerManager::StandbyStats st;
  const bool hadStandby = HalPowerManager::plusLastStandbyStats(st);
  char line[160];
  const time_t now = time(nullptr);
  struct tm tmv {};
  gmtime_r(&now, &tmv);
  const int len = snprintf(line, sizeof(line),
                           "%04d-%02d-%02d %02d:%02dZ,r%d,standby=%d,result=%lu,err=%lx,slices=%lu,slept=%lu,deep=%lu,usb=%d\n",
                           tmv.tm_year + 1900, tmv.tm_mon + 1, tmv.tm_mday, tmv.tm_hour, tmv.tm_min,
                           static_cast<int>(resetReason), hadStandby ? 1 : 0, static_cast<unsigned long>(st.result),
                           static_cast<unsigned long>(st.lastErr),
                           static_cast<unsigned long>(st.slices), static_cast<unsigned long>(st.sleptS),
                           static_cast<unsigned long>(st.deep), gpio.isUsbConnected() ? 1 : 0);
  if (len > 0 && static_cast<size_t>(len) < sizeof(line)) {
    HalFile f = Storage.open("/.crosspoint/boot-log.csv", O_WRONLY | O_CREAT | O_APPEND);
    if (f) {
      if (f.size() < 128 * 1024) f.write(line, static_cast<size_t>(len));
      f.close();
    }
  }
  // The battery page's history (not on Desk's minute ticks: those stay standby time).
  if (!HalPowerManager::plusDeskTickWake()) {
    plus_battery_history::onBoot(HalPowerManager::plusStandbyWake() || HalPowerManager::plusChargeWake());
  }
}
#endif

#if !FREEINK_DEVICE_PICCO
// The X3 has no pin for the cable: at a boot nobody pressed Power for, whether the gauge sees a charge current. A gauge
// at rest measures every 20 s only.
enum class CableBoot : uint8_t { None, Charging, Power };
[[maybe_unused]] static CableBoot waitForChargeCurrent() {
  constexpr uint32_t WAIT_MS = 21000;
  powerManager.setPowerSaving(true);
  CableBoot found = CableBoot::None;
  while (found == CableBoot::None && millis() < WAIT_MS) {
    delay(20);
    if (charging_layout::powerWakes(false)) {  // only a held press comes here (setup())
      found = CableBoot::Power;
    } else if (gpio.isUsbConnected()) {
      found = CableBoot::Charging;
    }
  }
  powerManager.setPowerSaving(false);
  return found;
}

// xteink-pokemon: a charger plugged in while the reader slept (PLAN 260, layOutWhileCharging): books are laid out as when
// it goes to sleep on a charger, then it sleeps again. No refresh, light, sound or radio, and nothing about the reader's
// state is saved: the sleep screen stays, and Power opens the reader as from any sleep. One start for each cable, and
// none after a try that crashed until the reader was used (Tries). afterCrash: that try's next boot, which only saves the
// crash report. powerFailed: the power gave way then, so the card stays off too. Comes back in the simulator only.
static void runChargeBoot(const bool afterCrash, const bool powerFailed) {
  using charging_layout::End;
  // From here on, not from the layout: a flat battery on a weak charger gives way as the card starts.
  if (!afterCrash) chargeRunMark.arm();
  LOG_INF("BOOT", "Charger plugged in while asleep%s", afterCrash ? ": the last try did not end" : "");
#ifndef SIMULATOR
  gpio.startButtonCapture();  // a press while the card and the fonts start still counts
#endif
  End end = End::Done;
  bool displayUp = false;
  uint64_t reminderWakeMs = 0;
#if CROSSINK_DESK
  deskpower::releasePinHolds();
#endif
  if (!powerFailed && Storage.begin()) {
    power_wake_log::flush();
    if (!FilePublication::recoverAtBoot()) LOG_ERR("MAIN", "Interrupted SD transfer needs recovery");
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
    notePlusBoot(esp_reset_reason());
#endif
    HalSystem::checkPanic();
    Frontlight.initializeHardware();
    SETTINGS.loadFromFile();
    mirrorWakeSettingsToNvs();
    Storage.installDateTimeCallback(&SETTINGS.clockUtcOffsetQ);
    if (afterCrash) {
      charging_layout::note("plugged in asleep: the last try crashed or hung, no other before the reader is used");
    } else if (SETTINGS.layOutWhileCharging && charging_layout::startTry()) {
      APP_STATE.loadFromFile();
      // What decides how a page is laid out, as in setup(): the reader must find the chapters it would make.
      I18N.begin(SETTINGS.languageCode, SETTINGS.languageCacheGeneration);
      HyphenationPackStore::begin();
      UITheme::getInstance().reload();
      Frontlight.begin(SETTINGS.frontlightBrightness, SETTINGS.frontlightWarmth, false);
      setupDisplayAndFonts(true, true, true);
      displayUp = true;
      end = charging_layout::run(renderer, READER_RENDER_TASK_STACK_BYTES, charging_layout::Trigger::PluggedInAsleep,
                                 msToNextReminder());
      if (end == End::Stuck || end == End::StuckWoken) {
        // Without the press the mark stays: the next boot goes back to sleep.
        if (end == End::StuckWoken) {
          chargeRunMark.clear();
          usbSleepWakeToken.arm();
        }
        ESP.restart();
        return;
      }
      charging_layout::endTry();
      power_wake_log::noteChargeBoot(static_cast<uint8_t>(end), millis());
      power_wake_log::flush();
    }
    reminderWakeMs = msToNextReminder();
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
    plus_battery_history::onSleep();
#endif
  }
  if (end != End::Woken && charging_layout::powerWakes(SETTINGS.shortPowerPressWakes())) end = End::Woken;

#ifndef SIMULATOR
  gpio.stopButtonCapture();
#endif
  libraryScanSleepToken.save(!library::libraryIndexNeedsRefresh());
  {
    RenderLock lock;
    if (!syncStorageBeforeTransition()) LOG_ERR("MAIN", "SD card could not be saved; sleeping anyway");
    Storage.shutdown();
    putTiltSensorToSleepForDeepSleep();
    if (displayUp) display.deepSleep();
  }
  chargeRunMark.clear();
  if (end == End::Woken) {
    LOG_INF("MAIN", "Power while on the charger: restarting");
#ifdef SIMULATOR
    SimulatorLifecycle::rebootAsPowerWake();
#else
    usbSleepWakeToken.arm();
    ESP.restart();
#endif
    return;
  }
  LOG_INF("BOOT", "Back to sleep");
#ifdef SIMULATOR
  std::_Exit(0);
#else
  preparePlusStandby(reminderWakeMs);
  setChargeWake(SETTINGS.layOutWhileCharging && charging_layout::watchAgain(end), reminderWakeMs);
  powerManager.startDeepSleep(gpio);
#endif
}
#endif

#if defined(CROSSINK_WIFI_BUFFER_LIMIT) && !defined(SIMULATOR)
void wifiRamNoteBoot();  // src/WifiBufferLimits.cpp
#endif

void setup() {
#if defined(CROSSINK_EXTMEM_MALLOC_BYTES) && !defined(SIMULATOR)
  // Plain malloc from this size up goes to PSRAM (internal RAM if it is full). Radio, DMA and stacks ask for
  // internal RAM by capability and are not affected. With the Game Boy core in IRAM and Bluetooth up, internal RAM
  // is otherwise too short to lay out a book.
  heap_caps_malloc_extmem_enable(CROSSINK_EXTMEM_MALLOC_BYTES);
#endif
#ifdef SIMULATOR
  SimulatorLifecycle::restoreSilentRebootToken(silentRebootMagic, silentRebootTarget, silentRebootPayload);
#endif
  BoardConfig::holdPowerRails();

  const esp_reset_reason_t rawResetReason = esp_reset_reason();
  if (rawResetReason != ESP_RST_DEEPSLEEP &&
      !(rawResetReason == ESP_RST_SW && silentRebootMagic == SILENT_REBOOT_MAGIC)) {
    ProgressBookIterator::resetLegacyLookups();
  }
  const esp_sleep_wakeup_cause_t rawWakeupCause = esp_sleep_get_wakeup_cause();
  const bool usbSleepWake = usbSleepWakeToken.consume(rawResetReason == ESP_RST_SW);
  // Resets that are no crash (a power-on, a flash over USB) do not count.
  const bool chargeBootCrashed =
      chargeRunMark.consume(rawResetReason == ESP_RST_PANIC || rawResetReason == ESP_RST_INT_WDT ||
                            rawResetReason == ESP_RST_TASK_WDT || rawResetReason == ESP_RST_WDT ||
                            rawResetReason == ESP_RST_CPU_LOCKUP || rawResetReason == ESP_RST_BROWNOUT ||
                            rawResetReason == ESP_RST_PWR_GLITCH || rawResetReason == ESP_RST_SW);
  if (libraryScanSleepToken.consume(rawResetReason == ESP_RST_DEEPSLEEP || usbSleepWake)) library::restoreLibraryIndexAfterSleep();

#ifdef ENABLE_SERIAL_LOG
#ifdef CROSSPOINT_WAIT_FOR_USB_SERIAL
  // Development builds preserve reliable early CDC logs; release builds let
  // enumeration proceed asynchronously so users do not pay this startup cost.
  delay(250);
#endif
  // Web Serial sends file data in 256-byte chunks and waits for a 1-byte ACK.
  // Native USB CDC needs a larger queue because TinyUSB can deliver several
  // chunks before the cooperative transfer loop runs.
#if !defined(SIMULATOR) && FREEINK_DEVICE_X4PRO && !ARDUINO_USB_MODE
  logSerial.setRxBufferSize(4096);
#else
  logSerial.setRxBufferSize(1024);
#endif
#if ARDUINO_USB_MODE
  logSerial.setTxBufferSize(1024);
#endif
  Serial.begin(115200);
#if !defined(SIMULATOR) && FREEINK_DEVICE_X4PRO && !ARDUINO_USB_MODE
  UsbSerialFileTransfer::registerUsbCdcOverflowHandler();
#endif
#if !defined(SIMULATOR) && LOG_SERIAL_HAS_TX_TIMEOUT
  logSerial.setTxTimeoutMs(1);  // This is a load-bearing 1. Do not modify.
#endif
#endif

  // Metalio Plus, USB-C audio builds: a reset during an earbuds session, kept before begin() clears the log ring.
  plus_usb_audio::captureResetEvidence(static_cast<int>(rawResetReason), resetReasonName(rawResetReason));
  HalSystem::begin();
  // checkPanic() clears the watchdog capture marker after a successful SD
  // dump, so retain the boot classification for the later activity route.
  const bool rebootedFromPanic = HalSystem::isRebootFromPanic();
  LOG_INF("BOOT", "Reset diagnostic: reset=%d(%s) sleepWake=%d(%s)", static_cast<int>(rawResetReason),
          resetReasonName(rawResetReason), static_cast<int>(rawWakeupCause), wakeupCauseName(rawWakeupCause));

  // Read-and-clear so a panic later in setup() doesn't loop into silent reboot.
  // Validate the target too — RTC_NOINIT memory is uninitialized on cold boot.
  const bool isSilentReboot = (silentRebootMagic == SILENT_REBOOT_MAGIC);
  const bool hasRestartFrontlight = (silentRebootTarget & SILENT_REBOOT_FRONTLIGHT_VALID) != 0;
  const bool restartFrontlightOn = (silentRebootTarget & SILENT_REBOOT_FRONTLIGHT_ON) != 0;
  silentRebootTarget &= ~(SILENT_REBOOT_FRONTLIGHT_VALID | SILENT_REBOOT_FRONTLIGHT_ON);
  const bool isValidSilentTarget =
      silentRebootTarget <= SILENT_REBOOT_TARGET_READER || isNetworkBootTargetValue(silentRebootTarget);
  const uint32_t snapshotTarget = (isSilentReboot && isValidSilentTarget) ? silentRebootTarget : 0;
  const uint32_t snapshotPayload = (isSilentReboot && isValidSilentTarget) ? silentRebootPayload : 0;
  const bool cleanImageBaseOnEntry =
      snapshotTarget == SILENT_REBOOT_TARGET_READER && (snapshotPayload & SILENT_REBOOT_READER_CLEAN_IMAGE_BASE) != 0;
  const bool isNetworkResume = snapshotTarget >= static_cast<uint32_t>(NetworkBootTarget::OTA);
  // Network screens need the reader-sized render stack on S3, including OTA
  // and KOReader Auth after their Wi-Fi child completes. C3 retains the smaller
  // network stack to preserve internal RAM.
  const bool useReaderRenderStack = !isNetworkResume || FREEINK_MCU_S3 || FREEINK_MCU_S31;
  silentRebootMagic = 0;
  silentRebootTarget = 0;
  silentRebootPayload = 0;
  if (!isSilentReboot || snapshotTarget != SILENT_REBOOT_TARGET_READER) {
    clearSilentRestartReaderPageBuild();
  }

  gpio.begin();
#if FREEINK_DEVICE_PICCO
  // Latch the boot position without changing the saved firmware state.
  piccoSlideSwitch.update(gpio.isToggleSwitchOn());
#endif
  // Sticky shares Confirm and Power on one GPIO. Emit Power first so the
  // configured shortcut wins; MappedInputManager mirrors it back to Confirm
  // only on screens that explicitly allow the fallback.
  gpio.setSharedConfirmPowerShortPressEmitsPower(true);
  powerManager.begin();
#if FREEINK_DEVICE_PICCO
  powerManager.restoreBatteryAfterSleep(usbSleepWake);
#endif

  const auto wakeupReason = usbSleepWake ? HalGPIO::WakeupReason::PowerButton : gpio.getWakeupReason();
#ifndef SIMULATOR
  const bool shortPressWakes = readWakeFlagFromNvs(WAKE_SHORT_PRESS_KEY);
  const bool chargeLayoutOn = readWakeFlagFromNvs(WAKE_CHARGE_LAYOUT_KEY);
  bool x3ChargeBoot = false;
  [[maybe_unused]] const bool powerDownAtBoot = gpio.isPowerButtonPhysicallyPressed();
  // A press that wakes a Desk deep-sleep tick (X4 Pro) is Desk's to judge (short: Desk, long:
  // off); failing this check would sleep without the tick's timer.
#if CROSSINK_DESK
  const bool deskTickWake = deskpower::batteryRunArmed();
#else
  const bool deskTickWake = false;
#endif
#if CROSSINK_POWER_WAKE_LOG
  power_wake_log::noteBoot(static_cast<int>(rawResetReason), static_cast<int>(rawWakeupCause), deskTickWake,
                           shortPressWakes,
                           BoardConfig::ACTIVE.input.power >= 0 &&
                               digitalRead(BoardConfig::ACTIVE.input.power) ==
                                   (BoardConfig::ACTIVE.input.powerActiveHigh ? HIGH : LOW));
#endif
  if (wakeupReason == HalGPIO::WakeupReason::PowerButton && !usbSleepWake && !deskTickWake &&
      !(FREEINK_DEVICE_PICCO && gpio.isUsbConnected()) &&
      !gpio.verifyPowerButtonWakeup(shortPressWakes, CrossPointSettings::POWER_BUTTON_LONG_PRESS_MS)) {
    bool pressed = false;
#if FREEINK_DEVICE_X3 && !FREEINK_DEVICE_PICCO
    // Nobody pressed Power: perhaps a cable started the X3, which the gauge shows later only.
    if (chargeLayoutOn && gpio.deviceIsX3() && rawResetReason == ESP_RST_POWERON && !powerDownAtBoot) {
      const CableBoot cable = waitForChargeCurrent();
      x3ChargeBoot = cable == CableBoot::Charging;
      pressed = cable == CableBoot::Power;
    }
#endif
    if (!x3ChargeBoot && !pressed) {
      LOG_DBG("MAIN", "Power-button wake not held through verification, sleeping");
      power_wake_log::noteSleepAgain(millis());
      // Never the Plus, which could not arm a reminder here (the card is not up): its Power key is no pin, so the check
      // above always says yes, and its standby sorts out its own wakes with the reminder still armed (HalPowerManager).
      setChargeWake(chargeLayoutOn);
      powerManager.startDeepSleep(gpio);
    }
  }
#endif

#ifndef SIMULATOR
  // X4 Pro and X4 Classic both map Up to the GPIO0 boot strap. Use Down for
  // recovery so holding the recovery chord cannot strand either S3 board in a
  // boot-mode loop.
  const auto recoveryButton = (BoardConfig::isX4Pro() || CROSSINK_APP_DEVICE_X4CLASSIC)
                                  ? MappedInputManager::Button::Down
                                  : MappedInputManager::Button::Up;
  const bool recoveryFirmwareMode = wakeupReason == HalGPIO::WakeupReason::PowerButton && !BoardConfig::isPaperMono() &&
                                    !FREEINK_DEVICE_PICCO && mappedInputManager.isPressed(recoveryButton);
#else
  const bool recoveryFirmwareMode = false;
#endif

  halTiltSensor.begin();
  halClock.begin();
#ifndef SIMULATOR
  // Convert the RTC's UTC calendar without depending on the display timezone.
  uint16_t rtcYear;
  uint8_t rtcMonth, rtcDay, rtcHour, rtcMinute, rtcSecond;
  if (halClock.getReadingDateTime(rtcYear, rtcMonth, rtcDay, rtcHour, rtcMinute, rtcSecond)) {
    int year = rtcYear - (rtcMonth <= 2);
    const int era = year / 400;
    const unsigned yoe = year - era * 400;
    const unsigned doy = (153 * (rtcMonth + (rtcMonth > 2 ? -3 : 9)) + 2) / 5 + rtcDay - 1;
    const int64_t days = era * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
    trustedtime::adopt(days * 86400 + rtcHour * 3600 + rtcMinute * 60 + rtcSecond);
  }
#endif
  trustedtime::init();

#if FREEINK_DEVICE_X4 || FREEINK_DEVICE_X3
  LOG_INF("MAIN", "Hardware detect: %s", gpio.deviceIsX3() ? "X3" : "X4");
  LOG_INF("BOOT", "Post-GPIO diagnostic: device=%s usb=%d silentReboot=%d silentTarget=%lu",
          gpio.deviceIsX3() ? "X3" : "X4", gpio.isUsbConnected() ? 1 : 0, isSilentReboot ? 1 : 0,
          static_cast<unsigned long>(snapshotTarget));
#else
#ifdef SIMULATOR
  LOG_INF("MAIN", "Device: Simulator");
#else
  LOG_INF("MAIN", "Device: %s", BoardConfig::ACTIVE.name);
#endif
#endif

#if !FREEINK_DEVICE_PICCO
  {
    using charging_layout::BootStep;
    charging_layout::BootFacts facts;
#ifdef SIMULATOR
    // The smoke test's --charging-layout: "cable", or "crashed" for the boot after a try that crashed.
    if (const char* chargeBoot = std::getenv("CROSSINK_SIMULATOR_CHARGE_BOOT")) {
      facts.enabled = facts.cablePowerOn = true;
      facts.crashed = strcmp(chargeBoot, "crashed") == 0;
      unsetenv("CROSSINK_SIMULATOR_CHARGE_BOOT");
    }
#else
    facts.enabled = chargeLayoutOn;
    facts.deskRun = deskTickWake;
    facts.crashed = chargeBootCrashed;
#if FREEINK_DEVICE_METALIO_PLUS
    facts.chargerWake = HalPowerManager::plusChargeWake();
#else
    facts.chargerWake = rawResetReason == ESP_RST_DEEPSLEEP && rawWakeupCause == ESP_SLEEP_WAKEUP_EXT0;
#endif
    // The Plus's deep standby finds a charger at any wake, one that reads as Power's pin included.
    facts.powerWake = wakeupReason == HalGPIO::WakeupReason::PowerButton && !x3ChargeBoot && !facts.chargerWake;
    facts.cablePowerOn = wakeupReason == HalGPIO::WakeupReason::AfterUSBPower || x3ChargeBoot;
#endif
    const BootStep step = charging_layout::bootStep(facts);
    if (step == BootStep::Sleep) {
      powerManager.startDeepSleep(gpio);
      return;
    }
    if (step != BootStep::Normal) {
      runChargeBoot(step == BootStep::SleepAfterCrash,
                    rawResetReason == ESP_RST_BROWNOUT || rawResetReason == ESP_RST_PWR_GLITCH);
      return;
    }
  }
#endif
  LOG_INF("BOOT", "Wake route: %s", wakeupRouteName(wakeupReason));
  wakePowerReleasePending = wakeupReason == HalGPIO::WakeupReason::PowerButton;
#if FREEINK_DEVICE_PICCO && !defined(SIMULATOR)
  // A Picco cold boot can report Other even when Power is physically held.
  if (wakeupReason == HalGPIO::WakeupReason::Other && gpio.isPowerButtonPhysicallyPressed()) {
    wakePowerReleasePending = true;
  }
#endif
  if (wakePowerReleasePending) {
    mappedInputManager.suppressNextPowerRelease();
    mappedInputManager.suppressNextPowerConfirmRelease();
  }
  switch (wakeupReason) {
    case HalGPIO::WakeupReason::PowerButton:
      break;
    case HalGPIO::WakeupReason::AfterUSBPower:
#if FREEINK_DEVICE_EEGO_A4
      // Native-USB resets after flashing can report POWERON. Keep A4 awake
      // so a flash or USB Drive exit cannot immediately send it back to sleep.
      LOG_INF("BOOT", "AfterUSBPower route: continuing EEGO A4 boot");
      break;
#endif
      LOG_INF("BOOT", "AfterUSBPower route: returning to sleep");
#if FREEINK_DEVICE_PICCO
      // Keep the retained screen and use the normal USB sleep/wake path.
      Frontlight.begin(0, 0, false);
      putTiltSensorToSleepForDeepSleep();
#if CROSSINK_BATTERY_DIAG_LOG
      // A cable-only boot reaches this sleep path before the normal SD mount.
      if (!Storage.begin()) LOG_ERR("BATLOG", "SD unavailable during USB sleep");
#endif
      {
        const bool buttonPressed = holdPiccoUsbSleep();
#if CROSSINK_BATTERY_DIAG_LOG
        if (Storage.ready() && !Storage.shutdown()) {
          LOG_ERR("BATLOG", "USB sleep SD shutdown failed; continuing normal boot");
          break;
        }
#endif
        if (buttonPressed) {
          usbSleepWakeToken.arm();
          ESP.restart();
          return;
        }
      }
#endif
      powerManager.startDeepSleep(gpio);
      return;
    case HalGPIO::WakeupReason::AfterFlash:
      // After flashing, just proceed to boot
      LOG_INF("BOOT", "AfterFlash route: continuing boot");
      break;
    case HalGPIO::WakeupReason::Other:
    default:
      LOG_INF("BOOT", "Other wake route: continuing boot");
      break;
  }

#if CROSSINK_DESK
  // A watchdog reset in Desk's battery loop can come while the SD and panel lines are held for
  // light sleep, and the hold outlives the reset: without this the card and panel stay dead.
  deskpower::releasePinHolds();
#endif

  // SD Card Initialization
  // We need 6 open files concurrently when parsing a new chapter
#ifdef SIMULATOR
  const char* failBegin = std::getenv("CROSSINK_FAIL_STORAGE_BEGIN");
  const bool storageStarted = (!failBegin || strcmp(failBegin, "1") != 0) && Storage.begin();
#else
  const bool storageStarted = Storage.begin();
#endif
  if (storageStarted) power_wake_log::flush();
  if (!storageStarted) {
    auto description = StrId::STR_SD_START_FAILED;
#ifndef SIMULATOR
    switch (Storage.startupError()) {
      case HalStorage::StartupError::CardNotDetected:
      case HalStorage::StartupError::CardCommunicationFailure:
        description = StrId::STR_SD_NO_RESPONSE;
        break;
      case HalStorage::StartupError::VolumeMountFailed:
        description = StrId::STR_SD_MOUNT_FAILED;
        break;
      default:
        break;
    }
#endif
    LOG_ERR("MAIN", "SD card initialization failed: %s", I18n::getInstance().get(description));
    setupDisplayAndFonts(isSilentReboot, false, useReaderRenderStack);
    activityManager.goToFullScreenMessage(StrId::STR_SD_START_ERROR, description, StrId::STR_SD_INSERT_TO_RESTART);
    sdStartFailed = true;
    return;
  }
  if (!FilePublication::recoverAtBoot()) LOG_ERR("MAIN", "Interrupted SD transfer needs recovery");
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  notePlusBoot(rawResetReason);
#endif
  logBootHeap("storage ready");
  display.startBegin();

  HalSystem::checkPanic();

  if (!PluginBundle::recoverPending()) LOG_ERR("PLUG", "Plugin install recovery pending");
  // I2C light capabilities must be known before settings validate saved gestures.
  // Apply brightness and wake policy only after the saved settings are loaded.
  Frontlight.initializeHardware();
  SETTINGS.loadFromFile();
#if CROSSINK_DESK
  // No Desk without an RTC (the X4): "Sleep opens Desk" would keep the power button's actions hidden.
  if (!halClock.isAvailable()) SETTINGS.deskOnSleep = 0;
#endif
#if FREEINK_DEVICE_EEGO_A4
  // Up + Down resets EEGO, so every boot must restore touch as the recovery path.
  SETTINGS.disableReaderTouchscreen = 0;
#endif
  pluginevents::refreshSubscriptions();
  Storage.installDateTimeCallback(&SETTINGS.clockUtcOffsetQ);
  APP_STATE.loadFromFile();
  comic_convert::begin();  // CBZ conversions queued before the last sleep go on (PLAN 147)
  // Settings > Rescan books at startup is off (the default): a restart keeps the Library's index when it is current
  // (this firmware's format, built with the metadata setting in use). Changes the reader makes or receives invalidate
  // it anyway; books copied with the card in a computer need Library > More > Rescan books.
  // Every boot leaves one line in the scan log saying why the index was kept or not (PLAN 153).
  if (SETTINGS.libraryRescanAtStartup) {
    library::invalidateLibraryIndex("rescan_at_startup");
    library_scan::scanLog("boot: rescan at startup is on");
  } else if (library::libraryIndexNeedsRefresh()) {
    library::LibraryIndexFile index;
    const uint8_t wantMetadata = static_cast<uint8_t>(SETTINGS.libraryUseMetadata != 0);
    if (!index.open(library::libraryIndexPath())) {
      library::invalidateLibraryIndex("boot_no_index");
      library_scan::scanLog("boot: index not usable (%s)", Storage.exists(library::libraryIndexPath())
                                                                   ? library::clixValidityName(index.validity())
                                                                   : "no file");
    } else if (index.header().metadataEnabled != wantMetadata) {
      library::invalidateLibraryIndex("boot_metadata_pass");
      library_scan::scanLog("boot: index has %u books built with metadata=%u, setting wants %u: scanning again",
                            static_cast<unsigned>(index.bookCount()),
                            static_cast<unsigned>(index.header().metadataEnabled), static_cast<unsigned>(wantMetadata));
    } else if (library_scan::metadataReadPending()) {
      library::invalidateLibraryIndex("boot_metadata_pending");
      library_scan::scanLog("boot: index has %u books, some titles still to read: scanning again",
                            static_cast<unsigned>(index.bookCount()));
    } else {
      library::restoreLibraryIndexAfterSleep();
      library_scan::scanLog("boot: keeping the index (%u books)", static_cast<unsigned>(index.bookCount()));
    }
  } else {
    library_scan::scanLog("boot: index already current");
  }
  // A scan stopped part way (sleep, a book opened on the X3 / X4) goes on, even over an index of its first books.
  if (library::stoppedScanPending()) {
    library::invalidateLibraryIndex("boot_stopped_scan");
    library_scan::scanLog("boot: a stopped scan goes on");
  }
#ifdef SIMULATOR
  prepareSimulatorSmokeState();
#endif
  mirrorWakeSettingsToNvs();
  // Needs SETTINGS for the clock's UTC offset, so it cannot run any earlier.
  BatteryDiagnosticLog::record(BatteryDiagnosticLog::Event::Wake, BoardConfig::ACTIVE.name,
                               wakeupRouteName(wakeupReason));
  const bool isSleepWake = wakeupReason == HalGPIO::WakeupReason::PowerButton;
  const bool languageBundleInstalled = language_bundle::installPending();
  I18N.begin(SETTINGS.languageCode, SETTINGS.languageCacheGeneration);
  if (languageBundleInstalled) language_bundle::applyPreferredLanguage();
  HyphenationPackStore::begin();
  // Normal boot store deferral adapted from Sichroteph/YACP commit
  // 20af8aee8d3e1d560456753b08d1f52e5488621f (MIT). Accessors load these
  // stores when Home, reader bookkeeping, or sync actually need them.
  if (!isNetworkResume) {
    Dictionary::isValidDictionary();
  } else if (snapshotTarget == static_cast<uint32_t>(NetworkBootTarget::KOREADER_SYNC) ||
             snapshotTarget == static_cast<uint32_t>(NetworkBootTarget::KOREADER_AUTH) ||
             snapshotTarget == static_cast<uint32_t>(NetworkBootTarget::FILE_TRANSFER)) {
    KOREADER_STORE.loadFromFile();
  }
  UITheme::getInstance().reload();
  ButtonNavigator::setMappedInputManager(mappedInputManager);
  logBootHeap("boot state ready");
  // Silent restarts are invisible recovery steps, so they always retain the
  // current light state rather than applying wake or schedule policy.
  const bool wasLightOnBeforeSleep =
      isSilentReboot && isValidSilentTarget && hasRestartFrontlight ? restartFrontlightOn : SETTINGS.frontlightOn != 0;
  const bool preserveLightAcrossRestart = FrontlightSchedule::shouldPreserveLightAcrossRestart(isSilentReboot);
  bool restoreLightOn = FrontlightSchedule::shouldRestoreLightOnStart(
      preserveLightAcrossRestart, SETTINGS.frontlightRestoreOnWake != 0, wasLightOnBeforeSleep);
  if (FrontlightSchedule::shouldApplyOnWakeSchedule(preserveLightAcrossRestart, SETTINGS.frontlightRestoreOnWake != 0,
                                                    wasLightOnBeforeSleep) &&
      FrontlightSchedule::hasCompleteWindow(SETTINGS.frontlightScheduleEnabled != 0, SETTINGS.frontlightScheduleStart,
                                            SETTINGS.frontlightScheduleEnd)) {
    uint8_t utcHour = 0;
    uint8_t utcMinute = 0;
    if (halClock.getTime(utcHour, utcMinute)) {
      const uint16_t localTimeOfDay = FrontlightSchedule::localTimeOfDay(utcHour, utcMinute, SETTINGS.clockUtcOffsetQ);
      restoreLightOn = FrontlightSchedule::containsTimeOfDay(SETTINGS.frontlightScheduleStart,
                                                             SETTINGS.frontlightScheduleEnd, localTimeOfDay);
    } else {
      restoreLightOn = false;
    }
  }
#if CROSSINK_DESK
  // Desk's battery run keeps the light off (DeskActivity::runBatteryLoop); a boot inside it (an
  // X4 Pro deep-sleep tick, a watchdog reset) must not light it until the tick sleeps again,
  // which blinked the light once a minute (owner's report 2026-11-25).
  if (deskpower::batteryRunArmed()) restoreLightOn = false;
#endif
  LOG_DBG("LIGHT", "Frontlight boot state: %s (silent=%d)", restoreLightOn ? "on" : "off", isSilentReboot ? 1 : 0);
  Frontlight.begin(SETTINGS.frontlightBrightness, SETTINGS.frontlightWarmth, restoreLightOn);

  if (recoveryFirmwareMode) {
    LOG_INF("MAIN", "Recovery firmware mode (%s + POWER held at boot)",
            (BoardConfig::isX4Pro() || CROSSINK_APP_DEVICE_X4CLASSIC) ? "DOWN" : "UP");
  }

  LOG_DBG("MAIN", "Starting CrossInk version %s", AppVersion::version());
  logMemoryStats("Boot");

  // Resolve the single boot-presentation decision. Skipping the splash also
  // skips the panel-clearing pass and the X3 initial-full-sync arming (see
  // HalDisplay::begin), so the first paint is FAST_REFRESH (~500ms) over the
  // retained frame and input dispatches against a visible UI.
  if (APP_STATE.quickLockResumePending) {
    // A timeout wake starts an unlocked session. Keep this separate from the
    // persisted short Power-button wake policy used before settings load.
    APP_STATE.quickLockResumePending = false;
    APP_STATE.quickLockRestoreFrontlight = false;
    APP_STATE.saveToFile();
  }
  // A boot-screen folder or an explicitly selected BMP opts a reader into
  // seeing its boot image after a power-button wake as well as a cold boot.
  // Without either, retain the fast splashless resume path.
  bool hasBootScreenDirectory = false;
  bool hasPinnedBootScreen = false;
  if (SETTINGS.customBootscreenEnabled && isSleepWake && !APP_STATE.showBootScreen) {
    std::string bootScreenDirectory;
    hasBootScreenDirectory = ImageFolderIndex::resolveBootScreenDirectory(bootScreenDirectory);
    hasPinnedBootScreen = !APP_STATE.favoriteBootImagePath.empty() &&
                          FsHelpers::hasBmpExtension(APP_STATE.favoriteBootImagePath) &&
                          Storage.exists(APP_STATE.favoriteBootImagePath.c_str());
  }
  const bool skipSplashOnWake =
      isSleepWake && !APP_STATE.showBootScreen && !hasBootScreenDirectory && !hasPinnedBootScreen;
  const BootResume resume = isNetworkResume    ? BootResume::Network
                            : isSilentReboot   ? BootResume::Silent
                            : skipSplashOnWake ? BootResume::SplashlessWake
                                               : BootResume::Splash;
  bool isUc8279X3 = false;
#ifndef SIMULATOR
  isUc8279X3 = gpio.deviceIsX3() && BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX3Uc8279;
#endif
  const bool hasValidSleepFrame = resume == BootResume::SplashlessWake && isUc8279X3 && preflightSleepFrameBuffer();
  const bool shouldRestoreSleepFrame =
      resume == BootResume::SplashlessWake && (isUc8279X3 ? hasValidSleepFrame : Storage.exists(SLEEP_FRAME_FILE));
  bool allowFastInitialReaderRefresh = false;
  bool x4WakeCanFastPaint = false;
  bool x3WakeNeedsRefresh = false;
  // A retained page is useful opening feedback even when a fast refresh is unavailable.
  bool quickResumeFrameVisible = false;

  // A boot inside a Desk battery run or a Desk probe run keeps the panel's picture and redraws
  // over it.
  bool deskProbeTick = false;
#if CROSSINK_DESK_PROBE
  deskProbeTick = deskprobe::bootContinuesRun(static_cast<int>(rawWakeupCause));
#endif
#if CROSSINK_DESK
  if (deskpower::batteryRunArmed() && deskpower::batteryResets() >= 50) {
    deskpower::setBatteryRunArmed(false);  // resetting over and over: give up, boot normally
  }
  deskProbeTick = deskProbeTick || deskpower::batteryRunArmed();
#endif
  setupDisplayAndFonts(
      deskProbeTick || SleepWakePolicy::shouldInitializeSeamlessly(resume, isUc8279X3, hasValidSleepFrame),
      resume != BootResume::Network, useReaderRenderStack);
  logBootHeap("display and font resolver ready");
#if CROSSINK_DESK_PROBE
  // Runs the tick and deep-sleeps again (no return) on the run's timer wakes; ends the run on
  // any other wake.
  deskprobe::handleBoot(static_cast<int>(rawWakeupCause), renderer);
#endif
#if CROSSINK_DESK
  // Back from a reset inside Desk's battery loop (the RTC watchdog): go on with it.
  if (deskpower::batteryRunArmed()) {
    // On the heap (in PSRAM where there is some), not 1.2 KB of .bss for a path most boots never take.
    static DeskActivity* const deskBattery = new DeskActivity(renderer, mappedInputManager);
    deskBattery->resumeBatteryFromBoot();
  }
#endif

  switch (resume) {
    case BootResume::Silent:
      // Splash skipped: the routing block below picks the target activity; the
      // panel keeps showing the pre-reboot popup until that first paint lands.
      break;
    case BootResume::Network:
      LOG_INF("BOOT", "Minimal network boot ready: target=%lu free=%u maxAlloc=%u",
              static_cast<unsigned long>(snapshotTarget), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      break;
    case BootResume::SplashlessWake:
      // Like upstream, clean the first Home paint unless a saved frame restores
      // the controller baseline or the recovery below already clears the panel.
      x3WakeNeedsRefresh = gpio.deviceIsX3();
      // One-shot flag: re-arm the splash for the next ordinary boot. Save
      // before any painting so a hang in the blocking paint path can't strand
      // us in a splashless-with-no-frame loop on the next boot.
      APP_STATE.showBootScreen = true;
      APP_STATE.saveToFile();
      if (shouldRestoreSleepFrame && loadSleepFrameBuffer()) {
        quickResumeFrameVisible = true;
        if (gpio.deviceIsX3()) {
          // begin() clears the X3 controller RAM. Restore the saved frame as
          // the baseline for the first reader paint without refreshing the panel.
          renderer.cleanupGrayscaleWithFrameBuffer();
          allowFastInitialReaderRefresh = true;
          x3WakeNeedsRefresh = false;
        }
#ifndef SIMULATOR
        else if (display.restoreVisibleFrame()) {
          // Quick Resume left this exact frame on the glass. Rebuild the panel's
          // old-image plane so the first Home/reader paint only drives changed
          // pixels, including removal of the sleep moon.
          allowFastInitialReaderRefresh = true;
          x4WakeCanFastPaint = true;
        }
#endif
      } else if (isUc8279X3 && hasValidSleepFrame) {
        // The frame passed the size preflight but could not be read after display
        // setup. Do one clean, device-specific recovery rather than painting
        // differentially against an invalid controller baseline.
        LOG_ERR("BOOT", "Quick Resume frame load failed; rebuilding UC8279 X3 display baseline");
        Storage.remove(SLEEP_FRAME_FILE);
        renderer.clearScreen();
        renderer.displayBuffer(HalDisplay::HALF_REFRESH);
        x3WakeNeedsRefresh = false;
      } else if (shouldClearX4WakeGhosting() && SETTINGS.fadingFix != 0) {
        LOG_INF("BOOT", "X4 wake: clearing retained sleep image with half refresh");
        renderer.clearScreen();
        renderer.displayBuffer(HalDisplay::HALF_REFRESH);
        // The explicit HALF refresh above has already established a clean panel
        // baseline, so the reader's first page can use its fast initial cycle
        // instead of repeating the cleanup waveform.
        allowFastInitialReaderRefresh = true;
        x4WakeCanFastPaint = true;
      }
      break;
    case BootResume::Splash:
      activityManager.goToBoot();
      break;
  }

  // Here, after the frame on the glass was restored in the polarity it was drawn in.
  if (resume != BootResume::Network && dark_schedule::apply()) SETTINGS.saveToFile();

  if (recoveryFirmwareMode) {
    // Skip normal home/reader routing: jump straight into the SD firmware picker.
    activityManager.replaceActivity(
        std::make_unique<SdFirmwareUpdateActivity>(renderer, mappedInputManager, /*recoveryMode=*/true));
  } else if (rebootedFromPanic) {
    // If we rebooted from a panic, go to crash report screen to show the panic info
    activityManager.goToCrashReport();
  } else if (resume == BootResume::Network) {
    bool launched = false;
    switch (static_cast<NetworkBootTarget>(snapshotTarget)) {
      case NetworkBootTarget::OTA: {
        auto otaActivity = makeUniqueNoThrow<OtaUpdateActivity>(renderer, mappedInputManager);
        if (otaActivity) {
          activityManager.replaceActivity(std::move(otaActivity));
          launched = true;
        } else {
          LOG_ERR("MAIN", "OOM: OTA activity after minimal boot (free=%u maxAlloc=%u)", ESP.getFreeHeap(),
                  ESP.getMaxAllocHeap());
        }
        break;
      }
      case NetworkBootTarget::OPDS:
        launched = activityManager.goToOpdsServer(snapshotPayload, true);
        break;
      case NetworkBootTarget::PLUGINS:
        launched = activityManager.goToPlugins(true);
        break;
      case NetworkBootTarget::KOREADER_SYNC:
        launched = startGlobalSyncProgress(true, decodeKOReaderSyncOrientation(snapshotPayload));
        break;
      case NetworkBootTarget::KOREADER_AUTH: {
        const auto mode =
            snapshotPayload == 1 ? KOReaderAuthActivity::Mode::SIGN_UP : KOReaderAuthActivity::Mode::AUTHENTICATE;
        auto authActivity = makeUniqueNoThrow<KOReaderAuthActivity>(renderer, mappedInputManager, mode);
        if (authActivity) {
          activityManager.replaceActivity(std::move(authActivity));
          launched = true;
        } else {
          LOG_ERR("MAIN", "OOM: KOReader auth activity after minimal boot (free=%u maxAlloc=%u)", ESP.getFreeHeap(),
                  ESP.getMaxAllocHeap());
        }
        break;
      }
      case NetworkBootTarget::FILE_TRANSFER:
        launched = activityManager.resumeFileTransferFromNetworkBoot(snapshotPayload);
        break;
      case NetworkBootTarget::DOWNLOAD_ASSETS: {
        // This fork has no download server (ASSET_DOWNLOAD_BASE_URL): every download is the release's one bundle.
        auto assets = makeUniqueNoThrow<LanguageBundleDownloadActivity>(renderer, mappedInputManager);
        if (assets) {
          activityManager.replaceActivity(std::move(assets));
          launched = true;
        } else {
          LOG_ERR("MAIN", "OOM: asset downloads after minimal boot");
        }
        break;
      }
      case NetworkBootTarget::DOWNLOAD_CONTENT: {
        auto content = makeUniqueNoThrow<ContentDownloadActivity>(
            renderer, mappedInputManager, snapshotPayload == 1 ? content::Kind::Voice : content::Kind::Dictionary);
        if (content) {
          activityManager.replaceActivity(std::move(content));
          launched = true;
        } else {
          LOG_ERR("MAIN", "OOM: content downloads after minimal boot");
        }
        break;
      }
      case NetworkBootTarget::MANAGE_FONTS: {
        auto fontsActivity = makeUniqueNoThrow<FontDownloadActivity>(renderer, mappedInputManager);
        if (fontsActivity) {
          activityManager.replaceActivity(std::move(fontsActivity));
          launched = true;
        } else {
          LOG_ERR("MAIN", "OOM: Manage Fonts activity after minimal boot (free=%u maxAlloc=%u)", ESP.getFreeHeap(),
                  ESP.getMaxAllocHeap());
        }
        break;
      }
    }
    if (!launched) {
      LOG_ERR("MAIN", "Minimal network boot target failed; returning home");
      silentRestart();
    }
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_HOME &&
             APP_STATE.pendingOverlayResume.returnsToBookList()) {
    if (APP_STATE.pendingOverlayResume.origin == PendingOverlayOrigin::Library) {
      activityManager.returnToLibrary();
    } else {
      activityManager.goToFileBrowser(APP_STATE.pendingOverlayResume.fileBrowserPath);
    }
  } else if (resume == BootResume::Silent && snapshotTarget == SILENT_REBOOT_TARGET_READER &&
             !APP_STATE.openEpubPath.empty()) {
    activityManager.goToReader(APP_STATE.openEpubPath, false, false, cleanImageBaseOnEntry);
  } else if (resume == BootResume::Silent) {
    // target == home (or reader with no open book): land on home — don't fall
    // through to the sleep-wake "resume reader" logic, which fires on stale
    // openEpubPath + lastSleepFromReader from a prior session.
    // X4's HALF refresh is the same single-pass clean transition already used
    // by network screens. Keep X3's existing full refresh behavior unchanged.
    const auto homeRefreshMode = gpio.deviceIsX3() ? HalDisplay::FULL_REFRESH : HalDisplay::HALF_REFRESH;
    activityManager.goHome(HomeMenuItem::NONE, homeRefreshMode);
#if CROSSINK_GAMEBOY
  } else if (APP_STATE.lastSleepFromGameBoy && !APP_STATE.gameBoyResumePath.empty() &&
             !mappedInputManager.isPressed(MappedInputManager::Button::Back) &&
             Storage.exists(APP_STATE.gameBoyResumePath.c_str())) {
    // Went to sleep in a Game Boy game: reopen it where it was. Cleared first,
    // so a game that fails to start cannot trap the reader in a boot loop.
    const auto path = APP_STATE.gameBoyResumePath;
    APP_STATE.lastSleepFromGameBoy = false;
    APP_STATE.gameBoyResumePath.clear();
    APP_STATE.saveToFile();
    activityManager.goToGameBoy(path, true);
#endif
  } else if (APP_STATE.openEpubPath.empty() || !APP_STATE.lastSleepFromReader ||
             mappedInputManager.isPressed(MappedInputManager::Button::Back) || APP_STATE.readerActivityLoadCount > 0) {
    // Boot to home screen if no book is open, last sleep was not from reader, back button is held, or reader activity
    // crashed (indicated by readerActivityLoadCount > 0)
    // Use the first Home paint to clean any retained sleep image without a restored baseline.
    const auto homeRefreshMode = x3WakeNeedsRefresh || (resume == BootResume::SplashlessWake &&
                                                        shouldClearX4WakeGhosting() && !x4WakeCanFastPaint)
                                     ? HalDisplay::HALF_REFRESH
                                     : HalDisplay::FAST_REFRESH;
    activityManager.goHome(HomeMenuItem::NONE, homeRefreshMode);
  } else {
    // Clear app state to avoid getting into a boot loop if the epub doesn't load
    const auto path = APP_STATE.openEpubPath;
    APP_STATE.openEpubPath = "";
    APP_STATE.readerActivityLoadCount++;
    APP_STATE.saveToFile();
    activityManager.goToReader(path, false, allowFastInitialReaderRefresh, false, quickResumeFrameVisible);
  }
  // Not resumed into the game (or already cleared there): the flag must not
  // make a later, ordinary exit from a game save a wake state.
  if (APP_STATE.lastSleepFromGameBoy) {
    APP_STATE.lastSleepFromGameBoy = false;
    APP_STATE.saveToFile();
  }

  if (resume == BootResume::Silent || resume == BootResume::Network) {
    // Block until the first paint physically completes. refreshDisplay()
    // waits on the panel BUSY pin so when this returns the user can see the
    // new activity. Without the wait, an edge captured by gpio.update()
    // during boot dispatches against an invisible Home and the default
    // selectorIndex=0 opens the most-recent book.
    activityManager.requestUpdateAndWait();
    // Absorb any button held at this point into currentState as a non-edge:
    // two gpio.update() calls separated by > InputManager's 5ms debounce
    // transition the held bit through lastDebounceTime into currentState
    // without setting pressedEvents, so the first loop()'s own gpio.update()
    // sees state == currentState and emits nothing.
    gpio.update();
    delay(10);
    gpio.update();
  }

#if CROSSINK_DESK
  // Desk's battery loop restarts the reader to leave (power button, USB plugged): open Desk
  // again rather than Home.
  if (deskpower::consumeOpenDeskRequest()) {
    activityManager.replaceActivity(std::make_unique<DeskActivity>(renderer, mappedInputManager));
  }
  // Or, after a long press, to power off: the first loop() sleeps.
  deskSleepAfterBoot = deskpower::consumeSleepRequest();
#endif

  // Network boots (file transfer, OTA, sync) keep the radio for WiFi alone.
  // Holding Back at power-on leaves Bluetooth off for this boot (an escape on
  // X3/X4, where its RAM can run short).
  if (!isNetworkResume) bt::begin(!mappedInputManager.isPressed(MappedInputManager::Button::Back));
  // Metalio Plus: read this unit's VCOM record from the BLE chip (background, a few seconds on UART1).
  plus_vcom::startRead();
  // Metalio Plus, USB-C audio builds: a charger boost the last session left on through a reset goes off.
  plus_usb_audio::begin();
#if CROSSINK_TTS
  readaloud::ReadAloudService::logBoot();
#endif

#ifndef SIMULATOR
  gpio.startButtonCapture();
#endif
#if defined(CROSSINK_WIFI_BUFFER_LIMIT) && !defined(SIMULATOR)
  wifiRamNoteBoot();
#endif
  allowSleepAt = millis() + 2000;
}

#if FREEINK_DEVICE_PICCO
static bool handleSlideSwitch() {
  if (!gpio.hasToggleSwitch() || !piccoSlideSwitch.update(gpio.isToggleSwitchOn())) return false;
  switch (static_cast<CrossPointSettings::SlideSwitchAction>(SETTINGS.slideSwitchAction)) {
    case CrossPointSettings::SlideSwitchAction::Light:
      if (!Frontlight.present()) return false;
      Frontlight.setOn(!Frontlight.isOn());
      SETTINGS.frontlightOn = Frontlight.isOn();
      break;
    case CrossPointSettings::SlideSwitchAction::NightMode:
      SETTINGS.screenInverted = SETTINGS.screenInverted ? 0 : 1;
      break;
    case CrossPointSettings::SlideSwitchAction::TouchControls:
      SETTINGS.disableReaderTouchscreen = SETTINGS.disableReaderTouchscreen ? 0 : 1;
      break;
    case CrossPointSettings::SlideSwitchAction::TiltPageTurn:
      if (!halTiltSensor.isAvailable()) return false;
      SETTINGS.tiltPageTurn = SETTINGS.tiltPageTurn == CrossPointSettings::TILT_OFF ? CrossPointSettings::TILT_ON
                                                                                    : CrossPointSettings::TILT_OFF;
      halTiltSensor.clearPendingEvents();
      break;
    default:
      LOG_ERR("SWITCH", "Unknown slide switch action");
      return false;
  }
  activityManager.persistGlobalSettings();
  activityManager.requestUpdate();
  return true;
}
#endif

// Adapted from Justin Mitchell, CrossPoint #4494. The A4 driver keeps panel
// power on for 500 ms after a completed refresh, regardless of input activity.
static void idleDisplayWhileAwake() {
#if FREEINK_DEVICE_EEGO_A4
  RenderLock lock(RenderLock::Mode::Try);
  if (lock.ownsLock()) display.controllerIdle();
#endif
}

// Settings > Display > Dark Mode Schedule: looked at every 10 s, and at once when it is changed.
static void darkScheduleTick() {
  static unsigned long lastCheck = 0;
  static uint32_t lastTimes = 0;
  const uint32_t times =
      SETTINGS.darkModeScheduleEnabled ? 1u + SETTINGS.darkModeOnAt * 1440u + SETTINGS.darkModeOffAt : 0u;
  if (times == lastTimes && (times == 0 || millis() - lastCheck < 10000)) return;
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  lastCheck = millis();
  lastTimes = times;
  const uint8_t before = SETTINGS.screenInverted;
  if (!dark_schedule::apply()) return;
  activityManager.persistGlobalSettings();  // a book's own settings stay out of the file
  if (SETTINGS.screenInverted != before) activityManager.requestUpdate();
}

// The loop while no card is mounted at boot (sdStartFailed).
static void noCardLoop() {
  static unsigned long lastTry = millis();
  if (mappedInputManager.isPressed(MappedInputManager::Button::Power) &&
      mappedInputManager.getHeldTime() >= CrossPointSettings::POWER_BUTTON_LONG_PRESS_MS) {
    LOG_INF("MAIN", "No SD card: Power held, turning off");
    {
      RenderLock lock;
      display.deepSleep();
    }
    powerManager.startDeepSleep(gpio);
    return;
  }
  // Every few seconds, or at once on a key, look for a card; with one, start again from the top.
  if (mappedInputManager.wasAnyReleased() || millis() - lastTry >= 3000) {
    lastTry = millis();
#ifdef SIMULATOR
    const char* failBegin = std::getenv("CROSSINK_FAIL_STORAGE_BEGIN");
    const bool found = (!failBegin || strcmp(failBegin, "1") != 0) && Storage.begin();
#else
    const bool found = Storage.begin();
#endif
    if (found) {
      LOG_INF("MAIN", "SD card found, restarting");
      ESP.restart();
      return;
    }
  }
  delay(50);
}

void loop() {
  static unsigned long maxLoopDuration = 0;
  const unsigned long loopStartTime = millis();
  static unsigned long lastMemPrint = 0;
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  // CPU power saving (Settings > System > Device, default off); never while the speaker or headphones path is open,
  // nor during a USB-C earbuds session (the USB host's isochronous stream runs between sentences too, and the clock
  // change switches the MSPI speed under it).
  const auto usbAudio = plus_usb_audio::state();
  const bool usbAudioSession = usbAudio != plus_usb_audio::State::Off && usbAudio != plus_usb_audio::State::Failed;
  HalPowerManager::setPlusCpuSaving(SETTINGS.plusCpuSaving == 1 && !plusaudio::isOpen() && !usbAudioSession &&
                                    !backgroundHoldsClock());
#endif

#ifndef SIMULATOR
  // The main task owns calibration. Exclude render-task battery/clock reads
  // during each short SDK step without blocking input behind a busy renderer.
  static bool checkBatteryCapacity = true;
  static bool batteryCalibrationStarted = false;
  if (checkBatteryCapacity) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) {
      checkBatteryCapacity = powerManager.updateBatteryCalibration();
      if (!checkBatteryCapacity && batteryCalibrationStarted) activityManager.requestUpdate();
      batteryCalibrationStarted = checkBatteryCapacity;
    }
  }
#endif

  // Keep release suppression in the mapped-input layer in sync with every
  // hardware input frame. A shortcut may open an activity that never queries
  // the originating button, so its one-shot release guard must still expire.
  mappedInputManager.update();
  if (sdStartFailed) {
    noCardLoop();
    return;
  }
#if CROSSINK_DESK
  // Turning "Sleep opens Desk" on in Settings takes the power button over at once (the
  // settings file follows on its next save, and on load).
  SETTINGS.applyDeskPowerButton();
  if (deskSleepAfterBoot) {
    deskSleepAfterBoot = false;
    enterDeepSleep();
    return;
  }
#endif
  // X3/X4: the radio runs in the reader only, and not while a page renders
  // (the stack's start takes RAM the render may be using).
  // A menu over the book still counts as the reader (stopping and starting the
  // stack splits the C3's heap); Settings over it does not (it needs the RAM).
  const bool inReader = activityManager.isReaderActivity() && !activityManager.isCurrentActivityNamed("Settings");
  bt::policyTick(activityManager.isCurrentActivityNamed("Bluetooth") ? bt::Place::Pairing
                 : inReader && RenderLock::peek()                    ? bt::Place::Rendering
                 : inReader                                          ? bt::Place::Reader
                                                                     : bt::Place::Other);
  if (gpio.wasAnyPressed()) bt::noteDeviceInput();
  // A Bluetooth keyboard types while a text entry is the screen the user sees; under a lock or another screen its keys
  // are dropped, never kept for later.
  {
    bool textEntry = activityManager.isCurrentActivityNamed("KeyboardEntry") && !buttonShortcutController.isQuickLocked();
#if CROSSINK_AUDIOBOOK
    textEntry = textEntry && !audiobook::screenLocked();
#endif
#if CROSSINK_TTS
    textEntry = textEntry && !readaloud::screenOff();
#endif
    typing::session().setOpen(textEntry);
  }
  bt::pump(mappedInputManager);
  typing::session().tick(millis());
#if CROSSINK_BLUETOOTH
  // A remote button learned for an action (Settings > System > Bluetooth > Controller buttons) runs the power
  // button's shortcut action; Quick Lock is let go by the same remote button, nothing else runs while locked.
  {
    uint8_t rawAction = 0;
    bool remoteAction = bt::takeAction(rawAction);
#if CROSSINK_TTS
    if (readaloud::screenOff()) remoteAction = false;  // read aloud with the screen off: only Power acts
#endif
    if (remoteAction) {
      const auto action = static_cast<CrossPointSettings::SHORT_PWRBTN>(rawAction);
      if (action == CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK) {
        if (!buttonShortcutController.isQuickLocked()) {
          handleGlobalPowerButtonAction(action, QuickLockTrigger::BluetoothButton);
        } else if (buttonShortcutController.tryUnlockWithTrigger(mappedInputManager.buttonSampleTime(),
                                                                 QuickLockTrigger::BluetoothButton)) {
          notifyQuickLockChanged();
        }
      } else if (!buttonShortcutController.isQuickLocked()) {
        dispatchShortcutAction(action);
      }
    }
  }
#endif
#if CROSSINK_SERIAL_INPUT && !CROSSINK_BLUETOOTH
  // No radio to start each frame's injected edges (bt::pump does it): the serial keys need it too.
  mappedInputManager.remoteBeginFrame();
#endif
  // Metalio Plus: the cover keys below the panel run their Settings actions (page turns go in as remote input).
  // Not under the audiobook's lock screen either: there only Power acts.
  bool frontKeysLocked = buttonShortcutController.isQuickLocked();
#if CROSSINK_AUDIOBOOK
  frontKeysLocked = frontKeysLocked || audiobook::screenLocked();
#endif
#if CROSSINK_TTS
  const bool touchIgnored = readaloud::screenOff();
  frontKeysLocked = frontKeysLocked || touchIgnored;
#else
  constexpr bool touchIgnored = false;
#endif
  if (!frontKeysLocked) plus_front_keys::tick();
  if (!touchIgnored) plus_haptics::tick();  // Metalio Plus: a buzz when a touch begins on the panel
#if FREEINK_DEVICE_METALIO_PLUS
  plus_battery_history::tick(!activityManager.requiresExclusiveStorageLoop());
#endif
#if CROSSINK_DESK && CROSSINK_REMINDERS
  // Reminders and alarms (PLAN 40): one that came due opens its alert over whatever is on screen (not over USB
  // Drive, which owns the card, nor over an alert already showing).
#if CROSSINK_TTS
  // Nor while Power closes the screens over the book being read aloud: they would take the alert with them.
  const bool alertCanOpen = !activityManager.returningToBook();
#else
  constexpr bool alertCanOpen = true;
#endif
  if (alertCanOpen && !activityManager.requiresExclusiveStorageLoop() &&
      !activityManager.hasActivityNamed(ReminderAlertActivity::NAME)) {
    std::vector<reminders::Due> due;
    if (reminders::takeDue(&due)) {
      activityManager.pushActivity(
          std::make_unique<ReminderAlertActivity>(renderer, mappedInputManager, std::move(due)));
    }
  }
#endif
#ifdef SIMULATOR
  simulatorHomeKeyInput.update();
#endif
  if (activityManager.requiresExclusiveStorageLoop()) {
    comic_convert::tick(false, true);  // a CBZ conversion lets go of the card and waits (PLAN 147)
    library_scan::tick(false, true, false);  // so does a background Library scan
    cover_worker::tick(false, true, false);  // and the cover task
    // USB Drive owns the USB PHY and raw SD card. Keep the normal serial
    // transfer handler suspended with the other filesystem users.
    activityManager.loop();
    idleDisplayWhileAwake();
#ifdef SIMULATOR
    // Let storage-handoff smoke checks advance while normal app work is paused.
    runSimulatorSmokeTestTick();
#endif
    if (activityManager.preventAutoSleep()) {
      powerManager.setPowerSaving(false);
      delay(10);
    } else {
      // No host is active, so a slower loop is safe. The activity itself times
      // out the raw-storage handoff rather than entering deep sleep detached.
      powerManager.setPowerSaving(!backgroundHoldsClock());
      delay(50);
    }
    return;
  }

  // Not under a lock screen: the switch waits for the unlock.
  if (!frontKeysLocked) darkScheduleTick();

#if FREEINK_DEVICE_PICCO
  bool slideSwitchChanged = false;
  {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) slideSwitchChanged = handleSlideSwitch();
  }
#endif
  if (!buttonShortcutController.isQuickLocked()) {
#if FREEINK_DEVICE_METALIO_PLUS
    // A screen outside the reader that turns with the device (Desk's main page): the sensor watches its orientation,
    // and no tilt page turns there.
    const int ownOrientation = SETTINGS.plusAutoRotate != 0 ? activityManager.autoRotateFrom() : -1;
#else
    const int ownOrientation = -1;
#endif
    halTiltSensor.update(ownOrientation >= 0 ? static_cast<uint8_t>(CrossPointTiltPageTurn::TILT_OFF)
                                             : SETTINGS.tiltPageTurn,
                         SETTINGS.tiltPageTurnDirection,
                         ownOrientation >= 0 ? static_cast<uint8_t>(ownOrientation) : SETTINGS.orientation,
                         activityManager.isReaderActivity() || ownOrientation >= 0, SETTINGS.tiltSensitivity,
#if FREEINK_DEVICE_METALIO_PLUS
                         SETTINGS.plusAutoRotate != 0
#else
                         false
#endif
    );
    uint8_t turnedTo = 0;
    if (halTiltSensor.wasRotated(turnedTo) && !RenderLock::peek()) activityManager.applyAutoOrientation(turnedTo);
  }

  renderer.setFadingFix(SETTINGS.fadingFix && CrossPointSettings::fadingFixSupported());

  // ROM logging works even when Arduino Serial reports no connected listener.
  if ((Serial || FREEINK_LOG_TRANSPORT == FREEINK_LOG_TRANSPORT_ROM_PRINTF) && millis() - lastMemPrint >= 10000) {
    logMemoryStats("Periodic");
    lastMemPrint = millis();
  }

  const auto usbResult = buttonShortcutController.isQuickLocked()
                             ? UsbSerialFileTransfer::ProcessResult::None
                             : UsbSerialFileTransfer::process(activityManager.isHomeActivity());
#if CROSSINK_SERIAL_INPUT
  // Test builds: a host-pressed button goes in through the remote-control path (as a Bluetooth page turner's
  // would) and is released after its hold time.
  {
    using Button = MappedInputManager::Button;
    static bool serialKeyHeld = false;
    static Button serialKey = Button::Confirm;
    static unsigned long serialKeyReleaseAt = 0;
    if (serialKeyHeld && static_cast<long>(millis() - serialKeyReleaseAt) >= 0) {
      mappedInputManager.remoteInjectRelease(serialKey);
      serialKeyHeld = false;
    }
    if (usbResult == UsbSerialFileTransfer::ProcessResult::KeyRequested && !serialKeyHeld) {
      static constexpr struct {
        const char* name;
        Button button;
      } kKeys[] = {{"BACK", Button::Back},     {"CONFIRM", Button::Confirm},   {"LEFT", Button::Left},
                   {"RIGHT", Button::Right},   {"UP", Button::Up},             {"DOWN", Button::Down},
                   {"POWER", Button::Power},   {"PAGEBACK", Button::PageBack}, {"PAGEFORWARD", Button::PageForward}};
      const auto& request = UsbSerialFileTransfer::keyRequest();
      for (const auto& key : kKeys) {
        if (strcmp(request.button, key.name) != 0) continue;
        serialKey = key.button;
        mappedInputManager.remoteInjectPress(serialKey);
        serialKeyHeld = true;
        serialKeyReleaseAt = millis() + std::max(40u, request.holdMs);
        logSerial.printf("KEY_OK:%s\n", key.name);
        break;
      }
    }
  }
#endif
#if CROSSINK_SERIAL_INPUT && CROSSINK_APP_CAP_TOUCH
  // Test builds: a host tap at a screen point, turned back into the panel's normalized coordinates
  // (the inverse of GfxRenderer::tapToLogical).
  // Screen point -> normalized panel point.
  const auto panelPoint = [](const int x, const int y, float& nx, float& ny) {
    const float w = renderer.getDisplayWidth(), h = renderer.getDisplayHeight();
    float px = x, py = y;
    switch (renderer.getOrientation()) {
      case GfxRenderer::Portrait:
        px = y, py = h - 1 - x;
        break;
      case GfxRenderer::PortraitInverted:
        px = w - 1 - y, py = x;
        break;
      case GfxRenderer::LandscapeClockwise:
        px = w - 1 - x, py = h - 1 - y;
        break;
      default:
        break;
    }
    nx = (px + 0.5f) / w;
    ny = (py + 0.5f) / h;
  };
  if (usbResult == UsbSerialFileTransfer::ProcessResult::TapRequested) {
    const auto& tap = UsbSerialFileTransfer::tapRequest();
    float nx = 0, ny = 0;
    panelPoint(tap.x, tap.y, nx, ny);
    if (tap.holdMs >= 500) {
      gpio.injectTouchLongPress(nx, ny);
    } else {
      gpio.injectTouchTap(nx, ny);
    }
    logSerial.printf("KEY_OK:TAP %d,%d\n", tap.x, tap.y);
  }
  if (usbResult == UsbSerialFileTransfer::ProcessResult::SwipeRequested) {
    const auto& sw = UsbSerialFileTransfer::swipeRequest();
    float a = 0, b = 0, c = 0, d = 0;
    panelPoint(sw.x1, sw.y1, a, b);
    panelPoint(sw.x2, sw.y2, c, d);
    gpio.injectTouchSwipe(a, b, c, d);
    logSerial.printf("KEY_OK:SWIPE %d,%d,%d,%d\n", sw.x1, sw.y1, sw.x2, sw.y2);
  }
#endif
  if (usbResult == UsbSerialFileTransfer::ProcessResult::ScreenshotRequested) {
    RenderLock lock;
    const uint32_t bufferSize = display.getBufferSize();
    logSerial.printf("SCREENSHOT_START:%d\n", bufferSize);
    uint8_t* buf = display.getFrameBuffer();
    logSerial.write(buf, bufferSize);
    logSerial.printf("SCREENSHOT_END\n");
  }

  // Notify the active activity before global shortcut and gesture routes consume
  // the input and skip its loop() for this frame.
  bool userInputReceived = gpio.wasAnyPressed() || gpio.wasAnyReleased()
#if CROSSINK_APP_CAP_TOUCH
                           || gpio.wasTouchActivity()
#endif
                           || halTiltSensor.hadActivity() || typing::session().takeActivity()
#if CROSSINK_REMOTE_INPUT
                           || mappedInputManager.hadRemoteInput()
#endif
#if FREEINK_DEVICE_PICCO
                           || slideSwitchChanged
#endif
      ;
#if CROSSINK_TTS
  // Read aloud with the screen off: what it ignores keeps neither the reader awake nor the voice going (3 h limit).
  if (readaloud::screenOff()) {
    userInputReceived = gpio.wasPressed(HalGPIO::BTN_POWER) || gpio.wasReleased(HalGPIO::BTN_POWER);
  }
#endif
  // A comic page decoding in the background gives way at once (the reader's render task would hold this input).
  if (userInputReceived) {
    comic_background::stop();
  }
  // Match upstream after all input sources have been sampled, before shortcut returns.
  idleDisplayWhileAwake();

  // Check for any user activity (button press or release) or active background work
  static unsigned long lastActivityTime = millis();
  const bool transitionWasAborted = storageTransitionAborted.exchange(false, std::memory_order_relaxed);
  // preventAutoSleep() alone does not reset the timer (the else branch below): a running slideshow stays
  // non-idle for a long time without real input.
  if (userInputReceived || transitionWasAborted || usbResult == UsbSerialFileTransfer::ProcessResult::SyncActivity) {
    lastActivityTime = millis();         // Reset inactivity timer
    powerManager.setPowerSaving(false);  // Restore normal CPU frequency on user activity
  } else if (backgroundHoldsClock()) {
    // A comic conversion is queued (PLAN 147), or the Library scans in the background: full clock the whole time, never switched while a page may be
    // decoding (a switch every loop crashed the Plus, 2026-12-12).
    powerManager.setPowerSaving(false);
  } else if (activityManager.preventAutoSleep()) {
    // Blocking sleep alone doesn't reset the inactivity timer (some activities,
    // e.g. a running slideshow, deliberately stay non-idle for a long time
    // without any real user input) - but most preventAutoSleep() users are
    // doing active network/IO work and still need full CPU speed throughout.
    if (activityManager.needsFullPowerWhilePreventingSleep()) powerManager.setPowerSaving(false);
  }
#if CROSSINK_TTS
  {
    // Reading aloud is work: the idle timer neither sleeps the device nor slows the CPU under it. Not without end:
    // after three hours with no input (the listener asleep) it pauses and lets the device sleep. A paused session
    // is not work.
    constexpr unsigned long READ_ALOUD_UNATTENDED_MS = 3UL * 60UL * 60UL * 1000UL;
    static unsigned long lastInputMs = millis();
    if (userInputReceived) lastInputMs = millis();
    READ_ALOUD.tick();
    if (READ_ALOUD.isActive() && !READ_ALOUD.isPaused() && millis() - lastInputMs >= READ_ALOUD_UNATTENDED_MS) {
      READ_ALOUD.pause();
    }
    if (READ_ALOUD.isSynthesizingOrPlaying() || readaloud::keepsAwake()) {
      lastActivityTime = millis();
      powerManager.setPowerSaving(false);
    }
  }
#endif
#if CROSSINK_AUDIOBOOK
  // The open audiobook plays on whatever the screen: its saves, sleep timer and reading stats run here.
  audiobook::tickSession();
  // A playing audiobook is work too: no idle sleep, full CPU speed. Once it stops the idle timer runs again.
  if (audiobook::keepsAwake()) {
    lastActivityTime = millis();
    powerManager.setPowerSaving(false);
  }
#endif
#if CROSSINK_VOICE_RECORDER
  // A running recording is never cut by the idle timer, also under a reminder's alert.
  voicerec::tick();
  if (voicerec::keepsAwake()) {
    lastActivityTime = millis();
    powerManager.setPowerSaving(false);
  }
#endif
  if (userInputReceived) {
    activityManager.notifyUserInput();
  }

  // Let wake continue as soon as its hold has been verified. The release can
  // arrive after setup, so consume that one input frame rather than making it
  // a page turn, refresh, or other short power-button action.
  if (wakePowerReleasePending && !gpio.isPressed(HalGPIO::BTN_POWER)) {
    wakePowerReleasePending = false;
    return;
  }

#if CROSSINK_TTS
  const bool readAloudScreenOff = readaloud::screenOff();  // also while the screens over the page still close
#else
  constexpr bool readAloudScreenOff = false;
#endif
#if CROSSINK_VOICE_RECORDER
  const bool recordingSound = voicerec::recording();  // also under a reminder's alert: the AI key must not take the mic
#else
  constexpr bool recordingSound = false;
#endif
  const bool modalOwnsInput = activityManager.blocksGlobalInput() || readAloudScreenOff || recordingSound;

#if FREEINK_DEVICE_METALIO_PLUS && CROSSINK_AI_VOICE
  // The AI key (BOOT, GPIO61, read as Confirm) opens the voice assistant from any screen (owner, 2026-12-06); a reader
  // passes its page. Its release is the assistant's no more than the screen's below.
  if (SETTINGS.plusAiKey && !modalOwnsInput && !buttonShortcutController.isQuickLocked() &&
      gpio.wasPressed(HalGPIO::BTN_CONFIRM) && activityManager.openAiAssistantFromKey()) {
    mappedInputManager.suppressNextConfirmRelease();
    lastActivityTime = millis();
    return;
  }
#endif

#if CROSSINK_VOICE_RECORDER
  // While it records, any Power press stops and saves, whatever the key is set to; that press does nothing else.
  static bool recorderTookPower = false;
  if (gpio.wasPressed(HalGPIO::BTN_POWER) && voicerec::stopByPower()) recorderTookPower = true;
  if (recorderTookPower) {
    lastActivityTime = millis();
    if (gpio.isPressed(HalGPIO::BTN_POWER) || gpio.wasReleased(HalGPIO::BTN_POWER)) return;
    recorderTookPower = false;
  }
#endif

  // Keep Power + Down screenshot-only. The configurable chord below uses Up,
  // so it cannot replace or double-fire this one. The controller consumes both
  // release orders even when an open modal blocks the screenshot itself.
  const bool screenshotActionBlocked = modalOwnsInput || buttonShortcutController.isQuickLocked();
  const auto screenshotChordResult = buttonShortcutController.updatePowerDown(
      gpio.isPressed(HalGPIO::BTN_POWER), gpio.isPressed(HalGPIO::BTN_DOWN), screenshotActionBlocked);
  if (screenshotChordResult.event == ButtonShortcutController::Event::Screenshot) {
    RenderLock lock;
    ScreenshotUtil::takeScreenshot(renderer);
  }
  if (screenshotChordResult.consumeInput) {
    return;
  }

#if !FREEINK_DEVICE_EEGO_A4
  const bool touchscreenEscapeHatch = !modalOwnsInput && !buttonShortcutController.isQuickLocked() && gpio.hasTouch() &&
                                      SETTINGS.disableReaderTouchscreen &&
                                      (activityManager.isReaderActivity() || deviceUsesGlobalTouchscreenLock());
  const auto sideButtonShortcutResult = buttonShortcutController.updateUpDown(
      mappedInputManager.buttonSampleTime(), gpio.isPressed(HalGPIO::BTN_UP), gpio.isPressed(HalGPIO::BTN_DOWN),
      configuredSideButtonChordAction(), touchscreenEscapeHatch, modalOwnsInput);
  if (dispatchButtonShortcut(sideButtonShortcutResult) || sideButtonShortcutResult.consumeInput) {
    lastActivityTime = millis();
    return;
  }
#endif

  const bool powerPressed = gpio.isPressed(HalGPIO::BTN_POWER);
  const bool chordButtonPressed = gpio.isPressed(HalGPIO::BTN_UP);
  const bool shortPowerRelease = gpio.wasReleased(HalGPIO::BTN_POWER) &&
                                 gpio.getPowerButtonHeldTime() < SETTINGS.getPowerButtonLongPressDuration();
  const bool quickLockOnShortPower =
      shortPowerRelease && !readAloudScreenOff &&  // there the press turns the screen on (below)
      SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK;
  const auto shortcutResult = buttonShortcutController.update(
      mappedInputManager.buttonSampleTime(), powerPressed, chordButtonPressed, shortPowerRelease, quickLockOnShortPower,
      configuredChordAction(), modalOwnsInput);
  if (dispatchButtonShortcut(shortcutResult)) {
    lastActivityTime = millis();
    return;
  }

#if CROSSINK_DESK
  DeskActivity::tickNetHandover();  // under Quick Lock too: it returns early below
#endif

  if (buttonShortcutController.isQuickLocked()) {
#ifdef SIMULATOR
    // Let this regression inject the slide-switch touch lock while Quick Lock
    // is active; ordinary smoke scenarios still wait for unlocked input.
    if (std::getenv("CROSSINK_SIMULATOR_SMOKE_QUICK_LOCK_TOUCH_RECOVERY")) runSimulatorSmokeTestTick();
#endif
    const bool longPowerPressed =
        powerPressed && gpio.getPowerButtonHeldTime() >= SETTINGS.getPowerButtonLongPressDuration();
    if (buttonShortcutController.tryUnlockLongPower(mappedInputManager.buttonSampleTime(), longPowerPressed)) {
      notifyQuickLockChanged();
      lastActivityTime = millis();
      return;
    }
    if (buttonShortcutController.tryUnlockSide(
            mappedInputManager.buttonSampleTime(), mappedInputManager.isPressed(MappedInputManager::Button::Up),
            mappedInputManager.wasPressed(MappedInputManager::Button::Up),
            mappedInputManager.wasReleased(MappedInputManager::Button::Up),
            SETTINGS.sideButtonUpLong != CrossPointSettings::IGNORE,
            mappedInputManager.isPressed(MappedInputManager::Button::Down),
            mappedInputManager.wasPressed(MappedInputManager::Button::Down),
            mappedInputManager.wasReleased(MappedInputManager::Button::Down),
            SETTINGS.sideButtonDownLong != CrossPointSettings::IGNORE, ReaderUtils::keyHoldMs())) {
      notifyQuickLockChanged();
      lastActivityTime = millis();
      return;
    }
    if (buttonShortcutController.tryUnlockFront(
            mappedInputManager.buttonSampleTime(), mappedInputManager.isPressed(MappedInputManager::Button::Left),
            mappedInputManager.wasPressed(MappedInputManager::Button::Left),
            mappedInputManager.wasReleased(MappedInputManager::Button::Left),
            mappedInputManager.isPressed(MappedInputManager::Button::Right),
            mappedInputManager.wasPressed(MappedInputManager::Button::Right),
            mappedInputManager.wasReleased(MappedInputManager::Button::Right), ReaderUtils::keyHoldMs())) {
      mappedInputManager.suppressNextFrontRelease(MappedInputManager::Button::Left);
      mappedInputManager.suppressNextFrontRelease(MappedInputManager::Button::Right);
      notifyQuickLockChanged();
      lastActivityTime = millis();
      return;
    }
    if (handleX4ProHomeKeyQuickLockUnlock()) {
      lastActivityTime = millis();
      return;
    }
    if (activityManager.handleQuickLockUnlock(buttonShortcutController.quickLockTrigger())) {
      lastActivityTime = millis();
      return;
    }
    const unsigned long sleepTimeoutMs = SETTINGS.getSleepTimeoutMs();
    if (sleepTimeoutMs > 0 && buttonShortcutController.shouldQuickLockSleep(millis(), sleepTimeoutMs)) {
      LOG_DBG("SLP", "Quick Lock timeout triggered after %lu ms", sleepTimeoutMs);
      APP_STATE.quickLockResumePending = true;
      enterDeepSleep(true);
      // The simulator's deep sleep returns, unlike hardware. Keep its next
      // test loop from treating the marker as a real reboot resume.
#ifdef SIMULATOR
      APP_STATE.quickLockResumePending = false;
#endif
      lastActivityTime = millis();
    }
    mappedInputManager.clearInjectedReleases();
    return;
  }

  // The entire chord is consumed until both buttons are released, so the
  // Power release cannot also run its ordinary short-press action.
  if (shortcutResult.consumeInput) return;

#ifdef SIMULATOR
  if (gpio.consumeSimulatorSleepRequest()) {
    enterDeepSleep();
    lastActivityTime = millis();
    return;
  }
#endif
  // Home-key taps are consumed until their single- or double-tap action is
  // known.
  if (handleX4ProHomeKeyShortcuts()) {
    // Simulator Home-key events bypass HalGPIO's raw touch activity signal.
    activityManager.notifyUserInput();
    return;
  }

  comic_convert::tick(userInputReceived, false);
  library_scan::tick(libraryScanScreen(), false, userInputReceived);
  cover_worker::tick(libraryScanScreen(), false, userInputReceived);
#if CROSSINK_DESK
  const bool wifiFree = !DeskActivity::netJobRunning();  // a closed Desk's job may still be joining a network
#else
  constexpr bool wifiFree = true;
#endif
  autosync::tick((libraryScanScreen() || activityManager.isCurrentActivityNamed("EpubReader")) && wifiFree &&
                 millis() - lastActivityTime >= 1500);
#ifdef SIMULATOR
  const bool chargingForConversion = comic_convert::keepsAwake(gpio.isUsbConnected());
#else
  const bool chargingForConversion = comic_convert::keepsAwake(gpio.isUsbConnectedCached());
#endif
  const unsigned long sleepTimeoutMs = SETTINGS.getSleepTimeoutMs();
  if (sleepTimeoutMs > 0 && !activityManager.preventAutoSleep() && !chargingForConversion &&
      millis() - lastActivityTime >= sleepTimeoutMs) {
    LOG_DBG("SLP", "Auto-sleep triggered after %lu ms of inactivity", sleepTimeoutMs);
    if (deskTakesSleep()) {
      lastActivityTime = millis();
      return;
    }
    enterDeepSleep(true);
    // This should never be hit as `enterDeepSleep` calls esp_deep_sleep_start
    // In the simulator, deep sleep is a no-op and returns — reset the timer so
    // the main loop does not immediately re-trigger auto-sleep.
    lastActivityTime = millis();
    return;
  }

  // Do not feed the wake gesture into getPowerButtonAction(). In particular,
  // the release edge can otherwise run the configured short/long Power action
  // in the same loop that arms the post-wake guard.
  if (!powerButtonReleasedSinceWake) {
    if (!gpio.isPressed(HalGPIO::BTN_POWER)) {
      powerButtonReleasedSinceWake = true;
    }
  } else if (millis() >= allowSleepAt) {
    const auto powerAction = getPowerButtonAction();
#if CROSSINK_AUDIOBOOK || CROSSINK_TTS
    // While a book plays (or on its lock screen) Power belongs to the audiobook - also a short press with no action
    // set (which would otherwise act as Confirm). The same for read aloud and its screen-off mode.
    static bool holdClaimed = false;  // a hold that was taken: its release is no press of its own
    const bool holdEnds = holdClaimed && gpio.wasReleased(HalGPIO::BTN_POWER);
    if (!powerPressed) holdClaimed = false;
    const bool shortPowerUp = !holdEnds && mappedInputManager.wasReleased(MappedInputManager::Button::Power) &&
                              mappedInputManager.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration();
    // With read aloud's screen off any press counts, also a long one with no action set.
    const bool screenOnPress = readAloudScreenOff && !holdEnds && gpio.wasReleased(HalGPIO::BTN_POWER);
    if (powerAction != CrossPointSettings::SHORT_PWRBTN::IGNORE || shortPowerUp || screenOnPress) {
      bool claimed = false;
#if CROSSINK_AUDIOBOOK
      claimed = audiobook::claimPowerPress(powerAction);
#endif
#if CROSSINK_TTS
      claimed = claimed || readaloud::claimPowerPress(powerAction);
#endif
      if (claimed) {
        holdClaimed = powerPressed;
        lastActivityTime = millis();
        return;
      }
    }
#endif
    if (powerAction == CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK) {
      const bool longPower = gpio.getPowerButtonHeldTime() >= SETTINGS.getPowerButtonLongPressDuration();
      if (handleGlobalPowerButtonAction(powerAction,
                                        longPower ? QuickLockTrigger::LongPower : QuickLockTrigger::ShortPower)) {
        lastActivityTime = millis();
        return;
      }
    } else if (dispatchShortcutAction(powerAction)) {
      lastActivityTime = millis();
      return;
    }
  }

  // Refresh the battery icon when USB is plugged or unplugged.
  // Placed after sleep guards so we never queue a render that won't be processed.
  if (gpio.wasUsbStateChanged()) {
    activityManager.requestUpdate();
  }

  // While on external power the percent climbs with no user interaction to
  // repaint it (gauge boards like the X4 Pro report SoC continuously), so poll
  // for a change once a minute. Off-charger the percent moves too slowly to
  // justify unsolicited e-ink refreshes.
#ifdef SIMULATOR
  const bool usbConnected = gpio.isUsbConnected();
#else
  const bool usbConnected = gpio.isUsbConnectedCached();
#endif
  if (usbConnected) {
    static unsigned long lastBatteryPollTime = 0UL;
    static uint16_t lastBatteryPercent = 0xFFFF;
    if (millis() - lastBatteryPollTime >= 60000UL) {
      lastBatteryPollTime = millis();
      const uint16_t percent = powerManager.getBatteryPercentage();
      if (lastBatteryPercent != 0xFFFF && percent != lastBatteryPercent) {
        activityManager.requestUpdate();
      }
      lastBatteryPercent = percent;
#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
      BatteryDiagnosticLog::pollChargeComplete(BoardConfig::ACTIVE.name);
#endif
    }
#if FREEINK_DEVICE_PICCO && CROSSINK_BATTERY_DIAG_LOG
  } else {
    BatteryDiagnosticLog::noteUsbDisconnected();
#endif
  }

  // Background delivery must not hold up text entry or wait for a screen
  // refresh after input was sampled: a stale touch-down can become a false hold.
  if (!activityManager.isReaderActivity() && !activityManager.hasActivityNamed("KeyboardEntry") &&
      !autosync::running()) {
    RenderLock lock(RenderLock::Mode::Try);
    if (lock.ownsLock()) pluginevents::pollOnline();
  }
  const unsigned long activityStartTime = millis();
  activityManager.loop();
#if CROSSINK_APP_CAP_TOUCH
  // A delayed Home event is valid for this activity dispatch only. If an
  // unrelated gesture took priority, do not carry it into the next activity.
  mappedInputManager.clearDeferredHomeGesture();
#endif
  const unsigned long activityDuration = millis() - activityStartTime;
  // A blocking activity (for example an OPDS download) is not idle time.
  lastActivityTime += activityDuration;

#ifdef SIMULATOR
  runSimulatorSmokeTestTick();
#endif

  const unsigned long loopDuration = millis() - loopStartTime;
  if (loopDuration > maxLoopDuration) {
    maxLoopDuration = loopDuration;
    if (maxLoopDuration > 50) {
      LOG_DBG("LOOP", "New max loop duration: %lu ms (activity: %lu ms)", maxLoopDuration, activityDuration);
      (void)activityDuration;
    }
  }

  // Add delay at the end of the loop to prevent tight spinning
  // When an activity requests skip loop delay (e.g., webserver running), use yield() for faster response
  // Otherwise, use longer delay to save power
  const auto waitForInput = [](const uint32_t timeoutMs) {
#ifdef SIMULATOR
    delay(timeoutMs);
#else
    // Wake before decoding/debouncing input, without raising the idle clock
    // or running the whole main loop more often while the device is untouched.
    if (gpio.waitForInput(timeoutMs)) powerManager.setPowerSaving(false);
#endif
  };
  const uint8_t inputPollDelayMs = activityManager.inputPollDelayMs();
  bool skipLoopDelay = false;
  {
    // Reader scheduling inspects state also owned by the render task. Never wait
    // here: the input loop must stay available while a page is being rendered.
    RenderLock lock(RenderLock::Mode::Try);
    if (!lock.ownsLock()) {
      // Continue polling at the activity's rate while its screen is drawn.
      waitForInput(inputPollDelayMs);
      return;
    }
    skipLoopDelay = activityManager.skipLoopDelay();
  }
  if (skipLoopDelay) {
    powerManager.setPowerSaving(false);  // Make sure we're at full performance when skipLoopDelay is requested
    yield();                             // Give FreeRTOS a chance to run tasks, but return immediately
  } else {
    if (millis() - lastActivityTime >= HalPowerManager::IDLE_POWER_SAVING_MS) {
      // If we've been inactive for a while, increase the delay to save power
      // The Bluetooth radio keeps the CPU at full speed while it is up.
      // Not while Bluetooth is up, nor while a comic conversion is queued or the Library scans (backgroundHoldsClock).
      if (!bt::running() && !backgroundHoldsClock()) powerManager.setPowerSaving(true);
      waitForInput(50);
    } else {
      // Short delay to prevent tight loop while still being responsive
      waitForInput(inputPollDelayMs);
    }
  }
}
