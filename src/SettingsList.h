#pragma once

#include <CrossInkHalFrontlight.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalTiltSensor.h>
#include <I18n.h>
#include <SdCardFontRegistry.h>
#include <WifiTransmitPower.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "CrossPointSettings.h"
#include "DarkModeScheduler.h"
#include "DeviceCapabilities.h"
#include "KOReaderCredentialStore.h"
#include "QuickActions.h"
#include "activities/settings/SettingsActivity.h"
#include "components/UITheme.h"
#include "util/Dictionary.h"
#include "util/DictionaryRegistry.h"
#include "util/FontFamilyLabel.h"
#include "util/FrontlightSchedule.h"

inline std::string fontSizePointLabel(const uint8_t pointSize) { return std::to_string(pointSize) + " pt"; }

inline SettingInfo buildBuiltinFontSizeSetting() {
  SettingInfo s;
  s.nameId = StrId::STR_FONT_SIZE;
  s.type = SettingType::ENUM;
  s.valuePtr = &CrossPointSettings::readerFontPointSize;
  s.key = "fontSize";
  s.category = StrId::STR_CAT_READER;
  s.enumStringValues.reserve(std::size(BUILTIN_READER_FONT_SIZES));
  s.enumRawValues.reserve(std::size(BUILTIN_READER_FONT_SIZES));
  for (uint8_t size : BUILTIN_READER_FONT_SIZES) {
    s.enumStringValues.push_back(fontSizePointLabel(size));
    s.enumRawValues.push_back(size);
  }

  return s;
}

inline SettingInfo buildSdFontSizeSetting(const SdCardFontFamilyInfo& family) {
  SettingInfo s;
  s.nameId = StrId::STR_FONT_SIZE;
  s.type = SettingType::ENUM;
  s.valuePtr = &CrossPointSettings::readerFontPointSize;
  s.key = "fontSize";
  s.category = StrId::STR_CAT_READER;

  const std::vector<uint8_t> sizes = family.availableSizes();
  s.enumStringValues.reserve(sizes.size());
  s.enumRawValues.reserve(sizes.size());
  for (size_t i = 0; i < sizes.size(); i++) {
    s.enumStringValues.push_back(fontSizePointLabel(sizes[i]));
    s.enumRawValues.push_back(sizes[i]);
  }
  return s;
}

inline void removeEnumRawValue(SettingInfo& setting, const uint8_t rawValue) {
  const auto it = std::find(setting.enumRawValues.begin(), setting.enumRawValues.end(), rawValue);
  if (it == setting.enumRawValues.end()) {
    return;
  }

  const size_t index = static_cast<size_t>(std::distance(setting.enumRawValues.begin(), it));
  setting.enumRawValues.erase(it);
  if (index < setting.enumValues.size()) {
    setting.enumValues.erase(setting.enumValues.begin() + index);
  }
}

inline bool settingKeyIs(const SettingInfo& setting, const char* key) {
  return setting.key && std::strcmp(setting.key, key) == 0;
}

inline bool isTiltPageTurnSetting(const SettingInfo& setting) {
  return settingKeyIs(setting, "tiltPageTurn") || settingKeyIs(setting, "tiltPageTurnDirection") ||
         settingKeyIs(setting, "tiltNextPageOnly") || settingKeyIs(setting, "tiltSensitivity") ||
         settingKeyIs(setting, "plusAutoRotate");
}

inline bool isPageGestureSettingDisabled(const SettingInfo& setting) {
  return SETTINGS.disablePageTurnGestures && (setting.valuePtr == &CrossPointSettings::pageTurnGesture ||
                                              setting.valuePtr == &CrossPointSettings::previousPageGesture);
}

// Dark Mode Schedule without a clock to go by.
inline bool isDarkScheduleDisabled(const SettingInfo& setting) {
  return setting.valuePtr == &CrossPointSettings::darkModeScheduleEnabled &&
         dark_schedule::clockState() != dark_schedule::Clock::Ready;
}

inline bool isSettingDisabled(const SettingInfo& setting) {
  return isPageGestureSettingDisabled(setting) || isDarkScheduleDisabled(setting);
}

inline bool isSideButtonActionSetting(const SettingInfo& setting) {
  return settingKeyIs(setting, "sideButtonUpShort") || settingKeyIs(setting, "sideButtonUpLong") ||
         settingKeyIs(setting, "sideButtonDownShort") || settingKeyIs(setting, "sideButtonDownLong");
}

inline bool isFrontButtonActionSetting(const SettingInfo& setting) {
  return settingKeyIs(setting, "frontButtonLeftLong") || settingKeyIs(setting, "frontButtonRightLong");
}

inline std::string sideButtonOptionLabel(const SettingInfo& setting, const uint8_t displayIndex) {
  if ((settingKeyIs(setting, "shortPwrBtn") || settingKeyIs(setting, "longPwrBtn")) &&
      displayIndex < setting.enumRawValues.size() && setting.enumRawValues[displayIndex] == CrossPointSettings::SLEEP) {
    return std::string(tr(STR_SLEEP)) + "/" + tr(STR_WAKE);
  }
  if ((isSideButtonActionSetting(setting) || isFrontButtonActionSetting(setting)) &&
      displayIndex < setting.enumRawValues.size()) {
    const uint8_t action = setting.enumRawValues[displayIndex];
    if (action == CrossPointSettings::SIDE_ROTATE_COUNTERCLOCKWISE ||
        action == CrossPointSettings::SIDE_ROTATE_CLOCKWISE || action == CrossPointSettings::SIDE_ROTATE_FLIP) {
      if (action == CrossPointSettings::SIDE_ROTATE_CLOCKWISE) return tr(STR_ROTATE_CW);
      if (action == CrossPointSettings::SIDE_ROTATE_FLIP) return tr(STR_ROTATE_FLIP);
      return tr(STR_ROTATE_CCW);
    }
  }
  return settingEnumOptionLabel(setting, displayIndex);
}

inline std::string sideButtonGroupLabel(const bool up) {
  return std::string(up ? tr(STR_DIR_LEFT) : tr(STR_DIR_RIGHT)) + "/" + (up ? tr(STR_DIR_UP) : tr(STR_DIR_DOWN));
}

inline SettingInfo buildFontSizeSetting(const SdCardFontRegistry* registry) {
  if (registry && SETTINGS.sdFontFamilyName[0] != '\0') {
    const SdCardFontFamilyInfo* family = registry->findFamily(SETTINGS.sdFontFamilyName);
    if (family && !family->files.empty()) {
      return buildSdFontSizeSetting(*family);
    }
  }
  return buildBuiltinFontSizeSetting();
}

inline uint8_t closestPointSizeIndex(const std::vector<uint8_t>& sizes, const uint8_t targetPointSize) {
  if (sizes.empty()) return 0;

  uint8_t bestIndex = 0;
  uint8_t bestDiff = UINT8_MAX;
  for (size_t i = 0; i < sizes.size(); i++) {
    const uint8_t size = sizes[i];
    const uint8_t diff = size > targetPointSize ? size - targetPointSize : targetPointSize - size;
    if (diff < bestDiff || (diff == bestDiff && size < sizes[bestIndex])) {
      bestIndex = static_cast<uint8_t>(i);
      bestDiff = diff;
    }
  }
  return bestIndex;
}

// Build the font family setting dynamically. When registry is non-null, SD card fonts
// are appended after the built-in fonts. Otherwise only built-in fonts are listed.
// Option 0 is Noto Sans and option 1 + i the SD family i: Bitter's FONT_FAMILY slot (value 1) is not offered.
inline SettingInfo buildFontFamilySetting(const SdCardFontRegistry* registry) {
  // Built-in font labels (StrId)
  std::vector<StrId> enumValues = {StrId::STR_NOTO_SANS};
  // Runtime string labels for SD card fonts
  std::vector<std::string> enumStringValues;

  // Reserve: first CrossPointSettings::BUILTIN_FONT_COUNT entries use StrId, rest use strings
  if (registry) {
    const auto& families = registry->getFamilies();
    enumStringValues.reserve(families.size());
    std::transform(families.begin(), families.end(), std::back_inserter(enumStringValues),
                   [](const SdCardFontFamilyInfo& f) { return fontFamilyLabel(f.name, fontFamilyPointSizeRange(f)); });
  }

  // Capture the SD font count for the lambdas
  const int sdFontCount = static_cast<int>(enumStringValues.size());

  // Total option count = built-in + SD card families
  // For the combined enumStringValues: we need all entries as strings (built-in names + SD names)
  // The render code checks enumStringValues first, then enumValues. So we build enumStringValues
  // with all options when SD fonts are present.
  std::vector<std::string> allStringValues;
  if (sdFontCount > 0) {
    constexpr auto builtinRange = BUILTIN_FONT_POINT_SIZE_RANGE;
    allStringValues.push_back(fontFamilyLabel(I18N.get(StrId::STR_NOTO_SANS), builtinRange));
    allStringValues.insert(allStringValues.end(), enumStringValues.begin(), enumStringValues.end());
  }

  SettingInfo s;
  s.nameId = StrId::STR_FONT_FAMILY;
  s.type = SettingType::ENUM;
  s.enumValues = std::move(enumValues);
  s.enumStringValues = std::move(allStringValues);
  s.key = "fontFamily";
  s.category = StrId::STR_CAT_READER;

  // Capture registry families by copy for the lambdas
  std::vector<std::string> sdFamilyNames;

  if (registry) {
    const auto& families = registry->getFamilies();
    sdFamilyNames.reserve(families.size());

    std::transform(families.begin(), families.end(), std::back_inserter(sdFamilyNames),
                   [](const SdCardFontFamilyInfo& f) { return f.name; });
  }

  s.valueGetter = [sdFamilyNames]() -> uint8_t {
    // If an SD card font is selected, find its index
    if (SETTINGS.sdFontFamilyName[0] != '\0') {
      for (int i = 0; i < static_cast<int>(sdFamilyNames.size()); i++) {
        if (sdFamilyNames[i] == SETTINGS.sdFontFamilyName) {
          return static_cast<uint8_t>(1 + i);
        }
      }
      // SD font name not found in registry — fall through to built-in
    }
    return 0;
  };

  s.valueSetter = [sdFamilyNames, registry](uint8_t v) {
    const uint8_t targetPointSize = SETTINGS.readerFontPointSize;

    if (v == 0) {
      SETTINGS.fontFamily = CrossPointSettings::NOTOSANS;
      SETTINGS.sdFontFamilyName[0] = '\0';
      SETTINGS.readerFontPointSize = closestBuiltinReaderPointSize(targetPointSize);
    } else {
      int sdIdx = v - 1;
      if (sdIdx < static_cast<int>(sdFamilyNames.size())) {
        const auto* family = registry ? registry->findFamily(sdFamilyNames[sdIdx]) : nullptr;
        const auto sizes = family ? family->availableSizes() : std::vector<uint8_t>{};
        if (sizes.empty()) return;
        SETTINGS.readerFontPointSize = sizes[closestPointSizeIndex(sizes, targetPointSize)];
        strncpy(SETTINGS.sdFontFamilyName, sdFamilyNames[sdIdx].c_str(), sizeof(SETTINGS.sdFontFamilyName) - 1);
        SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
      }
    }
  };

  return s;
}

