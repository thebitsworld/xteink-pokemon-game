#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

enum class EpubReaderMenuAction : uint8_t {
  SELECT_CHAPTER,
  FOOTNOTES,
  GO_TO_PERCENT,
  GO_TO_STABLE_PAGE,
  AUTO_PAGE_TURN,
  ROTATE_SCREEN,
  SCREENSHOT,
  DISPLAY_QR,
  GO_HOME,
  SYNC,
  NEARBY_POSITION_SYNC,
  SEND_NEARBY_BOOK,
  DELETE_STATS,
  DELETE_CACHE,
  RESET_READING_PACE,
  READING_STATS,
  TOGGLE_BOOK_STATS_TRACKING,
  TOGGLE_COMPLETED,
  READER_OPTIONS,
  CONTROLS_OPTIONS,
  BOOKMARK_TOGGLE,
  VIEW_BOOKMARKS,
  DELETE_BOOKMARKS,
  SAVE_CLIPPING,
  VIEW_CLIPPINGS,
  LOOKUP,
  LOOKUP_HISTORY,
  SET_BOOK_DICTIONARY,
  STATUS_BAR_SETTINGS,
  RESET_BOOK_READER_SETTINGS,
  ASK_AI,
#if CROSSINK_TTS
  READ_ALOUD_PLAY,
  READ_ALOUD_STOP,
  READ_ALOUD_GO_TO_POSITION,
  READ_ALOUD_SETTINGS,
#endif
  SEARCH_BOOK,  // appended: earlier values are kept in saved overlay state
  SET_BOOK_READER_SETTINGS_AS_DEFAULT,
  ZOOM_IMAGE,
};

enum class ReaderDrawerTab : uint8_t { Font = 0, Layout = 1, GoTo = 2, Tools = 3, Settings = 4, Count };

constexpr size_t READER_DRAWER_TAB_COUNT = static_cast<size_t>(ReaderDrawerTab::Count);
constexpr ReaderDrawerTab adjacentReaderDrawerTab(const ReaderDrawerTab tab, const bool forward) {
  const size_t current = static_cast<size_t>(tab);
  return static_cast<ReaderDrawerTab>((current + (forward ? 1 : READER_DRAWER_TAB_COUNT - 1)) %
                                      READER_DRAWER_TAB_COUNT);
}
constexpr uint16_t READER_AUTO_PAGE_TURN_MIN_SECONDS = 5;
constexpr uint16_t READER_AUTO_PAGE_TURN_MAX_SECONDS = 120;

enum class ReaderDrawerPane : uint8_t {
  Root = 0,
  ReaderFont,
  FontFamily,
  Spacing,
  Margins,
  Chapters,
  Percent,
  StablePage,
  AutoPageTurn,
  Dictionary,
  DictionaryFont,
  EnumOptions,
  TtfRendering,
  CharacterSpacing,
};

enum class ReaderButtonSliderInput : uint8_t { Next, Previous, Confirm, Back };
enum class ReaderButtonSliderAction : uint8_t { None, Increase, Decrease, LeavePane };

struct ReaderButtonSliderState {
  uint8_t focus = 0;
  bool editing = false;
};

constexpr ReaderButtonSliderAction readerButtonSliderInput(ReaderButtonSliderState& state,
                                                           const ReaderButtonSliderInput input) {
  if (input == ReaderButtonSliderInput::Back) {
    if (state.editing) {
      state.editing = false;
      return ReaderButtonSliderAction::None;
    }
    return ReaderButtonSliderAction::LeavePane;
  }
  if (input == ReaderButtonSliderInput::Confirm) {
    state.editing = !state.editing;
    return ReaderButtonSliderAction::None;
  }
  if (state.editing) {
    return input == ReaderButtonSliderInput::Next ? ReaderButtonSliderAction::Increase
                                                  : ReaderButtonSliderAction::Decrease;
  }
  state.focus = state.focus == 0 ? 1 : 0;  // two rows: Next and Previous both wrap to the other one
  return ReaderButtonSliderAction::None;
}

