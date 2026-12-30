#include "SettingsActivity.h"

#include <BoardConfig.h>
#include <GfxRenderer.h>
#include <HalGPIO.h>
#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <WiFi.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>

#include "AboutActivity.h"
#include "AppCapabilities.h"
#include "AppVersion.h"
#include "BackupStatsActivity.h"
#include "BluetoothActivity.h"
#if CROSSINK_AI
#include "activities/ai/AiSettingsActivity.h"
#endif
#if CROSSINK_TTS
#include "activities/reader/ReadAloudSettingsActivity.h"
#endif
#include "ButtonRemapActivity.h"
#include "ClearCacheActivity.h"
#include "ClockOffsetActivity.h"
#include "ClockSyncActivity.h"
#include "PlusBatteryActivity.h"
#if CROSSINK_DESK && CROSSINK_REMINDERS
#include "activities/desk/RemindersActivity.h"
#endif
#include "PlusHeadsetActivity.h"
#if CROSSINK_DESK
#include "activities/desk/DeskAgendaService.h"
#endif
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "DeviceCapabilities.h"
#include "FilenameFontSystem.h"
#include "FontSelectionActivity.h"
#include "HyphenationManagerActivity.h"
#include "util/PluginEvents.h"
#if CROSSINK_SCALABLE_FONTS
#include "TtfRenderOptionsActivity.h"
#endif
#include "AssetDownloadActivity.h"
#include "FrontlightTimePickerActivity.h"
#include "KOReaderSettingsActivity.h"
#include "KeyboardLayoutsActivity.h"
#include "MappedInputManager.h"
#include "OpdsServerListActivity.h"
#include "QuickActions.h"
#include "QuickActionsActivity.h"
#include "QuickPanelTilesActivity.h"
#include "QuoteDownloadActivity.h"
#include "ReleaseNotesActivity.h"
#include "activities/home/WelcomeActivity.h"
#include "ScreenCalibrationActivity.h"
#include "SdCardFontSystem.h"
#include "SdFirmwareUpdateActivity.h"
#include "SettingsList.h"
#include "SilentRestart.h"
#include "StatusBarSettingsActivity.h"
#include "util/QuoteLine.h"
#include "util/Quotes.h"
#include "activities/network/WifiSelectionActivity.h"
#include "activities/plugins/PluginCatalogActivity.h"
#include "activities/reader/GlobalReadingStats.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/IntervalSelectionActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "activities/util/OptionSelectionActivity.h"
#include "components/CompactHeader.h"
#include <InkUi.h>

#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "components/icons/frontlightHeaderIcons.h"
#include "fontIds.h"
#include "network/HotspotPassword.h"
#include "util/DictionaryRegistry.h"
#include "util/FrontlightSchedule.h"

namespace fui = freeink::ui;

namespace {
constexpr int16_t TOUCH_TAB_BAR_HEIGHT = 50;
#if CROSSINK_SCALABLE_FONTS
StrId uiFontErrorString(const FontLoadError error) {
  switch (error) {
    case FontLoadError::Memory:
      return StrId::STR_UI_FONT_MEMORY_ERROR;
    case FontLoadError::Unsupported:
      return StrId::STR_UI_FONT_UNSUPPORTED;
    case FontLoadError::TooLarge:
      return StrId::STR_UI_FONT_TOO_LARGE;
    case FontLoadError::InvalidFamily:
    case FontLoadError::NoFont:
      return StrId::STR_UI_FONT_FAMILY_ERROR;
    default:
      return StrId::STR_FONT_DATA_UNREADABLE;
  }
}
#endif
}  // namespace

const StrId SettingsActivity::categoryNames[categoryCount] = {StrId::STR_CAT_DISPLAY,     StrId::STR_CAT_READER,
                                                              StrId::STR_CAT_CONTROLS,    StrId::STR_CAT_CONNECTIONS,
                                                              StrId::STR_CAT_APPS,        StrId::STR_CAT_SYSTEM};

namespace {
constexpr int systemVersionFooterSideMargin = 20;
constexpr int systemVersionFooterBottomInset = 15;
constexpr size_t controlsParentBaseCount = 3;
constexpr size_t controlsHomeButtonCount = 4;
constexpr size_t controlsPowerMinCount = 2;
constexpr size_t controlsPowerMaxCount = 3;
constexpr size_t controlsFrontButtonCount = 7;
#if FREEINK_DEVICE_METALIO_PLUS
// xteink-pokemon: + the side-key switch, two headers and four rows for the front keys, a header and the vibration.
constexpr size_t controlsSideButtonBaseCount = 7 + 1 + 6 + 2;
#else
constexpr size_t controlsSideButtonBaseCount = 7;
#endif

void formatFrontlightScheduleTime(const uint16_t timeOfDay, char* const buf, const size_t len) {
  const FrontlightSchedule::TimeOfDay time = FrontlightSchedule::timeOfDayFromMinutes(timeOfDay);
  snprintf(buf, len, "%u:%02u %s", static_cast<unsigned>(time.hour12), static_cast<unsigned>(time.minute),
           I18N.get(time.isPm ? StrId::STR_PM : StrId::STR_AM));
}

bool isDarkScheduleTime(const SettingInfo& setting) {
  return setting.value16Ptr == &CrossPointSettings::darkModeOnAt ||
         setting.value16Ptr == &CrossPointSettings::darkModeOffAt;
}

const char* settingsHeaderTitle(const bool fileBrowser) {
  return fileBrowser ? tr(STR_FILE_BROWSER_SETTINGS) : tr(STR_SETTINGS_TITLE);
}

bool useLandscapeTouchLayout(const GfxRenderer& renderer) {
  // Layout is an app capability decision, not a live GT911 probe or SDK board
  // profile result. The simulator supplies touch through its own device
  // profile, while firmware can construct Settings during touch reinitialization.
#if CROSSINK_APP_CAP_TOUCH
  return renderer.getScreenWidth() > renderer.getScreenHeight();
#else
  return false;
#endif
}

uint8_t enumDisplayIndexForRawValue(const SettingInfo& setting, uint8_t rawValue) {
  if (setting.enumRawValues.empty()) {
    return rawValue;
  }

  auto it = std::find(setting.enumRawValues.begin(), setting.enumRawValues.end(), rawValue);
  if (it == setting.enumRawValues.end()) {
    return 0;
  }
  return static_cast<uint8_t>(std::distance(setting.enumRawValues.begin(), it));
}

uint8_t enumRawValueForDisplayIndex(const SettingInfo& setting, uint8_t displayIndex) {
  if (setting.enumRawValues.empty()) {
    return displayIndex;
  }
  if (displayIndex >= setting.enumRawValues.size()) {
    return setting.enumRawValues.front();
  }
  return setting.enumRawValues[displayIndex];
}

void drawCenteredTextLine(const GfxRenderer& renderer, const Rect& safe, const int y, const std::string& text) {
  const int labelWidth = renderer.getTextWidth(SMALL_FONT_ID, text.c_str());
  const int labelX = safe.x + (safe.width - labelWidth) / 2;
  renderer.drawText(SMALL_FONT_ID, labelX, y, text.c_str());
}

bool isVersionBreakChar(const char c) { return c == ' ' || c == '-' || c == '+' || c == '.' || c == '_'; }

std::string formatUtcOffset(uint8_t biasedQ) {
  if (biasedQ > 104) biasedQ = 48;
  const int totalMinutes = (static_cast<int>(biasedQ) - 48) * 15;
  const bool neg = totalMinutes < 0;
  const int absMinutes = neg ? -totalMinutes : totalMinutes;
  char buf[16];
  snprintf(buf, sizeof(buf), "UTC%c%d:%02d", neg ? '-' : '+', absMinutes / 60, absMinutes % 60);
  return buf;
}

std::string formatCompactDuration(const uint32_t seconds) {
  char buf[24];
  if (seconds < 60) {
    snprintf(buf, sizeof(buf), "%lus", static_cast<unsigned long>(seconds));
  } else if (seconds % 60 == 0) {
    snprintf(buf, sizeof(buf), "%lum", static_cast<unsigned long>(seconds / 60));
  } else {
    snprintf(buf, sizeof(buf), "%lum %lus", static_cast<unsigned long>(seconds / 60),
             static_cast<unsigned long>(seconds % 60));
  }
  return buf;
}

// Return the top of the footer so the list can reserve exactly the space drawn.
int drawSystemVersionFooter(const GfxRenderer& renderer, const ThemeMetrics& metrics) {
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const std::string label = AppVersion::versionLabel();
  const int maxWidth = safe.width - systemVersionFooterSideMargin * 2;
  const int bottomLineY = safe.y + safe.height - metrics.verticalSpacing - systemVersionFooterBottomInset;

  if (renderer.getTextWidth(SMALL_FONT_ID, label.c_str()) <= maxWidth) {
    drawCenteredTextLine(renderer, safe, bottomLineY, label);
    return bottomLineY;
  }

  size_t fallbackBreak = std::string::npos;
  size_t preferredBreak = std::string::npos;
  for (size_t i = 1; i < label.size(); i++) {
    if (!isVersionBreakChar(label[i - 1])) continue;

    const std::string firstLine = label.substr(0, i);
    if (renderer.getTextWidth(SMALL_FONT_ID, firstLine.c_str()) > maxWidth) break;

    fallbackBreak = i;
    const std::string secondLine = label.substr(i);
    if (renderer.getTextWidth(SMALL_FONT_ID, secondLine.c_str()) <= maxWidth) {
      preferredBreak = i;
    }
  }

  const size_t lineBreak = preferredBreak != std::string::npos ? preferredBreak : fallbackBreak;
  const std::string firstLine = lineBreak == std::string::npos
                                    ? renderer.truncatedText(SMALL_FONT_ID, label.c_str(), maxWidth)
                                    : label.substr(0, lineBreak);
  const std::string secondLine = lineBreak == std::string::npos
                                     ? ""
                                     : renderer.truncatedText(SMALL_FONT_ID, label.substr(lineBreak).c_str(), maxWidth);
  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  drawCenteredTextLine(renderer, safe, bottomLineY - lineHeight, firstLine);
  drawCenteredTextLine(renderer, safe, bottomLineY, secondLine);
  return bottomLineY - lineHeight;
}

std::string formatSettingValue(const SettingInfo& setting) {
  if (setting.value16Ptr == &CrossPointSettings::frontlightScheduleStart ||
      setting.value16Ptr == &CrossPointSettings::frontlightScheduleEnd) {
    const uint16_t timeOfDay = SETTINGS.*(setting.value16Ptr);
    if (SETTINGS.frontlightScheduleEnabled == 0 || !FrontlightSchedule::isTimeOfDayValid(timeOfDay)) return "--";
    char valueBuffer[16];
    formatFrontlightScheduleTime(timeOfDay, valueBuffer, sizeof(valueBuffer));
    return valueBuffer;
  }
  if (isDarkScheduleTime(setting)) {
    char valueBuffer[16];
    formatFrontlightScheduleTime(SETTINGS.*(setting.value16Ptr), valueBuffer, sizeof(valueBuffer));
    return valueBuffer;
  }
  if (setting.nameId == StrId::STR_TIME_TO_SLEEP) {
    if (SETTINGS.sleepTimeoutMinutes >= CrossPointSettings::SLEEP_TIMEOUT_NEVER_MINUTES) {
      return tr(STR_NEVER);
    }
    char valueBuffer[32];
    snprintf(valueBuffer, sizeof(valueBuffer), tr(STR_SLEEP_TIMER_VALUE_FORMAT),
             static_cast<unsigned int>(SETTINGS.*(setting.valuePtr)));
    return valueBuffer;
  }
  if (setting.valuePtr == &CrossPointSettings::lineHeightPercent) {
    return std::to_string(SETTINGS.*(setting.valuePtr)) + "%";
  }
  if (setting.valuePtr == &CrossPointSettings::readingIdleTimeThresholdUnits) {
    return formatCompactDuration(SETTINGS.getReadingIdleTimeThresholdSeconds());
  }
  if (setting.valuePtr == &CrossPointSettings::clockUtcOffsetQ) {
    return formatUtcOffset(SETTINGS.*(setting.valuePtr));
  }
  if (setting.valuePtr == &CrossPointSettings::wordSpacing) {
    return std::to_string(WordSpacing::level(SETTINGS.wordSpacing));
  }
  if (setting.valuePtr == &CrossPointSettings::characterSpacing) {
    char value[8];
    CrossPointSettings::formatCharacterSpacing(SETTINGS.characterSpacing, value, sizeof(value));
    return value;
  }
  return std::to_string(SETTINGS.*(setting.valuePtr));
}

fui::BitmapRef swipeActionIcon(const StrId nameId) {
  switch (nameId) {
    case StrId::STR_LEFT_EDGE_UP:
    case StrId::STR_RIGHT_EDGE_UP:
      return fui::bitmapFromIcon(icon_arrow_up_24);
    case StrId::STR_LEFT_EDGE_DOWN:
    case StrId::STR_RIGHT_EDGE_DOWN:
      return fui::bitmapFromIcon(icon_arrow_down_24);
    case StrId::STR_TWO_FINGER_SWIPE_UP:
      return fui::bitmapFromIcon(icon_arrows_up_24);
    case StrId::STR_TWO_FINGER_SWIPE_DOWN:
      return fui::bitmapFromIcon(icon_arrows_down_24);
    case StrId::STR_TWO_FINGER_SWIPE_LEFT:
      return fui::bitmapFromIcon(icon_arrows_left_24);
    case StrId::STR_TWO_FINGER_SWIPE_RIGHT:
      return fui::bitmapFromIcon(icon_arrows_right_24);
    default:
      return {};
  }
}

fui::BitmapRef frontlightScheduleEndpointIcon(const SettingInfo& setting) {
  if (setting.value16Ptr == &CrossPointSettings::frontlightScheduleStart) {
    return fui::bitmapFromIcon(icon_lightbulb_28);
  }
  if (setting.value16Ptr == &CrossPointSettings::frontlightScheduleEnd) {
    return fui::bitmapFromIcon(icon_lightbulb_off_28);
  }
  return {};
}

bool isTwoFingerSwipeSetting(const uint8_t CrossPointSettings::* const valuePtr) {
  return valuePtr == &CrossPointSettings::twoFingerSwipeUp || valuePtr == &CrossPointSettings::twoFingerSwipeDown ||
         valuePtr == &CrossPointSettings::twoFingerSwipeLeft || valuePtr == &CrossPointSettings::twoFingerSwipeRight;
}

std::string trimAsciiSpaces(const std::string& value) {
  size_t start = 0;
  while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start]))) {
    start++;
  }
  size_t end = value.size();
  while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1]))) {
    end--;
  }
  return value.substr(start, end - start);
}
}  // namespace

SettingsActivity::SettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool dismissOnUpSwipe,
                                   const bool returnToParentOnClose, const View view)
    : Activity(view == View::FileBrowser ? "FileBrowserSettings" : "Settings", renderer, mappedInput),
      dismissOnUpSwipe(dismissOnUpSwipe),
      returnToParentOnClose(returnToParentOnClose),
      view(view),
      entryOrientation(renderer.getOrientation()) {}

StrId SettingsActivity::settingRowsCategory(const int categoryIndex, const SettingAction submenu) {
  switch (categoryIndex) {
    case CATEGORY_DISPLAY:
      return StrId::STR_CAT_DISPLAY;
    case CATEGORY_READER:
      return StrId::STR_CAT_READER;
    case CATEGORY_CONTROLS:
      return StrId::STR_CAT_CONTROLS;
    case CATEGORY_APPS:
#if CROSSINK_DESK
      if (submenu == SettingAction::SystemDesk) return StrId::STR_CAT_DESK;
#endif
      return StrId::STR_CAT_SYSTEM;
    default:
      return StrId::STR_CAT_SYSTEM;
  }
}

