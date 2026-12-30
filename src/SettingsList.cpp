#include "SettingsList.h"

#include <initializer_list>

#include "sync/DocumentMatching.h"
#include "util/ImageDisplayMode.h"

namespace {

// One settings row as plain data: the table, its labels, values and field pointers stay in flash (PLAN 236). A
// SettingInfo, with vectors the caller may edit, is made only for the row being visited.
struct SettingDef {
  StrId name;
  SettingType type;
  SettingAction action = SettingAction::None;
  bool obfuscated = false;
  StrId category = StrId::STR_NONE_OPT;
  uint8_t CrossPointSettings::* field = nullptr;
  uint16_t CrossPointSettings::* field16 = nullptr;
  std::initializer_list<StrId> labels{};
  std::initializer_list<uint8_t> raw{};
  SettingInfo::ValueRange range{};
  const char* key = nullptr;
  // What is known only at run time: accessors, options by device, char[] fields.
  void (*finish)(SettingInfo&) = nullptr;
};

constexpr SettingDef toggle(const StrId name, uint8_t CrossPointSettings::* field, const char* key,
                            const StrId category = StrId::STR_NONE_OPT) {
  return {.name = name, .type = SettingType::TOGGLE, .category = category, .field = field, .key = key};
}

constexpr SettingDef value(const StrId name, uint8_t CrossPointSettings::* field, const SettingInfo::ValueRange range,
                           const char* key, const StrId category = StrId::STR_NONE_OPT) {
  return {.name = name, .type = SettingType::VALUE, .category = category, .field = field, .range = range, .key = key};
}

constexpr SettingDef value16(const StrId name, uint16_t CrossPointSettings::* field,
                             const SettingInfo::ValueRange range, const char* key,
                             const StrId category = StrId::STR_NONE_OPT) {
  return {.name = name, .type = SettingType::VALUE, .category = category, .field16 = field, .range = range, .key = key};
}

constexpr SettingDef submenu(const StrId name, const SettingAction action) {
  return {.name = name, .type = SettingType::SUBMENU, .action = action};
}

// A char[] field of CrossPointSettings.
template <auto Field>
constexpr SettingDef text(const StrId name, const char* key, const StrId category = StrId::STR_NONE_OPT,
                          const bool obfuscated = false) {
  return {.name = name,
          .type = SettingType::STRING,
          .obfuscated = obfuscated,
          .category = category,
          .key = key,
          .finish = [](SettingInfo& s) {
            const auto* field = reinterpret_cast<const char*>(&(SETTINGS.*Field));
            s.stringOffset = field - reinterpret_cast<const char*>(&SETTINGS);
            s.stringMaxLen = sizeof(SETTINGS.*Field);
          }};
}

template <ShortcutOptionCatalog Catalog>
constexpr SettingDef shortcut(const StrId name, uint8_t CrossPointSettings::* field, const char* key) {
  return {.name = name,
          .type = SettingType::ENUM,
          .category = StrId::STR_CAT_CONTROLS,
          .field = field,
          .key = key,
          .finish = [](SettingInfo& s) {
            appendShortcutOptions(s, Catalog);
            if constexpr (Catalog == ShortcutOptionCatalog::SideButton) appendSideButtonReaderOptions(s);
          }};
}

// The actions of a two-finger swipe and of a swipe along an edge.
constexpr std::initializer_list<StrId> twoFingerSwipeActions = {
    StrId::STR_NOT_SET,
    StrId::STR_INCREASE_BRIGHTNESS,
    StrId::STR_DECREASE_BRIGHTNESS,
    StrId::STR_INCREASE_WARMTH,
    StrId::STR_DECREASE_WARMTH,
    StrId::STR_NEXT_CHAPTER,
    StrId::STR_PREVIOUS_CHAPTER,
    StrId::STR_INCREASE_FONT_SIZE,
    StrId::STR_DECREASE_FONT_SIZE,
    StrId::STR_BACK_HOME,
    StrId::STR_HOME_READER,
    StrId::STR_SELECT_CHAPTER,
    StrId::STR_DISABLE_PAGE_TURN_GESTURES,
};
constexpr std::initializer_list<uint8_t> twoFingerSwipeActionValues = {
    CrossPointSettings::TWO_FINGER_SWIPE_NOT_SET,
    CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_BRIGHTNESS,
    CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_BRIGHTNESS,
    CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_WARMTH,
    CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_WARMTH,
    CrossPointSettings::TWO_FINGER_SWIPE_NEXT_CHAPTER,
    CrossPointSettings::TWO_FINGER_SWIPE_PREVIOUS_CHAPTER,
    CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_FONT_SIZE,
    CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_FONT_SIZE,
    CrossPointSettings::TWO_FINGER_SWIPE_BACK_HOME,
    CrossPointSettings::TWO_FINGER_SWIPE_HOME_READER,
    CrossPointSettings::TWO_FINGER_SWIPE_SELECT_CHAPTER,
    CrossPointSettings::TWO_FINGER_SWIPE_TOGGLE_PAGE_TURN_GESTURES,
};

constexpr SettingDef BASE_SETTINGS[] = {
    // --- Display ---
    {.name = StrId::STR_SLEEP_SCREEN, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::sleepScreen,
     .labels = {StrId::STR_NONE_OPT, StrId::STR_DARK, StrId::STR_LIGHT, StrId::STR_CUSTOM, StrId::STR_COVER,
                StrId::STR_COVER_CUSTOM, StrId::STR_COVER_TRANSPARENT, StrId::STR_PAGE_OVERLAY,
                StrId::STR_READING_STATS, StrId::STR_SLEEP_BOOK_CARD, StrId::STR_SLEEP_BOOK_CARD_STATS,
                StrId::STR_QUICK_RESUME,
#if defined(CROSSINK_ENABLE_VANQUYEN)
                StrId::STR_VANQUYEN,
#endif
     },
     .raw = {CrossPointSettings::BLANK, CrossPointSettings::DARK, CrossPointSettings::LIGHT, CrossPointSettings::CUSTOM,
             CrossPointSettings::COVER, CrossPointSettings::COVER_CUSTOM, CrossPointSettings::COVER_OVERLAY,
             CrossPointSettings::OVERLAY, CrossPointSettings::READING_STATS_SLEEP, CrossPointSettings::MINIMAL_SLEEP,
             CrossPointSettings::MINIMAL_STATS_SLEEP, CrossPointSettings::QUICK_RESUME,
#if defined(CROSSINK_ENABLE_VANQUYEN)
             CrossPointSettings::VANQUYEN_SLEEP,
#endif
     },
     .key = "sleepScreen",
     .finish =
         [](SettingInfo& s) {
           if (!gpio.deviceIsX3()) removeEnumRawValue(s, CrossPointSettings::MINIMAL_STATS_SLEEP);
         }},
    {.name = StrId::STR_SLEEP_COVER_MODE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::sleepScreenCoverMode, .labels = {StrId::STR_FIT, StrId::STR_CROP},
     .key = "sleepScreenCoverMode"},
    value16(StrId::STR_SLIDESHOW_INTERVAL, &CrossPointSettings::slideshowIntervalSeconds,
            {CrossPointSettings::MIN_SLIDESHOW_INTERVAL_SECONDS, CrossPointSettings::MAX_SLIDESHOW_INTERVAL_SECONDS,
             10},
            "slideshowIntervalSeconds", StrId::STR_CAT_DISPLAY),
    {.name = StrId::STR_SLIDESHOW_DISPLAY_MODE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::slideshowScaleMode, .labels = {StrId::STR_FIT, StrId::STR_CROP},
     .key = "slideshowScaleMode"},
    toggle(StrId::STR_SLIDESHOW_RANDOM_ORDER, &CrossPointSettings::slideshowRandomOrder, "slideshowRandomOrder",
           StrId::STR_CAT_DISPLAY),
    {.name = StrId::STR_SLEEP_COVER_FILTER, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::sleepScreenCoverFilter,
     .labels = {StrId::STR_NONE_OPT, StrId::STR_FILTER_CONTRAST, StrId::STR_INVERTED},
     .key = "sleepScreenCoverFilter"},
    toggle(StrId::STR_QUICK_RESUME_TIMEOUT, &CrossPointSettings::quickResumeSleepScreen, "quickResumeSleepScreen",
           StrId::STR_CAT_DISPLAY),
    toggle(StrId::STR_WORD_OF_THE_DAY, &CrossPointSettings::sleepWordOfDay, "sleepWordOfDay", StrId::STR_CAT_DISPLAY),
    // PLAN 166: Reader > Save looked-up words (src/util/VocabularyLog).
    toggle(StrId::STR_SAVE_VOCABULARY, &CrossPointSettings::saveVocabulary, "saveVocabulary", StrId::STR_CAT_READER),
    {.name = StrId::STR_HIDE_CLOCK, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::hideClock,
     .labels = {StrId::STR_NEVER, StrId::STR_IN_READER, StrId::STR_ALWAYS},
     .raw = {CrossPointSettings::HIDE_CLOCK_NEVER, CrossPointSettings::HIDE_CLOCK_IN_READER,
             CrossPointSettings::HIDE_CLOCK_ALWAYS},
     .key = "hideClock"},
    {.name = StrId::STR_REFRESH_FREQ, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::refreshFrequency,
     .labels = {StrId::STR_PAGES_1, StrId::STR_PAGES_2, StrId::STR_PAGES_3, StrId::STR_PAGES_5, StrId::STR_PAGES_10,
                StrId::STR_PAGES_15, StrId::STR_PAGES_30, StrId::STR_NEVER},
     .raw = {CrossPointSettings::REFRESH_1, CrossPointSettings::REFRESH_2, CrossPointSettings::REFRESH_3,
             CrossPointSettings::REFRESH_5, CrossPointSettings::REFRESH_10, CrossPointSettings::REFRESH_15,
             CrossPointSettings::REFRESH_30, CrossPointSettings::REFRESH_NEVER},
     .key = "refreshFrequency"},
    toggle(StrId::STR_READER_DARK_MODE, &CrossPointSettings::screenInverted, "screenInverted", StrId::STR_CAT_DISPLAY),
    toggle(StrId::STR_DARK_MODE_SCHEDULE, &CrossPointSettings::darkModeScheduleEnabled, "darkModeScheduleEnabled",
           StrId::STR_CAT_DISPLAY),
    value16(StrId::STR_DARK_MODE_ON_AT, &CrossPointSettings::darkModeOnAt,
            {0, FrontlightSchedule::kMinutesPerDay - 1, 1}, "darkModeOnAt", StrId::STR_CAT_DISPLAY),
    value16(StrId::STR_DARK_MODE_OFF_AT, &CrossPointSettings::darkModeOffAt,
            {0, FrontlightSchedule::kMinutesPerDay - 1, 1}, "darkModeOffAt", StrId::STR_CAT_DISPLAY),
#if defined(CROSSINK_ENABLE_POKEMON)
    // Persisted here, but edited from the Pokemon menu rather than the main Settings screen.
    toggle(StrId::STR_POKEMON_HOME_SCREEN, &CrossPointSettings::pokemonHomeScreen, "pokemonHomeScreen"),
    toggle(StrId::STR_POKEMON_BATTLE_ANIMATIONS, &CrossPointSettings::pokemonBattleAnimations,
           "pokemonBattleAnimations"),
#endif
#if CROSSINK_BLUETOOTH
    // Persisted here, but switched from Settings > System > Bluetooth.
    toggle(StrId::STR_BLUETOOTH, &CrossPointSettings::bluetoothEnabled, "bluetoothEnabled"),
#endif
    toggle(StrId::STR_LIBRARY_USE_METADATA, &CrossPointSettings::libraryUseMetadata, "libraryUseMetadata",
           StrId::STR_CAT_DISPLAY),
#if !CROSSINK_APP_CAP_TOUCH
    {.name = StrId::STR_BUTTON_KEY_STYLE, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::buttonKeyStyle,
     .labels = {StrId::STR_BUTTON_KEY_STYLE_CLASSIC, StrId::STR_BUTTON_KEY_STYLE_NEW}, .key = "buttonKeyStyle"},
#endif
    toggle(StrId::STR_LIBRARY_RESCAN_AT_STARTUP, &CrossPointSettings::libraryRescanAtStartup, "libraryRescanAtStartup",
           StrId::STR_CAT_DISPLAY),
    {.name = StrId::STR_LIBRARY_VIEW, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::libraryView,
     .labels = {StrId::STR_TTF_AUTO, StrId::STR_LIBRARY_VIEW_GRID, StrId::STR_LIBRARY_VIEW_LIST},
     .key = "libraryView"},
    {.name = StrId::STR_HOME_STYLE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::homeStyle,
     .labels = {StrId::STR_DEFAULT_VALUE, StrId::STR_HOME_STYLE_CAROUSEL}, .key = "homeStyle"},
    // Display > Tab bar: the optional icons (InkTheme.cpp tabShown).
    toggle(StrId::STR_TAB_SHOW_POKEMON, &CrossPointSettings::tabPokemon, "tabPokemon", StrId::STR_CAT_DISPLAY),
    toggle(StrId::STR_TAB_SHOW_VANQUYEN, &CrossPointSettings::tabVanQuyen, "tabVanQuyen", StrId::STR_CAT_DISPLAY),
    toggle(StrId::STR_TAB_SHOW_PHOTO, &CrossPointSettings::tabPhoto, "tabPhoto", StrId::STR_CAT_DISPLAY),
    toggle(StrId::STR_TAB_SHOW_SETTINGS, &CrossPointSettings::tabSettings, "tabSettings", StrId::STR_CAT_DISPLAY),
    // PLAN 183: Display > Carousel style (also on the File Transfer page's settings, where the note is easy to type).
    toggle(StrId::STR_CAROUSEL_LINE, &CrossPointSettings::carouselLine, "carouselLine", StrId::STR_CAT_DISPLAY),
    text<&CrossPointSettings::carouselNote>(StrId::STR_CAROUSEL_NOTE, "carouselNote", StrId::STR_CAT_DISPLAY),
    {.name = StrId::STR_CAROUSEL_NO_NOTE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::carouselNoNote,
     .labels = {StrId::STR_CAROUSEL_QUOTE, StrId::STR_CAROUSEL_EMPTY}, .key = "carouselNoNote"},
    {.name = StrId::STR_QUOTE_CHANGE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::quoteChange,
     .labels = {StrId::STR_QUOTE_EVERY_DAY, StrId::STR_QUOTE_NEVER}, .key = "quoteChange"},
    {.name = StrId::STR_UI_TEXT_SIZE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::uiTextSize,
     .labels = {StrId::STR_DEFAULT_VALUE, StrId::STR_UI_TEXT_SIZE_SMALL}, .key = "uiTextSize"},
    toggle(StrId::STR_SUNLIGHT_FADING_FIX, &CrossPointSettings::fadingFix, "fadingFix", StrId::STR_CAT_DISPLAY),
    toggle(StrId::STR_RESTORE_LIGHT_ON_WAKE, &CrossPointSettings::frontlightRestoreOnWake, "frontlightRestoreOnWake",
           StrId::STR_CAT_DISPLAY),
    // Kept in the shared catalog for persistence and the web API. On-device,
    // these values are presented only by Display > Frontlight.
    toggle(StrId::STR_FRONTLIGHT_SCHEDULE, &CrossPointSettings::frontlightScheduleEnabled, "frontlightScheduleEnabled",
           StrId::STR_CAT_DISPLAY),
    value16(StrId::STR_START, &CrossPointSettings::frontlightScheduleStart, {0, FrontlightSchedule::kUnsetTimeOfDay, 1},
            "frontlightScheduleStart", StrId::STR_CAT_DISPLAY),
    value16(StrId::STR_END, &CrossPointSettings::frontlightScheduleEnd, {0, FrontlightSchedule::kUnsetTimeOfDay, 1},
            "frontlightScheduleEnd", StrId::STR_CAT_DISPLAY),

    // --- Reader ---
    // Built-in font-family entry. Replaced per-call with a registry-aware
    // version when SD fonts are installed. Noto Sans is the only built-in family (Bitter's slot stays reserved in
    // FONT_FAMILY; a saved Bitter loads as Noto Sans).
    {.name = StrId::STR_FONT_FAMILY, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::fontFamily,
     .labels = {StrId::STR_NOTO_SANS}, .key = "fontFamily"},
    {.name = StrId::STR_FONT_SIZE, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::readerFontPointSize,
     .key = "fontSize",
     .finish = [](SettingInfo& s) { s = buildBuiltinFontSizeSetting(); }},
#if !((defined(FREEINK_DEVICE_METALIO_PLUS) && FREEINK_DEVICE_METALIO_PLUS) || defined(SIMULATOR_DEVICE_METALIO_PLUS))
    // xteink-pokemon: the Plus downloads only its own size set (SD_FONT_RANGE_PLUS), so no choice there.
    {.name = StrId::STR_SD_FONT_SIZE_RANGE, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::sdFontSizeRange,
     .labels = {StrId::STR_FONT_RANGE_TEENSY, StrId::STR_FONT_RANGE_TINY, StrId::STR_FONT_RANGE_XLARGE,
                StrId::STR_FONT_RANGE_ALL},
     .raw = {CrossPointSettings::SD_FONT_RANGE_TEENSY, CrossPointSettings::SD_FONT_RANGE_TINY,
             CrossPointSettings::SD_FONT_RANGE_XLARGE, CrossPointSettings::SD_FONT_RANGE_ALL},
     .key = "sdFontSizeRange"},
#endif
    value(StrId::STR_LINE_SPACING, &CrossPointSettings::lineHeightPercent,
          {CrossPointSettings::MIN_LINE_HEIGHT_PERCENT, CrossPointSettings::MAX_LINE_HEIGHT_PERCENT,
           CrossPointSettings::LINE_HEIGHT_PERCENT_STEP},
          "lineHeightPercent", StrId::STR_CAT_READER),
    toggle(StrId::STR_AUTO_FIT_LINE_SPACING, &CrossPointSettings::autoFitLineSpacing, "autoFitLineSpacing",
           StrId::STR_CAT_READER),
    value(StrId::STR_WORD_SPACING, &CrossPointSettings::wordSpacing, {0, CrossPointSettings::MAX_WORD_SPACING, 1},
          "wordSpacing", StrId::STR_CAT_READER),
    value(StrId::STR_CHARACTER_SPACING, &CrossPointSettings::characterSpacing,
          {0, CrossPointSettings::MAX_CHARACTER_SPACING, 1}, "characterSpacing", StrId::STR_CAT_READER),
    {.name = StrId::STR_ORIENTATION, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::orientation,
     .labels = {StrId::STR_PORTRAIT, StrId::STR_LANDSCAPE_CW, StrId::STR_LANDSCAPE_CCW,
                StrId::STR_ORIENTATION_INVERTED},
     .raw = {CrossPointSettings::PORTRAIT, CrossPointSettings::LANDSCAPE_CW, CrossPointSettings::LANDSCAPE_CCW,
             CrossPointSettings::INVERTED},
     .key = "orientation"},
    submenu(StrId::STR_SCREEN_MARGIN, SettingAction::ScreenMargin),
    value(StrId::STR_TOP_BOTTOM, &CrossPointSettings::screenMarginVertical,
          {CrossPointSettings::MIN_SCREEN_MARGIN, CrossPointSettings::MAX_SCREEN_MARGIN,
           CrossPointSettings::SCREEN_MARGIN_SMALL_STEP},
          "screenMarginVertical", StrId::STR_CAT_READER),
    value(StrId::STR_LEFT_RIGHT, &CrossPointSettings::screenMarginHorizontal,
          {CrossPointSettings::MIN_SCREEN_MARGIN, CrossPointSettings::MAX_SCREEN_MARGIN,
           CrossPointSettings::SCREEN_MARGIN_SMALL_STEP},
          "screenMarginHorizontal", StrId::STR_CAT_READER),
    toggle(StrId::STR_PUBLISHER_PAGE_NUMBERS, &CrossPointSettings::publisherPageNumbers, "publisherPageNumbers",
           StrId::STR_CAT_READER),
    {.name = StrId::STR_PARA_ALIGNMENT, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::paragraphAlignment,
     .labels = {StrId::STR_JUSTIFY, StrId::STR_DIR_LEFT, StrId::STR_CENTER, StrId::STR_DIR_RIGHT,
                StrId::STR_BOOK_S_STYLE},
     .key = "paragraphAlignment"},
#if CROSSINK_SCALABLE_FONTS
    {.name = StrId::STR_PUBLISHER_FONTS, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::publisherFonts,
     .labels = {StrId::STR_OFF, StrId::STR_PUBLISHER_FONTS_ACCENTS, StrId::STR_PUBLISHER_FONTS_ALL},
     .key = "publisherFonts"},
#endif
    toggle(StrId::STR_EMBEDDED_STYLE, &CrossPointSettings::embeddedStyle, "embeddedStyle", StrId::STR_CAT_READER),
    toggle(StrId::STR_HYPHENATION, &CrossPointSettings::hyphenationEnabled, "hyphenationEnabled",
           StrId::STR_CAT_READER),
    toggle(StrId::STR_WHOLE_HEADINGS, &CrossPointSettings::wholeHeadings, "wholeHeadings", StrId::STR_CAT_READER),
    // Page Background (pageBackground:: in Epub/PageBackground.h): Off, then lines, grid, dots.
    {.name = StrId::STR_RULED_LINES, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::ruledLines,
     .labels = {StrId::STR_OFF, StrId::STR_BG_LINES_LIGHT, StrId::STR_BG_LINES_MEDIUM, StrId::STR_BG_LINES_DARK,
                StrId::STR_BG_GRID_LIGHT, StrId::STR_BG_GRID_MEDIUM, StrId::STR_BG_GRID_DARK, StrId::STR_BG_DOTS_LIGHT,
                StrId::STR_BG_DOTS_MEDIUM, StrId::STR_BG_DOTS_DARK},
     .key = "ruledLines"},
    // Bold and Bolder also widen strokes (textDarkness::emboldenPixels).
    {.name = StrId::STR_TEXT_DARKNESS, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::textDarkness,
     .labels = {StrId::STR_SENSITIVITY_NORMAL, StrId::STR_DARK, StrId::STR_DARKER, StrId::STR_TEXT_BOLD,
                StrId::STR_TEXT_BOLDER},
     .key = "textDarkness"},
    toggle(StrId::STR_TEXT_AA, &CrossPointSettings::textAntiAliasing, "textAntiAliasing", StrId::STR_CAT_READER),
#if FREEINK_DEVICE_EEGO_A4
    toggle(StrId::STR_TWO_TONE_TEXT_AA, &CrossPointSettings::twoToneTextAA, "twoToneTextAA", StrId::STR_CAT_READER),
#endif
    {.name = StrId::STR_IMAGES, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .labels = {StrId::STR_IMAGES_DISPLAY, StrId::STR_IMAGES_DISPLAY_BW, StrId::STR_IMAGES_PLACEHOLDER,
                StrId::STR_IMAGES_SUPPRESS},
     .key = "imageRendering",
     .finish =
         [](SettingInfo& s) {
           s.valueGetter = [] { return ImageDisplayMode::selected(SETTINGS.imageRendering, SETTINGS.imageGrayscale); };
           s.valueSetter = [](const uint8_t mode) {
             ImageDisplayMode::apply(mode, SETTINGS.imageRendering, SETTINGS.imageGrayscale);
           };
         }},
    toggle(StrId::STR_DISABLE_TOUCHSCREEN, &CrossPointSettings::disableReaderTouchscreen, "disableReaderTouchscreen",
           StrId::STR_CAT_READER),
    toggle(StrId::STR_EXTRA_SPACING, &CrossPointSettings::extraParagraphSpacing, "extraParagraphSpacing",
           StrId::STR_CAT_READER),
    // ParagraphIndent.h: Book's Style, Auto, then 0-5 spaces.
    {.name = StrId::STR_PARAGRAPH_INDENTATION, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::paragraphIndentation, .labels = PARAGRAPH_INDENTATION_LABELS,
     .key = "paragraphIndentation"},
    toggle(StrId::STR_FOCUS_READING, &CrossPointSettings::focusReadingEnabled, "focusReadingEnabled",
           StrId::STR_CAT_READER),
    toggle(StrId::STR_GUIDE_READING, &CrossPointSettings::guideReadingEnabled, "guideReadingEnabled",
           StrId::STR_CAT_READER),
    {.name = StrId::STR_INDEXING_METHOD, .type = SettingType::ENUM, .category = StrId::STR_CAT_READER,
     .field = &CrossPointSettings::indexingMethod,
     .labels = {StrId::STR_INDEXING_INCREMENTAL, StrId::STR_INDEXING_FULL_SECTION}, .key = "indexingMethod"},

    // --- Controls ---
#if CROSSINK_APP_CAP_TOUCH
    {.name = StrId::STR_WORD_HOLD_ACTION, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::wordHoldAction,
     .labels = {StrId::STR_LOOKUP_SHORT, StrId::STR_CLIP, StrId::STR_ASK}, .key = "wordHoldAction"},
    toggle(StrId::STR_WORD_HOLD_LOOKUP, &CrossPointSettings::wordHoldLookup, "wordHoldLookup",
           StrId::STR_CAT_CONTROLS),
    toggle(StrId::STR_WORD_HOLD_HIGHLIGHT, &CrossPointSettings::wordHoldHighlight, "wordHoldHighlight",
           StrId::STR_CAT_CONTROLS),
#if CROSSINK_ASK_AI || CROSSINK_AI_VOICE
    toggle(StrId::STR_WORD_HOLD_ASK_AI, &CrossPointSettings::wordHoldAskAi, "wordHoldAskAi", StrId::STR_CAT_CONTROLS),
#endif
#endif
    toggle(StrId::STR_PINCH_FONT_RESIZE, &CrossPointSettings::pinchFontResizeEnabled, "pinchFontResizeEnabled",
           StrId::STR_CAT_CONTROLS),
    toggle(StrId::STR_TWO_FINGER_ROTATION, &CrossPointSettings::twoFingerRotationEnabled, "twoFingerRotationEnabled",
           StrId::STR_CAT_CONTROLS),
    {.name = StrId::STR_TWO_FINGER_SWIPE_UP, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::twoFingerSwipeUp, .labels = twoFingerSwipeActions,
     .raw = twoFingerSwipeActionValues, .key = "twoFingerSwipeUp"},
    {.name = StrId::STR_TWO_FINGER_SWIPE_DOWN, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::twoFingerSwipeDown, .labels = twoFingerSwipeActions,
     .raw = twoFingerSwipeActionValues, .key = "twoFingerSwipeDown"},
    {.name = StrId::STR_TWO_FINGER_SWIPE_LEFT, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::twoFingerSwipeLeft, .labels = twoFingerSwipeActions,
     .raw = twoFingerSwipeActionValues, .key = "twoFingerSwipeLeft"},
    {.name = StrId::STR_TWO_FINGER_SWIPE_RIGHT, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::twoFingerSwipeRight, .labels = twoFingerSwipeActions,
     .raw = twoFingerSwipeActionValues, .key = "twoFingerSwipeRight"},
#if defined(CROSSINK_APP_CAP_TOUCH) && CROSSINK_APP_CAP_TOUCH
    {.name = StrId::STR_LEFT_EDGE_UP, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::leftEdgeUp,
     .labels = twoFingerSwipeActions, .raw = twoFingerSwipeActionValues, .key = "leftEdgeUp"},
    {.name = StrId::STR_LEFT_EDGE_DOWN, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::leftEdgeDown,
     .labels = twoFingerSwipeActions, .raw = twoFingerSwipeActionValues, .key = "leftEdgeDown"},
    {.name = StrId::STR_RIGHT_EDGE_UP, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::rightEdgeUp,
     .labels = twoFingerSwipeActions, .raw = twoFingerSwipeActionValues, .key = "rightEdgeUp"},
    {.name = StrId::STR_RIGHT_EDGE_DOWN, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::rightEdgeDown,
     .labels = twoFingerSwipeActions, .raw = twoFingerSwipeActionValues, .key = "rightEdgeDown"},
#endif
    toggle(StrId::STR_ORIENTATION_AWARE, &CrossPointSettings::sideButtonOrientationAware, "sideButtonOrientationAware",
           StrId::STR_CAT_CONTROLS),
    shortcut<ShortcutOptionCatalog::SideButton>(StrId::STR_SHORT_PWR_BTN, &CrossPointSettings::sideButtonUpShort,
                                                "sideButtonUpShort"),
    shortcut<ShortcutOptionCatalog::SideButton>(StrId::STR_LONG_PRESS_ACTION, &CrossPointSettings::sideButtonUpLong,
                                                "sideButtonUpLong"),
    shortcut<ShortcutOptionCatalog::SideButton>(StrId::STR_SHORT_PWR_BTN, &CrossPointSettings::sideButtonDownShort,
                                                "sideButtonDownShort"),
    shortcut<ShortcutOptionCatalog::SideButton>(StrId::STR_LONG_PRESS_ACTION, &CrossPointSettings::sideButtonDownLong,
                                                "sideButtonDownLong"),
    {.name = StrId::STR_ORIENTATION_AWARE, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::frontButtonOrientationAware,
     .labels = {StrId::STR_NO, StrId::STR_NAV_BUTTONS, StrId::STR_ALL_BUTTONS}, .key = "frontButtonOrientationAware"},

    shortcut<ShortcutOptionCatalog::PowerButton>(StrId::STR_SHORT_PWR_BTN, &CrossPointSettings::shortPwrBtn,
                                                 "shortPwrBtn"),
    // Persist IMU preferences even when the hardware probe fails.
    toggle(StrId::STR_TILT_PAGE_TURN, &CrossPointSettings::tiltPageTurn, "tiltPageTurn", StrId::STR_CAT_CONTROLS),
#if CROSSINK_APP_DEVICE_X4CLASSIC || defined(SIMULATOR_DEVICE_X4_CLASSIC)
    // X4 Classic's X-axis has the opposite sign from the original X3 calibration.
    // Keep the stored direction, but name its physical motion accurately.
    {.name = StrId::STR_TILT_PAGE_TURN_DIRECTION, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::tiltPageTurnDirection,
     .labels = {StrId::STR_TILT_DIRECTION_LEFT_RIGHT_INVERTED, StrId::STR_TILT_DIRECTION_LEFT_RIGHT,
                StrId::STR_TILT_DIRECTION_FORWARD_BACK, StrId::STR_TILT_DIRECTION_FORWARD_BACK_INVERTED},
     .key = "tiltPageTurnDirection"},
#else
    {.name = StrId::STR_TILT_PAGE_TURN_DIRECTION, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::tiltPageTurnDirection,
     .labels = {StrId::STR_TILT_DIRECTION_LEFT_RIGHT, StrId::STR_TILT_DIRECTION_LEFT_RIGHT_INVERTED,
                StrId::STR_TILT_DIRECTION_FORWARD_BACK, StrId::STR_TILT_DIRECTION_FORWARD_BACK_INVERTED},
     .key = "tiltPageTurnDirection"},
#endif
    {.name = StrId::STR_TILT_SENSITIVITY, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::tiltSensitivity,
     .labels = {StrId::STR_SENSITIVITY_LOW, StrId::STR_SENSITIVITY_NORMAL, StrId::STR_SENSITIVITY_HIGH},
     .key = "tiltSensitivity"},
    toggle(StrId::STR_TILT_NEXT_PAGE_ONLY, &CrossPointSettings::tiltNextPageOnly, "tiltNextPageOnly",
           StrId::STR_CAT_CONTROLS),
#if FREEINK_DEVICE_METALIO_PLUS
    toggle(StrId::STR_PLUS_AUTO_ROTATE, &CrossPointSettings::plusAutoRotate, "plusAutoRotate", StrId::STR_CAT_CONTROLS),
    toggle(StrId::STR_PLUS_PAGE_ANIMATION, &CrossPointSettings::plusPageAnimation, "plusPageAnimation",
           StrId::STR_CAT_READER),
    {.name = StrId::STR_PLUS_SCREEN_ANIMATION, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::plusScreenAnimation,
     .labels = {StrId::STR_STATE_OFF, StrId::STR_SWEEP_TOP_DOWN, StrId::STR_SWEEP_DIAGONAL,
                StrId::STR_SWEEP_RIGHT_LEFT},
     .key = "plusScreenAnimation"},
#if CROSSINK_AI_VOICE
    toggle(StrId::STR_PLUS_AI_KEY, &CrossPointSettings::plusAiKey, "plusAiKey", StrId::STR_CAT_CONTROLS),
#endif
#endif
    shortcut<ShortcutOptionCatalog::PowerButton>(StrId::STR_LONG_PRESS_ACTION, &CrossPointSettings::longPwrBtn,
                                                 "longPwrBtn"),
    shortcut<ShortcutOptionCatalog::ButtonChord>(StrId::STR_POWER_BUTTON_CHORD, &CrossPointSettings::powerChordAction,
                                                 "powerChordAction"),
    shortcut<ShortcutOptionCatalog::ButtonChord>(StrId::STR_SIDE_BUTTON_CHORD,
                                                 &CrossPointSettings::sideButtonChordAction, "sideButtonChordAction"),
    {.name = StrId::STR_IN_READER, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::homeButtonInReaderEnabled,
     .labels = {StrId::STR_ENABLED, StrId::STR_DISABLED}, .raw = {1, 0}, .key = "homeButtonInReaderEnabled"},
    shortcut<ShortcutOptionCatalog::HomeButton>(StrId::STR_HOME_BUTTON_TAP, &CrossPointSettings::homeButtonTapAction,
                                                "homeButtonTapAction"),
    shortcut<ShortcutOptionCatalog::HomeButton>(StrId::STR_HOME_BUTTON_DOUBLE_TAP,
                                                &CrossPointSettings::homeButtonDoubleTapAction,
                                                "homeButtonDoubleTapAction"),
    shortcut<ShortcutOptionCatalog::HomeButton>(StrId::STR_LONG_PRESS_ACTION,
                                                &CrossPointSettings::homeButtonLongPressAction,
                                                "homeButtonLongPressAction"),
    shortcut<ShortcutOptionCatalog::SideButton>(StrId::STR_LONG_PRESS_LEFT_ACTION,
                                                &CrossPointSettings::frontButtonLeftLong, "frontButtonLeftLong"),
    shortcut<ShortcutOptionCatalog::SideButton>(StrId::STR_LONG_PRESS_RIGHT_ACTION,
                                                &CrossPointSettings::frontButtonRightLong, "frontButtonRightLong"),
    shortcut<ShortcutOptionCatalog::LongPress>(StrId::STR_LONG_PRESS_BACK_ACTION,
                                               &CrossPointSettings::longPressBackAction, "longPressBackAction"),
    shortcut<ShortcutOptionCatalog::LongPress>(StrId::STR_LONG_PRESS_MENU_ACTION,
                                               &CrossPointSettings::longPressMenuAction, "longPressMenuAction"),
    toggle(StrId::STR_PWR_BTN_FOOTNOTE_BACK, &CrossPointSettings::pwrBtnFootnoteBack, "pwrBtnFootnoteBack",
           StrId::STR_CAT_CONTROLS),
    {.name = StrId::STR_NEXT_PAGE, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::pageTurnGesture,
     .labels = {StrId::STR_TAP_AND_SWIPE, StrId::STR_TAP_ONLY, StrId::STR_SWIPE_ONLY, StrId::STR_INVERTED_TAP,
                StrId::STR_DISABLED},
     .key = "pageTurnGesture"},
    {.name = StrId::STR_PREV_PAGE, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::previousPageGesture,
     .labels = {StrId::STR_TAP_AND_SWIPE, StrId::STR_TAP_ONLY, StrId::STR_SWIPE_ONLY, StrId::STR_INVERTED_TAP,
                StrId::STR_DISABLED},
     .key = "previousPageGesture"},
    // tap_zones::Layout, in its order.
    {.name = StrId::STR_TAP_ZONES, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::tapZoneLayout,
     .labels = {StrId::STR_TAP_ZONES_LEFT_THIRD, StrId::STR_TAP_ZONES_LEFT_HALF, StrId::STR_TAP_ZONES_TOP_THIRD,
                StrId::STR_TAP_ZONES_MENU},
     .key = "tapZoneLayout"},
    toggle(StrId::STR_TAP_HIDE_STATUS_BAR, &CrossPointSettings::tapToHideStatusBar, "tapToHideStatusBar",
           StrId::STR_CAT_CONTROLS),

    // press_timing::LONG_PRESS_CHOICES and DOUBLE_TAP_CHOICES after the default.
    {.name = StrId::STR_LONG_PRESS_TIME, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::longPressTime,
     .labels = {StrId::STR_DEFAULT_VALUE, StrId::STR_PRESS_0_3_S, StrId::STR_PRESS_0_4_S, StrId::STR_PRESS_0_5_S,
                StrId::STR_PRESS_0_6_S, StrId::STR_PRESS_0_8_S, StrId::STR_PRESS_1_S, StrId::STR_PRESS_1_2_S},
     .raw = {0, 30, 40, 50, 60, 80, 100, 120},
     .key = "longPressTime"},
    {.name = StrId::STR_DOUBLE_TAP_TIME, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::homeDoubleTapTime,
     .labels = {StrId::STR_DEFAULT_VALUE, StrId::STR_PRESS_0_2_S, StrId::STR_PRESS_0_4_S, StrId::STR_PRESS_0_5_S},
     .raw = {0, 20, 40, 50},
     .key = "homeDoubleTapTime"},
    {.name = StrId::STR_MENU_NAVIGATION, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::menuNavigation,
     .labels = {StrId::STR_MENU_DIRECTIONAL, StrId::STR_MENU_CLASSIC}, .key = "menuNavigation"},

#if FREEINK_DEVICE_PICCO
    {.name = StrId::STR_SLIDE_SWITCH, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::slideSwitchAction,
     .labels = {StrId::STR_FRONTLIGHT, StrId::STR_READER_DARK_MODE, StrId::STR_TOGGLE_TOUCHSCREEN,
                StrId::STR_TILT_PAGE_TURN},
     .key = "slideSwitchAction"},
#endif

    // --- System ---
    {.name = StrId::STR_WIFI_TRANSMIT_POWER, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::wifiTransmitPower,
     .labels = {StrId::STR_DEFAULT_VALUE, StrId::STR_WIFI_TX_POWER_15, StrId::STR_WIFI_TX_POWER_8_5,
                StrId::STR_WIFI_TX_POWER_5, StrId::STR_WIFI_TX_POWER_2},
     .key = "wifiTransmitPower",
     .finish =
         [](SettingInfo& s) {
           s.enumRawValues.assign(std::begin(WifiTransmitPower::TRANSMIT_POWER_LEVELS),
                                  std::end(WifiTransmitPower::TRANSMIT_POWER_LEVELS));
         }},
    text<&CrossPointSettings::deviceName>(StrId::STR_DEVICE_NAME, "deviceName", StrId::STR_CAT_SYSTEM),
    value(StrId::STR_TIME_TO_SLEEP, &CrossPointSettings::sleepTimeoutMinutes,
          {CrossPointSettings::MIN_SLEEP_TIMEOUT_MINUTES, CrossPointSettings::MAX_SLEEP_TIMEOUT_MINUTES, 1},
          "sleepTimeoutMinutes", StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_LAY_OUT_WHILE_CHARGING, &CrossPointSettings::layOutWhileCharging, "layOutWhileCharging",
           StrId::STR_CAT_SYSTEM),
#if FREEINK_DEVICE_METALIO_PLUS
    {.name = StrId::STR_PLUS_STANDBY_POWER_OFF, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::plusStandbyPowerOff,
     .labels = {StrId::STR_PLUS_STANDBY_NOW, StrId::STR_PLUS_STANDBY_5MIN, StrId::STR_PLUS_STANDBY_10MIN,
                StrId::STR_PLUS_STANDBY_15MIN, StrId::STR_PLUS_STANDBY_20MIN, StrId::STR_PLUS_STANDBY_30MIN,
                StrId::STR_PLUS_STANDBY_2H, StrId::STR_PLUS_STANDBY_8H, StrId::STR_PLUS_STANDBY_NEVER},
     .key = "plusStandbyOff"},
    {.name = StrId::STR_PLUS_STANDBY_TYPE, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::plusStandbyDeep,
     .labels = {StrId::STR_PLUS_STANDBY_LIGHT, StrId::STR_PLUS_STANDBY_DEEP}, .key = "plusStandbyDeep"},
    toggle(StrId::STR_PLUS_CPU_SAVING, &CrossPointSettings::plusCpuSaving, "plusCpuSaving", StrId::STR_CAT_SYSTEM),
    value(StrId::STR_PLUS_SPEAKER_VOLUME, &CrossPointSettings::plusSpeakerVolume, {0, 100, 10}, "plusSpeakerVolume",
          StrId::STR_CAT_SYSTEM),
    {.name = StrId::STR_PLUS_SIDE_BUTTONS, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::plusSideButtons,
     .labels = {StrId::STR_PLUS_SIDE_PAGE_TURN, StrId::STR_PLUS_SIDE_VOLUME}, .key = "plusSideButtons"},
    shortcut<ShortcutOptionCatalog::PowerButton>(StrId::STR_SHORT_PWR_BTN, &CrossPointSettings::plusFrontLeftTap,
                                                 "plusFrontLeftTap"),
    shortcut<ShortcutOptionCatalog::PowerButton>(StrId::STR_LONG_PRESS_ACTION, &CrossPointSettings::plusFrontLeftHold,
                                                 "plusFrontLeftHold"),
    shortcut<ShortcutOptionCatalog::PowerButton>(StrId::STR_SHORT_PWR_BTN, &CrossPointSettings::plusFrontRightTap,
                                                 "plusFrontRightTap"),
    shortcut<ShortcutOptionCatalog::PowerButton>(StrId::STR_LONG_PRESS_ACTION, &CrossPointSettings::plusFrontRightHold,
                                                 "plusFrontRightHold"),
    {.name = StrId::STR_PLUS_HAPTICS, .type = SettingType::ENUM, .category = StrId::STR_CAT_CONTROLS,
     .field = &CrossPointSettings::plusHaptics,
     .labels = {StrId::STR_OFF, StrId::STR_PLUS_HAPTICS_WEAK, StrId::STR_MEDIUM, StrId::STR_PLUS_HAPTICS_STRONG},
     .key = "plusHaptics"},
#endif
#if CROSSINK_TTS
    // Persisted here, but edited from the reader drawer's Read Aloud Settings.
    {.name = StrId::STR_TTS_VOICE, .type = SettingType::ENUM, .field = &CrossPointSettings::readAloudVoice,
     .labels = {StrId::STR_TTS_VOICE_AUTO, StrId::STR_TTS_VOICE_ENGLISH, StrId::STR_TTS_VOICE_VIETNAMESE,
                StrId::STR_TTS_VOICE_VIETNAMESE_ENGLISH},
     .key = "readAloudVoice"},
    {.name = StrId::STR_TTS_SIZE, .type = SettingType::ENUM, .field = &CrossPointSettings::readAloudVoiceSize,
     .labels = {StrId::STR_TTS_SIZE_S, StrId::STR_TTS_SIZE_M}, .key = "readAloudVoiceSize"},
    value(StrId::STR_TTS_SPEED, &CrossPointSettings::readAloudSpeed, {0, 5, 1}, "readAloudSpeed"),
    {.name = StrId::STR_TTS_HIGHLIGHT, .type = SettingType::ENUM, .field = &CrossPointSettings::readAloudHighlight,
     .labels = {StrId::STR_TTS_HIGHLIGHT_UNDERLINE, StrId::STR_TTS_HIGHLIGHT_SHADE_LIGHT,
                StrId::STR_TTS_HIGHLIGHT_SHADE_DARK, StrId::STR_STATE_OFF},
     .key = "readAloudHighlight"},
#endif
    toggle(StrId::STR_WIFI_RADIO, &CrossPointSettings::wifiRadioEnabled, "wifiRadioEnabled", StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_CUSTOM_BOOTSCREEN, &CrossPointSettings::customBootscreenEnabled, "customBootscreenEnabled",
           StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_SHOW_HIDDEN_FILES, &CrossPointSettings::showHiddenFiles, "showHiddenFiles",
           StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_HIDE_FILE_EXTENSION, &CrossPointSettings::hideFileExtension, "hideFileExtension",
           StrId::STR_CAT_SYSTEM),
    {.name = StrId::STR_FILE_BROWSER_DISPLAY, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::fileBrowserDisplay,
     .labels = {StrId::STR_FILE_BROWSER_DISPLAY_1_LINE, StrId::STR_FILE_BROWSER_DISPLAY_2_LINES},
     .key = "fileBrowserDisplay"},
    toggle(StrId::STR_REMOVE_READ_FROM_RECENTS, &CrossPointSettings::removeReadBooksFromRecents,
           "removeReadBooksFromRecents", StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_MOVE_FINISHED_TO_READ, &CrossPointSettings::moveFinishedToReadFolder, "moveFinishedToReadFolder",
           StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_AUTO_BACKUP_STATS, &CrossPointSettings::autoBackupStats, "autoBackupStats",
           StrId::STR_CAT_SYSTEM),
    // Persisted and available to the web settings API, but category-less because
    // the on-device editor lives under System > OPDS Servers.
    text<&CrossPointSettings::opdsDownloadFolder>(StrId::STR_OPDS_DEFAULT_FOLDER, "opdsDownloadFolder"),
    // Persisted here, but edited from the nearby receive screen's folder picker.
    text<&CrossPointSettings::nearbyReceiveFolder>(StrId::STR_NEARBY_RECEIVE_FOLDER, "nearbyReceiveFolder"),
    value(StrId::STR_IDLE_TIME_THRESHOLD, &CrossPointSettings::readingIdleTimeThresholdUnits,
          {CrossPointSettings::MIN_READING_IDLE_TIME_THRESHOLD_UNITS,
           CrossPointSettings::MAX_READING_IDLE_TIME_THRESHOLD_UNITS, 1},
          "readingIdleTimeThresholdUnits", StrId::STR_CAT_SYSTEM),
    toggle(StrId::STR_TRACK_READING_STATS, &CrossPointSettings::trackReadingStats, "trackReadingStats",
           StrId::STR_CAT_SYSTEM),
    // Feature switches: off hides the feature from Home (FeatureToggles.h).
#if defined(CROSSINK_ENABLE_POKEMON)
    toggle(StrId::STR_POKEMON, &CrossPointSettings::pokemonGameEnabled, "pokemonGameEnabled", StrId::STR_CAT_SYSTEM),
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
    toggle(StrId::STR_VANQUYEN, &CrossPointSettings::vanQuyenEnabled, "vanQuyenEnabled", StrId::STR_CAT_SYSTEM),
    {.name = StrId::STR_VANQUYEN_ORIENTATION, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::vanQuyenOrientation,
     .labels = {StrId::STR_TTF_AUTO, StrId::STR_PORTRAIT, StrId::STR_VQ_LANDSCAPE}, .key = "vanQuyenOrientation"},
    {.name = StrId::STR_VANQUYEN_LOOK, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::vanQuyenLook,
     .labels = {StrId::STR_VQ_LOOK_MALE, StrId::STR_VQ_LOOK_FEMALE}, .key = "vanQuyenLook"},
#endif
#if defined(CROSSINK_ENABLE_LUA_APPS)
    toggle(StrId::STR_APPS_TITLE, &CrossPointSettings::applicationsEnabled, "applicationsEnabled",
           StrId::STR_CAT_SYSTEM),
#endif
    toggle(StrId::STR_SLIDESHOW, &CrossPointSettings::slideshowEnabled, "slideshowEnabled", StrId::STR_CAT_SYSTEM),
#if CROSSINK_DESK
    // Desk mode (Settings > System > Desk).
    toggle(StrId::STR_DESK_ON_SLEEP, &CrossPointSettings::deskOnSleep, "deskOnSleep", StrId::STR_CAT_DESK),
    {.name = StrId::STR_DESK_TEMP_UNIT, .type = SettingType::ENUM, .category = StrId::STR_CAT_DESK,
     .field = &CrossPointSettings::deskTempUnit,
     .labels = {StrId::STR_DESK_UNIT_C, StrId::STR_DESK_UNIT_F}, .key = "deskTempUnit"},
    text<&CrossPointSettings::deskCity>(StrId::STR_DESK_CITY, "deskCity", StrId::STR_CAT_DESK),
    toggle(StrId::STR_DESK_AIR_QUALITY, &CrossPointSettings::deskAirQuality, "deskAirQuality", StrId::STR_CAT_DESK),
    text<&CrossPointSettings::deskPcAddress>(StrId::STR_DESK_PC_ADDRESS, "deskPcAddress", StrId::STR_CAT_DESK),
    {.name = StrId::STR_DESK_PHOTO_SOURCE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DESK,
     .field = &CrossPointSettings::deskPhotoSource,
     .labels = {StrId::STR_DESK_SOURCE_SD, StrId::STR_DESK_SOURCE_PC}, .key = "deskPhotoSource"},
    toggle(StrId::STR_DESK_NIGHT, &CrossPointSettings::deskNightMode, "deskNightMode", StrId::STR_CAT_DESK),
    value(StrId::STR_DESK_NIGHT_FROM, &CrossPointSettings::deskNightStart, {0, 23, 1}, "deskNightStart",
          StrId::STR_CAT_DESK),
    value(StrId::STR_DESK_NIGHT_TO, &CrossPointSettings::deskNightEnd, {0, 23, 1}, "deskNightEnd", StrId::STR_CAT_DESK),
    {.name = StrId::STR_DESK_BATTERY_WEATHER, .type = SettingType::ENUM, .category = StrId::STR_CAT_DESK,
     .field = &CrossPointSettings::deskBatteryWeather,
     .labels = {StrId::STR_DESK_EVERY_30, StrId::STR_DESK_EVERY_60, StrId::STR_DESK_EVERY_120},
     .key = "deskBatteryWeather"},
    toggle(StrId::STR_DESK_LIGHT_AWAKE, &CrossPointSettings::deskLightAwake, "deskLightAwake", StrId::STR_CAT_DESK),
    toggle(StrId::STR_DESK_SHOW_CALENDAR, &CrossPointSettings::deskShowCalendar, "deskShowCalendar",
           StrId::STR_CAT_DESK),
    toggle(StrId::STR_DESK_SHOW_PC, &CrossPointSettings::deskShowPc, "deskShowPc", StrId::STR_CAT_DESK),
    toggle(StrId::STR_DESK_SHOW_PHOTO, &CrossPointSettings::deskShowPhoto, "deskShowPhoto", StrId::STR_CAT_DESK),
    toggle(StrId::STR_DESK_SHOW_POMODORO, &CrossPointSettings::deskShowPomodoro, "deskShowPomodoro",
           StrId::STR_CAT_DESK),
    toggle(StrId::STR_DESK_READING_STRIP, &CrossPointSettings::deskReadingStrip, "deskReadingStrip",
           StrId::STR_CAT_DESK),
    {.name = StrId::STR_DESK_CLOCK_FACE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DESK,
     .field = &CrossPointSettings::deskClockFace,
     .labels = {StrId::STR_DESK_FACE_DIGITS, StrId::STR_DESK_FACE_DIAL, StrId::STR_DESK_FACE_CARDS,
                StrId::STR_DESK_FACE_SEGMENTS, StrId::STR_DESK_FACE_CALENDAR},
     .key = "deskClockFace"},
    toggle(StrId::STR_DESK_SHOW_AGENDA, &CrossPointSettings::deskShowAgenda, "deskShowAgenda", StrId::STR_CAT_DESK),
    text<&CrossPointSettings::deskCalendarUrl>(StrId::STR_DESK_CALENDAR_ADDRESS, "deskCalendarUrl", StrId::STR_CAT_DESK,
                                               true),
#endif

    // Frontlight quick-panel state: persisted + web-exposed, category-less so
    // it stays off the Settings screen (edited from the swipe-down panel).
    value(StrId::STR_BRIGHTNESS, &CrossPointSettings::frontlightBrightness, {0, 100, 5}, "frontlightBrightness"),
    value(StrId::STR_WARMTH, &CrossPointSettings::frontlightWarmth, {0, 100, 5}, "frontlightWarmth"),
    toggle(StrId::STR_FRONTLIGHT, &CrossPointSettings::frontlightOn, "frontlightOn"),

    // --- KOReader Sync (web-only, uses KOReaderCredentialStore) ---
    {.name = StrId::STR_SERVER_TYPE, .type = SettingType::ENUM, .category = StrId::STR_SYNC_SERVER,
     .labels = {StrId::STR_CROSSPOINT, StrId::STR_KOSYNC_SERVER, StrId::STR_OTHER}, .key = "koServerType",
     .finish =
         [](SettingInfo& s) {
           s.valueGetter = [] { return static_cast<uint8_t>(KOREADER_STORE.getServerType()); };
           s.valueSetter = [](uint8_t value) {
             KOREADER_STORE.setServerType(static_cast<KOReaderServerType>(value));
             KOREADER_STORE.saveToFile();
           };
         }},
    {.name = StrId::STR_CUSTOM_HEADER_1, .type = SettingType::STRING, .category = StrId::STR_SYNC_SERVER,
     .key = "koCustomHeader1",
     .finish =
         [](SettingInfo& s) {
           s.stringGetter = [] { return formatHttpHeaderLine(KOREADER_STORE.getCustomHeaders()[0], true); };
           s.stringSetter = [](const std::string& value) {
             if (value == formatHttpHeaderLine(KOREADER_STORE.getCustomHeaders()[0], true)) return;
             HttpHeader header;
             if (parseHttpHeaderLine(value, header) && KOREADER_STORE.setCustomHeader(0, header.name, header.value))
               KOREADER_STORE.saveToFile();
           };
         }},
    {.name = StrId::STR_CUSTOM_HEADER_2, .type = SettingType::STRING, .category = StrId::STR_SYNC_SERVER,
     .key = "koCustomHeader2",
     .finish =
         [](SettingInfo& s) {
           s.stringGetter = [] { return formatHttpHeaderLine(KOREADER_STORE.getCustomHeaders()[1], true); };
           s.stringSetter = [](const std::string& value) {
             if (value == formatHttpHeaderLine(KOREADER_STORE.getCustomHeaders()[1], true)) return;
             HttpHeader header;
             if (parseHttpHeaderLine(value, header) && KOREADER_STORE.setCustomHeader(1, header.name, header.value))
               KOREADER_STORE.saveToFile();
           };
         }},
    {.name = StrId::STR_KOREADER_USERNAME, .type = SettingType::STRING, .category = StrId::STR_SYNC_SERVER,
     .key = "koUsername",
     .finish =
         [](SettingInfo& s) {
           s.stringGetter = [] { return KOREADER_STORE.getUsername(); };
           s.stringSetter = [](const std::string& v) {
             KOREADER_STORE.setCredentials(v, KOREADER_STORE.getPassword());
             KOREADER_STORE.saveToFile();
           };
         }},
    {.name = StrId::STR_KOREADER_PASSWORD, .type = SettingType::STRING, .category = StrId::STR_SYNC_SERVER,
     .key = "koPassword",
     .finish =
         [](SettingInfo& s) {
           s.stringGetter = [] { return KOREADER_STORE.getPassword(); };
           s.stringSetter = [](const std::string& v) {
             KOREADER_STORE.setCredentials(KOREADER_STORE.getUsername(), v);
             KOREADER_STORE.saveToFile();
           };
         }},
    {.name = StrId::STR_SYNC_SERVER_URL, .type = SettingType::STRING, .category = StrId::STR_SYNC_SERVER,
     .key = "koServerUrl",
     .finish =
         [](SettingInfo& s) {
           s.stringGetter = [] { return KOREADER_STORE.getServerUrl(); };
           s.stringSetter = [](const std::string& v) {
             KOREADER_STORE.setServerUrl(v);
             KOREADER_STORE.saveToFile();
           };
         }},
    {.name = StrId::STR_DOCUMENT_MATCHING, .type = SettingType::ENUM, .category = StrId::STR_SYNC_SERVER,
     .labels = {StrId::STR_FILENAME, StrId::STR_BINARY}, .key = "koMatchMethod",
     .finish =
         [](SettingInfo& s) {
           s.valueGetter = [] { return static_cast<uint8_t>(KOREADER_STORE.getMatchMethod()); };
           s.valueSetter = [](uint8_t v) { DocumentMatching::set(static_cast<DocumentMatchMethod>(v)); };
         }},
    {.name = StrId::STR_SEND_METADATA, .type = SettingType::ENUM, .category = StrId::STR_SYNC_SERVER,
     .labels = {StrId::STR_OFF, StrId::STR_ON},
     .key = "koSendMetadata",
     .finish =
         [](SettingInfo& s) {
           s.valueGetter = [] { return static_cast<uint8_t>(KOREADER_STORE.getSendMetadata()); };
           s.valueSetter = [](uint8_t v) {
             KOREADER_STORE.setSendMetadata(v != 0);
             KOREADER_STORE.saveToFile();
           };
         }},

    {.name = StrId::STR_SYNC_BEHAVIOR, .type = SettingType::ENUM, .category = StrId::STR_SYNC_SERVER,
     .labels = {StrId::STR_ASK_EVERY_TIME, StrId::STR_SMART_SYNC}, .key = "koSyncBehavior",
     .finish =
         [](SettingInfo& s) {
           s.valueGetter = [] { return static_cast<uint8_t>(KOREADER_STORE.getSyncBehavior()); };
           s.valueSetter = [](uint8_t v) {
             KOREADER_STORE.setSyncBehavior(static_cast<KOReaderSyncBehavior>(v));
             KOREADER_STORE.saveToFile();
           };
         }},

    // Legacy fields stay in JSON for one-time status bar migration; the web
    // editor uses /api/status-bars instead of exposing these controls.
    toggle(StrId::STR_CHAPTER_PAGE_COUNT, &CrossPointSettings::statusBarChapterPageCount, "statusBarChapterPageCount",
           StrId::STR_STATUS_BARS),
    toggle(StrId::STR_STABLE_PAGE_NUMBERS, &CrossPointSettings::stablePageNumbers, "stablePageNumbers",
           StrId::STR_STATUS_BARS),
    toggle(StrId::STR_BOOK_PROGRESS_PERCENTAGE, &CrossPointSettings::statusBarBookProgressPercentage,
           "statusBarBookProgressPercentage", StrId::STR_STATUS_BARS),
    {.name = StrId::STR_PERCENTAGE_FORMAT, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::statusBarBookPercentageFormat,
     .labels = {StrId::STR_PERCENTAGE_FORMAT_WHOLE, StrId::STR_PERCENTAGE_FORMAT_ONE_DECIMAL,
                StrId::STR_PERCENTAGE_FORMAT_TWO_DECIMALS},
     .key = "statusBarBookPercentageFormat"},
    {.name = StrId::STR_PROGRESS_BAR, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::statusBarProgressBar,
     .labels = {StrId::STR_HIDE, StrId::STR_BOOK, StrId::STR_CHAPTER},
     .raw = {CrossPointSettings::HIDE_PROGRESS, CrossPointSettings::BOOK_PROGRESS,
             CrossPointSettings::CHAPTER_PROGRESS},
     .key = "statusBarProgressBar"},
    {.name = StrId::STR_PROGRESS_BAR_THICKNESS, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::statusBarProgressBarThickness,
     .labels = {StrId::STR_PROGRESS_BAR_THIN, StrId::STR_PROGRESS_BAR_MEDIUM, StrId::STR_PROGRESS_BAR_THICK},
     .key = "statusBarProgressBarThickness"},
    {.name = StrId::STR_TITLE, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::statusBarTitle,
     .labels = {StrId::STR_HIDE, StrId::STR_BOOK, StrId::STR_CHAPTER},
     .raw = {CrossPointSettings::HIDE_TITLE, CrossPointSettings::BOOK_TITLE, CrossPointSettings::CHAPTER_TITLE},
     .key = "statusBarTitle"},
    {.name = StrId::STR_TIME_LEFT, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::statusBarTimeLeft,
     .labels = {StrId::STR_HIDE, StrId::STR_CHAPTER, StrId::STR_BOOK}, .key = "statusBarTimeLeft"},
    toggle(StrId::STR_BATTERY, &CrossPointSettings::statusBarBattery, "statusBarBattery", StrId::STR_STATUS_BARS),
    {.name = StrId::STR_XTC_STATUS_BAR, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::xtcStatusBarMode,
     .labels = {StrId::STR_HIDE, StrId::STR_BOTTOM, StrId::STR_TOP, StrId::STR_STATUS_BAR_BOTH},
     .key = "xtcStatusBarMode"},
    {.name = StrId::STR_STATUS_BAR_TEXT_SIZE, .type = SettingType::ENUM, .category = StrId::STR_STATUS_BARS,
     .field = &CrossPointSettings::statusBarTextSize,
     .labels = {StrId::STR_SMALL, StrId::STR_MEDIUM, StrId::STR_LARGE}, .key = "statusBarTextSize"},
    {.name = StrId::STR_STATUS_BAR_TEXT_SIZE, .type = SettingType::ENUM, .category = StrId::STR_CAT_DISPLAY,
     .field = &CrossPointSettings::displayStatusBarTextSize,
     .labels = {StrId::STR_SMALL, StrId::STR_MEDIUM, StrId::STR_LARGE}, .key = "displayStatusBarTextSize"},
    // Clock detail entries live under System > Device in the device UI.
    // Range 0..104 = quarter-hour steps from UTC-12:00 to UTC+14:00, biased by 48.
    value(StrId::STR_CLOCK_UTC_OFFSET, &CrossPointSettings::clockUtcOffsetQ, {0, 104, 1}, "clockUtcOffsetQ",
          StrId::STR_CAT_SYSTEM),
    {.name = StrId::STR_CLOCK_FORMAT, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::clockFormat,
     .labels = {StrId::STR_CLOCK_FORMAT_24H, StrId::STR_CLOCK_FORMAT_12H}, .key = "clockFormat"},
    {.name = StrId::STR_DATE_FORMAT, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::dateFormat,
     .labels = {StrId::STR_DATE_FORMAT_MONTH_DAY_YEAR_LONG, StrId::STR_DATE_FORMAT_DAY_MONTH_YEAR_LONG,
                StrId::STR_DATE_FORMAT_MONTH_DAY_YEAR_NUMERIC, StrId::STR_DATE_FORMAT_DAY_MONTH_YEAR_NUMERIC,
                StrId::STR_DATE_FORMAT_YEAR_MONTH_DAY_NUMERIC, StrId::STR_DATE_FORMAT_MONTH_DAY_NUMERIC,
                StrId::STR_DATE_FORMAT_DAY_MONTH_NUMERIC, StrId::STR_DATE_FORMAT_MONTH_DAY_LONG,
                StrId::STR_DATE_FORMAT_DAY_MONTH_LONG},
     .key = "dateFormat"},
    {.name = StrId::STR_DATE_SEPARATOR, .type = SettingType::ENUM, .category = StrId::STR_CAT_SYSTEM,
     .field = &CrossPointSettings::dateSeparator,
     .labels = {StrId::STR_DATE_SEPARATOR_PERIOD, StrId::STR_DATE_SEPARATOR_HYPHEN, StrId::STR_DATE_SEPARATOR_SLASH},
     .key = "dateSeparator"},
    // Persistence flag for NTP debounce. Resetting from the web UI forces a re-sync
    // on next WiFi connect, which is useful when crossing time zones.
    toggle(StrId::STR_CLOCK_SYNCED, &CrossPointSettings::clockHasBeenSynced, "clockHasBeenSynced",
           StrId::STR_CAT_SYSTEM),
};

template <size_t N>
constexpr bool validDefinitions(const SettingDef (&defs)[N]) {
  for (const auto& def : defs) {
    const bool field = def.field != nullptr || def.field16 != nullptr;
    if (def.type == SettingType::SUBMENU) continue;
    if (!def.key || (!field && !def.finish) || (def.field && def.field16)) return false;
    if (def.type == SettingType::VALUE && (def.range.max <= def.range.min || def.range.step == 0)) return false;
    if (def.type == SettingType::ENUM && def.labels.size() == 0 && !def.finish) return false;
    if (def.raw.size() != 0 && def.labels.size() != def.raw.size()) return false;
  }
  return true;
}
static_assert(validDefinitions(BASE_SETTINGS));

SettingInfo expand(const SettingDef& def) {
  SettingInfo setting;
  setting.nameId = def.name;
  setting.type = def.type;
  setting.action = def.action;
  setting.obfuscated = def.obfuscated;
  setting.category = def.category;
  setting.valuePtr = def.field;
  setting.value16Ptr = def.field16;
  if (def.labels.size() != 0) setting.enumValues.assign(def.labels);
  if (def.raw.size() != 0) setting.enumRawValues.assign(def.raw);
  setting.valueRange = def.range;
  setting.key = def.key;
  if (def.finish) def.finish(setting);
  return setting;
}

bool inCategory(const SettingDef& def, const StrId category) {
  return category == StrId::STR_NONE_OPT || def.category == category || def.category == StrId::STR_NONE_OPT;
}

size_t countInCategory(const StrId category) {
  return std::count_if(std::begin(BASE_SETTINGS), std::end(BASE_SETTINGS),
                       [category](const SettingDef& def) { return inCategory(def, category); });
}

bool isTwoFingerRow(const StrId name) {
  return name == StrId::STR_PINCH_FONT_RESIZE || name == StrId::STR_TWO_FINGER_ROTATION ||
         name == StrId::STR_TWO_FINGER_SWIPE_UP || name == StrId::STR_TWO_FINGER_SWIPE_DOWN ||
         name == StrId::STR_TWO_FINGER_SWIPE_LEFT || name == StrId::STR_TWO_FINGER_SWIPE_RIGHT;
}

bool isEdgeSwipeRow(const StrId name) {
  return name == StrId::STR_LEFT_EDGE_UP || name == StrId::STR_LEFT_EDGE_DOWN || name == StrId::STR_RIGHT_EDGE_UP ||
         name == StrId::STR_RIGHT_EDGE_DOWN;
}

bool isTouchRow(const StrId name) {
  return name == StrId::STR_WORD_HOLD_ACTION || name == StrId::STR_WORD_HOLD_LOOKUP ||
         name == StrId::STR_WORD_HOLD_HIGHLIGHT || name == StrId::STR_WORD_HOLD_ASK_AI ||
         name == StrId::STR_DISABLE_TOUCHSCREEN || name == StrId::STR_NEXT_PAGE || name == StrId::STR_PREV_PAGE || name == StrId::STR_TAP_ZONES ||
         name == StrId::STR_TAP_HIDE_STATUS_BAR ||         isTwoFingerRow(name) || isEdgeSwipeRow(name);
}

// What this reader shows of the base rows: which ones, and with which options. Availability controls the UI, never
// whether preferences survive a save. The state is read once, before the first row: a caller may change settings
// while it visits (the web page's save).
struct DeviceRows {
  explicit DeviceRows(const SdCardFontRegistry* fonts)
      : registry(fonts && fonts->getFamilyCount() > 0 ? fonts : nullptr) {
    if (registry && SETTINGS.sdFontFamilyName[0] != '\0') family = registry->findFamily(SETTINGS.sdFontFamilyName);
    if (family && family->files.empty()) family = nullptr;
  }

