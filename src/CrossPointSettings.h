#pragma once
#include <ArduinoJson.h>
#include <Epub/ReaderRenderSpec.h>
#include <Epub/WordSpacing.h>
#include <HalStorage.h>
#include <PersistableStore.h>

#include <cstddef>
#include <cstdint>
#include <iosfwd>
#include <mutex>

#include "ReaderFontSizeStep.h"
#include "TiltSensitivity.h"
#include "util/PressTiming.h"
#include "util/ReaderStatusBarConfig.h"

class CrossPointSettings : public PersistableStore<CrossPointSettings> {
 private:
  mutable std::mutex _mutex;

  CrossPointSettings() = default;
  friend class PersistableStore<CrossPointSettings>;

 public:
  // Access the settings mutex for protecting multi-field reads/writes from other cores.
  // Callers must not re-enter SETTINGS methods that lock _mutex while holding it.
  std::mutex& getMutex() const { return _mutex; }

  enum SLEEP_SCREEN_MODE {
    DARK = 0,
    LIGHT = 1,
    CUSTOM = 2,
    COVER = 3,
    BLANK = 4,
    COVER_CUSTOM = 5,
    OVERLAY = 6,
    READING_STATS_SLEEP = 7,
    MINIMAL_SLEEP = 8,
    QUICK_RESUME = 9,
    MINIMAL_STATS_SLEEP = 10,
    DASHBOARD_SLEEP = 11,
    COVER_OVERLAY = 12,
    // Offered only in builds with Vạn Quyển; other builds draw the default screen.
    VANQUYEN_SLEEP = 13,
    SLEEP_SCREEN_MODE_COUNT
  };
  enum SLEEP_SCREEN_COVER_MODE { FIT = 0, CROP = 1, SLEEP_SCREEN_COVER_MODE_COUNT };
  enum SLIDESHOW_SCALE_MODE { SLIDESHOW_FIT = 0, SLIDESHOW_CROP = 1, SLIDESHOW_SCALE_MODE_COUNT };
  enum SLEEP_SCREEN_COVER_FILTER {
    NO_FILTER = 0,
    BLACK_AND_WHITE = 1,
    INVERTED_BLACK_AND_WHITE = 2,
    SLEEP_SCREEN_COVER_FILTER_COUNT
  };

  // Status bar enum - legacy
  enum STATUS_BAR_MODE {
    NONE = 0,
    NO_PROGRESS = 1,
    FULL = 2,
    BOOK_PROGRESS_BAR = 3,
    ONLY_BOOK_PROGRESS_BAR = 4,
    CHAPTER_PROGRESS_BAR = 5,
    STATUS_BAR_MODE_COUNT
  };
  enum STATUS_BAR_PROGRESS_BAR {
    BOOK_PROGRESS = 0,
    CHAPTER_PROGRESS = 1,
    HIDE_PROGRESS = 2,
    STATUS_BAR_PROGRESS_BAR_COUNT
  };
  enum STATUS_BAR_PROGRESS_BAR_THICKNESS {
    PROGRESS_BAR_THIN = 0,
    PROGRESS_BAR_NORMAL = 1,
    PROGRESS_BAR_THICK = 2,
    STATUS_BAR_PROGRESS_BAR_THICKNESS_COUNT
  };
  enum BOOK_PERCENTAGE_FORMAT {
    BOOK_PERCENTAGE_WHOLE = 0,
    BOOK_PERCENTAGE_ONE_DECIMAL = 1,
    BOOK_PERCENTAGE_TWO_DECIMALS = 2,
    BOOK_PERCENTAGE_FORMAT_COUNT
  };
  enum STATUS_BAR_TITLE { BOOK_TITLE = 0, CHAPTER_TITLE = 1, HIDE_TITLE = 2, STATUS_BAR_TITLE_COUNT };
  enum STATUS_BAR_TIME_LEFT {
    TIME_LEFT_HIDE = 0,
    TIME_LEFT_CHAPTER = 1,
    TIME_LEFT_BOOK = 2,
    STATUS_BAR_TIME_LEFT_COUNT
  };
  enum XTC_STATUS_BAR_MODE {
    XTC_STATUS_BAR_HIDE = 0,
    XTC_STATUS_BAR_BOTTOM = 1,
    XTC_STATUS_BAR_TOP = 2,
    XTC_STATUS_BAR_BOTH = 3,
    XTC_STATUS_BAR_MODE_COUNT
  };
  enum HIDE_CLOCK_MODE { HIDE_CLOCK_NEVER = 0, HIDE_CLOCK_IN_READER = 1, HIDE_CLOCK_ALWAYS = 2, HIDE_CLOCK_MODE_COUNT };
  // Persisted date-format values mirror HalClock::DateFormat.
  enum DATE_FORMAT {
    DATE_FORMAT_MONTH_DAY_YEAR_LONG = 0,
    DATE_FORMAT_DAY_MONTH_YEAR_LONG = 1,
    DATE_FORMAT_MONTH_DAY_YEAR_NUMERIC = 2,
    DATE_FORMAT_DAY_MONTH_YEAR_NUMERIC = 3,
    DATE_FORMAT_YEAR_MONTH_DAY_NUMERIC = 4,
    DATE_FORMAT_MONTH_DAY_NUMERIC = 5,
    DATE_FORMAT_DAY_MONTH_NUMERIC = 6,
    DATE_FORMAT_MONTH_DAY_LONG = 7,
    DATE_FORMAT_DAY_MONTH_LONG = 8,
    DATE_FORMAT_COUNT
  };
  enum DATE_SEPARATOR {
    DATE_SEPARATOR_PERIOD = 0,
    DATE_SEPARATOR_HYPHEN = 1,
    DATE_SEPARATOR_SLASH = 2,
    DATE_SEPARATOR_COUNT
  };

  enum ORIENTATION {
    PORTRAIT = 0,       // 480x800 logical coordinates (current default)
    LANDSCAPE_CW = 1,   // 800x480 logical coordinates, rotated 180° (swap top/bottom)
    INVERTED = 2,       // 480x800 logical coordinates, inverted
    LANDSCAPE_CCW = 3,  // 800x480 logical coordinates, native panel orientation
    ORIENTATION_COUNT
  };

  // Front button layout options (legacy)
  // Default: Back, Confirm, Left, Right
  // Swapped: Left, Right, Back, Confirm
  enum MENU_NAVIGATION : uint8_t { MENU_NAV_DIRECTIONAL = 0, MENU_NAV_CLASSIC = 1 };

  enum FRONT_BUTTON_LAYOUT {
    BACK_CONFIRM_LEFT_RIGHT = 0,
    LEFT_RIGHT_BACK_CONFIRM = 1,
    LEFT_BACK_CONFIRM_RIGHT = 2,
    BACK_CONFIRM_RIGHT_LEFT = 3,
    FRONT_BUTTON_LAYOUT_COUNT
  };

  // Front button hardware identifiers (for remapping)
  enum FRONT_BUTTON_HARDWARE {
    FRONT_HW_BACK = 0,
    FRONT_HW_CONFIRM = 1,
    FRONT_HW_LEFT = 2,
    FRONT_HW_RIGHT = 3,
    FRONT_BUTTON_HARDWARE_COUNT
  };

  // Side button layout options
  // Default: Up = Previous, Down = Next
  enum SIDE_BUTTON_LAYOUT {
    PREV_NEXT = 0,
    NEXT_PREV = 1,
    SIDE_BUTTONS_DISABLED = 2,
    NEXT_NEXT = 3,
    SIDE_BUTTON_LAYOUT_COUNT
  };

  enum FRONT_BUTTON_ORIENTATION_AWARE {
    FRONT_ORIENTATION_AWARE_OFF = 0,
    FRONT_ORIENTATION_AWARE_NAV_BUTTONS = 1,
    FRONT_ORIENTATION_AWARE_ALL_BUTTONS = 2,
    FRONT_ORIENTATION_AWARE_COUNT
  };