enum class ReaderDrawerCatalogItem : uint8_t {
  ReaderFont,
  TtfRendering,
  DictionaryFont,
  Spacing,
  TextAa,
  TwoToneTextAa,
  TextDarkness,
  Focus,
  GuideDots,
  RuledLines,
  Margins,
  Orientation,
  Alignment,
  Hyphenation,
  PublisherPages,
  AutoFitLineSpacing,
  ExtraSpacing,
  ParagraphIndentation,
  EmbeddedStyle,
  PublisherFonts,
  Images,
  SelectChapter,
  GoToPercent,
  GoToStablePage,
  BookmarkToggle,
  ViewBookmarks,
  Screenshot,
  DisplayQr,
  Footnotes,
  Lookup,
  LookupHistory,
  SaveClipping,
  ViewClippings,
  DeleteBookmarks,
  StatusBar,
  BookDictionary,
  RenderMode,
  IndexingMethod,
  ToggleCompleted,
  Controls,
  ResetReadingPace,
  DeleteCache,
  DeleteStats,
  AutoPageTurn,
  FontFamily,
  FontSize,
  CharacterSpacing,
  DictionaryFontFamily,
  DictionaryFontSize,
  TtfHinting,
  TtfRaster,
  TtfInterpreter,
  TtfWeight,
  TtfSlant,
  TtfStemDarkening,
  TtfReset,
  ResetBookReaderSettings,
  ReadingStats,
  TrackBookStats,
  SyncProgress,
  NearbyPositionSync,
  SendNearbyBook,
  BookWordHoldAction,
  AskAi,
  SearchBook,
#if CROSSINK_TTS
  ReadAloud,  // Start / Pause / Resume
  ReadAloudStop,
  ReadAloudGoTo,
  ReadAloudSettings,
#endif
  SetBookReaderSettingsAsDefault,
  ZoomImage,
};

struct ReaderDrawerAvailability {
  bool hasFootnotes = false;
  bool hasDictionary = false;
  bool hasBookmarks = false;
  bool hasClippings = false;
  bool showReadingPaceReset = false;
  bool hasStablePageNumbers = false;
  bool buttonDevice = false;
  bool globalStatsEnabled = true;
  bool bookStatsEnabled = true;
#if CROSSINK_TTS
  bool readAloudActive = false;    // a session is open: Stop is offered
  bool readAloudFollowing = true;  // the view follows the speech; else "Go to reading position" is offered
#endif
  bool hasBookReaderOverrides = false;
  bool canZoomImage = false;  // the page shown has a picture worth enlarging
};

struct ReaderDrawerTabCatalog {
#if CROSSINK_TTS
  std::array<ReaderDrawerCatalogItem, 17> items{};  // the Tools tab's read aloud rows
#else
  std::array<ReaderDrawerCatalogItem, 13> items{};
#endif
  uint8_t count = 0;

  constexpr void add(const ReaderDrawerCatalogItem item) { items[count++] = item; }
};

using ReaderDrawerCatalog = std::array<ReaderDrawerTabCatalog, READER_DRAWER_TAB_COUNT>;