inline SettingInfo buildDictionaryFontFamilySetting(const SdCardFontRegistry* registry) {
  SettingInfo s;
  s.nameId = StrId::STR_DICTIONARY_FONT;
  s.type = SettingType::ENUM;
  s.key = "dictionaryFont";
  s.category = StrId::STR_CAT_READER;
  s.enumStringValues.push_back(I18N.get(StrId::STR_USE_READER_FONT));

  std::vector<std::string> familyNames;
  if (registry) {
    const auto& families = registry->getFamilies();
    familyNames.reserve(families.size());
    s.enumStringValues.reserve(families.size() + 1);
    for (const auto& family : families) {
      familyNames.push_back(family.name);
      s.enumStringValues.push_back(family.name);
    }
  }

  s.valueGetter = [familyNames]() -> uint8_t {
    for (size_t i = 0; i < familyNames.size(); ++i) {
      if (familyNames[i] == SETTINGS.dictionarySdFontFamilyName) return static_cast<uint8_t>(i + 1);
    }
    return 0;
  };
  s.valueSetter = [familyNames](const uint8_t value) {
    if (value == 0 || value > familyNames.size()) {
      SETTINGS.dictionarySdFontFamilyName[0] = '\0';
      SETTINGS.dictionaryFontPointSize = 0;
      return;
    }
    strncpy(SETTINGS.dictionarySdFontFamilyName, familyNames[value - 1].c_str(),
            sizeof(SETTINGS.dictionarySdFontFamilyName) - 1);
    SETTINGS.dictionarySdFontFamilyName[sizeof(SETTINGS.dictionarySdFontFamilyName) - 1] = '\0';
  };
  return s;
}

inline SettingInfo buildDictionaryFontSizeSetting(const SdCardFontRegistry* registry) {
  SettingInfo s;
  s.nameId = StrId::STR_DICTIONARY_FONT_SIZE;
  s.type = SettingType::ENUM;
  s.valuePtr = &CrossPointSettings::dictionaryFontPointSize;
  s.key = "dictionaryFontSize";
  s.category = StrId::STR_CAT_READER;
  s.enumStringValues.push_back(I18N.get(StrId::STR_USE_READER_FONT_SIZE));
  s.enumRawValues.push_back(0);

  if (!registry) return s;
  // With no dedicated dictionary family, a non-zero dictionary size applies
  // to the reader's SD-card family. Built-in reader fonts have no selectable
  // files, so they deliberately retain just the "use reader size" entry.
  const char* familyName =
      SETTINGS.dictionarySdFontFamilyName[0] != '\0' ? SETTINGS.dictionarySdFontFamilyName : SETTINGS.sdFontFamilyName;
  if (familyName[0] == '\0') return s;
  const auto* family = registry->findFamily(familyName);
  if (!family) return s;

  const auto sizes = family->availableSizes();
  s.enumStringValues.reserve(sizes.size() + 1);
  s.enumRawValues.reserve(sizes.size() + 1);
  for (const uint8_t pointSize : sizes) {
    s.enumStringValues.push_back(fontSizePointLabel(pointSize));
    s.enumRawValues.push_back(pointSize);
  }
  return s;
}

inline SettingInfo buildDictionarySetting(const DictionaryRegistry& dictRegistry) {
  SettingInfo s;
  s.nameId = StrId::STR_DICTIONARY;
  s.type = SettingType::ENUM;
  s.key = "dictionary";
  s.category = StrId::STR_CAT_READER;
  s.enumStringValues.push_back(I18N.get(StrId::STR_NONE_OPT));

  const auto& entries = dictRegistry.getEntries();
  std::vector<std::string> paths;
  paths.reserve(entries.size());
  s.enumStringValues.reserve(entries.size() + 1);
  for (const auto& entry : entries) {
    paths.push_back(entry.basePath);
    s.enumStringValues.push_back(entry.name);
  }

  s.valueGetter = [paths]() -> uint8_t {
    const auto path = Dictionary::readConfiguredDictPath();
    const auto it = std::find(paths.begin(), paths.end(), path);
    return it == paths.end() ? 0 : static_cast<uint8_t>(std::distance(paths.begin(), it) + 1);
  };
  s.valueSetter = [paths = std::move(paths)](uint8_t value) {
    if (value <= paths.size()) {
      Dictionary::saveGlobalDictPath(value == 0 ? "" : paths[value - 1].c_str());
    }
  };

  return s;
}

inline SettingInfo buildSleepScreenSetting() {
  std::vector<StrId> labels = {StrId::STR_NONE_OPT,
                               StrId::STR_DARK,
                               StrId::STR_LIGHT,
                               StrId::STR_CUSTOM,
                               StrId::STR_COVER,
                               StrId::STR_COVER_CUSTOM,
                               StrId::STR_COVER_TRANSPARENT,
                               StrId::STR_PAGE_OVERLAY,
                               StrId::STR_READING_STATS,
                               StrId::STR_SLEEP_BOOK_CARD,
                               StrId::STR_SLEEP_BOOK_CARD_STATS,
                               StrId::STR_QUICK_RESUME};
  std::vector<uint8_t> rawValues = {
      static_cast<uint8_t>(CrossPointSettings::BLANK),
      static_cast<uint8_t>(CrossPointSettings::DARK),
      static_cast<uint8_t>(CrossPointSettings::LIGHT),
      static_cast<uint8_t>(CrossPointSettings::CUSTOM),
      static_cast<uint8_t>(CrossPointSettings::COVER),
      static_cast<uint8_t>(CrossPointSettings::COVER_CUSTOM),
      static_cast<uint8_t>(CrossPointSettings::COVER_OVERLAY),
      static_cast<uint8_t>(CrossPointSettings::OVERLAY),
      static_cast<uint8_t>(CrossPointSettings::READING_STATS_SLEEP),
      static_cast<uint8_t>(CrossPointSettings::MINIMAL_SLEEP),
      static_cast<uint8_t>(CrossPointSettings::MINIMAL_STATS_SLEEP),
      static_cast<uint8_t>(CrossPointSettings::QUICK_RESUME),
  };
#if defined(CROSSINK_ENABLE_VANQUYEN)
  labels.push_back(StrId::STR_VANQUYEN);
  rawValues.push_back(static_cast<uint8_t>(CrossPointSettings::VANQUYEN_SLEEP));
#endif
  SettingInfo s = SettingInfo::Enum(StrId::STR_SLEEP_SCREEN, &CrossPointSettings::sleepScreen, std::move(labels),
                                    "sleepScreen", StrId::STR_CAT_DISPLAY);
  s.withEnumRawValues(std::move(rawValues));
  return s;
}

enum class ShortcutOptionCatalog { PowerButton, ButtonChord, LongPress, HomeButton, SideButton };

constexpr uint8_t SHORTCUT_OPTION_UNAVAILABLE = UINT8_MAX;

