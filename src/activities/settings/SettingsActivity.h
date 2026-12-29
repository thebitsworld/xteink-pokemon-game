#pragma once
#include <FreeInkApp.h>
#include <FreeInkUIGfxRenderer.h>
#include <I18n.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <iterator>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "FilenameFontSystem.h"
#include "UiFontSystem.h"
#include "activities/Activity.h"
#include "components/InkTheme.h"
#include "components/MenuNavigationNote.h"
#include "components/OptionPopup.h"
#include "util/ButtonNavigator.h"

enum class SettingType { TOGGLE, ENUM, ACTION, VALUE, STRING, SECTION_HEADER, SUBMENU };

enum class SettingAction {
  None,
  RemapFrontButtons,
  RemapFrontButtonsReader,
  CustomiseStatusBar,
  DisplayStatusBar,
  ScreenCalibration,
  KOReaderSync,
  OPDSBrowser,
  Plugins,
  DisplaySleepScreen,
  DisplayFrontlight,
  ReaderFontOptions,
  ReaderPageLayout,
  ScreenMargin,
  QuickActions,
  ControlsPowerButton,
  ControlsHomeButton,
  ControlsFrontButtons,
  ControlsSideButtons,
  ControlsTapsGestures,
  ControlsTwoFingerSwipe,
  ControlsEdgeGestures,
  ReleaseNotes,
  About,
  SystemDevice,
  SystemFilesCache,
  SystemDesk,
  SystemReadingStats,
  SystemGlobalStats,
  Network,
  BackupStats,
  ResetGlobalStats,
  ClearCache,
  CheckForUpdates,
  SdFirmwareUpdate,
  Language,
  DownloadLanguages,
  ManageHyphenation,
  FilenameFallbackFont,
  UiFont,
  KeyboardLayouts,
  DownloadFonts,
  TtfRendering,
  ClockSync,
  Bluetooth,
  AiAssistant,
  PlusHeadphones,  // xteink-pokemon: Metalio Plus Bluetooth headphones (PlusHeadsetActivity)
  DeskReminders,   // xteink-pokemon: Settings > System > Desk > Reminders and alarms (RemindersActivity)
  PlusBattery,     // xteink-pokemon: Metalio Plus battery and charger info (PlusBatteryActivity)
  // xteink-pokemon: pages of the settings regroup (2026-12-06)
  ControlsTilt,        // Controls > Tilt & rotation
  SystemDateTime,      // System > Date & time
  SystemPower,         // System > Power & battery
  SystemUpdates,       // System > Updates
  ReadAloudSettings,   // Apps & features > Read aloud settings (ReadAloudSettingsActivity)
  QuickPanelTiles,     // Controls > Quick panel tiles (QuickPanelTilesActivity, touch readers)
  WelcomeGuide,        // System > Updates > Getting started (WelcomeActivity, PLAN 178)
  // PLAN 183: Display > Carousel style and its quote rows
  DisplayCarousel,
  QuoteNext,      // another quote now
  QuoteSet,       // the set in use (read the card again)
  QuoteDownload,  // QuoteDownloadActivity
  DisplayTabBar,  // Display > Tab bar: the optional icons
  // PLAN 124: ContentDownloadActivity
  DownloadDictionaries,
  DownloadVoices,
};

struct SettingInfo {
  StrId nameId;
  SettingType type;
  uint8_t CrossPointSettings::* valuePtr = nullptr;
  uint16_t CrossPointSettings::* value16Ptr = nullptr;
  std::vector<StrId> enumValues;
  std::vector<uint8_t> enumRawValues;
  std::vector<std::string> enumStringValues;  // runtime alternative to StrId enumValues (for SD card fonts etc.)
  SettingAction action = SettingAction::None;

  struct ValueRange {
    uint16_t min;
    uint16_t max;
    uint16_t step;
  };
  ValueRange valueRange = {};

  const char* key = nullptr;             // JSON API key (nullptr for ACTION types)
  StrId category = StrId::STR_NONE_OPT;  // Category for web UI grouping
  bool obfuscated = false;               // Save/load via base64 obfuscation (passwords)