constexpr ReaderDrawerCatalog makeReaderDrawerCatalog(const ReaderDrawerAvailability available) {
  ReaderDrawerCatalog catalog{};
  auto& font = catalog[static_cast<size_t>(ReaderDrawerTab::Font)];
  font.add(ReaderDrawerCatalogItem::ReaderFont);
#if CROSSINK_SCALABLE_FONTS
  font.add(ReaderDrawerCatalogItem::PublisherFonts);
#endif
  font.add(ReaderDrawerCatalogItem::DictionaryFont);
  font.add(ReaderDrawerCatalogItem::Spacing);
  font.add(ReaderDrawerCatalogItem::AutoFitLineSpacing);
  font.add(ReaderDrawerCatalogItem::TextAa);
#if FREEINK_DEVICE_EEGO_A4
  font.add(ReaderDrawerCatalogItem::TwoToneTextAa);
#endif
  font.add(ReaderDrawerCatalogItem::TextDarkness);
  font.add(ReaderDrawerCatalogItem::Focus);
  font.add(ReaderDrawerCatalogItem::GuideDots);
  font.add(ReaderDrawerCatalogItem::RuledLines);

  auto& layout = catalog[static_cast<size_t>(ReaderDrawerTab::Layout)];
  layout.add(ReaderDrawerCatalogItem::Margins);
  layout.add(ReaderDrawerCatalogItem::Orientation);
  layout.add(ReaderDrawerCatalogItem::Alignment);
  layout.add(ReaderDrawerCatalogItem::Images);
  layout.add(ReaderDrawerCatalogItem::Hyphenation);
  layout.add(ReaderDrawerCatalogItem::PublisherPages);
  layout.add(ReaderDrawerCatalogItem::ExtraSpacing);
  layout.add(ReaderDrawerCatalogItem::ParagraphIndentation);
  layout.add(ReaderDrawerCatalogItem::EmbeddedStyle);

  // xteink-pokemon: "Go to" (moving through the book) and "Tools" (doing something with it) replaced "More" and
  // "Location" in the settings regroup (2026-12-06).
  auto& goTo = catalog[static_cast<size_t>(ReaderDrawerTab::GoTo)];
  goTo.add(ReaderDrawerCatalogItem::SelectChapter);
  goTo.add(ReaderDrawerCatalogItem::GoToPercent);
  if (available.hasStablePageNumbers) goTo.add(ReaderDrawerCatalogItem::GoToStablePage);
  goTo.add(ReaderDrawerCatalogItem::SearchBook);
  // Above footnotes and bookmarks, so a touch reader sees it without scrolling.
  goTo.add(ReaderDrawerCatalogItem::AutoPageTurn);
  if (available.hasFootnotes) goTo.add(ReaderDrawerCatalogItem::Footnotes);
  goTo.add(ReaderDrawerCatalogItem::BookmarkToggle);
  if (available.hasBookmarks) {
    goTo.add(ReaderDrawerCatalogItem::ViewBookmarks);
    goTo.add(ReaderDrawerCatalogItem::DeleteBookmarks);
  }

  auto& tools = catalog[static_cast<size_t>(ReaderDrawerTab::Tools)];
  if (available.canZoomImage) tools.add(ReaderDrawerCatalogItem::ZoomImage);
#if CROSSINK_ASK_AI || CROSSINK_AI_VOICE  // "AI assistant" without Ask AI
  tools.add(ReaderDrawerCatalogItem::AskAi);
#endif
#if CROSSINK_TTS
  tools.add(ReaderDrawerCatalogItem::ReadAloud);
  if (available.readAloudActive) {
    tools.add(ReaderDrawerCatalogItem::ReadAloudStop);
    if (!available.readAloudFollowing) tools.add(ReaderDrawerCatalogItem::ReadAloudGoTo);
  }
  tools.add(ReaderDrawerCatalogItem::ReadAloudSettings);
#endif
  // Look Up is listed without a dictionary too: choosing it says where to get one.
  tools.add(ReaderDrawerCatalogItem::Lookup);
  if (available.hasDictionary) tools.add(ReaderDrawerCatalogItem::LookupHistory);
  tools.add(ReaderDrawerCatalogItem::SaveClipping);
  if (available.hasClippings) tools.add(ReaderDrawerCatalogItem::ViewClippings);
  if (available.buttonDevice && available.globalStatsEnabled && available.bookStatsEnabled)
    tools.add(ReaderDrawerCatalogItem::ReadingStats);
  if (available.buttonDevice) {
    tools.add(ReaderDrawerCatalogItem::SyncProgress);
    tools.add(ReaderDrawerCatalogItem::NearbyPositionSync);
    tools.add(ReaderDrawerCatalogItem::SendNearbyBook);
  }
  tools.add(ReaderDrawerCatalogItem::Screenshot);
  tools.add(ReaderDrawerCatalogItem::DisplayQr);

  auto& settings = catalog[static_cast<size_t>(ReaderDrawerTab::Settings)];
  settings.add(ReaderDrawerCatalogItem::StatusBar);
  settings.add(ReaderDrawerCatalogItem::Controls);
#if CROSSINK_APP_CAP_TOUCH
  if (!available.buttonDevice) settings.add(ReaderDrawerCatalogItem::BookWordHoldAction);
#endif
  settings.add(ReaderDrawerCatalogItem::BookDictionary);
  settings.add(ReaderDrawerCatalogItem::RenderMode);
  settings.add(ReaderDrawerCatalogItem::IndexingMethod);
  settings.add(ReaderDrawerCatalogItem::ToggleCompleted);
  if (available.globalStatsEnabled) settings.add(ReaderDrawerCatalogItem::TrackBookStats);
  if (available.showReadingPaceReset) settings.add(ReaderDrawerCatalogItem::ResetReadingPace);
  settings.add(ReaderDrawerCatalogItem::DeleteCache);
  if (available.globalStatsEnabled && available.bookStatsEnabled) settings.add(ReaderDrawerCatalogItem::DeleteStats);
  settings.add(ReaderDrawerCatalogItem::ResetBookReaderSettings);
  if (available.hasBookReaderOverrides) settings.add(ReaderDrawerCatalogItem::SetBookReaderSettingsAsDefault);
  return catalog;
}