void SettingsActivity::rebuildSettingsLists() {
  settingsListStale = true;
  setCurrentSettingsForCategory();
}

// Builds only `target`, the list on screen, and frees every other one: each
// SettingInfo is 136 bytes on the C3, and all 21 lists built at once, beside
// the full list they are copied from, ran the X3 out of RAM with Bluetooth on.
void SettingsActivity::buildSettingsList(std::vector<SettingInfo>* const target) {
  for (std::vector<SettingInfo>* list :
       {&displaySettings, &displaySleepSettings, &displayFrontlightSettings, &displayCarouselSettings, &displayTabBarSettings, &readerSettings, &readerFontSettings,
        &readerPageLayoutSettings, &readerScreenMarginSettings, &controlsSettings, &controlsPowerSettings,
        &controlsHomeButtonSettings, &controlsFrontButtonSettings, &controlsSideButtonSettings,
        &controlsTapsGesturesSettings, &controlsTwoFingerSwipeSettings, &controlsEdgeGestureSettings,
        &controlsTiltSettings, &connectionsSettings, &appsSettings, &systemSettings, &systemDeviceSettings,
        &systemDateTimeSettings, &systemPowerSettings, &systemUpdatesSettings, &systemFilesCacheSettings,
        &systemDeskSettings, &fileBrowserSettings, &systemReadingStatsSettings, &systemGlobalStatsSettings}) {
    std::vector<SettingInfo>().swap(*list);
  }
  builtSettings = target;
  settingsListStale = false;

  if (target == &fileBrowserSettings) {
    fileBrowserSettings = buildFileBrowserSettingsList(getBaseSettingsList(StrId::STR_CAT_SYSTEM));
    return;
  }

  // Pick up any fonts uploaded/deleted over the web server since the last
  // reader activity ran — otherwise the font-family picker shows stale list.
  const bool needsFonts = activeSubmenu == SettingAction::ReaderFontOptions;
  if (needsFonts) sdFontSystem.refreshIfDirty();

  dictionaryRegistry.refreshIfDirty();
  const auto allSettings = getSettingsList(needsFonts ? &sdFontSystem.registry() : nullptr, &dictionaryRegistry,
                                           settingRowsCategory(selectedCategoryIndex, activeSubmenu));
  if (target == &displaySettings) displaySettings = buildGroupedDisplaySettingsList(allSettings);
#ifndef SIMULATOR
  if (!CrossPointSettings::fadingFixSupported()) {
    displaySettings.erase(
        std::remove_if(displaySettings.begin(), displaySettings.end(),
                       [](const SettingInfo& setting) { return setting.valuePtr == &CrossPointSettings::fadingFix; }),
        displaySettings.end());
  }
#endif
  if (target == &displaySleepSettings) displaySleepSettings = buildDisplaySleepSettingsList(allSettings);
  if (target == &displayFrontlightSettings) displayFrontlightSettings = buildDisplayFrontlightSettingsList(allSettings);
  if (target == &displayCarouselSettings) displayCarouselSettings = buildDisplayCarouselSettingsList(allSettings);
  if (target == &displayTabBarSettings) {
    displayTabBarSettings = buildDisplayTabBarSettingsList(allSettings, settingsTabOptional());
  }
  if (target == &readerSettings) readerSettings = buildReaderSettingsParentList(allSettings);
  if (target == &readerFontSettings) readerFontSettings = buildReaderFontSettingsList(allSettings);
#if CROSSINK_SCALABLE_FONTS
  if (needsFonts && sdFontSystem.isScalableFamily(SETTINGS.sdFontFamilyName)) {
    const auto fontSize =
        std::find_if(readerFontSettings.begin(), readerFontSettings.end(),
                     [](const SettingInfo& setting) { return setting.nameId == StrId::STR_FONT_SIZE; });
    const auto insertAt = fontSize == readerFontSettings.end() ? readerFontSettings.end() : std::next(fontSize);
    readerFontSettings.insert(insertAt, SettingInfo::Action(StrId::STR_TTF_RENDERING, SettingAction::TtfRendering));
  }
#endif
  if (target == &readerPageLayoutSettings) readerPageLayoutSettings = buildReaderPageLayoutSettingsList(allSettings);
  if (target == &readerScreenMarginSettings) {
    readerScreenMarginSettings = buildReaderScreenMarginSettingsList(allSettings);
  }
  if (target == &systemSettings) systemSettings = buildSystemSettingsParentList(allSettings);
  if (target == &systemDeviceSettings) systemDeviceSettings = buildSystemDeviceSettingsList(allSettings);
  if (target == &systemDateTimeSettings) systemDateTimeSettings = buildSystemDateTimeSettingsList(allSettings);
  if (target == &systemPowerSettings) systemPowerSettings = buildSystemPowerSettingsList(allSettings);
  if (target == &systemUpdatesSettings) systemUpdatesSettings = buildSystemUpdatesSettingsList(allSettings);
  if (target == &systemFilesCacheSettings) systemFilesCacheSettings = buildSystemFilesCacheSettingsList(allSettings);
  if (target == &connectionsSettings) connectionsSettings = buildConnectionsSettingsList(allSettings);
  if (target == &appsSettings) appsSettings = buildAppsSettingsList(allSettings);
  if (target == &controlsTiltSettings) controlsTiltSettings = buildControlsTiltSettingsList(allSettings);
#if CROSSINK_DESK
  if (target == &systemDeskSettings) systemDeskSettings = buildSystemDeskSettingsList(allSettings);
#endif
  if (target == &systemReadingStatsSettings) {
    systemReadingStatsSettings = buildSystemReadingStatsSettingsList(allSettings);
  }
  if (target == &systemGlobalStatsSettings) systemGlobalStatsSettings = buildSystemGlobalStatsSettingsList(allSettings);
  if (target == &controlsSettings) controlsSettings = buildControlsSettingsParentList(allSettings);
  if (target == &controlsPowerSettings) controlsPowerSettings = buildControlsPowerSettingsList(allSettings);
  if (target == &controlsHomeButtonSettings) {
    controlsHomeButtonSettings = buildControlsHomeButtonSettingsList(allSettings);
  }
  if (target == &controlsTapsGesturesSettings) {
    controlsTapsGesturesSettings = buildControlsTapsGesturesSettingsList(allSettings);
  }
  if (target == &controlsTwoFingerSwipeSettings) {
    controlsTwoFingerSwipeSettings = buildControlsTwoFingerSwipeSettingsList(allSettings);
  }
  if (target == &controlsEdgeGestureSettings) {
    controlsEdgeGestureSettings = buildControlsEdgeGestureSettingsList(allSettings);
  }
  const size_t expectedSideButtonCount =
      controlsSideButtonBaseCount + (hasSideButtonChordSetting(allSettings) ? 1u : 0u);
  const bool hasTiltSettings = hasSettingByName(allSettings, StrId::STR_TILT_PAGE_TURN) ||
                               hasSettingByName(allSettings, StrId::STR_TILT_PAGE_TURN_DIRECTION) ||
                               hasSettingByName(allSettings, StrId::STR_TILT_SENSITIVITY) ||
                               hasSettingByName(allSettings, StrId::STR_TILT_NEXT_PAGE_ONLY);
#if CROSSINK_APP_CAP_TOUCH
  if (target == &controlsFrontButtonSettings) {
    controlsFrontButtonSettings = buildControlsFrontButtonSettingsList(allSettings);
  }
  if (target == &controlsSideButtonSettings) {
    controlsSideButtonSettings = buildControlsSideButtonSettingsList(allSettings);
  }

  // Front Buttons and Menu Navigation are both absent from touch-device menus.
  const size_t expectedControlsCount = controlsParentBaseCount + SLIDE_SWITCH_SETTINGS_COUNT +
                                       // cppcheck-suppress knownConditionTrueFalse
                                       (deviceHasFrontButtons() ? 2u : 0u) + (gpio.hasHomeKey() ? 1u : 0u) +
                                       // xteink-pokemon: the tilt rows sit behind one "Tilt & rotation" row
                                       (hasTiltSettings ? 1u : 0u) +
#if FREEINK_DEVICE_METALIO_PLUS && CROSSINK_AI_VOICE
                                       1u +  // xteink-pokemon: "AI key opens the assistant"
#endif
                                       (hasSettingByName(allSettings, StrId::STR_NEXT_PAGE) ? 1u : 0u);
  const size_t expectedFrontButtonCount = deviceHasFrontButtons() ? controlsFrontButtonCount : 0u;
#else
  if (target == &controlsFrontButtonSettings) {
    controlsFrontButtonSettings = buildControlsFrontButtonSettingsList(allSettings);
  }
  if (target == &controlsSideButtonSettings) {
    controlsSideButtonSettings = buildControlsSideButtonSettingsList(allSettings);
  }

  const size_t expectedControlsCount = controlsParentBaseCount + (gpio.hasHomeKey() ? 1u : 0u) +
                                       (hasTiltSettings ? 1u : 0u) +
                                       (hasSettingByName(allSettings, StrId::STR_NEXT_PAGE) ? 1u : 0u);
  constexpr size_t expectedFrontButtonCount = controlsFrontButtonCount;
#endif
  // Only the list being shown is built: check the one that was.
  const bool countsOff = (target == &controlsSettings && controlsSettings.size() != expectedControlsCount) ||
                         (target == &controlsHomeButtonSettings && gpio.hasHomeKey() &&
                          controlsHomeButtonSettings.size() != controlsHomeButtonCount) ||
                         (target == &controlsPowerSettings && (controlsPowerSettings.size() < controlsPowerMinCount ||
                                                               controlsPowerSettings.size() > controlsPowerMaxCount)) ||
                         (target == &controlsFrontButtonSettings &&
                          controlsFrontButtonSettings.size() != expectedFrontButtonCount) ||
                         (target == &controlsSideButtonSettings &&
                          controlsSideButtonSettings.size() != expectedSideButtonCount);
  if (countsOff) {
    LOG_ERR("SET", "Unexpected controls menu count: %u entries", static_cast<uint32_t>(target->size()));
  }
}

void SettingsActivity::setCurrentSettingsForCategory() {
  // xteink-pokemon: rebuilding empties every list first; the render task must not draw the old count over an
  // emptied list (an X3 crash in renderInk, MTVAL 0x124, after the card was lost).
  std::optional<RenderLock> lock;
  if (!RenderLock::heldByCurrentTask()) lock.emplace();
  std::vector<SettingInfo>* target = &systemSettings;
  if (isFileBrowserView()) {
    target = &fileBrowserSettings;
  } else {
    switch (selectedCategoryIndex) {
      case 0:
        if (activeSubmenu == SettingAction::DisplaySleepScreen) {
          target = &displaySleepSettings;
        } else if (activeSubmenu == SettingAction::DisplayFrontlight) {
          target = &displayFrontlightSettings;
        } else if (activeSubmenu == SettingAction::DisplayCarousel) {
          target = &displayCarouselSettings;
        } else if (activeSubmenu == SettingAction::DisplayTabBar) {
          target = &displayTabBarSettings;
        } else {
          target = &displaySettings;
        }
        break;
      case 1:
        switch (activeSubmenu) {
          case SettingAction::ReaderFontOptions:
            target = &readerFontSettings;
            break;
          case SettingAction::ReaderPageLayout:
            target = &readerPageLayoutSettings;
            break;
          case SettingAction::ScreenMargin:
            target = &readerScreenMarginSettings;
            break;
          default:
            target = &readerSettings;
            break;
        }
        break;
      case 2:
        switch (activeSubmenu) {
          case SettingAction::ControlsPowerButton:
            target = &controlsPowerSettings;
            break;
          case SettingAction::ControlsHomeButton:
            target = &controlsHomeButtonSettings;
            break;
          case SettingAction::ControlsFrontButtons:
            target = &controlsFrontButtonSettings;
            break;
          case SettingAction::ControlsSideButtons:
            target = &controlsSideButtonSettings;
            break;
          case SettingAction::ControlsTapsGestures:
            target = &controlsTapsGesturesSettings;
            break;
          case SettingAction::ControlsTwoFingerSwipe:
            target = &controlsTwoFingerSwipeSettings;
            break;
          case SettingAction::ControlsEdgeGestures:
            target = &controlsEdgeGestureSettings;
            break;
          case SettingAction::ControlsTilt:
            target = &controlsTiltSettings;
            break;
          default:
            target = &controlsSettings;
            break;
        }
        break;
      case CATEGORY_CONNECTIONS:
        target = &connectionsSettings;
        break;
      case CATEGORY_APPS:
        target = activeSubmenu == SettingAction::SystemDesk ? &systemDeskSettings : &appsSettings;
        break;
      case CATEGORY_SYSTEM:
        switch (activeSubmenu) {
          case SettingAction::SystemDevice:
            target = &systemDeviceSettings;
            break;
          case SettingAction::SystemDateTime:
            target = &systemDateTimeSettings;
            break;
          case SettingAction::SystemPower:
            target = &systemPowerSettings;
            break;
          case SettingAction::SystemUpdates:
            target = &systemUpdatesSettings;
            break;
          case SettingAction::SystemFilesCache:
            target = &systemFilesCacheSettings;
            break;
          case SettingAction::SystemReadingStats:
            target = &systemReadingStatsSettings;
            break;
          case SettingAction::SystemGlobalStats:
            target = &systemGlobalStatsSettings;
            break;
          default:
            target = &systemSettings;
            break;
        }
        break;
    }
  }
  if (settingsListStale || builtSettings != target) buildSettingsList(target);
  currentSettings = target;
  settingsCount = static_cast<int>(currentSettings->size());
}

void SettingsActivity::enterCategory(int categoryIndex) {
  selectedCategoryIndex = categoryIndex;
  activeSubmenu = SettingAction::None;
  parentSubmenu = SettingAction::None;
  setCurrentSettingsForCategory();
  showSettingSelection = true;
}

StrId SettingsActivity::activeSubmenuTitleId() const {
  switch (activeSubmenu) {
    case SettingAction::DisplaySleepScreen:
      return StrId::STR_SLEEP_SCREEN;
    case SettingAction::DisplayFrontlight:
      return StrId::STR_FRONTLIGHT;
    case SettingAction::DisplayCarousel:
      return StrId::STR_CAROUSEL_STYLE;
    case SettingAction::DisplayTabBar:
      return StrId::STR_TAB_BAR;
    case SettingAction::ReaderFontOptions:
      return StrId::STR_READER_FONT_OPTIONS;
    case SettingAction::ReaderPageLayout:
      return StrId::STR_READER_PAGE_LAYOUT;
    case SettingAction::ScreenMargin:
      return StrId::STR_SCREEN_MARGIN;
    case SettingAction::ControlsPowerButton:
      return StrId::STR_POWER_BUTTON;
    case SettingAction::ControlsHomeButton:
      return StrId::STR_HOME_BUTTON;
    case SettingAction::ControlsFrontButtons:
      return StrId::STR_FRONT_BUTTONS;
    case SettingAction::ControlsSideButtons:
      return StrId::STR_SIDE_BUTTONS;
    case SettingAction::ControlsTapsGestures:
      return StrId::STR_TAPS_AND_GESTURES;
    case SettingAction::ControlsTwoFingerSwipe:
      return StrId::STR_TWO_FINGER_SWIPE;
    case SettingAction::ControlsEdgeGestures:
      return StrId::STR_EDGE_GESTURES;
    case SettingAction::ControlsTilt:
      return StrId::STR_TILT_AND_ROTATION;
    case SettingAction::SystemDevice:
      return StrId::STR_SYSTEM_DEVICE;
    case SettingAction::SystemDateTime:
      return StrId::STR_DATE_TIME;
    case SettingAction::SystemPower:
      return StrId::STR_POWER_BATTERY;
    case SettingAction::SystemUpdates:
      return StrId::STR_UPDATES;
    case SettingAction::SystemFilesCache:
      return StrId::STR_SYSTEM_FILES_CACHE;
    case SettingAction::SystemDesk:
      return StrId::STR_DESK_SETTINGS;
    case SettingAction::SystemReadingStats:
      return StrId::STR_READING_STATS;
    case SettingAction::SystemGlobalStats:
      return StrId::STR_ALL_TIME_STATS;
    default:
      return StrId::STR_NONE_OPT;
  }
}