  enum TWO_FINGER_SWIPE_ACTION {
    TWO_FINGER_SWIPE_NOT_SET = 0,
    TWO_FINGER_SWIPE_INCREASE_BRIGHTNESS,
    TWO_FINGER_SWIPE_DECREASE_BRIGHTNESS,
    TWO_FINGER_SWIPE_INCREASE_WARMTH,
    TWO_FINGER_SWIPE_DECREASE_WARMTH,
    TWO_FINGER_SWIPE_NEXT_CHAPTER,
    TWO_FINGER_SWIPE_PREVIOUS_CHAPTER,
    TWO_FINGER_SWIPE_INCREASE_FONT_SIZE,
    TWO_FINGER_SWIPE_DECREASE_FONT_SIZE,
    TWO_FINGER_SWIPE_BACK_HOME,
    TWO_FINGER_SWIPE_HOME_READER,
    TWO_FINGER_SWIPE_SELECT_CHAPTER,
    TWO_FINGER_SWIPE_TOGGLE_PAGE_TURN_GESTURES,
    TWO_FINGER_SWIPE_ACTION_COUNT,
  };

  // Side button long-press action options
  enum SIDE_LONG_PRESS {
    SIDE_LONG_CHAPTER_SKIP = 0,
    SIDE_LONG_FONT_SIZE = 1,
    SIDE_LONG_OFF = 2,
    SIDE_LONG_ORIENTATION_CHANGE = 3,
    SIDE_LONG_PRESS_COUNT
  };

  // Side-button actions share shortcut IDs with Power. These extra IDs are
  // reader-only actions; keep their persisted values separate and stable.
  enum SIDE_BUTTON_ACTION : uint8_t {
    SIDE_PREVIOUS_CHAPTER = 64,
    SIDE_NEXT_CHAPTER,
    SIDE_INCREASE_FONT,
    SIDE_DECREASE_FONT,
    SIDE_ROTATE_COUNTERCLOCKWISE,
    SIDE_ROTATE_CLOCKWISE,
    SIDE_ROTATE_FLIP,
  };

  // Font family options (built-in fonts only; SD card fonts use sdFontFamilyName)
  enum FONT_FAMILY { NOTOSANS = 0, BITTER = 1, FONT_FAMILY_COUNT };
  static constexpr uint8_t BUILTIN_FONT_COUNT = FONT_FAMILY_COUNT;
  // Font size options
  enum FONT_SIZE { TINY = 0, SMALL = 1, MEDIUM = 2, LARGE = 3, FONT_SIZE_COUNT };
  enum SD_FONT_SIZE_RANGE {
    SD_FONT_RANGE_TEENSY = 0,
    SD_FONT_RANGE_TINY = 1,
    SD_FONT_RANGE_XLARGE = 2,
    SD_FONT_RANGE_NO_EMOJI_LEGACY = 3,
    SD_FONT_RANGE_ALL = 4,
    // xteink-pokemon: the Metalio Plus's set (297 PPI), the only one it downloads (fonts-plus.json).
    SD_FONT_RANGE_PLUS = 5,
    SD_FONT_SIZE_RANGE_COUNT
  };
  // Legacy persisted values for the old Tight / Normal / Wide line-spacing setting.
  enum LINE_COMPRESSION { TIGHT = 0, NORMAL = 1, WIDE = 2, LINE_COMPRESSION_COUNT };
  enum PARAGRAPH_ALIGNMENT {
    JUSTIFIED = 0,
    LEFT_ALIGN = 1,
    CENTER_ALIGN = 2,
    RIGHT_ALIGN = 3,
    BOOK_STYLE = 4,
    PARAGRAPH_ALIGNMENT_COUNT
  };

  // Auto-sleep timeout options (in minutes)
  enum SLEEP_TIMEOUT {
    SLEEP_1_MIN = 0,
    SLEEP_5_MIN = 1,
    SLEEP_10_MIN = 2,
    SLEEP_15_MIN = 3,
    SLEEP_30_MIN = 4,
    SLEEP_TIMEOUT_COUNT
  };

  // E-ink refresh frequency (pages between full refreshes)
  enum REFRESH_FREQUENCY {
    REFRESH_1 = 0,
    REFRESH_5 = 1,
    REFRESH_10 = 2,
    REFRESH_15 = 3,
    REFRESH_30 = 4,
    REFRESH_NEVER = 5,
    // xteink-pokemon: appended so saved values keep their meaning; listed after 1 page in Settings.
    REFRESH_2 = 6,
    REFRESH_3 = 7,
    REFRESH_FREQUENCY_COUNT
  };

  enum FILE_BROWSER_DISPLAY {
    FILE_BROWSER_DISPLAY_1_LINE = 0,
    FILE_BROWSER_DISPLAY_2_LINES = 1,
    FILE_BROWSER_DISPLAY_COUNT
  };

  // Short power button press actions
  enum SHORT_PWRBTN {
    IGNORE = 0,
    SLEEP = 1,
    PAGE_TURN = 2,
    FORCE_REFRESH = 3,
    TOGGLE_FONT = 4,
    TOGGLE_GUIDE_DOTS = 5,
    TOGGLE_FOCUS_READING = 6,
    TOGGLE_BOOKMARK = 7,
    SYNC_PROGRESS = 8,
    MARK_FINISHED = 9,
    READING_STATS = 10,
    SCREENSHOT = 11,
    CYCLE_PAGE_TURN = 12,
    FILE_TRANSFER = 13,
    TOGGLE_TILT_PAGE_TURN = 14,
    TOGGLE_DARK_MODE = 15,
    FOOTNOTES = 16,
    FILE_BROWSER = 17,
    CALIBRE_WIRELESS = 18,
    JOIN_NETWORK = 19,
    CREATE_HOTSPOT = 20,
    CREATE_CLIPPING = 21,
    LOOKUP_WORD = 22,
    // Values 23-26 are already persisted by the X4 Pro Home-key feature.
    // Keep Quick Actions separate so existing Home-key mappings retain their meaning.
    TOGGLE_HOME_BUTTON_IN_READER = 26,
    QUICK_ACTIONS = 27,
    TOGGLE_FRONTLIGHT = 28,
    TOGGLE_TOUCHSCREEN = 29,
    // Appended after the X4 Pro and Quick Actions values so existing settings
    // files continue to mean exactly the same thing.
    QUICK_LOCK = 30,
    // Shortcut values are persisted. Append new actions; never reuse removed
    // raw values or they can silently change an existing binding's behavior.
    PREVIOUS_PAGE = 31,
    NEARBY_POSITION_SYNC = 32,
    LIBRARY = 33,
    // Power-only choices. Keep SLEEP=1 as the existing Sleep/Wake setting.
    SLEEP_ONLY = 34,
    WAKE_ONLY = 35,
    HOME_READER = 36,
    BACK_HOME = 37,
    SELECT_CHAPTER = 38,
    ROTATE_FLIP = 39,
    TOGGLE_PAGE_TURN_GESTURES = 40,
    // xteink-pokemon: a quarter turn of the reading page, for the Metalio Plus's front keys and the power button
    // (the side buttons have their own SIDE_ROTATE_* values).
    ROTATE_CW = 41,
    ROTATE_CCW = 42,
    SHORT_PWRBTN_COUNT
  };