inline uint8_t shortcutRawValue(const ShortcutOptionCatalog catalog, const CrossPointSettings::SHORT_PWRBTN action) {
  using Action = CrossPointSettings::SHORT_PWRBTN;
  using LongPress = CrossPointSettings::LONG_PRESS_MENU_ACTION;
  using Chord = CrossPointSettings::POWER_CHORD_ACTION;

  switch (catalog) {
    case ShortcutOptionCatalog::SideButton:
      if (action == Action::ROTATE_FLIP) return CrossPointSettings::SIDE_ROTATE_FLIP;
      if (action == Action::ROTATE_CW || action == Action::ROTATE_CCW) return SHORTCUT_OPTION_UNAVAILABLE;
      return static_cast<uint8_t>(action);
    case ShortcutOptionCatalog::PowerButton:
      return static_cast<uint8_t>(action);
    case ShortcutOptionCatalog::ButtonChord:
      switch (action) {
        case Action::IGNORE:
          return Chord::CHORD_DISABLED;
        case Action::SLEEP:
          return Chord::CHORD_SLEEP;
        case Action::PAGE_TURN:
          return Chord::CHORD_PAGE_TURN;
        case Action::PREVIOUS_PAGE:
          return Chord::CHORD_PREVIOUS_PAGE;
        case Action::TOGGLE_BOOKMARK:
          return Chord::CHORD_TOGGLE_BOOKMARK;
        case Action::READING_STATS:
          return Chord::CHORD_READING_STATS;
        case Action::MARK_FINISHED:
          return Chord::CHORD_MARK_FINISHED;
        case Action::FORCE_REFRESH:
          return Chord::CHORD_FORCE_REFRESH;
        case Action::TOGGLE_FONT:
          return Chord::CHORD_TOGGLE_FONT;
        case Action::TOGGLE_GUIDE_DOTS:
          return Chord::CHORD_TOGGLE_GUIDE_DOTS;
        case Action::TOGGLE_FOCUS_READING:
          return Chord::CHORD_TOGGLE_FOCUS_READING;
        case Action::CYCLE_PAGE_TURN:
          return Chord::CHORD_CYCLE_PAGE_TURN;
        case Action::SYNC_PROGRESS:
          return Chord::CHORD_SYNC_PROGRESS;
        case Action::NEARBY_POSITION_SYNC:
          return Chord::CHORD_NEARBY_POSITION_SYNC;
        case Action::LIBRARY:
          return Chord::CHORD_LIBRARY;
        case Action::SELECT_CHAPTER:
          return Chord::CHORD_SELECT_CHAPTER;
        case Action::ROTATE_FLIP:
          return Chord::CHORD_ROTATE_FLIP;
        case Action::FILE_TRANSFER:
          return Chord::CHORD_FILE_TRANSFER;
        case Action::CALIBRE_WIRELESS:
          return Chord::CHORD_CALIBRE_WIRELESS;
        case Action::JOIN_NETWORK:
          return Chord::CHORD_JOIN_NETWORK;
        case Action::CREATE_HOTSPOT:
          return Chord::CHORD_CREATE_HOTSPOT;
        case Action::SCREENSHOT:
          return Chord::CHORD_SCREENSHOT;
        case Action::TOGGLE_DARK_MODE:
          return Chord::CHORD_TOGGLE_DARK_MODE;
        case Action::FOOTNOTES:
          return Chord::CHORD_FOOTNOTES;
        case Action::FILE_BROWSER:
          return Chord::CHORD_FILE_BROWSER;
        case Action::CREATE_CLIPPING:
          return Chord::CHORD_CREATE_CLIPPING;
        case Action::LOOKUP_WORD:
          return Chord::CHORD_LOOKUP_WORD;
        case Action::TOGGLE_HOME_BUTTON_IN_READER:
          return Chord::CHORD_TOGGLE_HOME_BUTTON;
        case Action::QUICK_ACTIONS:
          return Chord::CHORD_QUICK_ACTIONS;
        case Action::TOGGLE_FRONTLIGHT:
          return Chord::CHORD_TOGGLE_FRONTLIGHT;
        case Action::TOGGLE_TOUCHSCREEN:
          return Chord::CHORD_TOGGLE_TOUCHSCREEN;
        case Action::TOGGLE_PAGE_TURN_GESTURES:
          return Chord::CHORD_TOGGLE_PAGE_TURN_GESTURES;
        case Action::QUICK_LOCK:
          return Chord::CHORD_QUICK_LOCK;
        case Action::HOME_READER:
          return Chord::CHORD_HOME_READER;
        case Action::BACK_HOME:
          return Chord::CHORD_BACK_HOME;
        case Action::TOGGLE_TILT_PAGE_TURN:
          return SHORTCUT_OPTION_UNAVAILABLE;
        default:
          return SHORTCUT_OPTION_UNAVAILABLE;
      }
      break;
    case ShortcutOptionCatalog::LongPress:
      switch (action) {
        case Action::IGNORE:
          return LongPress::LONG_MENU_OFF;
        case Action::SLEEP:
          return LongPress::LONG_MENU_SLEEP;
        case Action::TOGGLE_BOOKMARK:
          return LongPress::LONG_MENU_TOGGLE_BOOKMARK;
        case Action::READING_STATS:
          return LongPress::LONG_MENU_READING_STATS;
        case Action::MARK_FINISHED:
          return LongPress::LONG_MENU_MARK_FINISHED;
        case Action::FORCE_REFRESH:
          return LongPress::LONG_MENU_REFRESH_SCREEN;
        case Action::TOGGLE_FONT:
          return LongPress::LONG_MENU_CHANGE_FONT;
        case Action::TOGGLE_GUIDE_DOTS:
          return LongPress::LONG_MENU_TOGGLE_GUIDE_DOTS;
        case Action::TOGGLE_FOCUS_READING:
          return LongPress::LONG_MENU_TOGGLE_FOCUS;
        case Action::CYCLE_PAGE_TURN:
          return LongPress::LONG_MENU_CYCLE_PAGE_TURN;
        case Action::TOGGLE_TILT_PAGE_TURN:
          return LongPress::LONG_MENU_TOGGLE_TILT_PAGE_TURN;
        case Action::SYNC_PROGRESS:
          return LongPress::LONG_MENU_SYNC_PROGRESS;
        case Action::FILE_TRANSFER:
          return LongPress::LONG_MENU_FILE_TRANSFER;
        case Action::CALIBRE_WIRELESS:
          return LongPress::LONG_MENU_CALIBRE_WIRELESS;
        case Action::JOIN_NETWORK:
          return LongPress::LONG_MENU_JOIN_NETWORK;
        case Action::CREATE_HOTSPOT:
          return LongPress::LONG_MENU_CREATE_HOTSPOT;
        case Action::SCREENSHOT:
          return LongPress::LONG_MENU_SCREENSHOT;
        case Action::TOGGLE_DARK_MODE:
          return LongPress::LONG_MENU_TOGGLE_DARK_MODE;
        case Action::FOOTNOTES:
          return LongPress::LONG_MENU_FOOTNOTES;
        case Action::FILE_BROWSER:
          return LongPress::LONG_MENU_FILE_BROWSER;
        case Action::CREATE_CLIPPING:
          return LongPress::LONG_MENU_CREATE_CLIPPING;
        case Action::LOOKUP_WORD:
          return LongPress::LONG_MENU_LOOKUP_WORD;
        case Action::QUICK_ACTIONS:
          return LongPress::LONG_MENU_QUICK_ACTIONS;
        case Action::QUICK_LOCK:
          return LongPress::LONG_MENU_QUICK_LOCK;
        case Action::LIBRARY:
          return LongPress::LONG_MENU_LIBRARY;
        case Action::HOME_READER:
          return LongPress::LONG_MENU_HOME_READER;
        case Action::BACK_HOME:
          return LongPress::LONG_MENU_BACK_HOME;
        case Action::SELECT_CHAPTER:
          return LongPress::LONG_MENU_SELECT_CHAPTER;
        case Action::ROTATE_FLIP:
          return LongPress::LONG_MENU_ROTATE_FLIP;
        case Action::TOGGLE_PAGE_TURN_GESTURES:
          return LongPress::LONG_MENU_TOGGLE_PAGE_TURN_GESTURES;
        case Action::PAGE_TURN:
        case Action::PREVIOUS_PAGE:
        case Action::NEARBY_POSITION_SYNC:
        case Action::TOGGLE_HOME_BUTTON_IN_READER:
        case Action::TOGGLE_FRONTLIGHT:
        case Action::TOGGLE_TOUCHSCREEN:
          return SHORTCUT_OPTION_UNAVAILABLE;
        default:
          return SHORTCUT_OPTION_UNAVAILABLE;
      }
      break;
    case ShortcutOptionCatalog::HomeButton:
      switch (action) {
        case Action::BACK_HOME:
          return CrossPointSettings::HOME_BUTTON_BACK_HOME;
        case Action::TOGGLE_TILT_PAGE_TURN:
        case Action::TOGGLE_HOME_BUTTON_IN_READER:
        case Action::TOGGLE_FRONTLIGHT:
          return SHORTCUT_OPTION_UNAVAILABLE;
        default:
          return static_cast<uint8_t>(action);
      }
  }

  return SHORTCUT_OPTION_UNAVAILABLE;
}

inline void appendShortcutOptions(SettingInfo& setting, const ShortcutOptionCatalog catalog) {
  const size_t extraOptions = catalog == ShortcutOptionCatalog::PowerButton ? 2 : 0;
  setting.enumValues.reserve(QuickActions::shortcutActionOrder.size() + 3 + extraOptions);
  setting.enumRawValues.reserve(QuickActions::shortcutActionOrder.size() + 3 + extraOptions);

  if (catalog == ShortcutOptionCatalog::HomeButton) {
    setting.enumValues.push_back(StrId::STR_BACK_HOME);
    setting.enumRawValues.push_back(CrossPointSettings::HOME_BUTTON_BACK_HOME);
    setting.enumValues.push_back(StrId::STR_HOME_READER);
    setting.enumRawValues.push_back(CrossPointSettings::HOME_READER);
    if (Frontlight.present()) {
      setting.enumValues.push_back(StrId::STR_TOGGLE_FRONTLIGHT);
      setting.enumRawValues.push_back(CrossPointSettings::HOME_BUTTON_TOGGLE_FRONTLIGHT);
    }
    setting.enumValues.push_back(StrId::STR_READER_MENU);
    setting.enumRawValues.push_back(CrossPointSettings::HOME_BUTTON_READER_MENU);
  }

  for (const auto action : QuickActions::shortcutActionOrder) {
    if (catalog == ShortcutOptionCatalog::HomeButton &&
        (action == CrossPointSettings::HOME_READER || action == CrossPointSettings::BACK_HOME))
      continue;
    // Persist a saved stats shortcut even while tracking is disabled. The UI
    // removes it in getSettingsList(); availability must not invalidate storage.
    if (action != CrossPointSettings::READING_STATS && !QuickActions::isActionAvailable(static_cast<uint8_t>(action)))
      continue;
    const uint8_t rawValue = shortcutRawValue(catalog, action);
    if (rawValue == SHORTCUT_OPTION_UNAVAILABLE) continue;
    setting.enumValues.push_back(QuickActions::actionLabel(static_cast<uint8_t>(action)));
    setting.enumRawValues.push_back(rawValue);
    if (catalog == ShortcutOptionCatalog::PowerButton && action == CrossPointSettings::SLEEP) {
      setting.enumValues.push_back(StrId::STR_SLEEP);
      setting.enumRawValues.push_back(CrossPointSettings::SLEEP_ONLY);
      setting.enumValues.push_back(StrId::STR_WAKE);
      setting.enumRawValues.push_back(CrossPointSettings::WAKE_ONLY);
    }
  }
}

inline SettingInfo buildShortcutSetting(const StrId nameId, uint8_t CrossPointSettings::* const valuePtr,
                                        const char* const key, const ShortcutOptionCatalog catalog) {
  SettingInfo setting = SettingInfo::Enum(nameId, valuePtr, std::vector<StrId>{}, key, StrId::STR_CAT_CONTROLS);
  appendShortcutOptions(setting, catalog);
  return setting;
}

inline SettingInfo buildHomeButtonActionSetting(const StrId nameId, uint8_t CrossPointSettings::* const valuePtr,
                                                const char* const key) {
  return buildShortcutSetting(nameId, valuePtr, key, ShortcutOptionCatalog::HomeButton);
}