void SettingsActivity::openSubmenu(SettingAction action) {
  parentSubmenu = activeSubmenu;
  activeSubmenu = action;
  if (action == SettingAction::ReaderFontOptions) {
    RenderLock lock;
    GUI.drawPopup(renderer, tr(STR_LOADING), true);
    rebuildSettingsLists();
  }
  setCurrentSettingsForCategory();
  selectedSettingIndex = 1;
  showSettingSelection = true;
  while (selectedSettingIndex > 0 && selectedSettingIndex <= settingsCount &&
         (*currentSettings)[selectedSettingIndex - 1].type == SettingType::SECTION_HEADER) {
    selectedSettingIndex = ButtonNavigator::nextIndex(selectedSettingIndex, settingsCount + 1);
  }
}

void SettingsActivity::closeSubmenu() {
  const SettingAction closedSubmenu = activeSubmenu;
  activeSubmenu = parentSubmenu;
  parentSubmenu = SettingAction::None;
  setCurrentSettingsForCategory();
  showSettingSelection = true;

  // Return the highlight to the row that opened the submenu.
  selectedSettingIndex = 1;
  for (int index = 0; index < settingsCount; ++index) {
    const SettingInfo& setting = (*currentSettings)[index];
    if (setting.type == SettingType::SUBMENU && setting.action == closedSubmenu) {
      selectedSettingIndex = index + 1;
      break;
    }
  }
  topIndex = followListSelection(selectedSettingIndex - 1, topIndex, visibleRows, settingsCount);
}

bool SettingsActivity::currentSettingUsesOptionMenu(const SettingInfo& setting) const {
  return setting.nameId != StrId::STR_FONT_FAMILY && setting.type == SettingType::ENUM &&
         ((settingEnumOptionCount(setting) > 2 && !inkSwitchFits(setting)) ||
          setting.valuePtr == &CrossPointSettings::menuNavigation) &&
         (setting.valuePtr != nullptr || (setting.valueGetter && setting.valueSetter));
}

void SettingsActivity::openEnumOptionPicker(const SettingInfo& setting) {
  const size_t optionCount = settingEnumOptionCount(setting);
  if (optionCount == 0) return;

  std::vector<std::string> options;
  options.reserve(optionCount);
  for (uint8_t i = 0; i < optionCount; i++) {
    options.push_back(sideButtonOptionLabel(setting, i));
  }

  uint8_t currentIndex = 0;
  if (setting.valuePtr != nullptr) {
    currentIndex = enumDisplayIndexForRawValue(setting, SETTINGS.*(setting.valuePtr));
  } else if (setting.valueGetter) {
    currentIndex = setting.valueGetter();
  }
  if (currentIndex >= optionCount) currentIndex = 0;

  const SettingInfo selectedSetting = setting;
  OptionPopup::Note note;
  if (setting.valuePtr == &CrossPointSettings::wifiTransmitPower) {
    note = {tr(STR_NOTE), tr(STR_WIFI_TRANSMIT_POWER_HELP)};
  } else if (setting.valuePtr == &CrossPointSettings::sideButtonChordAction && mappedInput.hasTouchHardware()) {
    note = {tr(STR_NOTE), tr(STR_TOUCHSCREEN_ESCAPE_HATCH_NOTE)};
  }
  optionPopup.show(
      setting.nameId, options, currentIndex,
      [this, selectedSetting](int selectedIndex) {
        if (selectedSetting.valuePtr != nullptr) {
          SETTINGS.*(selectedSetting.valuePtr) =
              enumRawValueForDisplayIndex(selectedSetting, static_cast<uint8_t>(selectedIndex));
          if (isTwoFingerSwipeSetting(selectedSetting.valuePtr)) {
            CrossPointSettings::normalizeTwoFingerSwipeActions(SETTINGS, selectedSetting.valuePtr);
          }
          QuickActions::settingChanged(SETTINGS, selectedSetting.valuePtr);
        } else if (selectedSetting.valueSetter) {
          selectedSetting.valueSetter(static_cast<uint8_t>(selectedIndex));
        }

        const bool sleepScreenChanged = selectedSetting.valuePtr == &CrossPointSettings::sleepScreen;
        const bool quickResumeTimeoutChanged = selectedSetting.valuePtr == &CrossPointSettings::quickResumeSleepScreen;
        syncQuickResumeTimeoutForSleepScreen(sleepScreenChanged, quickResumeTimeoutChanged);
        SETTINGS.saveToFile();
        rebuildSettingsLists();
        requestUpdate();
      },
      note);
  if (setting.valuePtr == &CrossPointSettings::menuNavigation) {
    menuNavigationNote.apply(optionPopup);
  }
  requestUpdate();
}

void SettingsActivity::openScreenMarginPicker(const SettingInfo& setting) {
  if (setting.valuePtr == nullptr) return;

  const SettingInfo selectedSetting = setting;
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "ScreenMarginInterval", selectedSetting.nameId, SETTINGS.*(selectedSetting.valuePtr),
          CrossPointSettings::MIN_SCREEN_MARGIN, CrossPointSettings::MAX_SCREEN_MARGIN,
          CrossPointSettings::SCREEN_MARGIN_SMALL_STEP, CrossPointSettings::SCREEN_MARGIN_LARGE_STEP,
          StrId::STR_NONE_OPT, /*readerActivity=*/false,
          /*allowPowerAsConfirm=*/false, /*ignoreInitialConfirmRelease=*/false, /*showPercentValue=*/false,
          StrId::STR_NONE_OPT, /*overrideDisabledReaderTouchscreen=*/false, /*showTouchHeaderBackButton=*/true,
          /*valueFormatter=*/nullptr, /*tapStep=*/5, /*useReaderSlider=*/true,
          selectedSetting.valuePtr == &CrossPointSettings::screenMarginVertical
              ? IntervalSelectionActivity::ReaderPreviewSetting::VerticalMargin
              : IntervalSelectionActivity::ReaderPreviewSetting::HorizontalMargin),
      [this, selectedSetting](const ActivityResult& result) {
        if (!result.isCancelled) {
          SETTINGS.*(selectedSetting.valuePtr) = static_cast<uint8_t>(std::clamp(
              std::get<IntervalResult>(result.data).value, static_cast<uint32_t>(CrossPointSettings::MIN_SCREEN_MARGIN),
              static_cast<uint32_t>(CrossPointSettings::MAX_SCREEN_MARGIN)));
          SETTINGS.saveToFile();
        }
        requestUpdate();
      });
}

void SettingsActivity::openWordSpacingPicker() {
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "WordSpacingInterval", StrId::STR_WORD_SPACING,
          WordSpacing::sliderValue(SETTINGS.wordSpacing), 0, CrossPointSettings::MAX_WORD_SPACING, 1, 1,
          StrId::STR_NONE_OPT,
          /*readerActivity=*/false, /*allowPowerAsConfirm=*/false, /*ignoreInitialConfirmRelease=*/false,
          /*showPercentValue=*/false, StrId::STR_NONE_OPT, /*overrideDisabledReaderTouchscreen=*/false,
          /*showTouchHeaderBackButton=*/true, /*valueFormatter=*/CrossPointSettings::formatWordSpacingSlider,
          /*tapStep=*/1,
          /*useReaderSlider=*/true, IntervalSelectionActivity::ReaderPreviewSetting::WordSpacing),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          SETTINGS.wordSpacing = WordSpacing::fromSlider(std::get<IntervalResult>(result.data).value);
          SETTINGS.saveToFile();
        }
        requestUpdate();
      });
}

void SettingsActivity::openCharacterSpacingPicker() {
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "CharacterSpacingInterval", StrId::STR_CHARACTER_SPACING, SETTINGS.characterSpacing, 0,
          CrossPointSettings::MAX_CHARACTER_SPACING, 1, 1, StrId::STR_NONE_OPT,
          /*readerActivity=*/false, /*allowPowerAsConfirm=*/false, /*ignoreInitialConfirmRelease=*/false,
          /*showPercentValue=*/false, StrId::STR_NONE_OPT, /*overrideDisabledReaderTouchscreen=*/false,
          /*showTouchHeaderBackButton=*/true, /*valueFormatter=*/CrossPointSettings::formatCharacterSpacing,
          /*tapStep=*/1,
          /*useReaderSlider=*/true, IntervalSelectionActivity::ReaderPreviewSetting::CharacterSpacing),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          SETTINGS.characterSpacing =
              static_cast<uint8_t>(std::clamp(std::get<IntervalResult>(result.data).value, static_cast<uint32_t>(0),
                                              static_cast<uint32_t>(CrossPointSettings::MAX_CHARACTER_SPACING)));
          SETTINGS.saveToFile();
        }
        requestUpdate();
      });
}

void SettingsActivity::openFilenameFontPicker() {
#if CROSSINK_SCALABLE_FONTS
  RenderLock lock(*this);
  optionPopup.clear();
  if (!filenameFontSystem.discover(filenameFontNames)) {
    optionPopup.show(
        StrId::STR_FILENAME_FALLBACK_FONT, {tr(STR_OK)}, 0, [this](int) { requestUpdate(); },
        OptionPopup::Note(I18N.get(uiFontErrorString(filenameFontSystem.lastError())), tr(STR_FILENAME_FONT_HINT)));
    requestUpdate();
    return;
  }
  filenameFontNames.insert(filenameFontNames.begin(), {tr(STR_NONE_OPT), FontLoadError::None});
  int selected = 0;
  for (size_t i = 1; i < filenameFontNames.size(); ++i) {
    if (filenameFontNames[i].name == SETTINGS.filenameFallbackFont) selected = static_cast<int>(i);
  }
  optionPopup.showBorrowed(
      StrId::STR_FILENAME_FALLBACK_FONT,
      OptionLabels(&filenameFontNames, filenameFontNames.size(),
                   [](const void* owner, size_t i) {
                     return (*static_cast<const std::vector<FilenameFontSystem::Family>*>(owner))[i].name.c_str();
                   }),
      selected,
      [this](int index) {
        if (index < 0 || static_cast<size_t>(index) >= filenameFontNames.size()) return;
        std::strncpy(pendingFilenameFont, index ? filenameFontNames[index].name.c_str() : "",
                     sizeof(pendingFilenameFont) - 1);
        filenameFontSelectionPending = true;
      },
      OptionPopup::Note("", tr(STR_FILENAME_FONT_HINT)));
  // At most 65 borrowed-text notes (~2 KiB), allocated once on this cold path
  // and owned/reused by the popup; too large for the render-task stack.
  std::vector<OptionPopup::Note> notes;
  notes.reserve(filenameFontNames.size());
  for (const auto& family : filenameFontNames) {
    notes.emplace_back(family.error == FontLoadError::None ? "" : I18N.get(uiFontErrorString(family.error)),
                       family.error == FontLoadError::None ? tr(STR_FILENAME_FONT_HINT) : "");
  }
  optionPopup.setOptionNotes(std::move(notes));
  requestUpdate();
#endif
}

#if CROSSINK_SCALABLE_FONTS
void SettingsActivity::openUiFontPicker() {
  RenderLock lock(*this);
  optionPopup.clear();
  uiFontSystem.listFamilies(uiFontNames);
  uiFontNames.insert(uiFontNames.begin(), {tr(STR_DEFAULT_VALUE), true});
  int selected = 0;
  for (size_t i = 1; i < uiFontNames.size(); ++i) {
    if (uiFontNames[i].name == SETTINGS.uiFontFamily) selected = static_cast<int>(i);
  }
  optionPopup.showBorrowed(
      StrId::STR_UI_FONT,
      OptionLabels(&uiFontNames, uiFontNames.size(),
                   [](const void* owner, size_t i) {
                     return (*static_cast<const std::vector<UiFontSystem::Family>*>(owner))[i].name.c_str();
                   }),
      selected,
      [this](int index) {
        if (index < 0 || static_cast<size_t>(index) >= uiFontNames.size()) return;
        std::snprintf(pendingUiFont, sizeof(pendingUiFont), "%s", index ? uiFontNames[index].name.c_str() : "");
        uiFontSelectionPending = true;
      },
      OptionPopup::Note("", tr(STR_UI_FONT_HINT)));
  std::vector<OptionPopup::Note> notes;
  notes.reserve(uiFontNames.size());
  for (const auto& family : uiFontNames) {
    notes.emplace_back(family.usable ? "" : tr(STR_UI_FONT_NO_SIZE), family.usable ? tr(STR_UI_FONT_HINT) : "");
  }
  optionPopup.setOptionNotes(std::move(notes));
  requestUpdate();
}

void SettingsActivity::applyUiFontSelection() {
  RenderLock lock(*this);
  char previous[sizeof(SETTINGS.uiFontFamily)];
  std::strcpy(previous, SETTINGS.uiFontFamily);
  if (pendingUiFont[0]) GUI.drawPopup(renderer, tr(STR_LOADING), true);
  auto error = uiFontSystem.select(renderer, pendingUiFont);
  StrId message = error == UiFontSystem::Error::Size     ? StrId::STR_UI_FONT_NO_SIZE
                  : error == UiFontSystem::Error::Memory ? StrId::STR_UI_FONT_MEMORY_ERROR
                  : error == UiFontSystem::Error::Save   ? StrId::STR_UI_FONT_SAVE_ERROR
                                                         : StrId::STR_FONT_DATA_UNREADABLE;
  if (error == UiFontSystem::Error::None) {
    std::strcpy(SETTINGS.uiFontFamily, pendingUiFont);
    if (!SETTINGS.saveToFile()) {
      message = StrId::STR_UI_FONT_SAVE_ERROR;
      error = UiFontSystem::Error::Read;
      std::strcpy(SETTINGS.uiFontFamily, previous);
      uiFontSystem.select(renderer, previous);
    }
  }
  if (error != UiFontSystem::Error::None) {
    optionPopup.show(
        StrId::STR_UI_FONT, {tr(STR_OK)}, 0, [this](int) { requestUpdate(); }, OptionPopup::Note(I18N.get(message), ""));
  }
  requestUpdate();
}
#endif