  // Power + Up side-button chord actions. Keep this order aligned with
  // ButtonShortcutController::ChordAction because the runtime casts the
  // persisted value to that enum.
  enum POWER_CHORD_ACTION {
    CHORD_SCREENSHOT = 0,
    CHORD_QUICK_LOCK = 1,
    // Values 2 and 3 were removed Next Page and Previous Page actions. Keep
    // them unused so an interim settings file cannot remap them to another action.
    CHORD_DISABLED = 4,
    CHORD_SLEEP = 5,
    CHORD_PAGE_TURN = 6,
    CHORD_TOGGLE_BOOKMARK = 7,
    CHORD_READING_STATS = 8,
    CHORD_MARK_FINISHED = 9,
    CHORD_FORCE_REFRESH = 10,
    CHORD_TOGGLE_FONT = 11,
    CHORD_TOGGLE_GUIDE_DOTS = 12,
    CHORD_TOGGLE_FOCUS_READING = 13,
    CHORD_CYCLE_PAGE_TURN = 14,
    CHORD_SYNC_PROGRESS = 15,
    CHORD_FILE_TRANSFER = 16,
    CHORD_CALIBRE_WIRELESS = 17,
    CHORD_JOIN_NETWORK = 18,
    CHORD_CREATE_HOTSPOT = 19,
    CHORD_TOGGLE_DARK_MODE = 20,
    CHORD_FOOTNOTES = 21,
    CHORD_FILE_BROWSER = 22,
    CHORD_CREATE_CLIPPING = 23,
    CHORD_LOOKUP_WORD = 24,
    CHORD_TOGGLE_HOME_BUTTON = 25,
    CHORD_QUICK_ACTIONS = 26,
    CHORD_TOGGLE_FRONTLIGHT = 27,
    CHORD_TOGGLE_TOUCHSCREEN = 28,
    CHORD_PREVIOUS_PAGE = 29,
    CHORD_NEARBY_POSITION_SYNC = 30,
    CHORD_LIBRARY = 31,
    CHORD_HOME_READER = 32,
    CHORD_BACK_HOME = 33,
    CHORD_SELECT_CHAPTER = 34,
    CHORD_ROTATE_FLIP = 35,
    CHORD_TOGGLE_PAGE_TURN_GESTURES = 36,
    POWER_CHORD_ACTION_COUNT
  };

  // Home-key shortcuts reuse power-button actions where possible. Keep the
  // dedicated values stable because they are persisted in settings.bin.
  enum HOME_BUTTON_ACTION {
    HOME_BUTTON_BACK_HOME = 23,
    HOME_BUTTON_TOGGLE_FRONTLIGHT = 24,
    HOME_BUTTON_READER_MENU = 25,
    HOME_BUTTON_ACTION_COUNT = 26
  };

  static constexpr uint8_t QUICK_ACTION_SLOT_ACTION_COUNT = 23;

  // Legacy Hide Battery % values (migration only)
  enum HIDE_BATTERY_PERCENTAGE { HIDE_NEVER = 0, HIDE_READER = 1, HIDE_ALWAYS = 2, HIDE_BATTERY_PERCENTAGE_COUNT };

  // Page turn button long press behavior
  enum LONG_PRESS_BUTTON_BEHAVIOR {
    OFF = 0,
    CHAPTER_SKIP = 1,
    ORIENTATION_CHANGE = 2,
    FONT_SIZE_CHANGE = 3,
    ORIENTATION_FLIP = 4,
    LONG_PRESS_BUTTON_BEHAVIOR_COUNT
  };

  // UI Theme. Raw values are persisted in settings; keep existing values stable.
  enum UI_THEME {
    CLASSIC = 0,
    LYRA = 1,
    LYRA_3_COVERS = 2,
    ROUNDEDRAFF = 3,
    LYRA_CAROUSEL = 4,
    MINIMAL = 5,
    DASHBOARD = 6,
    COVER_GRID = 7,
    UI_THEME_COUNT = 8
  };
  enum RECENT_BOOKS_VIEW { RECENT_BOOKS_LIST = 0, RECENT_BOOKS_GRID = 1, RECENT_BOOKS_VIEW_COUNT };

  // Image rendering in EPUB reader
  enum IMAGE_RENDERING { IMAGES_DISPLAY = 0, IMAGES_PLACEHOLDER = 1, IMAGES_SUPPRESS = 2, IMAGE_RENDERING_COUNT };
  enum PAGE_TURN_GESTURE {
    TAP_AND_SWIPE = 0,
    TAP_ONLY = 1,
    SWIPE_ONLY = 2,
    INVERTED_TAP = 3,
    PAGE_TURN_GESTURE_DISABLED = 4,
    PAGE_TURN_GESTURE_COUNT
  };

  enum INDEXING_METHOD { INDEXING_INCREMENTAL = 0, INDEXING_FULL_SECTION = 1, INDEXING_METHOD_COUNT };
  static uint8_t defaultIndexingMethod();

  enum TILT_PAGE_TURN { TILT_OFF = 0, TILT_ON = 1, TILT_PAGE_TURN_COUNT };
  enum TILT_PAGE_TURN_DIRECTION {
    TILT_LEFT_RIGHT = 0,
    TILT_LEFT_RIGHT_INVERTED = 1,
    TILT_FORWARD_BACK = 2,
    TILT_FORWARD_BACK_INVERTED = 3,
    TILT_PAGE_TURN_DIRECTION_COUNT
  };

  // Long-press Confirm (menu button) quick action in reader
  enum LONG_PRESS_MENU_ACTION {
    LONG_MENU_OFF = 0,
    LONG_MENU_SLEEP = 1,
    LONG_MENU_CHANGE_FONT = 2,
    LONG_MENU_TOGGLE_GUIDE_DOTS = 3,
    LONG_MENU_TOGGLE_FOCUS = 4,
    LONG_MENU_TOGGLE_BOOKMARK = 5,
    LONG_MENU_REFRESH_SCREEN = 6,
    LONG_MENU_SYNC_PROGRESS = 7,
    LONG_MENU_MARK_FINISHED = 8,
    LONG_MENU_READING_STATS = 9,
    LONG_MENU_SCREENSHOT = 10,
    LONG_MENU_CYCLE_PAGE_TURN = 11,
    LONG_MENU_FILE_TRANSFER = 12,
    LONG_MENU_TOGGLE_TILT_PAGE_TURN = 13,
    LONG_MENU_TOGGLE_DARK_MODE = 14,
    LONG_MENU_FOOTNOTES = 15,
    LONG_MENU_FILE_BROWSER = 16,
    LONG_MENU_CALIBRE_WIRELESS = 17,
    LONG_MENU_JOIN_NETWORK = 18,
    LONG_MENU_CREATE_HOTSPOT = 19,
    LONG_MENU_CREATE_CLIPPING = 20,
    LONG_MENU_LOOKUP_WORD = 21,
    // Appended: values are persisted in settings.bin.
    LONG_MENU_QUICK_ACTIONS = 22,
    LONG_MENU_QUICK_LOCK = 23,
    LONG_MENU_LIBRARY = 24,
    LONG_MENU_HOME_READER = 25,
    LONG_MENU_BACK_HOME = 26,
    LONG_MENU_SELECT_CHAPTER = 27,
    LONG_MENU_ROTATE_FLIP = 28,
    LONG_MENU_TOGGLE_PAGE_TURN_GESTURES = 29,
    LONG_PRESS_MENU_ACTION_COUNT
  };

  // Clipping storage mode
  enum CLIPPING_STORAGE : uint8_t { SINGLE_FILE = 0, PER_BOOK = 1, CLIPPING_STORAGE_COUNT };
  // Clip selector navigation scheme
  enum CLIP_NAV_MODE : uint8_t { LINE_AWARE = 0, WORD_BY_WORD = 1, CLIP_NAV_MODE_COUNT };
  // Annotation underline visibility
  enum ANNOTATION_VISIBILITY : uint8_t { ANNOT_VISIBLE = 0, ANNOT_HIDDEN = 1, ANNOTATION_VISIBILITY_COUNT };

  enum QUICK_RESUME_SLEEP_SCREEN {
    QUICK_RESUME_NEVER = 0,
    QUICK_RESUME_AFTER_TIMEOUT = 1,
    QUICK_RESUME_SLEEP_SCREEN_COUNT
  };

  // UI scale for list-style screens: sizes list fonts and row heights
  // together so touch targets grow uniformly.
  enum UI_SCALE { UI_SCALE_SMALL = 0, UI_SCALE_LARGE = 1, UI_SCALE_COUNT };
  static uint8_t defaultUiScale();