inline SettingInfo buildSideButtonActionSetting(const StrId nameId, uint8_t CrossPointSettings::* const valuePtr,
                                                const char* const key) {
  SettingInfo setting = buildShortcutSetting(nameId, valuePtr, key, ShortcutOptionCatalog::SideButton);
  constexpr std::pair<CrossPointSettings::SIDE_BUTTON_ACTION, StrId> readerActions[] = {
      {CrossPointSettings::SIDE_PREVIOUS_CHAPTER, StrId::STR_PREVIOUS_CHAPTER},
      {CrossPointSettings::SIDE_NEXT_CHAPTER, StrId::STR_NEXT_CHAPTER},
      {CrossPointSettings::SIDE_INCREASE_FONT, StrId::STR_INCREASE_FONT_SIZE},
      {CrossPointSettings::SIDE_DECREASE_FONT, StrId::STR_DECREASE_FONT_SIZE},
      {CrossPointSettings::SIDE_ROTATE_COUNTERCLOCKWISE, StrId::STR_LONG_PRESS_BEHAVIOR_ORIENTATION},
      {CrossPointSettings::SIDE_ROTATE_CLOCKWISE, StrId::STR_LONG_PRESS_BEHAVIOR_ORIENTATION},
  };
  for (const auto& [action, label] : readerActions) {
    setting.enumValues.push_back(label);
    setting.enumRawValues.push_back(action);
  }
  return setting;
}

// Shared settings list used by both the device settings UI and the web settings API.
// Each entry has a key (for JSON API) and category (for grouping).
// ACTION-type entries and entries without a key are device-only.
//
// UI consumers own their descriptors; persistence visits and releases each entry.
// Counts include conditional publisher-font, touch and slide-switch entries.
// This fork adds 9 entries (the Wi-Fi switch is the 9th) to upstream's 112 (3 Slideshow, 2 Pokemon, 3 feature switches: Pokemon,
// Applications, Slideshow), plus Bluetooth and Desk where built. Keep it exact: one entry too many
// doubles the vector - the simulator smoke test checks it.
#if CROSSINK_BLUETOOTH
inline constexpr size_t BLUETOOTH_SETTINGS_COUNT = 1;
#else
inline constexpr size_t BLUETOOTH_SETTINGS_COUNT = 0;
#endif
#if FREEINK_DEVICE_METALIO_PLUS
#if CROSSINK_AI_VOICE
inline constexpr size_t PLUS_SETTINGS_COUNT = 14;  // standby before power off, standby type, CPU power saving, speaker volume, side keys, 4 front keys, vibration, auto-rotate, page turn animation, screen sweep, AI key (SettingsList.cpp)
#else
inline constexpr size_t PLUS_SETTINGS_COUNT = 13;  // standby before power off, standby type, CPU power saving, speaker volume, side keys, 4 front keys, vibration, auto-rotate, page turn animation, screen sweep (SettingsList.cpp)
#endif
#else
inline constexpr size_t PLUS_SETTINGS_COUNT = 0;
#endif
#if CROSSINK_DESK
inline constexpr size_t DESK_SETTINGS_COUNT = 19;  // Desk mode (SettingsList.cpp, under CROSSINK_DESK)
#else
inline constexpr size_t DESK_SETTINGS_COUNT = 0;
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
inline constexpr size_t VANQUYEN_SETTINGS_COUNT = 3;  // its on/off switch, its orientation, the cultivator's look
#else
inline constexpr size_t VANQUYEN_SETTINGS_COUNT = 0;
#endif
#if CROSSINK_TTS
inline constexpr size_t TTS_SETTINGS_COUNT = 4;  // read aloud voice, size, speed, highlight (SettingsList.cpp)
#else
inline constexpr size_t TTS_SETTINGS_COUNT = 0;
#endif
// The SD font size range (SettingsList.cpp): not on the Plus, which downloads only its own size set.
#if (defined(FREEINK_DEVICE_METALIO_PLUS) && FREEINK_DEVICE_METALIO_PLUS) || defined(SIMULATOR_DEVICE_METALIO_PLUS)
inline constexpr size_t SD_FONT_RANGE_SETTINGS_COUNT = 0;
#else
inline constexpr size_t SD_FONT_RANGE_SETTINGS_COUNT = 1;
#endif
#if CROSSINK_SCALABLE_FONTS
inline constexpr size_t BASE_SETTINGS_CAPACITY = 137 + SD_FONT_RANGE_SETTINGS_COUNT + (CROSSINK_APP_CAP_TOUCH ? 5 : 1) +
                                                 BLUETOOTH_SETTINGS_COUNT + DESK_SETTINGS_COUNT + PLUS_SETTINGS_COUNT +
                                                 TTS_SETTINGS_COUNT + VANQUYEN_SETTINGS_COUNT;
#else
inline constexpr size_t BASE_SETTINGS_CAPACITY = 136 + SD_FONT_RANGE_SETTINGS_COUNT + (CROSSINK_APP_CAP_TOUCH ? 5 : 1) +
                                                 BLUETOOTH_SETTINGS_COUNT + DESK_SETTINGS_COUNT + PLUS_SETTINGS_COUNT +
                                                 TTS_SETTINGS_COUNT + VANQUYEN_SETTINGS_COUNT;
#endif

#if FREEINK_DEVICE_PICCO
inline constexpr size_t SLIDE_SWITCH_SETTINGS_COUNT = 1;
#else
inline constexpr size_t SLIDE_SWITCH_SETTINGS_COUNT = 0;
#endif

inline size_t getBaseSettingsCapacity() { return BASE_SETTINGS_CAPACITY + 4 + SLIDE_SWITCH_SETTINGS_COUNT; }

using SettingVisitor = void (*)(SettingInfo&&, void*);
// Inspect or move each descriptor during the callback; borrowed references expire on return.
void forEachBaseSetting(SettingVisitor visitor, void* context);

template <typename Visitor>
void forEachBaseSetting(Visitor&& visitor) {
  forEachBaseSetting(
      [](SettingInfo&& setting, void* context) {
        (*static_cast<std::remove_reference_t<Visitor>*>(context))(std::move(setting));
      },
      &visitor);
}

// The rows getSettingsList() adds for a dictionary registry.
inline constexpr size_t DICTIONARY_SETTINGS_COUNT = 3;

// With a category, only its rows and those without one, counted first so that the vector never grows: every row at once
// is one block of 24 KB, which the X3 / X4 do not have while the Library is scanned (PLAN 227).
std::vector<SettingInfo> getBaseSettingsList(StrId category = StrId::STR_NONE_OPT);