void SettingsActivity::openLanguagePicker() {
  RenderLock lock(*this);
  optionPopup.clear();
  languageCatalog.reset();
  // Fixed <3 KiB catalog, cold-path only. A failed allocation still offers
  // English and the active cache without constructing any owning label list.
  languageCatalog.init(MemoryPool::None);
  const auto status = languageCatalog ? I18N.discover(*languageCatalog.get()) : language_cache::Result::Memory;
  const bool cached = std::strcmp(I18N.getCode(), "EN") != 0;
  int currentIndex = cached ? 1 : 0;
  OptionLabels labels;
  bool duplicates = false;
  if (status == language_cache::Result::Ok) {
    for (size_t i = 0; i < languageCatalog->count; ++i) {
      if (std::strcmp(languageCatalog->code(i), I18N.getCode()) == 0) currentIndex = static_cast<int>(i);
      duplicates = duplicates || languageCatalog->disabled(i);
    }
    labels = OptionLabels(
        languageCatalog.get(), languageCatalog->count,
        [](const void* owner, size_t i) { return static_cast<const I18n::Catalog*>(owner)->name(i); },
        [](const void* owner, size_t i) { return static_cast<const I18n::Catalog*>(owner)->disabled(i); });
  } else {
    LOG_ERR("LANG", "Language picker: %s", language_cache::resultName(status));
    languageCatalog.reset();
    labels =
        OptionLabels(nullptr, cached ? 2 : 1, [](const void*, size_t i) { return i ? I18N.getName() : "English"; });
  }
  const char* note = status == language_cache::Result::Ok
                         ? (duplicates ? tr(STR_LANGUAGE_DUPLICATE) : tr(STR_LANGUAGE_APPLY_HINT))
                     : status == language_cache::Result::Memory   ? tr(STR_MEMORY_ERROR)
                     : status == language_cache::Result::TooLarge ? tr(STR_LANGUAGE_CATALOG_LIMIT)
                                                                  : tr(STR_LANGUAGE_IO_ERROR);
  optionPopup.showBorrowed(
      StrId::STR_LANGUAGE, labels, currentIndex,
      [this](int index) {
        if (index < 0) return;
        if (languageCatalog) {
          if (static_cast<size_t>(index) >= languageCatalog->count || languageCatalog->disabled(index)) return;
          languageCatalog->select(index, pendingLanguage);
        } else {
          std::strcpy(pendingLanguage.code, index ? I18N.getCode() : "EN");
          pendingLanguage.path[0] = '\0';
          pendingLanguage.generation = index ? I18N.getGeneration() : 0;
        }
        // Installation starts on the next loop, after this callback returns.
      },
      OptionPopup::Note(tr(STR_LANGUAGE), note));
  requestUpdate();
}

int SettingsActivity::languageSourceIndex(const char* code) const {
  for (size_t i = 0; languageCatalog && i < languageCatalog->count; ++i)
    if (!std::strcmp(languageCatalog->code(i), code)) return static_cast<int>(i);
  return -1;
}
void SettingsActivity::openLanguageDownloads() {
  RenderLock lock(*this);
  optionPopup.clear();
  languageCatalog.reset();
  // Reuse the same bounded offline catalog as Language to tell installed languages
  // from ones to install; online TLS/catalog RAM is acquired only after the
  // network restart that an Install row triggers.
  languageCatalog.init(MemoryPool::None);
  const auto status = languageCatalog ? I18N.discover(*languageCatalog.get()) : language_cache::Result::Memory;
  if (status != language_cache::Result::Ok) {
    LOG_ERR("LANG", "Offline Downloads catalog: %s", language_cache::resultName(status));
    languageCatalog.reset();
    languageError = status == language_cache::Result::Memory ? StrId::STR_MEMORY_ERROR : StrId::STR_LANGUAGE_IO_ERROR;
    return;
  }
  const int currentIndex = static_cast<int>(I18n::languageFromCode(I18N.getCode()));
  languageDownloadsOpen = true;
  std::snprintf(languageRuntimeNote, sizeof(languageRuntimeNote), "%s %s / %llx", tr(STR_CURRENT_VERSION),
                I18N.getCode(), static_cast<unsigned long long>(I18N.getGeneration()));
  // Rows are the firmware's own language table; the shared scratch label is
  // rebuilt per row, so no per-language storage is kept.
  optionPopup.showBorrowed(
      StrId::STR_DOWNLOAD_LANGUAGES,
      OptionLabels(
          this, getLanguageCount(),
          [](const void* owner, size_t index) {
            const auto* self = static_cast<const SettingsActivity*>(owner);
            const char* code = LANGUAGE_CODES[index];
            const char* status = index == 0                             ? tr(STR_HYPHENATION_BUILT_IN)
                                 : !std::strcmp(code, I18N.getCode())   ? tr(STR_ASSET_CURRENT)
                                 : self->languageSourceIndex(code) >= 0 ? tr(STR_INSTALLED)
                                                                        : tr(STR_HYPHENATION_INSTALL_ACTION);
            std::snprintf(self->languageDownloadLabel, sizeof(self->languageDownloadLabel), "%s (%s): %s",
                          I18N.getLanguageName(static_cast<Language>(index)), code, status);
            return static_cast<const char*>(self->languageDownloadLabel);
          },
          [](const void* owner, size_t index) {
            const auto* self = static_cast<const SettingsActivity*>(owner);
            const int source = self->languageSourceIndex(LANGUAGE_CODES[index]);
            return source >= 0 && self->languageCatalog->disabled(source);
          }),
      currentIndex,
      [this](int index) {
        languageDownloadsOpen = false;
        if (index > 0 && index < static_cast<int>(getLanguageCount())) {
          languageDownloadRow = index;
          pendingLanguageDownloadAction = true;
        }
      },
      OptionPopup::Note(languageRuntimeNote, tr(STR_LANGUAGE_APPLY_HINT)));
  optionPopup.setInertOptionIndex(0);
  optionPopup.setCancelCallback([this] { languageDownloadsOpen = false; });
  requestUpdate();
}
void SettingsActivity::startLanguageDownload() {
  {
    RenderLock lock(*this);
    optionPopup.clear();
    languageCatalog.reset();
  }
  APP_STATE.pendingOverlayResume.clear();
  if (APP_STATE.saveToFile() && SETTINGS.saveToFile()) {
    RenderLock restartLock(*this);
    silentRestartToNetwork(NetworkBootTarget::DOWNLOAD_ASSETS,
                           AssetDownloadActivity::bootPayload(AssetCatalog::Kind::Translation, languageDownloadRow));
  } else {
    LOG_ERR("ASSET", "Cannot save state before network restart");
    languageError = StrId::STR_LANGUAGE_SAVE_FAILED;
  }
}
void SettingsActivity::selectLanguageDownload() {
  const char* code = LANGUAGE_CODES[languageDownloadRow];
  const int source = languageSourceIndex(code);
  if (source < 0) {
    startLanguageDownload();  // Not installed: download and install in one step.
    return;
  }
  const bool active = !std::strcmp(code, I18N.getCode());
  RenderLock lock(*this);
  const char* choices[] = {tr(STR_ASSET_USE), tr(STR_UPDATE), tr(STR_CANCEL)};
  const int first = active ? 1 : 0;  // The active language only offers Update / Cancel.
  optionPopup.show(
      I18N.getLanguageName(static_cast<Language>(languageDownloadRow)), choices + first, 3 - first, 2 - first,
      [this, first](int choice) {
        choice += first;
        if (choice == 0)
          languageCatalog->select(languageSourceIndex(LANGUAGE_CODES[languageDownloadRow]), pendingLanguage);
        else if (choice == 1)
          pendingLanguageDownloadConnect = true;
        else
          pendingLanguageDownloads = true;
      },
      OptionPopup::Note(languageRuntimeNote, ""));
  optionPopup.setCancelCallback([this] { pendingLanguageDownloads = true; });
  requestUpdate();
}

void SettingsActivity::applyLanguage(const I18n::Option& selected) {
  if (languageRestartRequired) {
    languageError = StrId::STR_HYPHENATION_APPLY_HINT;
    return;
  }
  // Rendering also reads popup labels; retire them under its existing lock.
  {
    RenderLock lock(*this);
    optionPopup.clear();
    languageCatalog.reset();
  }
  language_cache::Installed installed;
  std::strcpy(installed.metadata.code, selected.code);
  installed.generation = selected.generation;
  {
    RenderLock lock(*this);
    GUI.drawPopup(renderer, tr(STR_LOADING));
    if (selected.path[0]) {
      const auto status = I18N.prepare(selected.path, installed);
      if (status == language_cache::Result::Unchanged) {
        requestUpdate();
        return;
      }
      if (status != language_cache::Result::Ok) {
        if (status == language_cache::Result::RestartRequired) {
          languageRestartRequired = true;
          languageError = StrId::STR_HYPHENATION_APPLY_HINT;
          return;
        }
        languageError = status == language_cache::Result::StorageUnavailable ? StrId::STR_LANGUAGE_STORAGE_UNAVAILABLE
                        : status == language_cache::Result::Memory           ? StrId::STR_MEMORY_ERROR
                        : status == language_cache::Result::Io               ? StrId::STR_LANGUAGE_IO_ERROR
                                                                             : StrId::STR_LANGUAGE_FILE_INVALID;
        return;
      }
      languageRestartRequired = true;
    }
    // The active mapping and every existing string pointer remain untouched.
    // Only a successful settings save selects this generation on the next boot.
    char previousCode[sizeof(SETTINGS.languageCode)];
    std::strcpy(previousCode, SETTINGS.languageCode);
    const uint64_t previousGeneration = SETTINGS.languageCacheGeneration;
    APP_STATE.pendingOverlayResume.clear();
    if (!APP_STATE.saveToFile()) {
      languageError = StrId::STR_LANGUAGE_SAVE_FAILED;
      return;
    }
    std::strcpy(SETTINGS.languageCode, installed.metadata.code);
    SETTINGS.languageCacheGeneration = installed.generation;
    if (!SETTINGS.saveToFile()) {
      std::strcpy(SETTINGS.languageCode, previousCode);
      SETTINGS.languageCacheGeneration = previousGeneration;
      languageError = StrId::STR_LANGUAGE_SAVE_FAILED;
      return;
    }
    silentRestart();
  }
}


void SettingsActivity::openStringEditor(const SettingInfo& setting) {
  std::string initialText;
  if (setting.stringGetter) {
    initialText = setting.stringGetter();
  } else if (setting.stringMaxLen > 0) {
    initialText = reinterpret_cast<const char*>(&SETTINGS) + setting.stringOffset;
  }
#if CROSSINK_DESK
  // A private calendar's address is as good as a password: it is typed anew, not shown.
  if (setting.nameId == StrId::STR_DESK_CALENDAR_ADDRESS) initialText.clear();
#endif
  if (setting.nameId == StrId::STR_DEVICE_NAME && initialText.empty()) {
    initialText = SETTINGS.getEffectiveDeviceName();
  }

  const size_t maxLength = setting.stringMaxLen > 0 ? setting.stringMaxLen - 1 : 0;
  const size_t minLength = setting.nameId == StrId::STR_DEVICE_NAME ? CrossPointSettings::MIN_DEVICE_NAME_LENGTH : 0;
  const bool address =
      setting.nameId == StrId::STR_DESK_PC_ADDRESS || setting.nameId == StrId::STR_DESK_CALENDAR_ADDRESS;
  const InputType inputType = address || setting.obfuscated ? InputType::Credential : InputType::Text;
  const SettingInfo selectedSetting = setting;
  startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, I18N.get(setting.nameId),
                                                                 initialText, maxLength, inputType, minLength),
                         [this, selectedSetting](const ActivityResult& result) {
                           if (result.isCancelled) {
                             requestUpdate();
                             return;
                           }

                           const auto* kb = std::get_if<KeyboardResult>(&result.data);
                           if (kb == nullptr) {
                             requestUpdate();
                             return;
                           }

                           std::string value = trimAsciiSpaces(kb->text);
                           if (selectedSetting.nameId == StrId::STR_CAROUSEL_NOTE) {
                             value.resize(quotes::noteCutBytes(value));  // PLAN 183: 200 characters
                           }
                           if (selectedSetting.nameId == StrId::STR_DEVICE_NAME &&
                               (value.length() < CrossPointSettings::MIN_DEVICE_NAME_LENGTH ||
                                value.length() > CrossPointSettings::MAX_DEVICE_NAME_LENGTH)) {
                             requestUpdate();
                             return;
                           }

                           if (selectedSetting.stringSetter) {
                             selectedSetting.stringSetter(value);
                           } else if (selectedSetting.stringMaxLen > 0) {
                             char* ptr = reinterpret_cast<char*>(&SETTINGS) + selectedSetting.stringOffset;
                             strncpy(ptr, value.c_str(), selectedSetting.stringMaxLen - 1);
                             ptr[selectedSetting.stringMaxLen - 1] = '\0';
                           }
                           SETTINGS.saveToFile();
                           requestUpdate();
                         });
}

void SettingsActivity::onEnter() {
  Activity::onEnter();
  if (touchscreenRecovery) mappedInput.setTouchscreenRecoveryOverride(true);
  inkTabHoldHandled = inkTabKeyStillHeld(mappedInput);

  // Reapply the orientation captured before the activity being replaced (for
  // example, a landscape reader) performs its normal portrait reset.
  renderer.setOrientation(entryOrientation);
  if (!isFileBrowserView()) {
    // Dictionary names and paths are needed only while the full settings tree
    // is open. Keep the catalog out of the lightweight File Browser editor.
    dictionaryRegistry.discover();
  }

  selectedCategoryIndex = isFileBrowserView() ? CATEGORY_SYSTEM : CATEGORY_DISPLAY;
  selectedSettingIndex = 0;
  activeSubmenu = SettingAction::None;
  parentSubmenu = SettingAction::None;
  if (!isFileBrowserView()) {
    preserveQuickResumeTimeoutOn =
        SETTINGS.quickResumeSleepScreen == CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT;
    quickResumeTimeoutAutoEnabled = false;
    syncQuickResumeTimeoutForSleepScreen(/*sleepScreenChanged=*/true, /*quickResumeTimeoutChanged=*/false);
  }

  rebuildSettingsLists();

  visibleRows = 1;
  topIndex = 0;

  if (deskSettingsOnly && !isFileBrowserView()) {
    // From Desk: straight to Apps & features > Desk.
    enterCategory(CATEGORY_APPS);
    openSubmenu(SettingAction::SystemDesk);
  }

  if (openLanguageDownloadsPending && !isFileBrowserView()) {
    // Land on System > Device, then show the Download Languages popup from loop().
    openLanguageDownloadsPending = false;
    enterCategory(CATEGORY_SYSTEM);
    openSubmenu(SettingAction::SystemDevice);
    pendingLanguageDownloads = true;
  }
  if (openLanguagePickerPending && !isFileBrowserView()) {
    // The getting-started guide: System > Device with the language picker open (from loop()).
    openLanguagePickerPending = false;
    enterCategory(CATEGORY_SYSTEM);
    openSubmenu(SettingAction::SystemDevice);
    pendingLanguagePicker = true;
  }

  // Trigger first update
  requestUpdate();
}

void SettingsActivity::onExit() {
  if (touchscreenRecovery) mappedInput.setTouchscreenRecoveryOverride(false);
  if (!isFileBrowserView()) {
    dictionaryRegistry.clear();
    sdFontSystem.releaseRegistry();
  }
  // Child Settings returns to the reader's panel; ordinary Settings still
  // returns Home in its usual portrait orientation.
  renderer.setOrientation(returnToParentOnClose ? entryOrientation : GfxRenderer::Orientation::Portrait);
  Activity::onExit();

  UITheme::getInstance().reload();  // Re-apply theme in case it was changed
}

void SettingsActivity::closeRootSettings() {
  SETTINGS.saveToFile();
  if (returnToParentOnClose) {
    finishToParent();
  } else {
    onGoHome();
  }
}

void SettingsActivity::finishToParent() {
  setResult(TtfRenderOptionsResult{ttfRenderingChanged});
  finish();
}