  // Direct char[] string fields (for settings stored in CrossPointSettings)
  size_t stringOffset = 0;
  size_t stringMaxLen = 0;

  // Dynamic accessors (for settings stored outside CrossPointSettings, e.g. KOReaderCredentialStore)
  std::function<uint8_t()> valueGetter;
  std::function<void(uint8_t)> valueSetter;
  std::function<std::string()> stringGetter;
  std::function<void(const std::string&)> stringSetter;

  SettingInfo& withObfuscated() {
    obfuscated = true;
    return *this;
  }

  static SettingInfo Toggle(StrId nameId, uint8_t CrossPointSettings::* ptr, const char* key = nullptr,
                            StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::TOGGLE;
    s.valuePtr = ptr;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo Enum(StrId nameId, uint8_t CrossPointSettings::* ptr, std::vector<StrId> values,
                          const char* key = nullptr, StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ENUM;
    s.valuePtr = ptr;
    s.enumValues = std::move(values);
    s.key = key;
    s.category = category;
    return s;
  }

  SettingInfo& withEnumRawValues(std::vector<uint8_t> values) {
    enumRawValues = std::move(values);
    return *this;
  }

  static SettingInfo Action(StrId nameId, SettingAction action) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ACTION;
    s.action = action;
    return s;
  }