  // Sleep screen settings
  uint8_t sleepScreen = DARK;
  // Night mode: inverted output polarity, applied to every activity per render
  // by ActivityManager. Quick Resume preserves it; other sleep screens remain normal.
  uint8_t screenInverted = 0;
  // Dark Mode Schedule (src/DarkModeScheduler.h): local minutes since midnight.
  uint8_t darkModeScheduleEnabled = 0;
  uint16_t darkModeOnAt = 22 * 60;
  uint16_t darkModeOffAt = 7 * 60;
  // The last switch time applied: saved with screenInverted, so a change by hand holds until the next one.
  uint64_t darkModeAppliedBoundary = 0;
  // Sleep screen cover mode settings
  uint8_t sleepScreenCoverMode = FIT;
  // Sleep screen cover filter
  uint8_t sleepScreenCoverFilter = NO_FILTER;
  // Status bar settings (statusBar retained for migration only)
  uint8_t statusBar = FULL;
  uint8_t statusBarChapterPageCount = 1;
  uint8_t statusBarBookProgressPercentage = 1;
  uint8_t statusBarBookPercentageFormat = BOOK_PERCENTAGE_WHOLE;
  uint8_t stablePageNumbers = 0;
  uint8_t statusBarProgressBar = HIDE_PROGRESS;
  uint8_t statusBarProgressBarThickness = PROGRESS_BAR_NORMAL;
  uint8_t statusBarTitle = CHAPTER_TITLE;
  uint8_t statusBarTimeLeft = TIME_LEFT_HIDE;
  uint8_t statusBarBattery = 1;
  uint8_t xtcStatusBarMode = XTC_STATUS_BAR_HIDE;
  uint8_t displayStatusBarTextSize = 0;  // Global header status strip, independent of reader text.
  uint8_t statusBarTextSize = 0;         // Small (Inter 8), Medium (Inter 10), Large (Inter 12).
  ReaderStatusBarConfig topReaderStatusBar{};
  ReaderStatusBarConfig bottomReaderStatusBar = [] {
    ReaderStatusBarConfig config;
    config.slots = {ReaderStatusBarItem::Battery,
                    ReaderStatusBarItem::Empty,
                    ReaderStatusBarItem::Empty,
                    ReaderStatusBarItem::TitleChapter,
                    ReaderStatusBarItem::ChapterPageCount,
                    ReaderStatusBarItem::BookProgressPercentage,
                    ReaderStatusBarItem::Empty};
    return config;
  }();
  uint8_t legacyXtcTopUsesBottom = 0;
  DisplayStatusBarConfig displayStatusBar;
  // Clock visibility mode (requires an RTC-backed clock).
  uint8_t hideClock = HIDE_CLOCK_ALWAYS;
  // Clock UTC offset in quarter-hour steps, biased by 48 so it fits in uint8_t.
  // Value 48 = UTC+0, 0 = UTC-12:00, 104 = UTC+14:00.
  // Quarter-hour granularity supports oddball zones like Nepal (+5:45) and Chatham (+12:45).
  uint8_t clockUtcOffsetQ = 48;
  // Clock display format: 0 = 24-hour, 1 = 12-hour
  uint8_t clockFormat = 0;
  // Date display format. Values match HalClock::DateFormat; 0 preserves the existing "Jan 01, 2026" default.
  uint8_t dateFormat = DATE_FORMAT_MONTH_DAY_YEAR_LONG;
  // Separator for numeric dates. Text-based date formats do not use it.
  uint8_t dateSeparator = DATE_SEPARATOR_SLASH;
  // Set once an NTP sync succeeds. Used to skip re-syncing on every WiFi connect.
  // Resetting to 0 (e.g. via the web UI) forces a re-sync on next WiFi connect.
  uint8_t clockHasBeenSynced = 0;
  // Set once an NTP sync writes both date and time. Kept separate so older
  // time-only syncs do not unlock date display with stale RTC date registers.
  uint8_t clockDateHasBeenSynced = 0;
  // Text rendering settings
  uint8_t extraParagraphSpacing = 1;
  uint8_t paragraphIndentation = 0;  // ParagraphIndent.h, PLAN 241
  uint8_t textAntiAliasing = 1;
  uint8_t twoToneTextAA = 0;
  uint8_t textDarkness = 0;
  uint8_t ruledLines = 0;
  uint8_t autoFitLineSpacing = 0;  // PLAN 242, EPUB and TXT
  // Touch screen reader zones/gestures on boards with a touch controller.
  // Shortcut-only pause; keep the saved tap/swipe choices unchanged.
  uint8_t disablePageTurnGestures = 0;
  uint8_t pageTurnGesture = TAP_AND_SWIPE;
  uint8_t previousPageGesture = TAP_AND_SWIPE;
  uint8_t customBootscreenEnabled = 1;
  uint8_t tapToHideStatusBar = 1;
  uint8_t longPressTime = 0;      // tens of ms, 0 = each key's own (src/util/PressTiming.h), PLAN 240
  uint8_t homeDoubleTapTime = 0;  // the same for the Home key's second tap
  uint8_t tapZoneLayout = 0;  // tap_zones::Layout (src/util/TapZones.h), PLAN 239
  // Disables all touchscreen input while a reader is active. Reader menus temporarily override this.
  uint8_t disableReaderTouchscreen = 0;
  enum WordHoldAction : uint8_t { WORD_HOLD_LOOKUP, WORD_HOLD_CLIP, WORD_HOLD_ASK };
  // Only used by the per-book setting.
  static constexpr uint8_t WORD_HOLD_USE_GLOBAL = 3;
  // xteink-pokemon: a held word shows the selection toolbar (look up, highlight, Ask AI) by default.
  uint8_t wordHoldAction = WORD_HOLD_ASK;
  // Which actions a held word offers (src/util/WordHoldActions.h), PLAN 255. One stays on: keepWordHoldAction().
  uint8_t wordHoldLookup = 1;
  uint8_t wordHoldHighlight = 1;
  uint8_t wordHoldAskAi = 1;
  // Available only on multi-touch hardware; defaults on for pinch font resizing.
  uint8_t pinchFontResizeEnabled = 1;
  // Two-finger twist rotates the reader screen. Multi-touch hardware only.
  uint8_t twoFingerRotationEnabled = 1;
  // Configurable two-finger swipes. A non-empty action may be assigned to one direction only.
  uint8_t twoFingerSwipeUp = TWO_FINGER_SWIPE_NOT_SET;
  uint8_t twoFingerSwipeDown = TWO_FINGER_SWIPE_NOT_SET;
  uint8_t twoFingerSwipeLeft = TWO_FINGER_SWIPE_NOT_SET;
  uint8_t twoFingerSwipeRight = TWO_FINGER_SWIPE_NOT_SET;
  // One-finger slides along the screen edges. These can share action choices.
  uint8_t leftEdgeUp = TWO_FINGER_SWIPE_NOT_SET;
  uint8_t leftEdgeDown = TWO_FINGER_SWIPE_NOT_SET;
  uint8_t rightEdgeUp = TWO_FINGER_SWIPE_NOT_SET;
  uint8_t rightEdgeDown = TWO_FINGER_SWIPE_NOT_SET;
  // Short power button action behaviour
  uint8_t shortPwrBtn = IGNORE;
  // Long power button action behaviour
  uint8_t longPwrBtn = SLEEP;
  // Power + Up shortcut action. Disabled by default so the established
  // Power + Down screenshot chord remains screenshot-only.
  uint8_t powerChordAction = CHORD_DISABLED;
  // Up + Down shortcut action. On touch hardware, while the reader touchscreen
  // is disabled, this chord instead opens Settings as the recovery route.
  uint8_t sideButtonChordAction = CHORD_DISABLED;
  // X4 Pro capacitive Home-key actions. Values below SHORT_PWRBTN_COUNT map
  // directly to the matching power-button shortcut action.
  uint8_t homeButtonTapAction = HOME_BUTTON_BACK_HOME;
  uint8_t homeButtonDoubleTapAction = HOME_BUTTON_TOGGLE_FRONTLIGHT;
  uint8_t homeButtonLongPressAction = HOME_BUTTON_READER_MENU;
  // Home-key devices can lock the capacitive Home key while a reader page is
  // active. Reader menus temporarily override this without changing the value.
  uint8_t homeButtonInReaderEnabled = 1;
  // EPUB reading orientation settings
  // 0 = portrait (default), 1 = landscape clockwise, 2 = inverted, 3 = landscape counter-clockwise
  uint8_t orientation = PORTRAIT;
  // Legacy layouts are retained for migration only.
  uint8_t frontButtonLayout = BACK_CONFIRM_LEFT_RIGHT;
  uint8_t sideButtonLayout = PREV_NEXT;
  uint8_t frontButtonOrientationAware = FRONT_ORIENTATION_AWARE_OFF;
  uint8_t menuNavigation = MENU_NAV_DIRECTIONAL;
  uint8_t sideButtonOrientationAware = 0;
  // Legacy shared side-button long action, retained for migration only.
  uint8_t sideButtonLongPress = SIDE_LONG_CHAPTER_SKIP;
  uint8_t sideButtonUpShort = PREVIOUS_PAGE;
  uint8_t sideButtonUpLong = SIDE_PREVIOUS_CHAPTER;
  uint8_t sideButtonDownShort = PAGE_TURN;
  uint8_t sideButtonDownLong = SIDE_NEXT_CHAPTER;
  // Front button remap (logical -> hardware)
  // Used by MappedInputManager to translate logical buttons into physical front buttons.
  uint8_t frontButtonBack = FRONT_HW_BACK;
  uint8_t frontButtonConfirm = FRONT_HW_CONFIRM;
  uint8_t frontButtonLeft = FRONT_HW_LEFT;
  uint8_t frontButtonRight = FRONT_HW_RIGHT;
  // Reader-specific front button remap (overrides system mapping while in reader activities).
  // readerFrontButtonsEnabled = 0 means the reader uses the system mapping above.
  uint8_t readerFrontButtonsEnabled = 0;
  uint8_t readerFrontButtonBack = FRONT_HW_BACK;
  uint8_t readerFrontButtonConfirm = FRONT_HW_CONFIRM;
  uint8_t readerFrontButtonLeft = FRONT_HW_LEFT;
  uint8_t readerFrontButtonRight = FRONT_HW_RIGHT;
  // Reader font settings
  uint8_t fontFamily = NOTOSANS;
  // The physical reader size selected by the user. Built-in and SD-card font
  // families resolve this to their closest available file.
  uint8_t readerFontPointSize = 14;
  // Transient compatibility state for JSON settings written before fontSize
  // stored a point size. SdCardFontSystem resolves it once the family catalog
  // is available, then persists readerFontPointSize.
  uint8_t legacySdFontSizeStep = UINT8_MAX;
  uint8_t sdFontSizeRange = SD_FONT_RANGE_TINY;
  uint8_t lineSpacing = NORMAL;  // migration only; new saves use lineHeightPercent
  uint8_t lineHeightPercent = 100;
  uint8_t wordSpacing = 0;
  uint8_t characterSpacing = 5;  // 0..10 represents -5..+5; each step is half a pixel.
  uint8_t paragraphAlignment = JUSTIFIED;
  // Auto-sleep timeout setting (default 10 minutes). Legacy sleepTimeout enum values are migration-only.
  uint8_t sleepTimeoutMinutes = 10;
  // Photo slideshow: seconds between images, Fit/Crop display mode, and
  // whether to shuffle the image order instead of showing it sorted.
  uint16_t slideshowIntervalSeconds = 300;
  uint8_t slideshowScaleMode = SLIDESHOW_FIT;
  uint8_t slideshowRandomOrder = 0;
  // Quarter-dBm ceiling; 0 preserves the driver's default transmit power.
  uint8_t wifiTransmitPower = 0;
  // E-ink refresh frequency (default 15 pages)
  uint8_t refreshFrequency = REFRESH_15;
  uint8_t hyphenationEnabled = 0;