  // False: not a row of this reader.
  bool keep(SettingInfo& setting) const {
    const StrId name = setting.nameId;
    const bool power = settingKeyIs(setting, "shortPwrBtn") || settingKeyIs(setting, "longPwrBtn");
    const bool chord = settingKeyIs(setting, "powerChordAction") || settingKeyIs(setting, "sideButtonChordAction");
    const bool longPress = name == StrId::STR_LONG_PRESS_MENU_ACTION || name == StrId::STR_LONG_PRESS_BACK_ACTION;
    const bool homeKeyAction = settingKeyIs(setting, "homeButtonTapAction") ||
                               settingKeyIs(setting, "homeButtonDoubleTapAction") ||
                               settingKeyIs(setting, "homeButtonLongPressAction");

    if (!tilt && isTiltPageTurnSetting(setting)) return false;
    if (!frontButtons && name == StrId::STR_MENU_NAVIGATION) return false;
    if (!touch && isTouchRow(name)) return false;
    if (!multiTouch && isTwoFingerRow(name)) return false;
    if (touch && (name == StrId::STR_FRONT_BTN_FOLLOW_ORIENTATION || name == StrId::STR_SUNLIGHT_FADING_FIX)) {
      return false;
    }
    if (!homeKey && (name == StrId::STR_IN_READER || name == StrId::STR_DOUBLE_TAP_TIME || homeKeyAction)) return false;

    const auto dropPowerAction = [&](const CrossPointSettings::SHORT_PWRBTN action) {
      if (power) removeEnumRawValue(setting, shortcutRawValue(ShortcutOptionCatalog::PowerButton, action));
      if (chord) removeEnumRawValue(setting, shortcutRawValue(ShortcutOptionCatalog::ButtonChord, action));
    };
    if (!tilt) {
      if (power) removeEnumRawValue(setting, CrossPointSettings::TOGGLE_TILT_PAGE_TURN);
      if (longPress) removeEnumRawValue(setting, CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN);
    }
    if (!stats) {
      dropPowerAction(CrossPointSettings::READING_STATS);
      if (setting.valuePtr == &CrossPointSettings::sleepScreen) {
        removeEnumRawValue(setting, CrossPointSettings::READING_STATS_SLEEP);
        removeEnumRawValue(setting, CrossPointSettings::MINIMAL_STATS_SLEEP);
      }
      if (homeKeyAction || isSideButtonActionSetting(setting) || isFrontButtonActionSetting(setting)) {
        removeEnumRawValue(setting, CrossPointSettings::READING_STATS);
      }
      if (longPress) removeEnumRawValue(setting, CrossPointSettings::LONG_MENU_READING_STATS);
    }
    if (!homeKey) dropPowerAction(CrossPointSettings::TOGGLE_HOME_BUTTON_IN_READER);
    if (!frontlight) dropPowerAction(CrossPointSettings::TOGGLE_FRONTLIGHT);
    if (!touch) dropPowerAction(CrossPointSettings::TOGGLE_TOUCHSCREEN);

    const bool swipe = isEdgeSwipeRow(name) || (isTwoFingerRow(name) && name != StrId::STR_PINCH_FONT_RESIZE &&
                                                name != StrId::STR_TWO_FINGER_ROTATION);
    if (swipe && !frontlight) {
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_BRIGHTNESS);
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_BRIGHTNESS);
    }
    if (swipe && !warmth) {
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_WARMTH);
      removeEnumRawValue(setting, CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_WARMTH);
    }
    if (!refreshNever && name == StrId::STR_REFRESH_FREQ) {
      removeEnumRawValue(setting, CrossPointSettings::REFRESH_NEVER);
    }
    if (registry && name == StrId::STR_FONT_FAMILY) setting = buildFontFamilySetting(registry);
    if (family && name == StrId::STR_FONT_SIZE) setting = buildSdFontSizeSetting(*family);
    return true;
  }

  const SdCardFontRegistry* registry;
  const SdCardFontFamilyInfo* family = nullptr;
  bool tilt = QuickActions::supportsTiltPageTurn();
  bool stats = SETTINGS.shouldTrackReadingStats();
  bool frontButtons = deviceHasFrontButtons();
  bool touch = gpio.hasTouch();
  bool multiTouch = gpio.supportsMultiTouch();
  bool homeKey = gpio.hasHomeKey();
  bool frontlight = Frontlight.present();
  bool warmth = Frontlight.present() && Frontlight.hasColorTemperature();
  bool refreshNever = CrossPointSettings::isRefreshNeverAvailable();
};
}  // namespace