  static SettingInfo Submenu(StrId nameId, SettingAction action) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::SUBMENU;
    s.action = action;
    return s;
  }

  static SettingInfo SectionHeader(StrId nameId) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::SECTION_HEADER;
    return s;
  }

  static SettingInfo Value(StrId nameId, uint8_t CrossPointSettings::* ptr, const ValueRange valueRange,
                           const char* key = nullptr, StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::VALUE;
    s.valuePtr = ptr;
    s.valueRange = valueRange;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo Value16(StrId nameId, uint16_t CrossPointSettings::* ptr, const ValueRange valueRange,
                             const char* key = nullptr, StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::VALUE;
    s.value16Ptr = ptr;
    s.valueRange = valueRange;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo String(StrId nameId, char* ptr, size_t maxLen, const char* key = nullptr,
                            StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::STRING;
    s.stringOffset = (size_t)ptr - (size_t)&SETTINGS;
    s.stringMaxLen = maxLen;
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo DynamicEnum(StrId nameId, std::vector<StrId> values, std::function<uint8_t()> getter,
                                 std::function<void(uint8_t)> setter, const char* key = nullptr,
                                 StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::ENUM;
    s.enumValues = std::move(values);
    s.valueGetter = std::move(getter);
    s.valueSetter = std::move(setter);
    s.key = key;
    s.category = category;
    return s;
  }

  static SettingInfo DynamicString(StrId nameId, std::function<std::string()> getter,
                                   std::function<void(const std::string&)> setter, const char* key = nullptr,
                                   StrId category = StrId::STR_NONE_OPT) {
    SettingInfo s;
    s.nameId = nameId;
    s.type = SettingType::STRING;
    s.stringGetter = std::move(getter);
    s.stringSetter = std::move(setter);
    s.key = key;
    s.category = category;
    return s;
  }
};

inline size_t settingEnumOptionCount(const SettingInfo& setting) {
  return setting.enumStringValues.empty() ? setting.enumValues.size() : setting.enumStringValues.size();
}

inline std::string settingEnumOptionLabel(const SettingInfo& setting, const uint8_t displayIndex) {
  if (!setting.enumStringValues.empty()) {
    return displayIndex < setting.enumStringValues.size() ? setting.enumStringValues[displayIndex] : std::string();
  }
  return displayIndex < setting.enumValues.size() ? std::string(I18N.get(setting.enumValues[displayIndex]))
                                                  : std::string();
}

inline bool settingShowsNavigationCaret(const SettingInfo& setting) {
  return setting.type == SettingType::SUBMENU || setting.action == SettingAction::CustomiseStatusBar ||
         setting.action == SettingAction::DisplayStatusBar || setting.action == SettingAction::QuickActions ||
         setting.action == SettingAction::TtfRendering;
}

class SettingsActivity final : public Activity {
#ifdef SIMULATOR
  friend struct AssetDownloadSmokeTest;
  friend struct ScreenCalibrationSmokeTest;
  friend struct ReaderDrawerLayoutSmokeTest;
#endif
  StrId languageError = StrId::_COUNT;
#ifdef SIMULATOR
#endif
 public:
  enum class View : uint8_t { Root, FileBrowser };

 private:
  ButtonNavigator buttonNavigator;

  int selectedCategoryIndex = 0;  // Currently selected category
  int selectedSettingIndex = 0;
  int settingsCount = 0;

  // Per-category settings derived from shared list + device-only actions
  std::vector<SettingInfo> displaySettings;
  std::vector<SettingInfo> displaySleepSettings;
  std::vector<SettingInfo> displayFrontlightSettings;
  std::vector<SettingInfo> displayCarouselSettings;
  std::vector<SettingInfo> displayTabBarSettings;
  std::vector<SettingInfo> readerSettings;
  std::vector<SettingInfo> readerFontSettings;
  std::vector<SettingInfo> readerPageLayoutSettings;
  std::vector<SettingInfo> readerScreenMarginSettings;
  std::vector<SettingInfo> controlsSettings;
  std::vector<SettingInfo> controlsPowerSettings;
  std::vector<SettingInfo> controlsHomeButtonSettings;
  std::vector<SettingInfo> controlsFrontButtonSettings;
  std::vector<SettingInfo> controlsSideButtonSettings;
  std::vector<SettingInfo> controlsTapsGesturesSettings;
  std::vector<SettingInfo> controlsTwoFingerSwipeSettings;
  std::vector<SettingInfo> controlsEdgeGestureSettings;
  std::vector<SettingInfo> controlsTiltSettings;
  std::vector<SettingInfo> connectionsSettings;
  std::vector<SettingInfo> appsSettings;
  std::vector<SettingInfo> systemSettings;
  std::vector<SettingInfo> systemDeviceSettings;
  std::vector<SettingInfo> systemDateTimeSettings;
  std::vector<SettingInfo> systemPowerSettings;
  std::vector<SettingInfo> systemUpdatesSettings;
  std::vector<SettingInfo> systemFilesCacheSettings;
  std::vector<SettingInfo> systemDeskSettings;
  std::vector<SettingInfo> fileBrowserSettings;
  std::vector<SettingInfo> systemReadingStatsSettings;
  std::vector<SettingInfo> systemGlobalStatsSettings;
  const std::vector<SettingInfo>* currentSettings = nullptr;
  // Only the list on screen is built (buildSettingsList()); the others stay empty.
  const std::vector<SettingInfo>* builtSettings = nullptr;
  bool settingsListStale = true;

  bool preserveQuickResumeTimeoutOn = false;
  bool quickResumeTimeoutAutoEnabled = false;
  // The frontlight-panel shortcut opens Settings as a transient Home menu.
  // Its swipe-up closes the screen; regular Settings keeps swipe scrolling.
  bool dismissOnUpSwipe = false;
  // The frontlight drawer pushes Settings over an active reader. Closing that
  // instance must pop back to the panel instead of replacing the reader with Home.
  bool returnToParentOnClose = false;
  bool touchscreenRecovery = false;
  bool deskSettingsOnly = false;
  View view = View::Root;
  // Settings can be created over a landscape reader. Its teardown resets the
  // renderer before this activity enters, so retain the requested layout.
  GfxRenderer::Orientation entryOrientation;
  bool showSettingSelection = true;
  bool ttfRenderingChanged = false;
  SettingAction activeSubmenu = SettingAction::None;
  SettingAction parentSubmenu = SettingAction::None;

  OptionPopup optionPopup;
  HeapObject<I18n::Catalog> languageCatalog;
  I18n::Option pendingLanguage;
  bool languageDownloadsOpen = false;
  bool languageRestartRequired = false;
  bool pendingLanguageDownloads = false;
  bool openLanguageDownloadsPending = false;
  bool openLanguagePickerPending = false;  // the getting-started guide's language step (PLAN 178)
  bool pendingLanguagePicker = false;
  bool pendingLanguageDownloadConnect = false;
  bool pendingLanguageDownloadAction = false;
  uint8_t languageDownloadRow = 0;  // Index into LANGUAGE_CODES of the tapped download row.
  mutable char languageDownloadLabel[256] = {};
  char languageRuntimeNote[96] = {};
#if CROSSINK_SCALABLE_FONTS
  std::vector<FilenameFontSystem::Family> filenameFontNames;
  char pendingFilenameFont[64] = {};
  std::vector<UiFontSystem::Family> uiFontNames;
  char pendingUiFont[64] = {};
  bool uiFontSelectionPending = false;
  bool filenameFontSelectionPending = false;
#endif
  MenuNavigationNote menuNavigationNote;

  // xteink-pokemon: six categories since the settings regroup (2026-12-06).
  static constexpr int categoryCount = 6;
  static const StrId categoryNames[categoryCount];

 public:
  static constexpr int CATEGORY_DISPLAY = 0;
  static constexpr int CATEGORY_READER = 1;
  static constexpr int CATEGORY_CONTROLS = 2;
  static constexpr int CATEGORY_CONNECTIONS = 3;
  static constexpr int CATEGORY_APPS = 4;
  static constexpr int CATEGORY_SYSTEM = 5;
  // The category of the rows (SettingsList.cpp) that a page of Settings is made of.
  static StrId settingRowsCategory(int categoryIndex, SettingAction submenu);

 private:

  // FreeInkApp hosts the tab bar + settings list (themed, touch-routed); the
  // header stays on GUI.drawHeader for the battery, OptionPopup stays legacy.
  int visibleRows = 1;  // rows per page; set by renderInk()
  int topIndex = 0;     // viewport scroll position, decoupled from the selection

  static std::string settingValueText(const SettingInfo& setting);

  void enterCategory(int categoryIndex);
  void setCurrentSettingsForCategory();
  StrId activeSubmenuTitleId() const;
  void openSubmenu(SettingAction action);
  void closeSubmenu();
  bool currentSettingUsesOptionMenu(const SettingInfo& setting) const;
  void openEnumOptionPicker(const SettingInfo& setting);
  void openScreenMarginPicker(const SettingInfo& setting);
  void openWordSpacingPicker();
  void openCharacterSpacingPicker();
  void openLanguagePicker();
  void openLanguageDownloads();
  void selectLanguageDownload();
  void startLanguageDownload();
  int languageSourceIndex(const char* code) const;
  void openFilenameFontPicker();
#if CROSSINK_SCALABLE_FONTS
  void openUiFontPicker();
  void applyUiFontSelection();
#endif
  void applyLanguage(const I18n::Option& selected);
  void openIdleTimeThresholdPicker();
  void toggleCurrentSetting();
  void openSleepTimeoutPicker();
  void openSlideshowIntervalPicker();
  void openLineHeightPicker();
  void openFrontlightScheduleTimePicker(uint16_t CrossPointSettings::* valuePtr, StrId titleId);
  void openStringEditor(const SettingInfo& setting);
  void rebuildSettingsLists();
  void buildSettingsList(std::vector<SettingInfo>* target);
  void syncQuickResumeTimeoutForSleepScreen(bool sleepScreenChanged, bool quickResumeTimeoutChanged);
  void closeRootSettings();
  void finishToParent();
  bool isFileBrowserView() const { return view == View::FileBrowser; }
  // New UI: a category page first, then the category's rows drawn with InkUi.
  bool inkCategoryPage = true;
  InkSidePager inkSidePager;       // inkKeys(): a held key's page steps
  bool inkTabHoldHandled = false;  // a Left/Right hold already changed tab (or was held when Settings opened)
  static constexpr int INK_BACK_ID = 900;
  static constexpr int INK_CATEGORY_ID = 800;
  bool inkShowsCategoryPage() const {
    return inkCategoryPage && !isFileBrowserView() && activeSubmenu == SettingAction::None;
  }
  void renderInk();
  bool handleInkInput();
  void openInkCategory(int index);

  // Unified controls (owner's design, 2026-12-18): a switch for on/off, a two- or three-way switch for two or three
  // short choices, a list for more, a bar with − / + for numbers and ordered choices.
  enum class InkRowKind : uint8_t { Plain, Toggle, Switch, SwitchStacked, Bar, Disabled };
  struct InkBar {
    int steps = 0;
    int index = 0;
    bool choices = false;  // an ordered list (one cell per option)
  };
  struct InkRowHit {
    int index = -1;
    InkRowKind kind = InkRowKind::Plain;
    ink::Box row;
    ink::Box control;  // a switch's cells
    int count = 0;     // a switch's cell count
    ink::BarHits bar;
  };
  static constexpr int INK_ROW_HITS = 24;
  InkRowHit inkRowHits[INK_ROW_HITS];
  int inkRowHitCount = 0;
  bool inkBarEditing = false;  // a button reader changes the selected bar row with Left / Right

  InkRowKind inkRowKind(const SettingInfo& setting, int width) const;
  int inkRowHeight(InkRowKind kind) const;
  bool inkSwitchLabels(const SettingInfo& setting, std::string* labels, int& count) const;
  bool inkSwitchFits(const SettingInfo& setting) const;
  static bool inkBarOf(const SettingInfo& setting, InkBar& bar);
  void inkSetBar(const SettingInfo& setting, int index);
  void inkSetChoice(const SettingInfo& setting, int displayIndex);
  void inkSettingChanged(const SettingInfo& setting);
  bool handleInkRowTap(int index, int tapX, int tapY);
  bool handleInkBarEditing();
  // Why a setting cannot be changed now (nullptr when it can): "Off while ... is on".
  const char* inkDisabledReason(const SettingInfo& setting, char* buffer, size_t size) const;
  char inkNoteText[96] = {};  // the greyed row's note: OptionPopup::Note keeps only the pointer

 public:
  explicit SettingsActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, bool dismissOnUpSwipe = false,
                            bool returnToParentOnClose = false, View view = View::Root);
  bool allowGlobalHomeSwipeGesture() const override { return !dismissOnUpSwipe && !optionPopup.isActive(); }
  bool handleHomeGesture() override;
  // Opens System > Device with the Download Languages popup once the activity enters.
  void openLanguageDownloadsOnEnter() { openLanguageDownloadsPending = true; }
  void openLanguagePickerOnEnter() { openLanguagePickerPending = true; }
  void enableTouchscreenRecovery() { touchscreenRecovery = true; }
  // Opens System > Desk on enter; Back there closes Settings (back to Desk).
  void openDeskSettingsOnEnter() { deskSettingsOnly = true; }
#ifdef SIMULATOR
  void simulatorOpenFrontButtons();
  int simulatorCategoryIndex() const { return selectedCategoryIndex; }
  // Classic keys change the category by holding a side key, which a smoke script cannot time.
  void simulatorEnterCategory(const int index) {
    enterCategory(index);
    requestUpdate();
  }
  // Selects a row (1 = the first) and acts on it as Confirm would.
  void simulatorActivateRow(const int index) {
    selectedSettingIndex = index;
    showSettingSelection = true;
    toggleCurrentSetting();
    requestUpdate();
  }
  int simulatorSelectedIndex() const { return selectedSettingIndex; }
  bool simulatorOptionPopupActive() const { return optionPopup.isActive(); }
#if CROSSINK_SCALABLE_FONTS
  const std::vector<FilenameFontSystem::Family>& simulatorFilenameFontNames() const { return filenameFontNames; }
#endif
  freeink::ui::Rect simulatorSafeRect() const {
    const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    return {static_cast<int16_t>(safe.x), static_cast<int16_t>(safe.y), static_cast<int16_t>(safe.width),
            static_cast<int16_t>(safe.height)};
  }
  SettingAction simulatorActiveSubmenu() const { return activeSubmenu; }
  bool simulatorLanguageDownloadsOpen() const { return languageDownloadsOpen && optionPopup.isActive(); }
#endif
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;
};