constexpr bool readerDrawerStepChangesSettings(const ReaderDrawerPane pane) {
  return pane == ReaderDrawerPane::CharacterSpacing || pane == ReaderDrawerPane::Spacing ||
         pane == ReaderDrawerPane::Margins || pane == ReaderDrawerPane::AutoPageTurn;
}

constexpr bool readerDrawerPreviewsEnum(const ReaderDrawerCatalogItem row) {
  return row == ReaderDrawerCatalogItem::FontSize || row == ReaderDrawerCatalogItem::Alignment ||
         row == ReaderDrawerCatalogItem::RuledLines;
}

// Only settings with an existing live text preview reserve sample space.
constexpr bool readerDrawerShowsSamplePreview(const ReaderDrawerPane pane, const ReaderDrawerTab tab,
                                              const ReaderDrawerCatalogItem option) {
  return (pane == ReaderDrawerPane::Root && tab == ReaderDrawerTab::Font) || pane == ReaderDrawerPane::ReaderFont ||
         pane == ReaderDrawerPane::FontFamily || pane == ReaderDrawerPane::CharacterSpacing ||
         pane == ReaderDrawerPane::Spacing || pane == ReaderDrawerPane::Margins ||
         (pane == ReaderDrawerPane::EnumOptions && readerDrawerPreviewsEnum(option));
}

constexpr bool readerDrawerSliderPreviewsText(const ReaderDrawerPane pane) {
  return pane == ReaderDrawerPane::CharacterSpacing || pane == ReaderDrawerPane::Spacing ||
         pane == ReaderDrawerPane::Margins;
}

// A landscape body is too short to stack a readable sample above the controls,
// so every preview pane puts the sample in a full-height column beside them.
constexpr bool readerDrawerSamplePreviewBesideControls(const bool landscape) { return landscape; }

constexpr bool shouldRenderReaderDrawerAntiAliasing(const bool previewRendered, const bool textAntiAliasing,
                                                    const bool foregroundBlack) {
  return previewRendered && textAntiAliasing && foregroundBlack;
}

// Panes with more vertical content than a single control row: Spacing/Margins place
// two annotated sliders, and Percent/StablePage place a 4-row numeric keypad. Keep
// their extra landscape height separate from the compact list panes.
constexpr bool readerDrawerNeedsTallLandscapeSheet(const ReaderDrawerPane pane) {
  return readerDrawerSliderPreviewsText(pane) || pane == ReaderDrawerPane::Percent ||
         pane == ReaderDrawerPane::StablePage;
}

constexpr bool readerDrawerNeedsExternalBackdrop(const bool previewDirty, const bool previewModelValid,
                                                 const bool activeFontChanged) {
  return !previewDirty || (!previewModelValid && !activeFontChanged);
}

constexpr bool isReaderDrawerRowFocused(const bool buttonFocusActive, const int16_t selectedIndex,
                                        const int16_t rowIndex) {
  return buttonFocusActive && selectedIndex == rowIndex;
}