inline std::vector<SettingInfo> getSettingsList(const SdCardFontRegistry* registry = nullptr,
                                                const DictionaryRegistry* dictRegistry = nullptr,
                                                const StrId category = StrId::STR_NONE_OPT) {
  std::vector<SettingInfo> v = getBaseSettingsList(category);
  // Availability controls the UI, never whether preferences survive a save.
  if (!QuickActions::supportsTiltPageTurn()) {
    v.erase(std::remove_if(v.begin(), v.end(), isTiltPageTurnSetting), v.end());
    for (auto& setting : v) {
      if (settingKeyIs(setting, "shortPwrBtn") || settingKeyIs(setting, "longPwrBtn")) {
        removeEnumRawValue(setting, static_cast<uint8_t>(CrossPointSettings::TOGGLE_TILT_PAGE_TURN));
      } else if (setting.nameId == StrId::STR_LONG_PRESS_MENU_ACTION ||
                 setting.nameId == StrId::STR_LONG_PRESS_BACK_ACTION) {
        removeEnumRawValue(setting, static_cast<uint8_t>(CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN));
      }
    }
  }
  if (!SETTINGS.shouldTrackReadingStats()) {
    for (auto& setting : v) {
      if (setting.valuePtr == &CrossPointSettings::sleepScreen) {
        removeEnumRawValue(setting, static_cast<uint8_t>(CrossPointSettings::READING_STATS_SLEEP));
        removeEnumRawValue(setting, static_cast<uint8_t>(CrossPointSettings::MINIMAL_STATS_SLEEP));
      } else if (setting.valuePtr == &CrossPointSettings::shortPwrBtn ||
                 setting.valuePtr == &CrossPointSettings::longPwrBtn ||
                 setting.valuePtr == &CrossPointSettings::homeButtonTapAction ||
                 setting.valuePtr == &CrossPointSettings::homeButtonDoubleTapAction ||
                 setting.valuePtr == &CrossPointSettings::homeButtonLongPressAction ||
                 isSideButtonActionSetting(setting) || isFrontButtonActionSetting(setting)) {
        removeEnumRawValue(setting, CrossPointSettings::READING_STATS);
      } else if (setting.valuePtr == &CrossPointSettings::powerChordAction ||
                 setting.valuePtr == &CrossPointSettings::sideButtonChordAction) {
        removeEnumRawValue(setting,
                           shortcutRawValue(ShortcutOptionCatalog::ButtonChord, CrossPointSettings::READING_STATS));
      } else if (setting.valuePtr == &CrossPointSettings::longPressMenuAction ||
                 setting.valuePtr == &CrossPointSettings::longPressBackAction) {
        removeEnumRawValue(setting, static_cast<uint8_t>(CrossPointSettings::LONG_MENU_READING_STATS));
      }
    }
  }
  if (!deviceHasFrontButtons()) {
    v.erase(
        std::remove_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_MENU_NAVIGATION; }),
        v.end());
  }
  const bool hasTouch = gpio.hasTouch();
  if (!hasTouch) {
    v.erase(std::remove_if(v.begin(), v.end(),
                           [](const SettingInfo& s) {
                             return s.nameId == StrId::STR_WORD_HOLD_ACTION ||
                                    s.nameId == StrId::STR_DISABLE_TOUCHSCREEN || s.nameId == StrId::STR_NEXT_PAGE ||
                                    s.nameId == StrId::STR_PREV_PAGE || s.nameId == StrId::STR_TAP_HIDE_STATUS_BAR ||
                                    s.nameId == StrId::STR_PINCH_FONT_RESIZE ||
                                    s.nameId == StrId::STR_TWO_FINGER_ROTATION ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_UP ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_DOWN ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_LEFT ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_RIGHT ||
                                    s.nameId == StrId::STR_LEFT_EDGE_UP || s.nameId == StrId::STR_LEFT_EDGE_DOWN ||
                                    s.nameId == StrId::STR_RIGHT_EDGE_UP || s.nameId == StrId::STR_RIGHT_EDGE_DOWN;
                           }),
            v.end());
  }
  if (!gpio.supportsMultiTouch()) {
    v.erase(std::remove_if(v.begin(), v.end(),
                           [](const SettingInfo& s) {
                             return s.nameId == StrId::STR_PINCH_FONT_RESIZE ||
                                    s.nameId == StrId::STR_TWO_FINGER_ROTATION ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_UP ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_DOWN ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_LEFT ||
                                    s.nameId == StrId::STR_TWO_FINGER_SWIPE_RIGHT;
                           }),
            v.end());
  }
  for (auto& setting : v) {
    const bool isConfigurableSwipe =
        setting.nameId == StrId::STR_TWO_FINGER_SWIPE_UP || setting.nameId == StrId::STR_TWO_FINGER_SWIPE_DOWN ||
        setting.nameId == StrId::STR_TWO_FINGER_SWIPE_LEFT || setting.nameId == StrId::STR_TWO_FINGER_SWIPE_RIGHT ||
        setting.nameId == StrId::STR_LEFT_EDGE_UP || setting.nameId == StrId::STR_LEFT_EDGE_DOWN ||
        setting.nameId == StrId::STR_RIGHT_EDGE_UP || setting.nameId == StrId::STR_RIGHT_EDGE_DOWN;
    if (!isConfigurableSwipe) continue;
    if (!Frontlight.present()) {
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_BRIGHTNESS);
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_BRIGHTNESS);
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_WARMTH);
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_WARMTH);
    } else if (!Frontlight.hasColorTemperature()) {
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_WARMTH);
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_WARMTH);
    }
  }
  if (hasTouch) {
    v.erase(std::remove_if(v.begin(), v.end(),
                           [](const SettingInfo& s) {
                             return s.nameId == StrId::STR_FRONT_BTN_FOLLOW_ORIENTATION ||
                                    s.nameId == StrId::STR_SUNLIGHT_FADING_FIX;
                           }),
            v.end());

  }
  if (!gpio.hasHomeKey()) {
    v.erase(std::remove_if(v.begin(), v.end(),
                           [](const SettingInfo& s) {
                             return s.nameId == StrId::STR_IN_READER || s.nameId == StrId::STR_HOME_BUTTON_TAP ||
                                    s.nameId == StrId::STR_HOME_BUTTON_DOUBLE_TAP ||
                                    settingKeyIs(s, "homeButtonLongPressAction");
                           }),
            v.end());
    for (auto& setting : v) {
      if (settingKeyIs(setting, "shortPwrBtn") || settingKeyIs(setting, "longPwrBtn")) {
        removeEnumRawValue(setting, CrossPointSettings::TOGGLE_HOME_BUTTON_IN_READER);
      } else if (settingKeyIs(setting, "powerChordAction") || settingKeyIs(setting, "sideButtonChordAction")) {
        removeEnumRawValue(setting, shortcutRawValue(ShortcutOptionCatalog::ButtonChord,
                                                     CrossPointSettings::TOGGLE_HOME_BUTTON_IN_READER));
      }
    }
  }
  if (!Frontlight.present() || !gpio.hasTouch()) {
    for (auto& setting : v) {
      if (!settingKeyIs(setting, "shortPwrBtn") && !settingKeyIs(setting, "longPwrBtn") &&
          !settingKeyIs(setting, "powerChordAction") && !settingKeyIs(setting, "sideButtonChordAction")) {
        continue;
      }
      const auto catalog = settingKeyIs(setting, "powerChordAction") || settingKeyIs(setting, "sideButtonChordAction")
                               ? ShortcutOptionCatalog::ButtonChord
                               : ShortcutOptionCatalog::PowerButton;
      if (!Frontlight.present()) {
        removeEnumRawValue(setting, shortcutRawValue(catalog, CrossPointSettings::TOGGLE_FRONTLIGHT));
      }
      if (!gpio.hasTouch()) {
        removeEnumRawValue(setting, shortcutRawValue(catalog, CrossPointSettings::TOGGLE_TOUCHSCREEN));
      }
    }
  }
  if (!CrossPointSettings::isRefreshNeverAvailable()) {
    for (auto& setting : v) {
      if (setting.nameId == StrId::STR_REFRESH_FREQ) {
        removeEnumRawValue(setting, CrossPointSettings::REFRESH_NEVER);
      }
    }
  }
  if (registry && registry->getFamilyCount() > 0) {
    auto it = std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_FONT_FAMILY; });
    if (it != v.end()) {
      *it = buildFontFamilySetting(registry);
    }
    auto fontSizeIt =
        std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_FONT_SIZE; });
    if (fontSizeIt != v.end()) {
      *fontSizeIt = buildFontSizeSetting(registry);
    }
  }
  if (dictRegistry && (category == StrId::STR_NONE_OPT || category == StrId::STR_CAT_READER)) {
    if (dictRegistry->count() > 0) {
      auto fontSizeIt =
          std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_FONT_SIZE; });
      const size_t insertIndex =
          fontSizeIt == v.end() ? v.size() : static_cast<size_t>(std::distance(v.begin(), fontSizeIt) + 1);
      v.insert(v.begin() + insertIndex, buildDictionaryFontFamilySetting(registry));
      v.insert(v.begin() + insertIndex + 1, buildDictionaryFontSizeSetting(registry));
    }
    auto guideIt =
        std::find_if(v.begin(), v.end(), [](const SettingInfo& s) { return s.nameId == StrId::STR_GUIDE_READING; });
    const auto insertPos = guideIt == v.end() ? v.end() : guideIt + 1;
    v.insert(insertPos, buildDictionarySetting(*dictRegistry));
  }
  return v;
}

inline void addSettingByName(std::vector<SettingInfo>& target, const std::vector<SettingInfo>& allSettings,
                             StrId nameId) {
  const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                               [nameId](const auto& setting) { return setting.nameId == nameId; });
  if (it != allSettings.end()) {
    target.push_back(*it);
  }
}

inline void addSettingByKey(std::vector<SettingInfo>& target, const std::vector<SettingInfo>& allSettings,
                            const char* key);

inline std::vector<SettingInfo> buildReaderSettingsParentList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> readerSettings;
  readerSettings.reserve(13);
  readerSettings.push_back(SettingInfo::Submenu(StrId::STR_READER_FONT_OPTIONS, SettingAction::ReaderFontOptions));
  readerSettings.push_back(SettingInfo::Submenu(StrId::STR_READER_PAGE_LAYOUT, SettingAction::ReaderPageLayout));
  readerSettings.push_back(SettingInfo::Action(StrId::STR_STATUS_BARS, SettingAction::CustomiseStatusBar));
  addSettingByName(readerSettings, allSettings, StrId::STR_PUBLISHER_PAGE_NUMBERS);
  addSettingByName(readerSettings, allSettings, StrId::STR_DISABLE_TOUCHSCREEN);
  addSettingByName(readerSettings, allSettings, StrId::STR_EMBEDDED_STYLE);
  addSettingByName(readerSettings, allSettings, StrId::STR_IMAGES);
#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: the page-turn wipe (src/platform/PlusPageWipe).
  addSettingByKey(readerSettings, allSettings, "plusPageAnimation");
#endif
  addSettingByName(readerSettings, allSettings, StrId::STR_DICTIONARY);
  readerSettings.push_back(SettingInfo::Action(StrId::STR_DOWNLOAD_DICTIONARIES, SettingAction::DownloadDictionaries));
  addSettingByKey(readerSettings, allSettings, "saveVocabulary");
  addSettingByName(readerSettings, allSettings, StrId::STR_INDEXING_METHOD);
  return readerSettings;
}

inline std::vector<SettingInfo> buildBookReaderSettingsParentList(const std::vector<SettingInfo>& allSettings) {
  auto settings = buildReaderSettingsParentList(allSettings);
  settings.erase(
      std::remove_if(settings.begin(), settings.end(),
                     [](const SettingInfo& setting) {
                       // A reader-wide choice, not one of the book's own settings.
                       return setting.nameId == StrId::STR_DISABLE_TOUCHSCREEN ||
                              setting.nameId == StrId::STR_DOWNLOAD_DICTIONARIES ||
                              setting.nameId == StrId::STR_SAVE_VOCABULARY;
                     }),
      settings.end());
  return settings;
}

inline std::vector<SettingInfo> buildReaderFontSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(16);
  addSettingByName(settings, allSettings, StrId::STR_FONT_FAMILY);
  addSettingByName(settings, allSettings, StrId::STR_FONT_SIZE);
  addSettingByName(settings, allSettings, StrId::STR_PUBLISHER_FONTS);
  addSettingByName(settings, allSettings, StrId::STR_DICTIONARY_FONT);
  addSettingByName(settings, allSettings, StrId::STR_DICTIONARY_FONT_SIZE);
  addSettingByName(settings, allSettings, StrId::STR_LINE_SPACING);
  addSettingByName(settings, allSettings, StrId::STR_WORD_SPACING);
  addSettingByName(settings, allSettings, StrId::STR_CHARACTER_SPACING);
  addSettingByName(settings, allSettings, StrId::STR_TEXT_AA);
#if FREEINK_DEVICE_EEGO_A4
  addSettingByName(settings, allSettings, StrId::STR_TWO_TONE_TEXT_AA);
#endif
  addSettingByName(settings, allSettings, StrId::STR_TEXT_DARKNESS);
  addSettingByName(settings, allSettings, StrId::STR_FOCUS_READING);
  addSettingByName(settings, allSettings, StrId::STR_GUIDE_READING);
  addSettingByName(settings, allSettings, StrId::STR_RULED_LINES);
  settings.push_back(SettingInfo::Action(StrId::STR_DOWNLOAD_FONTS, SettingAction::DownloadFonts));
  addSettingByName(settings, allSettings, StrId::STR_SD_FONT_SIZE_RANGE);
  return settings;
}