  // Reader screen margins. Legacy single-axis settings initialize both values.
  uint8_t screenMarginVertical = 5;
  uint8_t screenMarginHorizontal = 5;
  // Show EPUB publisher pagebreak labels in the reader margin when present.
  uint8_t publisherPageNumbers = 0;
  // OPDS browser settings
  char opdsServerUrl[128] = "";
  char opdsUsername[64] = "";
  char opdsPassword[64] = "";
  // OPDS download destination (empty = SD root). Edited from the OPDS server list.
  char opdsDownloadFolder[64] = "";
  // Nearby file receive destination (empty = SD root).
  char nearbyReceiveFolder[64] = "";
  // Legacy Hide Battery % choice, read only to migrate into per-bar battery styles.
  uint8_t hideBatteryPercentage = HIDE_NEVER;
  // Long-press page turn button behavior
  uint8_t longPressButtonBehavior = OFF;  // Legacy binary migration only.
  uint8_t frontButtonLeftLong = IGNORE;
  uint8_t frontButtonRightLong = IGNORE;
  // CrossInk's UI theme: only read from old settings files (there is one look now).
  uint8_t uiTheme = LYRA;
#if defined(CROSSINK_ENABLE_POKEMON)
  // Show the companion card on the Today tab. Training continues when hidden.
  uint8_t pokemonHomeScreen = 1;
  // Play each move's animation in battle before the turn's result.
  uint8_t pokemonBattleAnimations = 1;
#endif
#if CROSSINK_BLUETOOTH
  // Bluetooth controllers / page turners (Settings > System > Bluetooth).
  uint8_t bluetoothEnabled = 0;
#endif
  // xteink-pokemon: Settings > System > Wi-Fi. Off blocks every start of the radio (src/WifiControl.h).
  uint8_t wifiRadioEnabled = 1;
#if CROSSINK_TTS
  // xteink-pokemon (Metalio Plus): read aloud in the reader (src/audio/ReadAloudService.h), edited from the reader
  // drawer's Read Aloud Settings. readaloud::VoiceChoice, VoiceSize, an index into audiobook::PLAYBACK_SPEEDS
  // (0.75x..2x, 1 = 1x) and readaloud::HighlightStyle.
  uint8_t readAloudVoice = 0;      // Auto: by the book's language
  uint8_t readAloudVoiceSize = 0;  // S
  uint8_t readAloudSpeed = 1;
  uint8_t readAloudHighlight = 0;  // underline
#endif
#if CROSSINK_DESK
  // Desk mode: a sleep (power button, idle timeout) opens Desk instead (its battery loop on
  // battery) - for a reader kept on a desk.
  uint8_t deskOnSleep = 0;
  // Settings > System > Desk (kept here so they are saved, and shown on the web settings page).
  uint8_t deskTempUnit = 0;        // 0 °C, 1 °F
  // xteink-pokemon (Metalio Plus): how long the standby lasts before the unit powers off: 0 = immediately (no
  // standby), 1 = 5 min, 2 = 10, 3 = 15, 4 = 20, 5 = 30 min (as the vendor), 6 = 2 h, 7 = 8 h, 8 = never (saved as
  // "plusStandbyOff" since 2.5.4; the old "plusStandbyPowerOff" 0-3 = 30 min / 2 h / 8 h / never is moved over at
  // load). Inside the standby Power wakes the reader in about a second; after a power-off it cold-boots. Default
  // 10 min (owner, 2026-12-08: 30 min still costs battery).
  static constexpr uint8_t PLUS_STANDBY_OFF_DEFAULT = 2;
  static constexpr uint8_t PLUS_STANDBY_OFF_30MIN = 5;
  static constexpr uint8_t PLUS_STANDBY_OFF_COUNT = 9;
  uint8_t plusStandbyPowerOff = PLUS_STANDBY_OFF_DEFAULT;
  // plusStandbyPowerOff in seconds: 0 = never, PLUS_STANDBY_OFF_NOW_S = immediately (no standby). Test builds with
  // CROSSINK_PLUS_POWEROFF_TEST use minutes for the short choices.
  static constexpr uint32_t PLUS_STANDBY_OFF_NOW_S = 0xFFFFFFFFu;
  uint32_t plusStandbyPowerOffSeconds() const;
  // xteink-pokemon (Metalio Plus): speaker volume in percent (steps of 10), read aloud and the voice assistant.
  uint8_t plusSpeakerVolume = 70;
  // xteink-pokemon (Metalio Plus): what the two side keys do in a book: 0 = turn pages (the side-button settings
  // apply), 1 = speaker volume up/down (ReaderButtonShortcuts).
  uint8_t plusSideButtons = 0;
  // xteink-pokemon (Metalio Plus): the two touch keys below the panel, SHORT_PWRBTN actions for a tap and a hold
  // (src/platform/PlusFrontKeys). Previous page is Back outside a book.
  uint8_t plusFrontLeftTap = PREVIOUS_PAGE;
  uint8_t plusFrontLeftHold = BACK_HOME;
  uint8_t plusFrontRightTap = PAGE_TURN;
  uint8_t plusFrontRightHold = TOGGLE_FRONTLIGHT;
  // xteink-pokemon (Metalio Plus): a buzz of the motor when a touch begins on the panel or a front key is pressed:
  // 0 off, 1 weak, 2 medium, 3 strong (src/platform/PlusHaptics).
  uint8_t plusHaptics = 1;
  // xteink-pokemon (Metalio Plus): turn the book with the device (accelerometer, HalTiltSensor): 0 off, 1 on.
  uint8_t plusAutoRotate = 0;
  // xteink-pokemon (Metalio Plus): the new page comes in as a wipe across the page on a turn (src/platform/PlusPageWipe):
  // 0 off, 1 on.
  uint8_t plusPageAnimation = 1;
  // xteink-pokemon (Metalio Plus): a new screen sweeps across the screen as it comes up (src/platform/PlusScreenWipe):
  // 0 off (default until seen on a unit, owner 2026-12-18), 1 top to bottom (was "on" in 2.16.0), 2 diagonal from the
  // top-left corner, 3 right to left.
  uint8_t plusScreenAnimation = 0;
  // xteink-pokemon: the Metalio Plus's AI key (BOOT, GPIO61): 1 opens the voice assistant from any screen, 0 keeps it
  // as Confirm (owner, 2026-12-06).
  uint8_t plusAiKey = 1;
  // xteink-pokemon (Metalio Plus): the standby after Power: 0 light sleep (Power wakes in about a second, as before),
  // 1 deep sleep (lower drain; each wake is a fresh boot). HalPowerManager::setPlusDeepStandby.
  uint8_t plusStandbyDeep = 0;
  // xteink-pokemon (Metalio Plus): lower the CPU clock after a second without input (0 off, the default; 1 on),
  // HalPowerManager::setPlusCpuSaving and lib/PlusPower/PlusCpuPolicy.h.
  uint8_t plusCpuSaving = 0;
  char deskCity[48] = "";          // weather place by name; empty = locate by IP
  uint8_t deskAirQuality = 1;      // AQI / PM2.5 on the weather card
  char deskPcAddress[64] = "";     // PC agent "host:port"; empty = find it by mDNS
  uint8_t deskPhotoSource = 0;     // 0 SD card (Photo Slideshow's folder), 1 the PC agent
  uint8_t deskNightMode = 1;       // quiet hours: fewer redraws, no weather
  uint8_t deskNightStart = 23;     // hour (local)
  uint8_t deskNightEnd = 6;        // hour (local)
  uint8_t deskBatteryWeather = 1;  // weather on battery: 0 every 30 min, 1 60 min, 2 120 min
  // Readers with a frontlight: while the light is on, Desk stays awake on battery (no battery
  // saver), since the light's PWM stops in sleep.
  uint8_t deskLightAwake = 0;
  uint8_t deskShowCalendar = 1;  // pages after the clock
  uint8_t deskShowPc = 0;  // off by default (owner 2026-12-17): most readers have no PC agent sending data
  uint8_t deskShowPhoto = 1;
  uint8_t deskShowPomodoro = 1;
  uint8_t deskReadingStrip = 1;    // main page: the book open last (and the next reminder) under the weather
  uint8_t deskClockFace = 0;       // main page's clock: desk::ClockFace (0 digits, 1 dial, 2 cards, 3 segments, 4 calendar)
  uint8_t deskShowAgenda = 1;      // tasks and events; shows nothing until there is a list or a calendar
  char deskCalendarUrl[320] = "";  // a calendar's https address. A secret: never logged, never shown whole
#endif
  // Settings > System feature switches (see FeatureToggles.h).
  uint8_t slideshowEnabled = 1;
#if defined(CROSSINK_ENABLE_POKEMON)
  uint8_t pokemonGameEnabled = 1;
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  // On by default (owner's choice, 2026-12-08), like the Pokemon game; a saved "off" stays off.
  uint8_t vanQuyenEnabled = 1;
  // The game's orientation: 0 auto (the tilt sensor where it turns screens, else the reader's orientation),
  // 1 portrait, 2 landscape. The sleep screen stays portrait.
  uint8_t vanQuyenOrientation = 0;
  // The cultivator's look (PLAN 199): 0 male, 1 female. Only the art changes (files named "<base>-nu"; the male art
  // stands in while the card has no female set).
  uint8_t vanQuyenLook = 0;
#endif
#if defined(CROSSINK_ENABLE_LUA_APPS)
  uint8_t applicationsEnabled = 1;
#endif
  uint8_t swapLibraryFileBrowser = 0;  // unused since CrossInk's themes left; kept for the settings layout
  // Recently Opened layout in Library; keep the original raw values for older settings.
  uint8_t recentBooksView = RECENT_BOOKS_LIST;
  // CrossInk's UI scale: unused (sizes come from the device), kept for the settings layout.
  uint8_t uiScale = defaultUiScale();
  // Sunlight fading compensation
  uint8_t fadingFix = 0;
  static bool fadingFixSupported();
  // Quick-return from footnotes when a footnote shortcut is active.
  uint8_t pwrBtnFootnoteBack = 1;
  // Use book's embedded CSS styles for EPUB rendering (1 = enabled, 0 = disabled)
  uint8_t embeddedStyle = 1;
  uint8_t publisherFonts = 1;
  // EPUB section indexing policy. The current chapter keeps its active build.
  uint8_t indexingMethod = defaultIndexingMethod();
  // Focus Reading - emphasizes the first part of words with bold
  uint8_t focusReadingEnabled = 0;
  // Guide Dots - places a middle dot between words to guide the eye
  uint8_t guideReadingEnabled = 0;
  // Per-book EPUB render mode runtime value. This is intentionally not saved as a global setting.
  uint8_t epubRenderMode = 0;
  // SD card font family name, including optional range suffix (empty = use built-in fontFamily)
  char sdFontFamilyName[64] = "";
  // Global dictionary SD-card font (empty = use the reader font).
  char dictionarySdFontFamilyName[64] = "";
  // Zero follows the active reader size.
  uint8_t dictionaryFontPointSize = 0;
  uint8_t pluginsEnabled = 0;
  uint8_t pluginHubPromptHidden = 0;
  // Show hidden files/directories (starting with '.') in the file browser (0 = hidden, 1 = show)
  uint8_t showHiddenFiles = 0;
  // Prefer embedded EPUB titles/authors in Library; disable for filename-only scans.
  uint8_t libraryUseMetadata = 1;
  // xteink-pokemon: read the card again after every restart (0 = only after changes the reader knows of, or Rescan
  // books). Off by default: with 11,000 books even an unchanged card takes a while on the X3 / X4.
  uint8_t libraryRescanAtStartup = 0;
  // xteink-pokemon: readers without touch, Settings > Controls > Key style. 0 = Classic (Left/Right change tab, Up/Down
  // move), 1 = New (front keys move, side keys page, a held side key changes tab). See DeviceCapabilities.h.
  uint8_t buttonKeyStyle = 0;
  // xteink-pokemon: Library tab layout. 0 = by device (touch readers: covers in a grid; button readers: a list of
  // titles, since the X3 / X4 rarely have the memory for covers), 1 = grid, 2 = list.
  uint8_t libraryView = 0;
  // xteink-pokemon: Today tab layout. 0 = the cards, 1 = Carousel (recent books' covers, PLAN 53).
  uint8_t homeStyle = 0;
  // xteink-pokemon: Settings > Display > Tab bar (owner, 2026-12-17). Which optional icons the tab bar shows (1 =
  // shown); Today, Library and Apps always show. Settings can leave the bar only where the pull-down panel opens it
  // (touch readers with a frontlight, InkTheme.cpp settingsTabOptional). A game switched off leaves the bar anyway.
  uint8_t tabPokemon = 1;
  uint8_t tabVanQuyen = 1;
  uint8_t tabPhoto = 0;  // off by default (owner, 2026-12-17): the slideshow opens from Apps
  uint8_t tabSettings = 1;
  // xteink-pokemon (PLAN 183): Settings > Display > Carousel style. The line under the covers (on / off), the
  // reader's note (up to 200 characters), what shows without a note (0 = a quote, 1 = nothing) and how often the
  // quote changes (0 = every day, 1 = never).
  uint8_t carouselLine = 1;
  char carouselNote[608] = "";
  uint8_t carouselNoNote = 0;
  uint8_t quoteChange = 0;
  // xteink-pokemon: Settings > Display > UI text size. 0 = default, 1 = small (every UI text a size down, PLAN 177;
  // the reader, Lua apps and screens still on UI_10 / UI_12 keep theirs).
  uint8_t uiTextSize = 0;
  uint8_t librarySortMethod = 4;
  uint8_t librarySortDescending = 1;
  uint8_t libraryListExpanded = 1;
  uint8_t libraryShowSeries = 1;
  uint8_t libraryShowGenre = 1;
  uint8_t libraryShowEpub = 1;
  uint8_t libraryShowXtc = 1;
  uint8_t libraryShowTxt = 1;
  uint8_t libraryShowMarkdown = 1;
  uint8_t libraryHideFinishedBooks = 0;
  // Hide file extensions in the file browser right-side value column (0 = show, 1 = hide)
  uint8_t hideFileExtension = 0;
  // File browser display row style (0 = one-line theme list, 1 = two-line compact display)
  uint8_t fileBrowserDisplay = FILE_BROWSER_DISPLAY_1_LINE;
  // Remove a book from the Recent Books list when its End-of-Book screen is reached (0 = off, 1 = on)
  uint8_t removeReadBooksFromRecents = 0;
  // Move epub to /Read/ folder on SD card when marked as finished (0 = disabled, 1 = enabled)
  uint8_t moveFinishedToReadFolder = 0;
  // Automatically write a dated global reading-stats backup before sleep when an RTC is available (0 = off, 1 = on).
  uint8_t autoBackupStats = 1;
  // xteink-pokemon: lay out the books being read while the reader sleeps on a charger (src/util/ChargingLayout.h).
  uint8_t layOutWhileCharging = 0;
  // Idle threshold for reading stats, stored in 10-second units to fit uint8_t.
  uint8_t readingIdleTimeThresholdUnits = 30;
  // Image rendering mode in EPUB reader
  uint8_t imageRendering = IMAGES_DISPLAY;
  uint8_t imageGrayscale = 1;
  // Long-press Confirm (menu button) quick action in reader (0 = off)
  uint8_t longPressMenuAction = LONG_MENU_OFF;
  // Long-press Back quick action in reader (defaults to the historical file browser shortcut)
  uint8_t longPressBackAction = LONG_MENU_FILE_BROWSER;
  // Five reusable reader commands and their single owning shortcut. Keep these
  // adjacent so old settings files simply retain their default-initialized tail.
  uint8_t quickActionSlots[5] = {IGNORE, IGNORE, IGNORE, IGNORE, IGNORE};
  uint8_t quickActionsTrigger = 0;
  // xteink-pokemon: the swipe-down panel's hidden tiles, one bit per QuickTileKind (touch readers).
  uint8_t quickPanelHidden = 0;
  // xteink-pokemon: hyphenation leaves headings (h1-h6) alone.
  uint8_t wholeHeadings = 0;
  // xteink-pokemon: untried ways of driving the panel, one bit each (src/util/PanelTrials.h); hidden, all off.
  uint8_t panelTrials = 0;
  // Tilt-based page turning on devices with a supported IMU (X3 and Sticky).
  uint8_t tiltPageTurn = TILT_OFF;
  uint8_t tiltPageTurnDirection = TILT_LEFT_RIGHT;
  uint8_t tiltNextPageOnly = 0;
  uint8_t tiltSensitivity = TiltSensitivity::NORMAL;
  // Frontlight quick-panel state (boards with FREEINK_CAP_FRONTLIGHT, e.g. X4
  // Pro). Applied at boot, edited only from the frontlight panel; persisted as
  // category-less entries so they stay out of the Settings screen. Writes are
  // debounced by the panel (saved once on exit), not per slider tick.
  uint8_t frontlightBrightness = 60;
  uint8_t frontlightWarmth = 50;  // 0 = cool .. 100 = warm
  uint8_t frontlightOn = 0;
#if FREEINK_DEVICE_PICCO
  enum class SlideSwitchAction : uint8_t { Light, NightMode, TouchControls, TiltPageTurn };
  uint8_t slideSwitchAction = static_cast<uint8_t>(SlideSwitchAction::Light);
#endif
  // When enabled, restore a previously-on light after sleep. A previous off
  // state falls through to a complete schedule.
  uint8_t frontlightRestoreOnWake = 1;
  // Daily wake-only schedule, in local minutes since midnight.
  // An unset endpoint keeps the schedule inactive; its value is retained while
  // the schedule toggle is off so it can be re-enabled without re-entry.
  uint8_t frontlightScheduleEnabled = 0;
  uint16_t frontlightScheduleStart = 0xFFFF;
  uint16_t frontlightScheduleEnd = 0xFFFF;
  // Language setting (Language enum index, default 0 = EN)
  char filenameFallbackFont[64] = "";  // Folder name under /.crossink/languages/fonts; empty disables fallback.
  // xteink-pokemon: the menus' font, a family of /.fonts (src/UiFontSystem.h); empty = the built-in one.
  char uiFontFamily[64] = "";
  char languageCode[32] = "EN";        // Preferred identity survives temporary English fallback.
  uint64_t languageCacheGeneration = 0;
  // Enabled keyboard layouts. Zero derives a default from the UI language;
  // non-zero bits follow KeyboardLayoutSet::ALL table order.
  uint16_t keyboardLayouts = 0;
  // Custom KOReader sync device display name. Empty means use the hardware default.
  char deviceName[21] = "";
  // Quick Resume: keep current content visible with moon icon instead of showing a static sleep screen.
  uint8_t quickResumeSleepScreen = QUICK_RESUME_NEVER;
  // Word of the day on the book-card sleep screens: a word from the book's dictionary lookup history (off by default).
  uint8_t sleepWordOfDay = 0;
  // xteink-pokemon (PLAN 166): each word the dictionary knew goes to /Vocabulary.txt as a JSON line (off by default).
  uint8_t saveVocabulary = 0;
  // Master switch for automatic reading statistics; Time Left pace remains independent.
  uint8_t trackReadingStats = 1;