void SettingsActivity::loop() {
#if CROSSINK_SCALABLE_FONTS
  if (uiFontSelectionPending) {
    uiFontSelectionPending = false;
    applyUiFontSelection();
    return;
  }
  if (filenameFontSelectionPending) {
    filenameFontSelectionPending = false;
    RenderLock lock(*this);
    char previous[sizeof(SETTINGS.filenameFallbackFont)];
    std::strcpy(previous, SETTINGS.filenameFallbackFont);
    std::strcpy(SETTINGS.filenameFallbackFont, pendingFilenameFont);
    filenameFontSystem.invalidate();
    if (pendingFilenameFont[0]) GUI.drawPopup(renderer, tr(STR_LOADING), true);
    const bool loaded = filenameFontSystem.ensureLoaded(renderer);
    if (loaded && SETTINGS.saveToFile()) {
      // The selected font and persisted setting are ready together.
    } else {
      // Restoring the previous family resets the loader's last failure.
      const StrId error = loaded ? StrId::STR_UI_FONT_SAVE_ERROR : uiFontErrorString(filenameFontSystem.lastError());
      std::strcpy(SETTINGS.filenameFallbackFont, previous);
      filenameFontSystem.ensureLoaded(renderer);
      optionPopup.show(
          StrId::STR_FILENAME_FALLBACK_FONT, {tr(STR_OK)}, 0, [this](int) { requestUpdate(); },
          OptionPopup::Note(I18N.get(error), ""));
    }
    requestUpdate();
    return;
  }
#endif
  if (pendingLanguagePicker) {
    pendingLanguagePicker = false;
    openLanguagePicker();
    requestUpdate();
    return;
  }
  if (pendingLanguageDownloads) {
    pendingLanguageDownloads = false;
    openLanguageDownloads();
    return;
  }
  if (pendingLanguageDownloadAction) {
    pendingLanguageDownloadAction = false;
    selectLanguageDownload();
    return;
  }
  if (pendingLanguageDownloadConnect) {
    pendingLanguageDownloadConnect = false;
    startLanguageDownload();
    return;
  }
  if (pendingLanguage.code[0]) {
    const auto selected = pendingLanguage;
    pendingLanguage.code[0] = '\0';
    applyLanguage(selected);
    return;
  }
  // Defer replacing the popup callback until its previous invocation has returned.
  if (languageError != StrId::_COUNT) {
    const StrId error = languageError;
    languageError = StrId::_COUNT;
    RenderLock lock(*this);
    const StrId options[] = {languageRestartRequired ? StrId::STR_CANCEL : StrId::STR_OK, StrId::STR_OK};
    optionPopup.show(
        languageRestartRequired ? error : StrId::STR_LANGUAGE, options, languageRestartRequired ? 2 : 1, 0,
        [this](int choice) {
          if (languageRestartRequired && choice == 1) {
            RenderLock restartLock(*this);
            silentRestart();
          } else
            requestUpdate();
        },
        languageRestartRequired ? OptionPopup::Note(tr(STR_ASSET_USE), tr(STR_HYPHENATION_APPLY_HINT))
                                : OptionPopup::Note(tr(STR_LANGUAGE_INSTALL_FAILED), I18N.get(error)));
    requestUpdate();
    return;
  }
  if (languageDownloadsOpen) {
    // This popup's callbacks only queue work. Serialize its shared label scratch
    // with render/getLayout, without imposing a lock on other Settings callbacks.
    RenderLock lock(*this);
    optionPopup.handleInput(mappedInput, [this] { requestUpdate(); });
    return;
  }
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  const auto& metrics = UITheme::getInstance().getMetrics();
  (void)metrics;
  if (inkBarEditing && handleInkBarEditing()) return;
  if (handleInkInput()) return;
  if (false) {
    if (!isFileBrowserView() && activeSubmenu != SettingAction::None &&
        !(deskSettingsOnly && activeSubmenu == SettingAction::SystemDesk)) {
      closeSubmenu();
      requestUpdate();
    } else {
      closeRootSettings();
    }
    return;
  }

  bool hasChangedCategory = false;

  // Handle actions with early return
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    showSettingSelection = true;
    if (!isFileBrowserView() && selectedSettingIndex == 0) {
      enterCategory((selectedCategoryIndex < categoryCount - 1) ? (selectedCategoryIndex + 1) : 0);
      hasChangedCategory = true;
      requestUpdate();
    } else {
      toggleCurrentSetting();
      requestUpdate();
      return;
    }
  }

  if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    if (isFileBrowserView()) {
      closeRootSettings();
      return;
    }
    if (deskSettingsOnly && activeSubmenu == SettingAction::SystemDesk) {
      closeRootSettings();
      return;
    }
    if (activeSubmenu != SettingAction::None) {
      closeSubmenu();
      requestUpdate();
      return;
    }
    if (selectedSettingIndex > 0) {
      selectedSettingIndex = 0;
      showSettingSelection = true;
      requestUpdate();
    } else {
      closeRootSettings();
    }
    return;
  }

  // Swipes scroll the viewport; the selection stays put (it may scroll
  // off-screen) and button navigation pulls the view back to it.
  const auto swipe = mappedInput.wasSwipe();
#if CROSSINK_APP_CAP_TOUCH
  // Settings opened from the frontlight panel keeps its quick exit, but only
  // from the lower-edge gesture band. Ordinary upward swipes scroll the list
  // in both portrait and landscape.
  const bool dismissFromBottomEdge =
      dismissOnUpSwipe && swipe == MappedInputManager::SwipeDir::Up && mappedInput.wasBottomEdgeUpSwipe();
  if (dismissFromBottomEdge) {
#else
  if (dismissOnUpSwipe && swipe == MappedInputManager::SwipeDir::Up) {
#endif
    SETTINGS.saveToFile();
    finishToParent();
    return;
  }
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const int delta = swipe == MappedInputManager::SwipeDir::Up ? visibleRows : -visibleRows;
    const int next = scrollListBy(topIndex, delta, visibleRows, settingsCount);
    if (next != topIndex) {
      topIndex = next;
      requestUpdate();
    }
    return;
  }

  // Buttons walk the rows (1..settingsCount) and wrap around at either end (xteink-pokemon: index 0 was the old tab
  // band, which the Inkdex UI never draws; wrapping through it left no row selected going down and stuck on the
  // first row going up).
  const auto wrapRow = [this](const int index) {
    if (index < 1) return settingsCount;
    if (index > settingsCount) return 1;
    return index;
  };
  const auto moveSelection = [this, &wrapRow](int index, const bool forward) {
    if (settingsCount <= 0) return;
    index = wrapRow(index);
    for (int guard = 0; guard < settingsCount && (*currentSettings)[index - 1].type == SettingType::SECTION_HEADER;
         ++guard) {
      index = wrapRow(forward ? index + 1 : index - 1);
    }
    selectedSettingIndex = index;
    showSettingSelection = true;
    if (selectedSettingIndex == 0) {
      topIndex = 0;
    } else {
      topIndex = followListSelection(selectedSettingIndex - 1, topIndex, visibleRows, settingsCount);
    }
    requestUpdate();
  };
  const auto up = mappedInput.menuButton(MappedInputManager::Button::Up);
  const auto down = mappedInput.menuButton(MappedInputManager::Button::Down);
  const auto navigateRows = [this, &moveSelection](const bool forward) {
    moveSelection(forward ? selectedSettingIndex + 1 : selectedSettingIndex - 1, forward);
  };
  const bool classicNavigation = SETTINGS.menuNavigation == CrossPointSettings::MENU_NAV_CLASSIC;
  const auto previousButtons =
      (isFileBrowserView() || classicNavigation) ? ButtonNavigator::getPreviousButtons() : std::array{up, up};
  const auto nextButtons =
      (isFileBrowserView() || classicNavigation) ? ButtonNavigator::getNextButtons() : std::array{down, down};
  buttonNavigator.onRelease(nextButtons, [&] { navigateRows(true); });
  buttonNavigator.onRelease(previousButtons, [&] { navigateRows(false); });

  if (!isFileBrowserView()) {
    const auto changeCategory = [this, &hasChangedCategory](const bool forward) {
      hasChangedCategory = true;
      showSettingSelection = true;
      enterCategory(forward ? ButtonNavigator::nextIndex(selectedCategoryIndex, categoryCount)
                            : ButtonNavigator::previousIndex(selectedCategoryIndex, categoryCount));
      requestUpdate();
    };
    if (classicNavigation) {
      buttonNavigator.onNextContinuous([&] { changeCategory(true); });
      buttonNavigator.onPreviousContinuous([&] { changeCategory(false); });
    } else {
      buttonNavigator.onContinuous(nextButtons, [&] { navigateRows(true); });
      buttonNavigator.onContinuous(previousButtons, [&] { navigateRows(false); });
      const auto left = mappedInput.menuButton(MappedInputManager::Button::Left);
      const auto right = mappedInput.menuButton(MappedInputManager::Button::Right);
      buttonNavigator.onRelease({right, right}, [&] { changeCategory(true); });
      buttonNavigator.onRelease({left, left}, [&] { changeCategory(false); });
      buttonNavigator.onContinuous({right, right}, [&] { changeCategory(true); });
      buttonNavigator.onContinuous({left, left}, [&] { changeCategory(false); });
    }
  }

  if (hasChangedCategory) {
    topIndex = 0;
    selectedSettingIndex = (selectedSettingIndex == 0) ? 0 : 1;
    setCurrentSettingsForCategory();
    // Advance past any leading section headers
    while (selectedSettingIndex > 0 && selectedSettingIndex <= settingsCount &&
           (*currentSettings)[selectedSettingIndex - 1].type == SettingType::SECTION_HEADER) {
      const int nextIndex = ButtonNavigator::nextIndex(selectedSettingIndex, settingsCount + 1);
      if (nextIndex <= selectedSettingIndex) {
        selectedSettingIndex = settingsCount;
        break;
      }
      selectedSettingIndex = nextIndex;
    }
  }
}

bool SettingsActivity::handleHomeGesture() {
  // The edge swipe exits Settings directly; the Home key still steps back
  // through its selection and submenus. Save before leaving the whole stack.
  if (mappedInput.wasBottomEdgeUpSwipe() && !optionPopup.isActive()) {
    SETTINGS.saveToFile();
    onGoHome();
  } else if (optionPopup.isActive()) {
    optionPopup.dismiss(mappedInput, [this] { requestUpdate(); });
  } else if (!isFileBrowserView() && activeSubmenu != SettingAction::None) {
    closeSubmenu();
    requestUpdate();
  } else if (!isFileBrowserView() && selectedSettingIndex > 0) {
    selectedSettingIndex = 0;
    showSettingSelection = true;
    requestUpdate();
  } else {
    closeRootSettings();
  }
  return true;
}