inline std::vector<SettingInfo> buildReaderPageLayoutSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(8);
  addSettingByName(settings, allSettings, StrId::STR_ORIENTATION);
  addSettingByName(settings, allSettings, StrId::STR_SCREEN_MARGIN);
  addSettingByName(settings, allSettings, StrId::STR_PARA_ALIGNMENT);
  addSettingByName(settings, allSettings, StrId::STR_HYPHENATION);
  settings.push_back(SettingInfo::Action(StrId::STR_HYPHENATION_PACKS, SettingAction::ManageHyphenation));
  addSettingByName(settings, allSettings, StrId::STR_WHOLE_HEADINGS);
  addSettingByName(settings, allSettings, StrId::STR_EXTRA_SPACING);
  addSettingByName(settings, allSettings, StrId::STR_FORCE_PARAGRAPH_INDENTS);
  return settings;
}

inline std::vector<SettingInfo> buildReaderScreenMarginSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(2);
  addSettingByName(settings, allSettings, StrId::STR_TOP_BOTTOM);
  addSettingByName(settings, allSettings, StrId::STR_LEFT_RIGHT);
  return settings;
}

inline void addSettingByKey(std::vector<SettingInfo>& target, const std::vector<SettingInfo>& allSettings,
                            const char* key) {
  const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                               [key](const auto& setting) { return settingKeyIs(setting, key); });
  if (it != allSettings.end()) {
    target.push_back(*it);
  }
}

inline bool hasSettingByName(const std::vector<SettingInfo>& allSettings, StrId nameId) {
  return std::any_of(allSettings.begin(), allSettings.end(),
                     [nameId](const auto& setting) { return setting.nameId == nameId; });
}

inline bool hasSideButtonChordSetting(const std::vector<SettingInfo>& allSettings) {
  return deviceSupportsSideButtonChord(gpio) && hasSettingByName(allSettings, StrId::STR_SIDE_BUTTON_CHORD);
}

inline std::vector<SettingInfo> buildControlsSettingsParentList(const std::vector<SettingInfo>& allSettings) {
  const bool hasTiltPageTurnSetting = hasSettingByName(allSettings, StrId::STR_TILT_PAGE_TURN);
  const bool hasTiltPageTurnDirectionSetting = hasSettingByName(allSettings, StrId::STR_TILT_PAGE_TURN_DIRECTION);
  const bool hasTiltNextPageOnlySetting = hasSettingByName(allSettings, StrId::STR_TILT_NEXT_PAGE_ONLY);
  const bool hasTiltSensitivitySetting = hasSettingByName(allSettings, StrId::STR_TILT_SENSITIVITY);
  const bool hasTapsGestures = hasSettingByName(allSettings, StrId::STR_NEXT_PAGE);
  const bool hasFrontButtons = deviceHasFrontButtons();
  const bool hasHomeKey = gpio.hasHomeKey();

  std::vector<SettingInfo> settings;
  settings.reserve(3 + SLIDE_SWITCH_SETTINGS_COUNT + (hasHomeKey ? 1u : 0u) + (hasFrontButtons ? 2u : 0u) +
                   (hasTiltPageTurnSetting ? 1u : 0u) + (hasTiltPageTurnDirectionSetting ? 1u : 0u) +
                   (hasTiltNextPageOnlySetting ? 1u : 0u) + (hasTiltSensitivitySetting ? 1u : 0u) +
                   (hasTapsGestures ? 1u : 0u) + 2u);
  if (hasHomeKey) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_HOME_BUTTON, SettingAction::ControlsHomeButton));
  }
  settings.push_back(SettingInfo::Submenu(StrId::STR_POWER_BUTTON, SettingAction::ControlsPowerButton));
  if (hasFrontButtons) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_FRONT_BUTTONS, SettingAction::ControlsFrontButtons));
  }
  settings.push_back(SettingInfo::Submenu(StrId::STR_SIDE_BUTTONS, SettingAction::ControlsSideButtons));
  settings.push_back(SettingInfo::Action(StrId::STR_QUICK_ACTIONS, SettingAction::QuickActions));
  // xteink-pokemon: the swipe-down panel's tiles, shown or hidden (touch readers only).
  if (gpio.hasTouch()) settings.push_back(SettingInfo::Action(StrId::STR_QP_TILES, SettingAction::QuickPanelTiles));
  if (hasTapsGestures) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_TAPS_AND_GESTURES, SettingAction::ControlsTapsGestures));
  }
  // xteink-pokemon: the tilt rows (and the Plus's auto-rotate) live on their own page (settings regroup, 2026-12-06).
  if (hasTiltPageTurnSetting || hasTiltPageTurnDirectionSetting || hasTiltSensitivitySetting ||
      hasTiltNextPageOnlySetting) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_TILT_AND_ROTATION, SettingAction::ControlsTilt));
  }
#if FREEINK_DEVICE_METALIO_PLUS && CROSSINK_AI_VOICE
  // xteink-pokemon: the AI key (BOOT) opens the voice assistant from any screen.
  addSettingByKey(settings, allSettings, "plusAiKey");
#endif
  if (hasFrontButtons) addSettingByKey(settings, allSettings, "menuNavigation");
#if FREEINK_DEVICE_PICCO
  addSettingByKey(settings, allSettings, "slideSwitchAction");
#endif
  return settings;
}

// Controls > Tilt & rotation: page turns by tilting, and the Plus's auto-rotate.
inline std::vector<SettingInfo> buildControlsTiltSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(5);
  addSettingByName(settings, allSettings, StrId::STR_TILT_PAGE_TURN);
  addSettingByName(settings, allSettings, StrId::STR_TILT_PAGE_TURN_DIRECTION);
  addSettingByName(settings, allSettings, StrId::STR_TILT_SENSITIVITY);
  addSettingByName(settings, allSettings, StrId::STR_TILT_NEXT_PAGE_ONLY);
#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: turn the book with the device (HalTiltSensor; hidden with the tilt rows when there is no sensor).
  addSettingByKey(settings, allSettings, "plusAutoRotate");
#endif
  return settings;
}

inline std::vector<SettingInfo> buildControlsTapsGesturesSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  const bool hasPinch = hasSettingByName(allSettings, StrId::STR_PINCH_FONT_RESIZE);
  const bool hasRotation = hasSettingByName(allSettings, StrId::STR_TWO_FINGER_ROTATION);
  const bool hasTwoFingerSwipe = hasSettingByName(allSettings, StrId::STR_TWO_FINGER_SWIPE_UP);
  const bool hasEdgeGestures = hasSettingByName(allSettings, StrId::STR_LEFT_EDGE_UP);
  settings.reserve(5 + (hasPinch ? 1u : 0u) + (hasRotation ? 1u : 0u) + (hasTwoFingerSwipe ? 1u : 0u) +
                   (hasEdgeGestures ? 1u : 0u));
  addSettingByName(settings, allSettings, StrId::STR_NEXT_PAGE);
  addSettingByName(settings, allSettings, StrId::STR_PREV_PAGE);
  addSettingByName(settings, allSettings, StrId::STR_WORD_HOLD_ACTION);
  if (hasPinch) addSettingByName(settings, allSettings, StrId::STR_PINCH_FONT_RESIZE);
  if (hasRotation) addSettingByName(settings, allSettings, StrId::STR_TWO_FINGER_ROTATION);
  addSettingByName(settings, allSettings, StrId::STR_TAP_HIDE_STATUS_BAR);
  if (hasTwoFingerSwipe) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_TWO_FINGER_SWIPE, SettingAction::ControlsTwoFingerSwipe));
  }
  if (hasEdgeGestures) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_EDGE_GESTURES, SettingAction::ControlsEdgeGestures));
  }
  return settings;
}

inline std::vector<SettingInfo> buildControlsTwoFingerSwipeSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(4);
  addSettingByName(settings, allSettings, StrId::STR_TWO_FINGER_SWIPE_UP);
  addSettingByName(settings, allSettings, StrId::STR_TWO_FINGER_SWIPE_DOWN);
  addSettingByName(settings, allSettings, StrId::STR_TWO_FINGER_SWIPE_LEFT);
  addSettingByName(settings, allSettings, StrId::STR_TWO_FINGER_SWIPE_RIGHT);
  return settings;
}

inline std::vector<SettingInfo> buildControlsEdgeGestureSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  if (!hasSettingByName(allSettings, StrId::STR_LEFT_EDGE_UP)) return settings;
  settings.reserve(6);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_LEFT_EDGE));
  addSettingByName(settings, allSettings, StrId::STR_LEFT_EDGE_UP);
  addSettingByName(settings, allSettings, StrId::STR_LEFT_EDGE_DOWN);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_RIGHT_EDGE));
  addSettingByName(settings, allSettings, StrId::STR_RIGHT_EDGE_UP);
  addSettingByName(settings, allSettings, StrId::STR_RIGHT_EDGE_DOWN);
  return settings;
}

inline std::vector<SettingInfo> buildControlsHomeButtonSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(4);
  addSettingByName(settings, allSettings, StrId::STR_IN_READER);
  addSettingByName(settings, allSettings, StrId::STR_HOME_BUTTON_TAP);
  addSettingByName(settings, allSettings, StrId::STR_HOME_BUTTON_DOUBLE_TAP);
  addSettingByKey(settings, allSettings, "homeButtonLongPressAction");
  return settings;
}

inline std::vector<SettingInfo> buildControlsPowerSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(4);
  // "Sleep opens Desk" sets both power-button actions itself (applyDeskPowerButton).
  if (!SETTINGS.deskOwnsPowerButton()) {
    addSettingByKey(settings, allSettings, "shortPwrBtn");
    addSettingByKey(settings, allSettings, "longPwrBtn");
  }
  if (SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::FOOTNOTES ||
      SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::FOOTNOTES ||
      SETTINGS.longPressMenuAction == CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_FOOTNOTES ||
      SETTINGS.longPressBackAction == CrossPointSettings::LONG_PRESS_MENU_ACTION::LONG_MENU_FOOTNOTES) {
    addSettingByName(settings, allSettings, StrId::STR_PWR_BTN_FOOTNOTE_BACK);
  }
  addSettingByName(settings, allSettings, StrId::STR_POWER_BUTTON_CHORD);
  return settings;
}

inline std::vector<SettingInfo> buildControlsFrontButtonSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(8);
#if !CROSSINK_APP_CAP_TOUCH
  addSettingByKey(settings, allSettings, "buttonKeyStyle");