  ~CrossPointSettings() = default;

  static constexpr uint16_t POWER_BUTTON_LONG_PRESS_MS = press_timing::POWER_LONG_PRESS_MS;
  static constexpr uint16_t POWER_BUTTON_WAKE_SHORT_MS = 10;
  static constexpr uint16_t POWER_BUTTON_WAKE_LONG_MS = POWER_BUTTON_LONG_PRESS_MS;
  static constexpr uint8_t MIN_SLEEP_TIMEOUT_MINUTES = 1;
  static constexpr uint8_t SLEEP_TIMEOUT_NEVER_MINUTES = 31;
  static constexpr uint8_t MAX_SLEEP_TIMEOUT_MINUTES = SLEEP_TIMEOUT_NEVER_MINUTES;
  static constexpr uint16_t MIN_SLIDESHOW_INTERVAL_SECONDS = 10;
  static constexpr uint16_t MAX_SLIDESHOW_INTERVAL_SECONDS = 600;
  static constexpr uint8_t SD_FONT_MAX_SIZE_STEPS = 8;
  static constexpr uint8_t MIN_READER_FONT_POINT_SIZE = 8;
  static constexpr uint8_t MIN_LINE_HEIGHT_PERCENT = 70;
  static constexpr uint8_t MAX_LINE_HEIGHT_PERCENT = 200;
  static constexpr uint8_t LINE_HEIGHT_PERCENT_STEP = 1;
  static constexpr uint8_t MIN_SCREEN_MARGIN = 5;
  static constexpr uint8_t MAX_SCREEN_MARGIN = 150;
  static constexpr uint8_t SCREEN_MARGIN_SMALL_STEP = 1;
  static constexpr uint8_t SCREEN_MARGIN_LARGE_STEP = 5;
  static constexpr uint8_t MAX_WORD_SPACING = WordSpacing::MAX_VALUE;
  static void formatWordSpacingSlider(int value, char* buffer, size_t length);
  static constexpr uint8_t MAX_CHARACTER_SPACING = 10;
  static int8_t characterSpacingLevel(uint8_t value) {
    return static_cast<int8_t>(std::min<uint8_t>(value, MAX_CHARACTER_SPACING)) - 5;
  }
  static void formatCharacterSpacing(int value, char* buffer, size_t length);
  static constexpr uint16_t DEFAULT_READING_IDLE_TIME_THRESHOLD_SECONDS = 5 * 60;
  static constexpr uint16_t MIN_READING_IDLE_TIME_THRESHOLD_SECONDS = 30;
  static constexpr uint16_t MAX_READING_IDLE_TIME_THRESHOLD_SECONDS = 10 * 60;
  static constexpr uint8_t READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS = 10;
  static constexpr uint8_t MIN_READING_IDLE_TIME_THRESHOLD_UNITS =
      MIN_READING_IDLE_TIME_THRESHOLD_SECONDS / READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS;
  static constexpr uint8_t MAX_READING_IDLE_TIME_THRESHOLD_UNITS =
      MAX_READING_IDLE_TIME_THRESHOLD_SECONDS / READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS;
  static constexpr size_t MIN_DEVICE_NAME_LENGTH = 2;
  static constexpr size_t MAX_DEVICE_NAME_LENGTH = sizeof(deviceName) - 1;