void SettingsActivity::toggleCurrentSetting() {
  int selectedSetting = selectedSettingIndex - 1;
  if (selectedSetting < 0 || selectedSetting >= settingsCount) {
    return;
  }

  const auto& setting = (*currentSettings)[selectedSetting];
  if (isSettingDisabled(setting)) {
    // A greyed row: say where it is turned back on instead of doing nothing.
    if (const char* reason = inkDisabledReason(setting, inkNoteText, sizeof(inkNoteText))) {
      optionPopup.show(setting.nameId, {tr(STR_OK)}, 0, [this](int) { requestUpdate(); },
                       OptionPopup::Note(reason, ""));
      requestUpdate();
    }
    return;
  }
  {
    // A bar row changes in place: Confirm starts changing it on button readers; touch readers use its − / + and bar.
    InkBar bar;
    if (inkBarOf(setting, bar)) {
      if (!inkTheme(renderer).touch) {
        inkBarEditing = true;
        requestUpdate();
      }
      return;
    }
  }
  const bool sleepScreenChanged = setting.valuePtr == &CrossPointSettings::sleepScreen;
  const bool quickResumeTimeoutChanged = setting.valuePtr == &CrossPointSettings::quickResumeSleepScreen;

  if (setting.nameId == StrId::STR_TIME_TO_SLEEP) {
    openSleepTimeoutPicker();
    return;
  }
  if (setting.value16Ptr == &CrossPointSettings::frontlightScheduleStart ||
      setting.value16Ptr == &CrossPointSettings::frontlightScheduleEnd || isDarkScheduleTime(setting)) {
    openFrontlightScheduleTimePicker(setting.value16Ptr, setting.nameId);
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::lineHeightPercent) {
    openLineHeightPicker();
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::characterSpacing) {
    openCharacterSpacingPicker();
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::wordSpacing) {
    openWordSpacingPicker();
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::screenMarginVertical ||
      setting.valuePtr == &CrossPointSettings::screenMarginHorizontal) {
    openScreenMarginPicker(setting);
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::readingIdleTimeThresholdUnits) {
    openIdleTimeThresholdPicker();
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::clockUtcOffsetQ) {
    startActivityForResult(std::make_unique<ClockOffsetActivity>(renderer, mappedInput), [this](const ActivityResult&) {
      SETTINGS.saveToFile();
      requestUpdate();
    });
    return;
  }
  if (setting.type == SettingType::STRING) {
    openStringEditor(setting);
    return;
  }
  if (setting.nameId == StrId::STR_FONT_FAMILY && setting.type == SettingType::ENUM) {
    startActivityForResult(std::make_unique<FontSelectionActivity>(renderer, mappedInput, &sdFontSystem.registry()),
                           [this](const ActivityResult&) {
                             SETTINGS.saveToFile();
                             rebuildSettingsLists();
                           });
    return;
  }

  if (currentSettingUsesOptionMenu(setting)) {
    openEnumOptionPicker(setting);
    return;
  }

  if (setting.type == SettingType::TOGGLE && setting.valuePtr != nullptr) {
    // Toggle the boolean value using the member pointer
    const bool currentValue = SETTINGS.*(setting.valuePtr);
    const uint8_t wordHoldBefore = SETTINGS.wordHoldActions();
    SETTINGS.*(setting.valuePtr) = !currentValue;
    if (isWordHoldSwitch(setting) && CrossPointSettings::keepWordHoldAction(SETTINGS, wordHoldBefore)) {
      optionPopup.show(setting.nameId, {tr(STR_OK)}, 0, [this](int) { requestUpdate(); });
      optionPopup.setDetails(tr(STR_WORD_HOLD_KEEP_ONE));
      requestUpdate();
      return;
    }
  } else if (setting.type == SettingType::ENUM && setting.valuePtr != nullptr) {
    const uint8_t currentValue = SETTINGS.*(setting.valuePtr);
    const uint8_t currentIndex = enumDisplayIndexForRawValue(setting, currentValue);
    const size_t optionCount = settingEnumOptionCount(setting);
    if (optionCount == 0) return;
    const uint8_t nextIndex = (currentIndex + 1) % static_cast<uint8_t>(optionCount);
    SETTINGS.*(setting.valuePtr) = enumRawValueForDisplayIndex(setting, nextIndex);
    QuickActions::settingChanged(SETTINGS, setting.valuePtr);
  } else if (setting.type == SettingType::ENUM && setting.valueGetter && setting.valueSetter) {
    if (setting.nameId == StrId::STR_FONT_FAMILY) {
      // Launch font selection submenu instead of cycling
      startActivityForResult(std::make_unique<FontSelectionActivity>(renderer, mappedInput, &sdFontSystem.registry()),
                             [this](const ActivityResult&) {
                               SETTINGS.saveToFile();
                               rebuildSettingsLists();
                             });
      return;
    }
    const size_t optionCount = settingEnumOptionCount(setting);
    if (optionCount == 0) return;
    const uint8_t totalValues = static_cast<uint8_t>(optionCount);
    const uint8_t cur = setting.valueGetter();
    setting.valueSetter((cur + 1) % totalValues);
  } else if (setting.type == SettingType::VALUE && setting.valuePtr != nullptr) {
    const int8_t currentValue = SETTINGS.*(setting.valuePtr);
    if (currentValue + setting.valueRange.step > setting.valueRange.max) {
      SETTINGS.*(setting.valuePtr) = setting.valueRange.min;
    } else {
      SETTINGS.*(setting.valuePtr) = currentValue + setting.valueRange.step;
    }
  } else if (setting.type == SettingType::ACTION) {
    auto resultHandler = [this](const ActivityResult&) { SETTINGS.saveToFile(); };

    switch (setting.action) {
      case SettingAction::ScreenCalibration: {
        auto activity = makeUniqueNoThrow<ScreenCalibrationActivity>(renderer, mappedInput);
        if (!activity) {
          LOG_ERR("SET", "Failed to allocate screen calibration");
          break;
        }
        startActivityForResult(std::move(activity), [this](const ActivityResult&) { requestUpdate(); });
        break;
      }
      case SettingAction::WelcomeGuide:
        startActivityForResult(std::make_unique<WelcomeActivity>(renderer, mappedInput, true), resultHandler);
        break;
      case SettingAction::QuoteNext:
        quotes::nextQuote();
        requestUpdate();
        break;
      case SettingAction::QuoteSet:
        quotes::info(true);
        requestUpdate();
        break;
      case SettingAction::QuoteDownload:
        startActivityForResult(std::make_unique<QuoteDownloadActivity>(renderer, mappedInput),
                               [this](const ActivityResult&) { requestUpdate(); });
        break;
      case SettingAction::ReleaseNotes: {
        auto notes =
            makeUniqueNoThrow<ReleaseNotesActivity>(renderer, mappedInput, ReleaseNotesActivity::Mode::FromSettings);
        if (!notes) {
          LOG_ERR("SET", "OOM: Release Notes activity");
          return;
        }
        startActivityForResult(std::move(notes), [this](const ActivityResult& result) {
          const auto* menu = std::get_if<MenuResult>(&result.data);
          if (!result.isCancelled && menu && menu->action == ReleaseNotesActivity::RESULT_OPEN_LANGUAGE_DOWNLOADS) {
            // Release notes sit in System > Updates: land on System > Device (Back returns to System).
            if (activeSubmenu != SettingAction::SystemDevice) {
              activeSubmenu = SettingAction::None;
              parentSubmenu = SettingAction::None;
              openSubmenu(SettingAction::SystemDevice);
            }
            pendingLanguageDownloads = true;  // Handled in loop(), once the Settings screen is current again.
          }
          requestUpdate();
        });
        break;
      }
      case SettingAction::About: {
        // The bounded activity owns its snapshot and UI host only while open.
        auto about = makeUniqueNoThrow<AboutActivity>(renderer, mappedInput);
        if (!about) {
          LOG_ERR("SET", "OOM: About activity");
          return;
        }
        startActivityForResult(std::move(about), [this](const ActivityResult&) { requestUpdate(); });
        break;
      }
      case SettingAction::RemapFrontButtons:
        startActivityForResult(std::make_unique<ButtonRemapActivity>(renderer, mappedInput, false), resultHandler);
        break;
      case SettingAction::RemapFrontButtonsReader:
        startActivityForResult(std::make_unique<ButtonRemapActivity>(renderer, mappedInput, true), resultHandler);
        break;
      case SettingAction::DisplayStatusBar: {
        auto activity = makeUniqueNoThrow<StatusBarSettingsActivity>(renderer, mappedInput, false, false, true);
        if (!activity) {
          LOG_ERR("SET", "Failed to allocate status bar settings");
          break;
        }
        startActivityForResult(std::move(activity), resultHandler);
        break;
      }
      case SettingAction::CustomiseStatusBar:
        startActivityForResult(std::make_unique<StatusBarSettingsActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::KOReaderSync:
        startActivityForResult(std::make_unique<KOReaderSettingsActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::Plugins: {
        // Back (or a tap outside) dismisses the popup; "Cancel" as a third radio read like a setting value.
        static constexpr StrId OPTIONS[] = {StrId::STR_ENABLED, StrId::STR_DISABLED};
        optionPopup.show(StrId::STR_PLUGINS, OPTIONS, 2, SETTINGS.pluginsEnabled ? 0 : 1, [this](const int idx) {
          if (idx < 0 || idx > 1) return;
          SETTINGS.pluginsEnabled = idx == 0 ? 1 : 0;
          pluginevents::refreshSubscriptions();
          if (SETTINGS.pluginsEnabled) SETTINGS.pluginHubPromptHidden = 0;
          SETTINGS.saveToFile();
          rebuildSettingsLists();
        });
        requestUpdate();
        return;
      }
      case SettingAction::OPDSBrowser:
        startActivityForResult(std::make_unique<OpdsServerListActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::Network:
        startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput, false),
                               [](const ActivityResult&) {
                                 SETTINGS.saveToFile();
                                 // Settings only manages credentials; no parent needs the connection.
                                 // Cancelled selections already stop WiFi in the picker.
                                 if (WiFi.getMode() == WIFI_MODE_NULL) return;
                                 WiFi.disconnect(false);
                                 delay(30);
                                 if (!WiFi.mode(WIFI_OFF)) {
                                   LOG_ERR("SET", "Failed to stop WiFi after network settings");
                                 }
                               });
        break;
      case SettingAction::BackupStats:
        startActivityForResult(std::make_unique<BackupStatsActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::ResetGlobalStats:
        startActivityForResult(
            std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_RESET_ALL_TIME_STATS),
                                                   tr(STR_RESET_ALL_TIME_STATS_CONFIRM)),
            [this](const ActivityResult& result) {
              if (!result.isCancelled && !GlobalReadingStats::resetLocal()) {
                LOG_ERR("SET", "Failed to reset all-time reading stats");
              }
              requestUpdate();
            });
        break;
      case SettingAction::NewHotspotPassword:
        startActivityForResult(
            std::make_unique<ConfirmationActivity>(renderer, mappedInput, tr(STR_NEW_HOTSPOT_PASSWORD),
                                                   tr(STR_NEW_HOTSPOT_PASSWORD_CONFIRM)),
            [this](const ActivityResult& result) {
              if (!result.isCancelled && !hotspotpassword::renew()) {
                LOG_ERR("SET", "Failed to remove the hotspot password");
              }
              requestUpdate();
            });
        break;
      case SettingAction::ClearCache:
        startActivityForResult(std::make_unique<ClearCacheActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::CheckForUpdates:
        silentRestartToNetwork(NetworkBootTarget::OTA);
        break;
      case SettingAction::SdFirmwareUpdate:
        startActivityForResult(std::make_unique<SdFirmwareUpdateActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::DownloadFonts:
        silentRestartToManageFonts();
        break;
      case SettingAction::DownloadDictionaries:
        silentRestartToNetwork(NetworkBootTarget::DOWNLOAD_CONTENT, 0);
        break;
      case SettingAction::DownloadVoices:
        silentRestartToNetwork(NetworkBootTarget::DOWNLOAD_CONTENT, 1);
        break;
      case SettingAction::TtfRendering: {
#if CROSSINK_SCALABLE_FONTS
        auto activity =
            makeUniqueNoThrow<TtfRenderOptionsActivity>(renderer, mappedInput, SETTINGS.sdFontFamilyName, false);
        if (!activity) {
          LOG_ERR("SET", "Failed to allocate TTF rendering settings");
          break;
        }
        startActivityForResult(std::move(activity), [this](const ActivityResult& result) {
          if (const auto* options = std::get_if<TtfRenderOptionsResult>(&result.data)) {
            ttfRenderingChanged = ttfRenderingChanged || options->activeFamilyChanged;
          }
          rebuildSettingsLists();
        });
#endif
        break;
      }
      case SettingAction::FilenameFallbackFont:
        openFilenameFontPicker();
        break;
      case SettingAction::UiFont:
#if CROSSINK_SCALABLE_FONTS
        openUiFontPicker();
#endif
        break;
      case SettingAction::ManageHyphenation:
        if (auto manager = makeUniqueNoThrow<HyphenationManagerActivity>(renderer, mappedInput)) {
          startActivityForResult(std::move(manager), [](const ActivityResult&) {});
        } else {
          LOG_ERR("HYPH", "OOM: hyphenation manager");
        }
        break;
      case SettingAction::DownloadLanguages:
        openLanguageDownloads();
        break;
      case SettingAction::Language:
        openLanguagePicker();
        break;
      case SettingAction::KeyboardLayouts:
        startActivityForResult(std::make_unique<KeyboardLayoutsActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::ClockSync:
        startActivityForResult(std::make_unique<ClockSyncActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::PlusHeadphones:
        startActivityForResult(std::make_unique<PlusHeadsetActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::DeskReminders:
#if CROSSINK_DESK && CROSSINK_REMINDERS
        startActivityForResult(std::make_unique<RemindersActivity>(renderer, mappedInput), resultHandler);
#endif
        break;
      case SettingAction::PlusBattery:
        startActivityForResult(std::make_unique<PlusBatteryActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::Bluetooth:
#if CROSSINK_BLUETOOTH
        startActivityForResult(std::make_unique<BluetoothActivity>(renderer, mappedInput), resultHandler);
#endif
        break;
      case SettingAction::AiAssistant:
#if CROSSINK_AI
        startActivityForResult(std::make_unique<AiSettingsActivity>(renderer, mappedInput), resultHandler);
#endif
        break;
      case SettingAction::ReadAloudSettings:
#if CROSSINK_TTS
        startActivityForResult(std::make_unique<ReadAloudSettingsActivity>(renderer, mappedInput), resultHandler);
#endif
        break;
      case SettingAction::QuickActions:
        startActivityForResult(std::make_unique<QuickActionsActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::QuickPanelTiles:
        startActivityForResult(std::make_unique<QuickPanelTilesActivity>(renderer, mappedInput), resultHandler);
        break;
      case SettingAction::ReaderFontOptions:
      case SettingAction::ReaderPageLayout:
      case SettingAction::ScreenMargin:
      case SettingAction::ControlsPowerButton:
      case SettingAction::ControlsHomeButton:
      case SettingAction::ControlsFrontButtons:
      case SettingAction::ControlsSideButtons:
      case SettingAction::ControlsTapsGestures:
      case SettingAction::ControlsTwoFingerSwipe:
      case SettingAction::ControlsEdgeGestures:
      case SettingAction::ControlsTilt:
      case SettingAction::SystemDevice:
      case SettingAction::SystemDateTime:
      case SettingAction::SystemPower:
      case SettingAction::SystemUpdates:
      case SettingAction::SystemFilesCache:
      case SettingAction::SystemDesk:
      case SettingAction::SystemReadingStats:
      case SettingAction::SystemGlobalStats:
      case SettingAction::DisplaySleepScreen:
      case SettingAction::DisplayFrontlight:
      case SettingAction::DisplayCarousel:
      case SettingAction::DisplayTabBar:
      case SettingAction::None:
        // Do nothing
        break;
    }
    return;  // Results will be handled in the result handler, so we can return early here
  } else if (setting.type == SettingType::SUBMENU) {
    openSubmenu(setting.action);
    return;
  } else {
    return;
  }

  syncQuickResumeTimeoutForSleepScreen(sleepScreenChanged, quickResumeTimeoutChanged);
  if (isTwoFingerSwipeSetting(setting.valuePtr)) {
    CrossPointSettings::normalizeTwoFingerSwipeActions(SETTINGS, setting.valuePtr);
  }
  QuickActions::settingChanged(SETTINGS, setting.valuePtr);
  SETTINGS.saveToFile();
  rebuildSettingsLists();
  selectedSettingIndex = std::min(selectedSettingIndex, settingsCount);
}

void SettingsActivity::syncQuickResumeTimeoutForSleepScreen(bool sleepScreenChanged, bool quickResumeTimeoutChanged) {
  if (quickResumeTimeoutChanged) {
    preserveQuickResumeTimeoutOn =
        SETTINGS.quickResumeSleepScreen == CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT;
    quickResumeTimeoutAutoEnabled = false;
  }

  if (SETTINGS.sleepScreen == CrossPointSettings::SLEEP_SCREEN_MODE::QUICK_RESUME) {
    if (SETTINGS.quickResumeSleepScreen != CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT) {
      SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_AFTER_TIMEOUT;
      quickResumeTimeoutAutoEnabled = !preserveQuickResumeTimeoutOn;
    } else if (sleepScreenChanged && !preserveQuickResumeTimeoutOn) {
      quickResumeTimeoutAutoEnabled = true;
    }
    return;
  }

  if (sleepScreenChanged && quickResumeTimeoutAutoEnabled && !preserveQuickResumeTimeoutOn) {
    SETTINGS.quickResumeSleepScreen = CrossPointSettings::QUICK_RESUME_SLEEP_SCREEN::QUICK_RESUME_NEVER;
    quickResumeTimeoutAutoEnabled = false;
  }
}

void SettingsActivity::openSleepTimeoutPicker() {
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "SleepTimeoutInterval", StrId::STR_TIME_TO_SLEEP, SETTINGS.sleepTimeoutMinutes,
          CrossPointSettings::MIN_SLEEP_TIMEOUT_MINUTES, CrossPointSettings::MAX_SLEEP_TIMEOUT_MINUTES, 1, 5,
          StrId::STR_SLEEP_TIMER_VALUE_FORMAT,
          /*readerActivity=*/false, /*allowPowerAsConfirm=*/false, /*ignoreInitialConfirmRelease=*/true,
          /*showPercentValue=*/false, StrId::STR_NEVER, /*overrideDisabledReaderTouchscreen=*/false,
          /*showTouchHeaderBackButton=*/true, /*valueFormatter=*/nullptr, /*tapStep=*/0,
          /*useReaderSlider=*/true),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          SETTINGS.sleepTimeoutMinutes = static_cast<uint8_t>(std::get<IntervalResult>(result.data).value);
          SETTINGS.saveToFile();
        }
        requestUpdate();
      });
}

void SettingsActivity::openLineHeightPicker() {
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "LineHeightInterval", StrId::STR_LINE_SPACING, SETTINGS.lineHeightPercent,
          CrossPointSettings::MIN_LINE_HEIGHT_PERCENT, CrossPointSettings::MAX_LINE_HEIGHT_PERCENT, 1, 5,
          StrId::STR_NONE_OPT, /*readerActivity=*/false,
          /*allowPowerAsConfirm=*/false, /*ignoreInitialConfirmRelease=*/false, /*showPercentValue=*/true,
          StrId::STR_NONE_OPT, /*overrideDisabledReaderTouchscreen=*/false, /*showTouchHeaderBackButton=*/true,
          /*valueFormatter=*/nullptr, /*tapStep=*/5, /*useReaderSlider=*/true,
          IntervalSelectionActivity::ReaderPreviewSetting::LineSpacing),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          SETTINGS.lineHeightPercent = CrossPointSettings::clampedLineHeightPercent(
              static_cast<uint8_t>(std::get<IntervalResult>(result.data).value));
          SETTINGS.saveToFile();
        }
        requestUpdate();
      });
}

void SettingsActivity::openFrontlightScheduleTimePicker(uint16_t CrossPointSettings::* const valuePtr,
                                                        const StrId titleId) {
  const uint16_t storedValue = SETTINGS.*valuePtr;
  startActivityForResult(std::make_unique<FrontlightTimePickerActivity>(renderer, mappedInput, titleId, storedValue),
                         [this, valuePtr](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             SETTINGS.*valuePtr = static_cast<uint16_t>(std::get<IntervalResult>(result.data).value);
                             SETTINGS.saveToFile();
                           }
                           requestUpdate();
                         });
}