#endif
  settings.push_back(SettingInfo::Action(StrId::STR_REMAP_FRONT_BUTTONS, SettingAction::RemapFrontButtons));
  settings.push_back(
      SettingInfo::Action(StrId::STR_REMAP_FRONT_BUTTONS_READER, SettingAction::RemapFrontButtonsReader));
  addSettingByKey(settings, allSettings, "frontButtonOrientationAware");
  addSettingByKey(settings, allSettings, "frontButtonLeftLong");
  addSettingByKey(settings, allSettings, "frontButtonRightLong");
  addSettingByName(settings, allSettings, StrId::STR_LONG_PRESS_BACK_ACTION);
  addSettingByName(settings, allSettings, StrId::STR_LONG_PRESS_MENU_ACTION);
  return settings;
}

inline std::vector<SettingInfo> buildControlsSideButtonSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  const bool hasChord = hasSideButtonChordSetting(allSettings);
  settings.reserve(9 + (hasChord ? 1u : 0u));
#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: first, since "Volume" makes the rest of this page idle in a book.
  addSettingByKey(settings, allSettings, "plusSideButtons");
#endif
  addSettingByKey(settings, allSettings, "sideButtonOrientationAware");
  if (hasChord) {
    addSettingByName(settings, allSettings, StrId::STR_SIDE_BUTTON_CHORD);
  }
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_DIR_LEFT));
  addSettingByKey(settings, allSettings, "sideButtonUpShort");
  addSettingByKey(settings, allSettings, "sideButtonUpLong");
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_DIR_RIGHT));
  addSettingByKey(settings, allSettings, "sideButtonDownShort");
  addSettingByKey(settings, allSettings, "sideButtonDownLong");
#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: the two touch keys below the panel (src/platform/PlusFrontKeys).
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_PLUS_FRONT_LEFT));
  addSettingByKey(settings, allSettings, "plusFrontLeftTap");
  addSettingByKey(settings, allSettings, "plusFrontLeftHold");
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_PLUS_FRONT_RIGHT));
  addSettingByKey(settings, allSettings, "plusFrontRightTap");
  addSettingByKey(settings, allSettings, "plusFrontRightHold");
  // xteink-pokemon: the motor's buzz on a touch or a front key (src/platform/PlusHaptics).
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_PLUS_VIBRATION));
  addSettingByKey(settings, allSettings, "plusHaptics");
#endif
  return settings;
}

inline std::vector<SettingInfo> buildGroupedDisplaySettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> displaySettings;
  displaySettings.reserve(18);

  auto addDisplaySetting = [&](StrId nameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) {
      displaySettings.push_back(*it);
    }
  };

  displaySettings.push_back(SettingInfo::Submenu(StrId::STR_SLEEP_SCREEN, SettingAction::DisplaySleepScreen));
  if (Frontlight.present()) {
    displaySettings.push_back(SettingInfo::Submenu(StrId::STR_FRONTLIGHT, SettingAction::DisplayFrontlight));
  }
  displaySettings.push_back(SettingInfo::Action(StrId::STR_SCREEN_CALIBRATION, SettingAction::ScreenCalibration));
  addDisplaySetting(StrId::STR_HOME_STYLE);
  displaySettings.push_back(SettingInfo::Submenu(StrId::STR_CAROUSEL_STYLE, SettingAction::DisplayCarousel));
  displaySettings.push_back(SettingInfo::Submenu(StrId::STR_TAB_BAR, SettingAction::DisplayTabBar));
  addDisplaySetting(StrId::STR_LIBRARY_VIEW);
  addDisplaySetting(StrId::STR_UI_TEXT_SIZE);
#if CROSSINK_SCALABLE_FONTS
  // Readers with PSRAM only: the X3 / X4 have no room for the letters (docs/sd-card-fonts.md).
  displaySettings.push_back(SettingInfo::Action(StrId::STR_UI_FONT, SettingAction::UiFont));
#endif
#if FREEINK_DEVICE_METALIO_PLUS
  // xteink-pokemon: the screen sweep (src/platform/PlusScreenWipe).
  addDisplaySetting(StrId::STR_PLUS_SCREEN_ANIMATION);
#endif
  addDisplaySetting(StrId::STR_REFRESH_FREQ);
  addDisplaySetting(StrId::STR_READER_DARK_MODE);
  addDisplaySetting(StrId::STR_DARK_MODE_SCHEDULE);
  if (SETTINGS.darkModeScheduleEnabled && dark_schedule::clockState() == dark_schedule::Clock::Ready) {
    addDisplaySetting(StrId::STR_DARK_MODE_ON_AT);
    addDisplaySetting(StrId::STR_DARK_MODE_OFF_AT);
  }
  addDisplaySetting(StrId::STR_SUNLIGHT_FADING_FIX);

  return displaySettings;
}

// PLAN 183: Display > Carousel style, the line under Today's Carousel covers.
inline std::vector<SettingInfo> buildDisplayCarouselSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(10);
  auto add = [&](const StrId nameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) settings.push_back(*it);
  };
  add(StrId::STR_CAROUSEL_LINE);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_CAROUSEL_CONTENT));
  add(StrId::STR_CAROUSEL_NOTE);
  add(StrId::STR_CAROUSEL_NO_NOTE);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_QUOTES_HEADER));
  add(StrId::STR_QUOTE_CHANGE);
  settings.push_back(SettingInfo::Action(StrId::STR_QUOTE_NEXT, SettingAction::QuoteNext));
  settings.push_back(SettingInfo::Action(StrId::STR_QUOTE_SET, SettingAction::QuoteSet));
  settings.push_back(SettingInfo::Action(StrId::STR_QUOTE_DOWNLOAD, SettingAction::QuoteDownload));
  return settings;
}

// Display > Tab bar: the optional icons (Today, Library and Apps always show). `settingsOptional`: the pull-down panel
// opens Settings on this reader, so its icon may leave the bar too.
inline std::vector<SettingInfo> buildDisplayTabBarSettingsList(const std::vector<SettingInfo>& allSettings,
                                                               const bool settingsOptional) {
  std::vector<SettingInfo> settings;
  settings.reserve(4);
  auto add = [&](const StrId nameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) settings.push_back(*it);
  };
  add(StrId::STR_TAB_SHOW_POKEMON);
  add(StrId::STR_TAB_SHOW_VANQUYEN);
  add(StrId::STR_TAB_SHOW_PHOTO);
  if (settingsOptional) add(StrId::STR_TAB_SHOW_SETTINGS);
  return settings;
}

inline std::vector<SettingInfo> buildDisplayFrontlightSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(4);

  auto addDisplaySetting = [&](const StrId nameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) settings.push_back(*it);
  };

  addDisplaySetting(StrId::STR_RESTORE_LIGHT_ON_WAKE);
  if (halClock.isAvailable()) {
    addDisplaySetting(StrId::STR_FRONTLIGHT_SCHEDULE);
    addDisplaySetting(StrId::STR_START);
    addDisplaySetting(StrId::STR_END);
  }
  return settings;
}

inline std::vector<SettingInfo> buildDisplaySleepSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> sleepSettings;
  sleepSettings.reserve(5);

  auto addSleepSetting = [&](StrId nameId, StrId displayNameId) {
    const auto it = std::find_if(allSettings.begin(), allSettings.end(),
                                 [nameId](const auto& setting) { return setting.nameId == nameId; });
    if (it != allSettings.end()) {
      sleepSettings.push_back(*it);
      sleepSettings.back().nameId = displayNameId;
    }
  };

  addSleepSetting(StrId::STR_SLEEP_SCREEN, StrId::STR_SLEEP_SCREEN_WALLPAPER);
  addSleepSetting(StrId::STR_SLEEP_COVER_MODE, StrId::STR_SLEEP_COVER_MODE);
  addSleepSetting(StrId::STR_SLEEP_COVER_FILTER, StrId::STR_SLEEP_COVER_FILTER);
  addSleepSetting(StrId::STR_QUICK_RESUME_TIMEOUT, StrId::STR_QUICK_RESUME_TIMEOUT);
  addSleepSetting(StrId::STR_WORD_OF_THE_DAY, StrId::STR_WORD_OF_THE_DAY);

  return sleepSettings;
}

// xteink-pokemon: Settings > Connections (settings regroup, 2026-12-06): Wi-Fi, Bluetooth remotes, the Plus's sound
// output and the sync/catalog servers, each under a section header.
inline std::vector<SettingInfo> buildConnectionsSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(14);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_WIFI_RADIO));
  addSettingByName(settings, allSettings, StrId::STR_WIFI_RADIO);
  settings.push_back(SettingInfo::Action(StrId::STR_WIFI_NETWORKS, SettingAction::Network));
  addSettingByKey(settings, allSettings, "wifiTransmitPower");
#if CROSSINK_BLUETOOTH
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_BLUETOOTH));
  settings.push_back(SettingInfo::Action(StrId::STR_BT_REMOTES, SettingAction::Bluetooth));
#endif
#if FREEINK_DEVICE_METALIO_PLUS || defined(SIMULATOR_DEVICE_METALIO_PLUS)
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_SET_GROUP_SOUND));
  settings.push_back(SettingInfo::Action(StrId::STR_PLUS_HEADPHONES, SettingAction::PlusHeadphones));
  addSettingByName(settings, allSettings, StrId::STR_PLUS_SPEAKER_VOLUME);
#endif
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_SET_GROUP_SYNC));
  settings.push_back(SettingInfo::Action(StrId::STR_SYNC_SERVER, SettingAction::KOReaderSync));
  settings.push_back(SettingInfo::Action(StrId::STR_OPDS_SERVERS, SettingAction::OPDSBrowser));
  return settings;
}

// xteink-pokemon: Settings > Apps & features: the feature switches (FeatureToggles.h), then Desk, AI, read aloud and
// plugins.
inline std::vector<SettingInfo> buildAppsSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(13);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_SYSTEM_FEATURES));
#if defined(CROSSINK_ENABLE_POKEMON)
  addSettingByName(settings, allSettings, StrId::STR_POKEMON);
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  addSettingByName(settings, allSettings, StrId::STR_VANQUYEN);
  addSettingByName(settings, allSettings, StrId::STR_VANQUYEN_ORIENTATION);
  addSettingByName(settings, allSettings, StrId::STR_VANQUYEN_LOOK);
#endif
#if defined(CROSSINK_ENABLE_LUA_APPS)
  addSettingByName(settings, allSettings, StrId::STR_APPS_TITLE);