  uint16_t getPowerButtonWakeDuration() const {
    return shortPowerPressWakes() ? POWER_BUTTON_WAKE_SHORT_MS : POWER_BUTTON_WAKE_LONG_MS;
  }

  bool shortPowerPressWakes() const { return shortPwrBtn == SLEEP || shortPwrBtn == WAKE_ONLY; }

  // "Sleep opens Desk" owns the power button: a short press sleeps (Desk takes that sleep), a
  // long one sleeps for real. Its own actions are hidden in Settings while it is on. Returns
  // true when it changed a setting.
  bool applyDeskPowerButton() {
#if CROSSINK_DESK
    if (!deskOnSleep || (shortPwrBtn == SLEEP && longPwrBtn == SLEEP)) return false;
    shortPwrBtn = SLEEP;
    longPwrBtn = SLEEP;
    return true;
#else
    return false;
#endif
  }
  bool deskOwnsPowerButton() const {
#if CROSSINK_DESK
    return deskOnSleep != 0;
#else
    return false;
#endif
  }

  bool usesQuickResumeSleep(bool fromTimeout) const {
    return sleepScreen == QUICK_RESUME || (fromTimeout && quickResumeSleepScreen == QUICK_RESUME_AFTER_TIMEOUT);
  }

  bool shouldTrackReadingStats() const { return trackReadingStats != 0; }
  static const char* getDefaultDeviceName();
  const char* getEffectiveDeviceName() const;
  uint16_t getReadingIdleTimeThresholdSeconds() const;