void SettingsActivity::openIdleTimeThresholdPicker() {
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "IdleTimeThresholdInterval", StrId::STR_IDLE_TIME_THRESHOLD,
          SETTINGS.getReadingIdleTimeThresholdSeconds(), CrossPointSettings::MIN_READING_IDLE_TIME_THRESHOLD_SECONDS,
          CrossPointSettings::MAX_READING_IDLE_TIME_THRESHOLD_SECONDS,
          CrossPointSettings::READING_IDLE_TIME_THRESHOLD_UNIT_SECONDS, 60, StrId::STR_SECONDS_VALUE_FORMAT,
          /*readerActivity=*/false, /*allowPowerAsConfirm=*/false, /*ignoreInitialConfirmRelease=*/false,
          /*showPercentValue=*/false, StrId::STR_NONE_OPT, /*overrideDisabledReaderTouchscreen=*/false,
          /*showTouchHeaderBackButton=*/true),
      [this](const ActivityResult& result) {
        if (!result.isCancelled) {
          SETTINGS.readingIdleTimeThresholdUnits = CrossPointSettings::readingIdleTimeThresholdUnitsForSeconds(
              static_cast<uint16_t>(std::get<IntervalResult>(result.data).value));
          SETTINGS.saveToFile();
        }
        requestUpdate();
      });
}

std::string SettingsActivity::settingValueText(const SettingInfo& setting) {
  if (isSettingDisabled(setting)) return tr(STR_DISABLED);
  if (setting.action == SettingAction::Plugins) return SETTINGS.pluginsEnabled ? tr(STR_ENABLED) : tr(STR_DISABLED);
  if (settingShowsNavigationCaret(setting)) return ">";
  if (setting.type == SettingType::TOGGLE && setting.valuePtr != nullptr) {
    return SETTINGS.*(setting.valuePtr) ? tr(STR_ON) : tr(STR_OFF);
  }
  if (setting.type == SettingType::ENUM && setting.valuePtr != nullptr) {
    const uint8_t displayIndex = enumDisplayIndexForRawValue(setting, SETTINGS.*(setting.valuePtr));
    return sideButtonOptionLabel(setting, displayIndex);
  }
  if (setting.type == SettingType::ENUM && setting.valueGetter) {
    return settingEnumOptionLabel(setting, setting.valueGetter());
  }
  if (setting.type == SettingType::VALUE && (setting.valuePtr != nullptr || setting.value16Ptr != nullptr)) {
    return formatSettingValue(setting);
  }
  if (setting.type == SettingType::ACTION && setting.action == SettingAction::FilenameFallbackFont) {
    return SETTINGS.filenameFallbackFont[0] ? SETTINGS.filenameFallbackFont : tr(STR_NONE_OPT);
  }
#if CROSSINK_SCALABLE_FONTS
  if (setting.type == SettingType::ACTION && setting.action == SettingAction::UiFont) {
    if (!SETTINGS.uiFontFamily[0]) return tr(STR_DEFAULT_VALUE);
    if (uiFontSystem.active()) return SETTINGS.uiFontFamily;
    // Chosen, but its prepared copy is not on this card: the menus are in the built-in font.
    return std::string(SETTINGS.uiFontFamily) + " · " + tr(STR_UI_FONT_CHOOSE_AGAIN);
  }
#endif
  if (setting.type == SettingType::ACTION && setting.action == SettingAction::Language) {
    return I18N.getName();
  }
  if (setting.type == SettingType::ACTION && setting.action == SettingAction::QuoteSet) {
    const auto& set = quotes::info();
    char text[96];
    const StrId id = set.source == quotes::Source::CardFile     ? StrId::STR_QUOTE_SET_CARD
                     : set.source == quotes::Source::Downloaded ? StrId::STR_QUOTE_SET_DOWNLOADED
                                                                : StrId::STR_QUOTE_SET_BUILTIN;
    int n = snprintf(text, sizeof(text), I18N.get(id), static_cast<unsigned>(set.count));
    if (set.skipped > 0 && n > 0 && n < static_cast<int>(sizeof(text))) {
      snprintf(text + n, sizeof(text) - n, " · ");
      n += static_cast<int>(strlen(text + n));
      snprintf(text + n, sizeof(text) - n, tr(STR_QUOTE_SKIPPED), static_cast<unsigned>(set.skipped));
    }
    return text;
  }
  if (setting.type == SettingType::STRING) {
    if (setting.nameId == StrId::STR_DEVICE_NAME) return SETTINGS.getEffectiveDeviceName();
    if (setting.stringGetter) return setting.stringGetter();
    if (setting.stringMaxLen > 0) {
      const char* text = reinterpret_cast<const char*>(&SETTINGS) + setting.stringOffset;
#if CROSSINK_DESK
      // Empty Desk fields mean "automatic": say so instead of an empty value.
      if (text[0] == '\0' && setting.nameId == StrId::STR_DESK_CITY) return tr(STR_DESK_CITY_AUTO);
      if (text[0] == '\0' && setting.nameId == StrId::STR_DESK_PC_ADDRESS) return tr(STR_DESK_PC_AUTO);
      if (setting.nameId == StrId::STR_DESK_CALENDAR_ADDRESS) return deskagenda::addressText();
#endif
      return text;
    }
  }
  return "";
}

void SettingsActivity::render(RenderLock&&) {
  if (optionPopup.processRender(renderer, mappedInput)) return;
  renderInk();
}

#ifdef SIMULATOR
void SettingsActivity::simulatorOpenFrontButtons() {
  controlsFrontButtonSettings = buildControlsFrontButtonSettingsList(getSettingsList());
  selectedCategoryIndex = 2;
  openSubmenu(SettingAction::ControlsFrontButtons);
}
#endif

namespace {

ink::Icon inkCategoryIcon(int index) {
  switch (index) {
    case SettingsActivity::CATEGORY_DISPLAY:
      return ink::Icon::Display;
    case SettingsActivity::CATEGORY_READER:
      return ink::Icon::Book;
    case SettingsActivity::CATEGORY_CONTROLS:
      return ink::Icon::Gesture;
    case SettingsActivity::CATEGORY_CONNECTIONS:
      return ink::Icon::Wifi;
    case SettingsActivity::CATEGORY_APPS:
      return ink::Icon::Apps;
    default:
      return ink::Icon::Device;
  }
}

StrId inkCategoryHint(int index) {
  switch (index) {
    case 0:
      return StrId::STR_INK_CAT_DISPLAY_HINT;
    case 1:
      return StrId::STR_INK_CAT_READER_HINT;
    case 2:
      return StrId::STR_INK_CAT_CONTROLS_HINT;
    case SettingsActivity::CATEGORY_CONNECTIONS:
      return StrId::STR_INK_CAT_CONNECTIONS_HINT;
    case SettingsActivity::CATEGORY_APPS:
      return StrId::STR_INK_CAT_APPS_HINT;
    default:
      return StrId::STR_INK_CAT_SYSTEM_HINT;
  }
}

}  // namespace

void SettingsActivity::openInkCategory(const int index) {
  enterCategory(index);
  inkCategoryPage = false;
  topIndex = 0;
  selectedSettingIndex = 1;
  while (selectedSettingIndex <= settingsCount &&
         (*currentSettings)[selectedSettingIndex - 1].type == SettingType::SECTION_HEADER) {
    ++selectedSettingIndex;
  }
  if (selectedSettingIndex > settingsCount) selectedSettingIndex = settingsCount > 0 ? 1 : 0;
  requestUpdate();
}

// Touch targets and the steps the InkUi layout adds; returns true when the input was used.
bool SettingsActivity::handleInkInput() {
  using Button = MappedInputManager::Button;
#if CROSSINK_APP_CAP_TOUCH
  // Opened from the reader's frontlight panel: an up swipe from the bottom edge returns to the book, on the category
  // page as on a category's list (the list code below never sees it when this handler takes the input).
  if (dismissOnUpSwipe && mappedInput.wasSwipe() == MappedInputManager::SwipeDir::Up &&
      mappedInput.wasBottomEdgeUpSwipe()) {
    SETTINGS.saveToFile();
    finishToParent();
    return true;
  }
#endif
  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id == static_cast<int>(InkTab::Settings)) {
      if (!inkShowsCategoryPage()) {
        enterCategory(selectedCategoryIndex);
        inkCategoryPage = true;
        requestUpdate();
      }
    } else {
      const uint32_t saveAt = millis();
      SETTINGS.saveToFile();
      LOG_INF("SET", "Saved on tab change: %lu ms", static_cast<unsigned long>(millis() - saveAt));
      openInkTab(static_cast<InkTab>(id));
    }
    return true;
  }
  if (mappedInput.wasItemTapped(id)) {
    if (id == INK_BACK_ID) {
      if (activeSubmenu != SettingAction::None) {
        closeSubmenu();
      } else if (isFileBrowserView()) {
        closeRootSettings();
        return true;
      } else {
        inkCategoryPage = true;
      }
      requestUpdate();
    } else if (id >= INK_CATEGORY_ID && id < INK_CATEGORY_ID + categoryCount) {
      openInkCategory(id - INK_CATEGORY_ID);
    } else if (!inkShowsCategoryPage() && id >= 0 && id < settingsCount &&
               (*currentSettings)[id].type != SettingType::SECTION_HEADER) {
      selectedSettingIndex = id + 1;
      showSettingSelection = !inkTheme(renderer).touch;
      int tapX = 0;
      int tapY = 0;
      if (!(mappedInput.wasScreenTapped(tapX, tapY) && handleInkRowTap(id, tapX, tapY))) toggleCurrentSetting();
      requestUpdate();
    }
    return true;
  }

  if (inkShowsCategoryPage()) {
    // Button devices (inkKeys()): a tab change (Apps / Today, the tab strip's neighbours), or a step through the
    // groups (a move, a side key or a page).
    const InkKeys keys = inkKeys(mappedInput, inkTabHoldHandled, inkSidePager);
    if (keys.tab) {
      SETTINGS.saveToFile();
      openInkTab(inkTabNeighbour(InkTab::Settings, keys.tab));
      return true;
    }
    if (keys.swallowed) return true;
    if (const int step = keys.move ? keys.move : (keys.side ? keys.side : keys.page)) {
      selectedCategoryIndex = (selectedCategoryIndex + (step < 0 ? categoryCount - 1 : 1)) % categoryCount;
      requestUpdate();
    } else if (mappedInput.wasReleased(Button::Confirm)) {
      openInkCategory(selectedCategoryIndex);
    } else if (mappedInput.wasPressed(Button::Back)) {
      closeRootSettings();
    }
    return true;
  }
  // Back from a category's own list returns to the category page.
  if (!isFileBrowserView() && activeSubmenu == SettingAction::None && mappedInput.wasPressed(Button::Back)) {
    inkCategoryPage = true;
    requestUpdate();
    return true;
  }
  // The old tab band (row index 0) is not drawn; keep the selection on a row.
  if (selectedSettingIndex == 0 && settingsCount > 0) selectedSettingIndex = 1;
  return false;
}

void SettingsActivity::renderInk() {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();
  drawInkStatusBar(renderer);

  int bottom = renderer.getScreenHeight();
  if (t.touch) bottom = drawInkTabs(renderer, InkTab::Settings);

  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  int y = t.statusH;

  if (inkShowsCategoryPage()) {
    // Touch: the page title (the tab bar is at the bottom). Buttons: the tab strip, as on the other tabs.
    // Buttons: the tab strip is at the bottom now, above the key hints (PLAN 182).
    y = t.touch ? ink::screenTitle(renderer, t, y, tr(STR_SETTINGS_TITLE)) : inkContentTop(renderer);
    renderer.fillRect(x, y, w, t.border, true);
    y += t.border;
    for (int i = 0; i < categoryCount; ++i) {
      ink::categoryRow(renderer, t, x, y, w, inkCategoryIcon(i), I18N.get(categoryNames[i]),
                       I18N.get(inkCategoryHint(i)), !t.touch && i == selectedCategoryIndex);
      touch.add(Rect{x, y, w, t.bigRowH}, INK_CATEGORY_ID + i, TouchRegistry::Item);
      y += t.bigRowH;
    }
    if (!t.touch) {
      const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
      ink::keyHints(renderer, t, hints);
      drawInkTabs(renderer, InkTab::Settings);
    }
    renderer.displayBuffer();
    return;
  }

  // Title: "< parent" back button (touch) and the page name.
  const char* backLabel = tr(STR_SETTINGS_TITLE);
  const char* title =
      isFileBrowserView() ? tr(STR_FILE_BROWSER_SETTINGS) : I18N.get(categoryNames[selectedCategoryIndex]);
  if (activeSubmenu != SettingAction::None) {
    title = I18N.get(activeSubmenuTitleId());
    if (parentSubmenu != SettingAction::None) {
      const SettingAction saved = activeSubmenu;
      activeSubmenu = parentSubmenu;
      backLabel = I18N.get(activeSubmenuTitleId());
      activeSubmenu = saved;
    } else {
      backLabel = I18N.get(categoryNames[selectedCategoryIndex]);
    }
  }
  const int titleTop = y;
  y = ink::subScreenTitle(renderer, t, y, backLabel, title);
  if (t.touch) {
    touch.add(Rect{0, titleTop, renderer.getScreenWidth() / 2, y - titleTop}, INK_BACK_ID, TouchRegistry::Item);
  }
  renderer.fillRect(x, y, w, t.border, true);
  y += t.border;

  if (!t.touch) {
    const bool picks = selectedSettingIndex > 0 && selectedSettingIndex <= settingsCount &&
                       (*currentSettings)[selectedSettingIndex - 1].type != SettingType::TOGGLE;
    // The front pair moves the rows only with the New key style (or classic menu navigation / the file browser view);
    // with the Classic keys it changes the category, the side keys move (handleInput's changeCategory).
    const bool frontMovesRows = isFileBrowserView() || SETTINGS.menuNavigation == CrossPointSettings::MENU_NAV_CLASSIC;
    const char* hints[4] = {tr(STR_BACK), picks ? tr(STR_SELECT) : tr(STR_TOGGLE),
                            frontMovesRows ? tr(STR_DIR_UP) : inkFrontHintPrev(),
                            frontMovesRows ? tr(STR_DIR_DOWN) : inkFrontHintNext()};
    if (inkBarEditing) {
      hints[0] = tr(STR_DONE);
      hints[1] = tr(STR_DONE);
      hints[2] = "-";
      hints[3] = "+";
    }
    bottom = ink::keyHints(renderer, t, hints);
  }

  const int listTop = y;
  const int listBottom = bottom - t.gap / 2;
  const int listH = std::max(t.rowH, listBottom - listTop);
  // Rows differ in height (a bar or a switch under its label takes two lines): the page holds what fits.
  const auto heightOf = [&](const int i) {
    const SettingInfo& setting = (*currentSettings)[i];
    if (setting.type == SettingType::SECTION_HEADER) return t.rowH;
    return inkRowHeight(inkRowKind(setting, w));
  };
  // Buttons scroll by moving the selection; touch scrolls by swipe and must not snap back to the last tapped row.
  if (!t.touch && showSettingSelection && selectedSettingIndex > 0) {
    const int sel = selectedSettingIndex - 1;
    if (sel < topIndex) topIndex = sel;
    for (;;) {
      int used = 0;
      for (int i = topIndex; i <= sel && i < settingsCount; ++i) used += heightOf(i);
      if (used <= listH || topIndex >= sel) break;
      ++topIndex;
    }
  }
  topIndex = std::clamp(topIndex, 0, std::max(0, settingsCount - 1));
  // The last page: no empty space under the last row while rows above it are scrolled away.
  {
    int used = 0;
    for (int i = topIndex; i < settingsCount; ++i) used += heightOf(i);
    while (topIndex > 0 && used + heightOf(topIndex - 1) <= listH) used += heightOf(--topIndex);
  }
  const int right = x + w;
  inkRowHitCount = 0;
  int rowY = y;
  int shown = 0;
  for (int i = topIndex; i < settingsCount; ++i) {
    const SettingInfo& setting = (*currentSettings)[i];
    const int h = heightOf(i);
    if (rowY + h > listBottom && shown > 0) break;
    ++shown;
    const int cy = rowY + h / 2;
    if (setting.type == SettingType::SECTION_HEADER) {
      ink::overline(renderer, t, x, rowY + h - renderer.getLineHeight(t.caption.id) - t.pad / 2,
                    I18N.get(setting.nameId));
      rowY += h;
      continue;
    }
    const bool selected = !t.touch && showSettingSelection && selectedSettingIndex == i + 1;
    const char* label = I18N.get(setting.nameId);
    touch.add(Rect{x, rowY, w, h}, i, TouchRegistry::Item);
    InkRowHit hit;
    hit.index = i;
    hit.row = ink::Box{x, rowY, w, h};
    hit.kind = inkRowKind(setting, w);

    switch (hit.kind) {
      case InkRowKind::Toggle:
        ink::row(renderer, t, x, rowY, w, label, nullptr, {selected, false, true, t.controlH * 2});
        ink::toggle(renderer, t, right, cy, SETTINGS.*(setting.valuePtr) != 0, selected);
        break;
      case InkRowKind::Switch:
      case InkRowKind::SwitchStacked: {
        std::string labels[3];
        int count = 0;
        inkSwitchLabels(setting, labels, count);
        const char* names[3] = {labels[0].c_str(), labels[1].c_str(), labels[2].c_str()};
        const uint8_t index = setting.valuePtr != nullptr
                                  ? enumDisplayIndexForRawValue(setting, SETTINGS.*(setting.valuePtr))
                                  : (setting.valueGetter ? setting.valueGetter() : 0);
        if (hit.kind == InkRowKind::Switch) {
          int cell = 0;
          for (int k = 0; k < count; ++k) cell = std::max(cell, ink::textWidth(renderer, t.secondary, names[k]) + 2 * t.pad);
          const int segW = cell * count;
          ink::row(renderer, t, x, rowY, w, label, nullptr, {selected, false, true, segW});
          ink::segmentedFill(renderer, t, right - segW, cy, segW, names, count, index, selected);
          hit.control = ink::Box{right - segW, cy - t.controlH / 2, segW, t.controlH};
        } else {
          const int ccy = ink::stackedRow(renderer, t, x, rowY, w, label, selected);
          ink::segmentedFill(renderer, t, x, ccy, w, names, count, index);
          hit.control = ink::Box{x, ccy - t.controlH / 2, w, t.controlH};
        }
        hit.count = count;
        break;
      }
      case InkRowKind::Bar: {
        InkBar bar;
        inkBarOf(setting, bar);
        const std::string value = settingValueText(setting);
        hit.bar = ink::barRow(renderer, t, x, rowY, w, label, value.c_str(), bar.steps, bar.index, selected,
                              selected && inkBarEditing, true, bar.choices);
        break;
      }
      case InkRowKind::Disabled: {
        char reason[96];
        ink::disabledRow(renderer, t, x, rowY, w, label, settingValueText(setting).c_str(),
                         inkDisabledReason(setting, reason, sizeof(reason)), selected);
        break;
      }
      case InkRowKind::Plain:
      default: {
        const std::string value = settingValueText(setting);
        // Every row that is neither a switch nor a two-way control opens a page, a picker or a popup: all of them get
        // a chevron (owner's choice, 2026-12-03), which also lines up the value column.
        const bool opens = !isSettingDisabled(setting);
        ink::row(renderer, t, x, rowY, w, label, value == ">" ? nullptr : value.c_str(), {selected, opens, true});
        break;
      }
    }
    if (inkRowHitCount < INK_ROW_HITS) inkRowHits[inkRowHitCount++] = hit;
    rowY += h;
  }
  visibleRows = std::max(1, shown);

  // Scroll position when the list runs past the screen.
  if (settingsCount > visibleRows) {
    const int trackTop = listTop, trackH = listH;
    const int thumbH = std::max(t.pad * 2, trackH * visibleRows / settingsCount);
    const int thumbY = trackTop + (trackH - thumbH) * topIndex / std::max(1, settingsCount - visibleRows);
    renderer.fillRect(renderer.getScreenWidth() - t.margin / 2 - t.border, thumbY, t.border, thumbH, true);
  }
  renderer.displayBuffer();
}