#endif
  addSettingByName(settings, allSettings, StrId::STR_SLIDESHOW);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_INK_APPS));
#if CROSSINK_DESK
  // No Desk without an RTC (the X4).
  if (halClock.isAvailable()) {
    settings.push_back(SettingInfo::Submenu(StrId::STR_DESK_SETTINGS, SettingAction::SystemDesk));
  }
#endif
#if CROSSINK_AI
  settings.push_back(SettingInfo::Action(StrId::STR_AI, SettingAction::AiAssistant));
#endif
#if CROSSINK_TTS
  settings.push_back(SettingInfo::Action(StrId::STR_TTS_SETTINGS, SettingAction::ReadAloudSettings));
  settings.push_back(SettingInfo::Action(StrId::STR_DOWNLOAD_VOICES, SettingAction::DownloadVoices));
#endif
  settings.push_back(SettingInfo::Action(StrId::STR_PLUGINS, SettingAction::Plugins));
  return settings;
}

inline std::vector<SettingInfo> buildSystemSettingsParentList(const std::vector<SettingInfo>& allSettings) {
  (void)allSettings;
  std::vector<SettingInfo> systemSettings;
  systemSettings.reserve(7);
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_SYSTEM_DEVICE, SettingAction::SystemDevice));
  if (halClock.isAvailable()) {
    systemSettings.push_back(SettingInfo::Submenu(StrId::STR_DATE_TIME, SettingAction::SystemDateTime));
  }
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_POWER_BATTERY, SettingAction::SystemPower));
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_SYSTEM_FILES_CACHE, SettingAction::SystemFilesCache));
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_READING_STATS, SettingAction::SystemReadingStats));
  systemSettings.push_back(SettingInfo::Submenu(StrId::STR_UPDATES, SettingAction::SystemUpdates));
  systemSettings.push_back(SettingInfo::Action(StrId::STR_ABOUT, SettingAction::About));
  return systemSettings;
}

// System > Device: the reader's name, its languages and keyboards, the boot screen.
inline std::vector<SettingInfo> buildSystemDeviceSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(6);
  addSettingByName(settings, allSettings, StrId::STR_DEVICE_NAME);
  settings.push_back(SettingInfo::Action(StrId::STR_LANGUAGE, SettingAction::Language));
  settings.push_back(SettingInfo::Action(StrId::STR_DOWNLOAD_LANGUAGES, SettingAction::DownloadLanguages));
#if CROSSINK_SCALABLE_FONTS
  settings.push_back(SettingInfo::Action(StrId::STR_FILENAME_FALLBACK_FONT, SettingAction::FilenameFallbackFont));
#endif
  settings.push_back(SettingInfo::Action(StrId::STR_KEYBOARD_LAYOUTS, SettingAction::KeyboardLayouts));
  addSettingByName(settings, allSettings, StrId::STR_CUSTOM_BOOTSCREEN);
  return settings;
}

// System > Date & time (readers with a clock).
inline std::vector<SettingInfo> buildSystemDateTimeSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(5);
  if (!halClock.isAvailable()) return settings;
  addSettingByName(settings, allSettings, StrId::STR_CLOCK_FORMAT);
  addSettingByName(settings, allSettings, StrId::STR_CLOCK_UTC_OFFSET);
  addSettingByName(settings, allSettings, StrId::STR_DATE_FORMAT);
  addSettingByName(settings, allSettings, StrId::STR_DATE_SEPARATOR);
  settings.push_back(SettingInfo::Action(StrId::STR_CLOCK_SYNC_NOW, SettingAction::ClockSync));
  return settings;
}

// System > Power & battery: sleep timer, books laid out on a charger; on the Plus its standby and the battery page.
inline std::vector<SettingInfo> buildSystemPowerSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(6);
  addSettingByName(settings, allSettings, StrId::STR_TIME_TO_SLEEP);
  addSettingByName(settings, allSettings, StrId::STR_LAY_OUT_WHILE_CHARGING);
#if FREEINK_DEVICE_METALIO_PLUS
  addSettingByName(settings, allSettings, StrId::STR_PLUS_STANDBY_POWER_OFF);
  addSettingByName(settings, allSettings, StrId::STR_PLUS_STANDBY_TYPE);
  addSettingByName(settings, allSettings, StrId::STR_PLUS_CPU_SAVING);
#endif
#if FREEINK_DEVICE_METALIO_PLUS || defined(SIMULATOR_DEVICE_METALIO_PLUS)
  settings.push_back(SettingInfo::Action(StrId::STR_BATTERY, SettingAction::PlusBattery));
#endif
  return settings;
}

// System > Updates.
inline std::vector<SettingInfo> buildSystemUpdatesSettingsList(const std::vector<SettingInfo>& allSettings) {
  (void)allSettings;
  std::vector<SettingInfo> settings;
  settings.reserve(4);
#if !FREEINK_DEVICE_PICCO
  // Picco retains the vendor recovery slot and has no spare application slot.
  settings.push_back(SettingInfo::Action(StrId::STR_CHECK_UPDATES, SettingAction::CheckForUpdates));
  settings.push_back(SettingInfo::Action(StrId::STR_SD_FIRMWARE_UPDATE, SettingAction::SdFirmwareUpdate));
#endif
  settings.push_back(SettingInfo::Action(StrId::STR_WELCOME_GUIDE, SettingAction::WelcomeGuide));
  settings.push_back(SettingInfo::Action(StrId::STR_RELEASE_NOTES, SettingAction::ReleaseNotes));
  return settings;
}

inline std::vector<SettingInfo> buildSystemFilesCacheSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(6);
  addSettingByName(settings, allSettings, StrId::STR_SHOW_HIDDEN_FILES);
  addSettingByName(settings, allSettings, StrId::STR_HIDE_FILE_EXTENSION);
  addSettingByName(settings, allSettings, StrId::STR_FILE_BROWSER_DISPLAY);
  addSettingByName(settings, allSettings, StrId::STR_REMOVE_READ_FROM_RECENTS);
  addSettingByName(settings, allSettings, StrId::STR_MOVE_FINISHED_TO_READ);
  settings.push_back(SettingInfo::Action(StrId::STR_CLEAR_READING_CACHE, SettingAction::ClearCache));
  return settings;
}

#if CROSSINK_DESK
// Settings > Apps & features > Desk; Desk opens it straight away on a held Select.
inline std::vector<SettingInfo> buildSystemDeskSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(DESK_SETTINGS_COUNT + 6);
#if CROSSINK_REMINDERS
  settings.push_back(SettingInfo::Action(StrId::STR_REMINDERS, SettingAction::DeskReminders));
#endif
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_DESK_GROUP_DISPLAY));
  addSettingByName(settings, allSettings, StrId::STR_DESK_CLOCK_FACE);
  addSettingByName(settings, allSettings, StrId::STR_DESK_TEMP_UNIT);
  addSettingByName(settings, allSettings, StrId::STR_DESK_SHOW_CALENDAR);
  addSettingByName(settings, allSettings, StrId::STR_DESK_SHOW_AGENDA);
  addSettingByName(settings, allSettings, StrId::STR_DESK_CALENDAR_ADDRESS);
  addSettingByName(settings, allSettings, StrId::STR_DESK_SHOW_PC);
  addSettingByName(settings, allSettings, StrId::STR_DESK_SHOW_PHOTO);
  addSettingByName(settings, allSettings, StrId::STR_DESK_SHOW_POMODORO);
  addSettingByName(settings, allSettings, StrId::STR_DESK_READING_STRIP);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_DESK_GROUP_WEATHER));
  addSettingByName(settings, allSettings, StrId::STR_DESK_CITY);
  addSettingByName(settings, allSettings, StrId::STR_DESK_AIR_QUALITY);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_DESK_GROUP_PHOTOS_PC));
  addSettingByName(settings, allSettings, StrId::STR_DESK_PHOTO_SOURCE);
  addSettingByName(settings, allSettings, StrId::STR_DESK_PC_ADDRESS);
  settings.push_back(SettingInfo::SectionHeader(StrId::STR_DESK_GROUP_POWER));
  addSettingByName(settings, allSettings, StrId::STR_DESK_ON_SLEEP);
  addSettingByName(settings, allSettings, StrId::STR_DESK_BATTERY_WEATHER);
  // The light's PWM stops in sleep: with it on, Desk can only stay awake (frontlight readers).
  if (Frontlight.present()) addSettingByName(settings, allSettings, StrId::STR_DESK_LIGHT_AWAKE);
  addSettingByName(settings, allSettings, StrId::STR_DESK_NIGHT);
  addSettingByName(settings, allSettings, StrId::STR_DESK_NIGHT_FROM);
  addSettingByName(settings, allSettings, StrId::STR_DESK_NIGHT_TO);
  return settings;
}
#endif

inline std::vector<SettingInfo> buildFileBrowserSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(3);
  addSettingByName(settings, allSettings, StrId::STR_SHOW_HIDDEN_FILES);
  addSettingByName(settings, allSettings, StrId::STR_HIDE_FILE_EXTENSION);
  addSettingByName(settings, allSettings, StrId::STR_FILE_BROWSER_DISPLAY);
  return settings;
}

inline std::vector<SettingInfo> buildSystemReadingStatsSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(3);
  addSettingByName(settings, allSettings, StrId::STR_TRACK_READING_STATS);
  if (!SETTINGS.shouldTrackReadingStats()) return settings;
  settings.push_back(SettingInfo::Submenu(StrId::STR_ALL_TIME_STATS, SettingAction::SystemGlobalStats));
  addSettingByName(settings, allSettings, StrId::STR_IDLE_TIME_THRESHOLD);
  return settings;
}

inline std::vector<SettingInfo> buildSystemGlobalStatsSettingsList(const std::vector<SettingInfo>& allSettings) {
  std::vector<SettingInfo> settings;
  settings.reserve(3);
  if (halClock.isAvailable()) {
    addSettingByName(settings, allSettings, StrId::STR_AUTO_BACKUP_STATS);
  }
  settings.push_back(SettingInfo::Action(StrId::STR_BACKUP_NOW, SettingAction::BackupStats));
  settings.push_back(SettingInfo::Action(StrId::STR_RESET_ALL_TIME_STATS, SettingAction::ResetGlobalStats));
  return settings;
}