  // Callback to resolve SD card font IDs. Set by SdCardFontSystem::begin().
  // Returns font ID or 0 if not found.
  using SdFontIdResolver = int (*)(void* ctx, const char* familyName, uint8_t pointSize);
  SdFontIdResolver sdFontIdResolver = nullptr;
  void* sdFontResolverCtx = nullptr;

  uint16_t getPowerButtonDuration() const { return getPowerButtonWakeDuration(); }
  // Waking from sleep and turning off without a card keep POWER_BUTTON_LONG_PRESS_MS: they run before the settings.
  uint16_t getPowerButtonLongPressDuration() const {
    return press_timing::longPress(longPressTime, press_timing::POWER_LONG_PRESS_MS);
  }
  uint16_t getReaderButtonLongPressDuration() const {
    return press_timing::longPress(longPressTime, press_timing::READER_KEY_LONG_PRESS_MS);
  }
  uint16_t getReaderBackLongPressDuration() const {
    return press_timing::longPress(longPressTime, press_timing::READER_BACK_LONG_PRESS_MS);
  }
  uint16_t getHomeKeyDoubleTapDuration() const { return press_timing::doubleTap(homeDoubleTapTime); }
  static uint8_t getActiveReaderFontSizeCount();
  static uint8_t getStoredReaderFontSize(FONT_SIZE size);
  static uint8_t getReaderFontPointSize(FONT_SIZE size);
  static uint8_t getSdFontRangePointSize(uint8_t range, uint8_t step);
  static bool isSdFontPointSizeAllowedForRange(uint8_t pointSize, uint8_t range);
  FONT_SIZE getEffectiveReaderFontSize() const;
  uint8_t getSdFontTargetPointSize() const;
  bool changeReaderFontSize(bool larger, FontSizeStepMode mode = FontSizeStepMode::Wrap);
  int getReaderFontId() const;
  int getBuiltInReaderFontId() const;

  // If count_only is true, returns the number of settings items that would be written.
  uint8_t writeSettings(HalFile& file, bool count_only = false) const;

  bool saveToFile() const;
  bool loadFromFile();
 private:
  // The snapshot last read or written (CRC-32 of its JSON); guarded by storeMutex. saveToFile() skips the card when
  // nothing changed: writing the file took ~0.9 s on the X4 Pro on every tab change out of Settings (2026-12-17).
  mutable uint32_t lastSavedCrc = 0;
  mutable bool lastSavedCrcValid = false;
  uint32_t snapshotCrc() const;

 public:
  static const char* getFilePath() { return "/.crosspoint/crossink-settings.json"; }
  void toJson(JsonDocument& doc) const;
  bool fromJson(JsonVariantConst doc, bool importingCrossPoint = false);

  static bool parseReaderStatusBars(JsonVariantConst json, ReaderStatusBarsPayload& config);
  ReaderStatusBarConfig readerStatusBar(ReaderStatusBarPosition position) const;
  void setReaderStatusBar(ReaderStatusBarPosition position, const ReaderStatusBarConfig& config);
  ReaderRenderSpec readerRenderSpec(uint16_t viewportWidth, uint16_t viewportHeight,
                                    EpubRenderMode renderMode = EpubRenderMode::CrossInkDefault) const;

  static void validateFrontButtonMapping(CrossPointSettings& settings);
  static void validateReaderFrontButtonMapping(CrossPointSettings& settings);
  static bool isTwoFingerSwipeActionAvailable(uint8_t action, bool frontlightPresent, bool hasColorTemperature);
  static bool normalizeTwoFingerSwipeActions(CrossPointSettings& settings,
                                             uint8_t CrossPointSettings::* editedField = nullptr);
  uint8_t wordHoldActions() const;  // the wordHold switches as a word_hold mask
  // One of the wordHold switches stays on: when a change left none, they go back to `before` (0: all on). True then.
  static bool keepWordHoldAction(CrossPointSettings& settings, uint8_t before = 0);
  static uint8_t sleepTimeoutEnumToMinutes(uint8_t legacyValue);
  static uint8_t sleepScreenStorageToMode(uint8_t storedValue);
  static uint8_t sleepScreenModeToStorage(uint8_t mode);
  static uint8_t legacyLineSpacingToPercent(uint8_t legacyValue, uint8_t fontFamily, bool sdFontSelected);
  static uint8_t clampedLineHeightPercent(uint8_t value);
  static uint8_t readingIdleTimeThresholdUnitsForSeconds(uint16_t seconds);
  static uint16_t readingIdleTimeThresholdSecondsForUnits(uint8_t units);
#ifdef SIMULATOR
  static bool verifySleepTimeoutMigrationContract();
  static bool verifySleepScreenMigrationContract();
#endif

 private:
  bool loadFromBinaryFile();
  bool migrateLanguageBinaryFile();

 public:
  float getReaderLineCompression() const;
  unsigned long getSleepTimeoutMs() const;
  static bool isRefreshNeverAvailable();
  int getRefreshFrequency() const;
};

// Helper macro to access settings
#define SETTINGS CrossPointSettings::getInstance()