// --- Unified controls (owner's design, 2026-12-18) ---

bool SettingsActivity::inkSwitchLabels(const SettingInfo& setting, std::string* labels, int& count) const {
  count = 0;
  if (setting.type != SettingType::ENUM || setting.nameId == StrId::STR_FONT_FAMILY ||
      setting.valuePtr == &CrossPointSettings::menuNavigation) {
    return false;
  }
  if (setting.valuePtr == nullptr && !(setting.valueGetter && setting.valueSetter)) return false;
  const size_t options = settingEnumOptionCount(setting);
  if (options < 2 || options > 3) return false;
  for (size_t i = 0; i < options; ++i) labels[i] = settingEnumOptionLabel(setting, static_cast<uint8_t>(i));
  count = static_cast<int>(options);
  return true;
}

// A two- or three-way switch whose labels fit their cells across the list's width.
bool SettingsActivity::inkSwitchFits(const SettingInfo& setting) const {
  std::string labels[3];
  int count = 0;
  if (!inkSwitchLabels(setting, labels, count)) return false;
  const auto& t = inkTheme(renderer);
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  for (int i = 0; i < count; ++i) {
    if (ink::textWidth(renderer, t.secondary, labels[i].c_str()) + t.pad > w / count) return false;
  }
  return true;
}

bool SettingsActivity::inkBarOf(const SettingInfo& setting, InkBar& bar) {
  bar = InkBar{};
  if (setting.type == SettingType::ENUM && setting.valuePtr != nullptr &&
      (setting.valuePtr == &CrossPointSettings::refreshFrequency ||
       setting.valuePtr == &CrossPointSettings::plusStandbyPowerOff)) {
    // Ordered choices (page counts, waiting times): a stepped bar, one cell per choice.
    const size_t options = settingEnumOptionCount(setting);
    if (options < 2 || options > static_cast<size_t>(ink::BAR_MAX_CELLS)) return false;
    bar.steps = static_cast<int>(options);
    bar.index = enumDisplayIndexForRawValue(setting, SETTINGS.*(setting.valuePtr));
    bar.choices = true;
    return true;
  }
  if (setting.type != SettingType::VALUE) return false;
  // The schedules' times keep their clock picker (the frontlight's can also be unset).
  if (isDarkScheduleTime(setting) ||
      setting.value16Ptr == &CrossPointSettings::frontlightScheduleStart ||
      setting.value16Ptr == &CrossPointSettings::frontlightScheduleEnd ||
      setting.valuePtr == &CrossPointSettings::clockUtcOffsetQ) {
    return false;
  }
  if (setting.valuePtr == &CrossPointSettings::wordSpacing) {
    bar.steps = CrossPointSettings::MAX_WORD_SPACING + 1;
    bar.index = WordSpacing::sliderValue(SETTINGS.wordSpacing);
    return true;
  }
  const int step = std::max<int>(1, setting.valueRange.step);
  const int lo = setting.valueRange.min;
  const int hi = std::max<int>(lo + step, setting.valueRange.max);
  int value = 0;
  if (setting.valuePtr != nullptr) {
    value = SETTINGS.*(setting.valuePtr);
  } else if (setting.value16Ptr != nullptr) {
    value = SETTINGS.*(setting.value16Ptr);
  } else {
    return false;
  }
  bar.steps = (hi - lo) / step + 1;
  bar.index = std::clamp((value - lo + step / 2) / step, 0, bar.steps - 1);
  return bar.steps >= 2;
}

SettingsActivity::InkRowKind SettingsActivity::inkRowKind(const SettingInfo& setting, const int width) const {
  if (isSettingDisabled(setting)) return InkRowKind::Disabled;
  if (setting.type == SettingType::TOGGLE && setting.valuePtr != nullptr) return InkRowKind::Toggle;
  InkBar bar;
  if (inkBarOf(setting, bar)) return InkRowKind::Bar;
  std::string labels[3];
  int count = 0;
  if (!inkSwitchLabels(setting, labels, count) || !inkSwitchFits(setting)) return InkRowKind::Plain;
  const auto& t = inkTheme(renderer);
  int cell = 0;
  for (int i = 0; i < count; ++i) cell = std::max(cell, ink::textWidth(renderer, t.secondary, labels[i].c_str()) + 2 * t.pad);
  const int segW = cell * count;
  const ink::Font labelFont{t.body.id, EpdFontFamily::BOLD};
  if (segW <= width / 2 && ink::textWidth(renderer, labelFont, I18N.get(setting.nameId)) + t.gap + segW <= width) {
    return InkRowKind::Switch;
  }
  return InkRowKind::SwitchStacked;
}

int SettingsActivity::inkRowHeight(const InkRowKind kind) const {
  const auto& t = inkTheme(renderer);
  switch (kind) {
    case InkRowKind::Bar:
      return ink::barRowHeight(renderer, t);
    case InkRowKind::SwitchStacked:
      return ink::stackedRowHeight(renderer, t);
    case InkRowKind::Disabled:
      return ink::disabledRowHeight(renderer, t);
    default:
      return t.rowH;
  }
}

void SettingsActivity::inkSettingChanged(const SettingInfo& setting) {
  syncQuickResumeTimeoutForSleepScreen(setting.valuePtr == &CrossPointSettings::sleepScreen,
                                       setting.valuePtr == &CrossPointSettings::quickResumeSleepScreen);
  if (setting.valuePtr != nullptr) {
    if (isTwoFingerSwipeSetting(setting.valuePtr)) {
      CrossPointSettings::normalizeTwoFingerSwipeActions(SETTINGS, setting.valuePtr);
    }
    QuickActions::settingChanged(SETTINGS, setting.valuePtr);
  }
  SETTINGS.saveToFile();
  rebuildSettingsLists();
  selectedSettingIndex = std::min(selectedSettingIndex, settingsCount);
  requestUpdate();
}

void SettingsActivity::inkSetChoice(const SettingInfo& setting, const int displayIndex) {
  const size_t options = settingEnumOptionCount(setting);
  if (displayIndex < 0 || static_cast<size_t>(displayIndex) >= options) return;
  if (setting.valuePtr != nullptr) {
    SETTINGS.*(setting.valuePtr) = enumRawValueForDisplayIndex(setting, static_cast<uint8_t>(displayIndex));
  } else if (setting.valueSetter) {
    setting.valueSetter(static_cast<uint8_t>(displayIndex));
  } else {
    return;
  }
  inkSettingChanged(setting);
}

void SettingsActivity::inkSetBar(const SettingInfo& setting, int index) {
  InkBar bar;
  if (!inkBarOf(setting, bar)) return;
  index = std::clamp(index, 0, bar.steps - 1);
  if (index == bar.index) return;
  if (bar.choices) {
    inkSetChoice(setting, index);
    return;
  }
  if (setting.valuePtr == &CrossPointSettings::wordSpacing) {
    SETTINGS.wordSpacing = WordSpacing::fromSlider(index);
  } else {
    const int step = std::max<int>(1, setting.valueRange.step);
    const int value = std::min<int>(setting.valueRange.min + index * step, setting.valueRange.max);
    if (setting.valuePtr == &CrossPointSettings::lineHeightPercent) {
      SETTINGS.lineHeightPercent = CrossPointSettings::clampedLineHeightPercent(static_cast<uint8_t>(value));
    } else if (setting.valuePtr != nullptr) {
      SETTINGS.*(setting.valuePtr) = static_cast<uint8_t>(value);
    } else if (setting.value16Ptr != nullptr) {
      SETTINGS.*(setting.value16Ptr) = static_cast<uint16_t>(value);
    }
  }
  inkSettingChanged(setting);
}

// A tap on a row's control: a switch's cell, a bar's − / + or a spot on the bar. Returns false for the rest of the
// row (toggleCurrentSetting() takes it).
bool SettingsActivity::handleInkRowTap(const int index, const int tapX, const int tapY) {
  const InkRowHit* hit = nullptr;
  for (int i = 0; i < inkRowHitCount; ++i) {
    if (inkRowHits[i].index == index) hit = &inkRowHits[i];
  }
  if (hit == nullptr || index < 0 || index >= settingsCount) return false;
  const SettingInfo setting = (*currentSettings)[index];
  if (hit->kind == InkRowKind::Switch || hit->kind == InkRowKind::SwitchStacked) {
    // The whole row is the switch's: a tap left of the cells (on the label) moves to the next choice.
    if (hit->control.contains(tapX, tapY)) {
      inkSetChoice(setting, ink::segmentedCellAt(hit->control.x, hit->control.w, hit->count, tapX));
      return true;
    }
    return false;
  }
  if (hit->kind != InkRowKind::Bar) return false;
  InkBar bar;
  if (!inkBarOf(setting, bar)) return true;
  if (hit->bar.minus.contains(tapX, tapY)) {
    inkSetBar(setting, bar.index - 1);
  } else if (hit->bar.plus.contains(tapX, tapY)) {
    inkSetBar(setting, bar.index + 1);
  } else if (hit->bar.bar.contains(tapX, tapY)) {
    inkSetBar(setting, ink::barIndexAt(hit->bar.bar, bar.steps, tapX, bar.choices));
  }
  return true;  // a bar row has no other action
}

// Button readers: Confirm on a bar row starts changing it; Left / Right change it by a step, the side keys by five
// (one on a stepped bar), Confirm or Back end it.
bool SettingsActivity::handleInkBarEditing() {
  using Button = MappedInputManager::Button;
  const int sel = selectedSettingIndex - 1;
  InkBar bar;
  if (sel < 0 || sel >= settingsCount || !inkBarOf((*currentSettings)[sel], bar)) {
    inkBarEditing = false;
    return false;
  }
  const SettingInfo setting = (*currentSettings)[sel];
  if (mappedInput.wasReleased(Button::Confirm) || mappedInput.wasPressed(Button::Back)) {
    inkBarEditing = false;
    requestUpdate();
    return true;
  }
  const int big = bar.steps <= ink::BAR_MAX_CELLS + 1 ? 1 : 5;
  const auto stepBy = [this, &setting](const int delta) {
    InkBar now;
    if (inkBarOf(setting, now)) inkSetBar(setting, now.index + delta);
  };
  const auto left = mappedInput.menuButton(Button::Left);
  const auto right = mappedInput.menuButton(Button::Right);
  const auto up = mappedInput.menuButton(Button::Up);
  const auto down = mappedInput.menuButton(Button::Down);
  buttonNavigator.onRelease({right, right}, [&] { stepBy(1); });
  buttonNavigator.onRelease({left, left}, [&] { stepBy(-1); });
  buttonNavigator.onContinuous({right, right}, [&] { stepBy(1); });
  buttonNavigator.onContinuous({left, left}, [&] { stepBy(-1); });
  buttonNavigator.onRelease({down, down}, [&] { stepBy(big); });
  buttonNavigator.onRelease({up, up}, [&] { stepBy(-big); });
  return true;
}

const char* SettingsActivity::inkDisabledReason(const SettingInfo& setting, char* buffer, const size_t size) const {
  if (!isSettingDisabled(setting)) return nullptr;
  if (setting.valuePtr == &CrossPointSettings::darkModeScheduleEnabled) {
    return halClock.isAvailable() ? tr(STR_CLOCK_NOT_SET) : tr(STR_NO_CLOCK);
  }
  std::snprintf(buffer, size, I18N.get(StrId::STR_SETTING_OFF_WHILE), tr(STR_DISABLE_PAGE_TURN_GESTURES));
  return buffer;
}