size_t getBaseSettingsCapacity() { return std::size(BASE_SETTINGS); }

void forEachBaseSetting(SettingVisitor visitor, void* context, const StrId category) {
  for (const SettingDef& def : BASE_SETTINGS) {
    if (inCategory(def, category)) visitor(expand(def), context);
  }
}

std::vector<SettingInfo> getBaseSettingsList(const StrId category) {
  std::vector<SettingInfo> settings;
  settings.reserve(countInCategory(category));
  forEachBaseSetting([&settings](SettingInfo&& setting) { settings.push_back(std::move(setting)); }, category);
  return settings;
}

void forEachSetting(SettingVisitor visitor, void* context, const SdCardFontRegistry* registry, const StrId category) {
  const DeviceRows device(registry);
  for (const SettingDef& def : BASE_SETTINGS) {
    if (!inCategory(def, category)) continue;
    SettingInfo setting = expand(def);
    if (device.keep(setting)) visitor(std::move(setting), context);
  }
}

std::vector<SettingInfo> getSettingsList(const SdCardFontRegistry* registry, const DictionaryRegistry* dictRegistry,
                                         const StrId category) {
  const bool withDictionaries =
      dictRegistry && (category == StrId::STR_NONE_OPT || category == StrId::STR_CAT_READER);
  std::vector<SettingInfo> v;
  v.reserve(countInCategory(category) + (withDictionaries ? DICTIONARY_SETTINGS_COUNT : 0));
  forEachSetting(
      [&](SettingInfo&& setting) {
        const StrId name = setting.nameId;
        v.push_back(std::move(setting));
        if (!withDictionaries) return;
        if (name == StrId::STR_FONT_SIZE && dictRegistry->count() > 0) {
          v.push_back(buildDictionaryFontFamilySetting(registry));
          v.push_back(buildDictionaryFontSizeSetting(registry));
        } else if (name == StrId::STR_GUIDE_READING) {
          v.push_back(buildDictionarySetting(*dictRegistry));
        }
      },
      registry, category);
  return v;
}