constexpr int16_t readerDrawerFocusedWindowIndex(const bool buttonFocusActive, const int16_t selectedIndex,
                                                 const int16_t topIndex) {
  return buttonFocusActive ? static_cast<int16_t>(selectedIndex - topIndex) : -1;
}

constexpr int readerDrawerVisibleRows(const int16_t listHeight, const int16_t rowHeight, const int16_t rowGap) {
  return rowHeight + rowGap > 0 ? (listHeight + rowGap) / (rowHeight + rowGap) : 1;
}

constexpr int16_t readerDrawerListHeightForRows(const int rows, const int16_t rowHeight, const int16_t rowGap) {
  if (rows <= 0) return 0;
  return static_cast<int16_t>(rows * rowHeight + (rows - 1) * rowGap);
}

struct ReaderDrawerState {
  ReaderDrawerTab tab = ReaderDrawerTab::Font;
  ReaderDrawerPane pane = ReaderDrawerPane::Root;
  int16_t selectedIndex = 0;
  std::array<int16_t, READER_DRAWER_TAB_COUNT> rootTopIndex{};
  int16_t paneTopIndex = 0;
  int16_t pendingFontIndex = -1;
};

inline ReaderDrawerState initialReaderDrawerState(const bool hasTouchHardware) {
  ReaderDrawerState state;
  state.tab = hasTouchHardware ? ReaderDrawerTab::Font : ReaderDrawerTab::GoTo;
  return state;
}

inline void restoreReaderDrawerScroll(ReaderDrawerState& state, const int16_t scrollPosition) {
  if (state.pane == ReaderDrawerPane::Root) {
    state.rootTopIndex[static_cast<size_t>(state.tab)] = scrollPosition;
  } else {
    state.paneTopIndex = scrollPosition;
  }
}

struct ReaderSettingsDraft {
  uint8_t fontFamily = 0;
  uint8_t readerFontPointSize = 0;
  std::array<char, 64> sdFontFamilyName{};
  uint8_t lineHeightPercent = 0;
  uint8_t wordSpacing = 0;
  uint8_t characterSpacing = 5;
  uint8_t screenMarginVertical = 0;
  uint8_t screenMarginHorizontal = 0;
  uint8_t orientation = 0;
  uint8_t paragraphAlignment = 0;
  uint8_t textAntiAliasing = 0;
  uint8_t twoToneTextAA = 0;
  uint8_t textDarkness = 0;
  uint8_t ruledLines = 0;
  uint8_t autoFitLineSpacing = 0;
  uint8_t focusReadingEnabled = 0;
  uint8_t guideReadingEnabled = 0;
  uint8_t hyphenationEnabled = 0;
  uint8_t publisherPageNumbers = 0;
  uint8_t extraParagraphSpacing = 0;
  uint8_t paragraphIndentation = 0;
  uint8_t embeddedStyle = 0;
  uint8_t publisherFonts = 0;
  uint8_t imageRendering = 0;
  uint8_t imageGrayscale = 1;
  uint8_t epubRenderMode = 0;
  uint8_t indexingMethod = 0;
};

inline void restoreReaderDraftFont(ReaderSettingsDraft& draft, const ReaderSettingsDraft& lastGood) {
  draft.fontFamily = lastGood.fontFamily;
  draft.readerFontPointSize = lastGood.readerFontPointSize;
  draft.sdFontFamilyName = lastGood.sdFontFamilyName;
}

enum class ReaderSettingsChangeMask : uint8_t {
  None = 0,
  Preview = 1 << 0,
  Relayout = 1 << 1,
  Orientation = 1 << 2,
  NonLayout = 1 << 3,
};

constexpr ReaderSettingsChangeMask operator|(const ReaderSettingsChangeMask left,
                                             const ReaderSettingsChangeMask right) {
  return static_cast<ReaderSettingsChangeMask>(static_cast<uint8_t>(left) | static_cast<uint8_t>(right));
}

constexpr bool hasReaderSettingsChange(const ReaderSettingsChangeMask mask, const ReaderSettingsChangeMask change) {
  return (static_cast<uint8_t>(mask) & static_cast<uint8_t>(change)) != 0;
}
