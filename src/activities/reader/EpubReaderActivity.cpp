#include "EpubReaderActivity.h"

#include <Arduino.h>
#include <BidiUtils.h>
#include <Bitmap.h>
#include <BookKey.h>
#include <BookTextSearch.h>
#include <FootnoteText.h>
#include <Epub/Page.h>
#include <Epub/PageCountEstimator.h>
#include <Epub/ParagraphIndent.h>
#include <Epub/SpineSizeLookup.h>
#include <Epub/blocks/TextBlock.h>
#include <Epub/hyphenation/Hyphenator.h>
#include <FontCacheManager.h>
#include <FontDecompressor.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <HalDisplay.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#if CROSSINK_SCALABLE_FONTS
#include <HalScalableFont.h>
#endif
#include <I18n.h>
#ifndef SIMULATOR
#include <InputWake.h>
#endif
#include <LibraryText.h>
#include <Logging.h>
#include <Memory.h>
#include <MemoryBudget.h>
#include <Utf8.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

#include "../settings/DictionarySelectActivity.h"
#include "../settings/KOReaderSettingsActivity.h"
#include "../util/ImageViewerGrayscale.h"
#include "BookFontSystem.h"
#include "BookStatsActivity.h"
#include "BookStatsTracking.h"
#include "ClipSelectionActivity.h"
#include "ClippingStore.h"
#include "BluetoothInput.h"
#include "ClippingOffsetUpgrade.h"
#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "FeatureToggles.h"
#include "BookSearchActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "DictionaryNotice.h"
#include "DictionaryWordSelectActivity.h"
#include "EpubGrayscale.h"
#include "EpubImageZoomActivity.h"
#include "EpubReaderBookmarkListActivity.h"
#include "EpubReaderChapterSelectionActivity.h"
#include "EpubReaderClippingListActivity.h"
#include "EpubReaderDrawerActivity.h"
#include "EpubReaderFootnoteSelectActivity.h"
#include "EpubReaderFootnotesActivity.h"
#include "EpubReaderPercentSelectionActivity.h"
#include "EpubReaderUtils.h"
#include "FootnoteSheetActivity.h"
#include "GlobalActions.h"
#include "HyphenationPackStore.h"
#include "KOReaderCredentialStore.h"
#include "KOReaderSyncActivity.h"
#include "LinkAnchor.h"
#include "LookedUpWordsActivity.h"
#include "MappedInputManager.h"
#include "NearbyBookPositionSyncActivity.h"
#include "PageWordGeometry.h"
#include "ProgressMapper.h"
#include "QrDisplayActivity.h"
#include "QuickActions.h"
#include "ReadFolderMove.h"
#include "ReaderFontLoading.h"
#include "ReaderRefreshScope.h"
#include "ReaderRuling.h"
#include "ReaderUtils.h"
#include "ReadingPace.h"
#include "ReadingSessionStats.h"
#include "ReadingSpeedStore.h"
#include "RecentBooksStore.h"
#include "SdCardFont.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "SourcePageSearch.h"
#include "WordRef.h"
#include "activities/home/RecentBookProgress.h"
#include "activities/reader/ControlsOptionsActivity.h"
#include "activities/settings/HyphenationManagerActivity.h"
#include "activities/settings/StatusBarSettingsActivity.h"
#include "activities/util/ConfirmationActivity.h"
#include "activities/util/IntervalSelectionActivity.h"
#include "clippings/ClippingHighlightGeometry.h"
#include "clippings/ClippingMatchTracker.h"
#include "clippings/ClippingTextMatcher.h"
#include "clippings/ClippingsManager.h"
#include "components/UITheme.h"
#if CROSSINK_APP_CAP_TOUCH
#include "components/TouchHeaderBackButton.h"
#endif
#include "fontIds.h"
#include "platform/PlusPageWipe.h"
#if defined(CROSSINK_ENABLE_POKEMON)
#include "pokemon/PokemonService.h"
#endif
#include "ReadingCompanions.h"
#include "sync/AutoSync.h"
#include "sync/AutoSyncDecision.h"
#include "sync/BookSyncFile.h"
#include "sync/BookmarkSync.h"
#include "util/BookCacheUtils.h"
#include "util/BookMoveUtils.h"
#include "util/CoverCache.h"
#include "util/CoverWorker.h"
#include "util/Dictionary.h"
#include "util/ScreenshotUtil.h"
#include "util/VocabularyLog.h"
#if CROSSINK_AI
#if CROSSINK_ASK_AI
#include <ai_proto.h>
#include <ai_reader.h>

#include "activities/ai/AiAnswerActivity.h"
#include "activities/ai/AiSettingsActivity.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "ai/ai_setup.h"
#endif
#include "ai/ai_book_text.h"
#if CROSSINK_AI_VOICE
#include "activities/ai/AiAssistantActivity.h"
#endif
#include "activities/util/OptionSelectionActivity.h"
#endif
#if CROSSINK_TTS
#include <CrossInkHalFrontlight.h>
#include <InkUi.h>

#include <climits>

#include "activities/reader/ReadAloudPageWords.h"
#include "activities/reader/ReadAloudPower.h"
#include "activities/reader/ReadAloudSettingsActivity.h"
#include "audio/ReadAloudService.h"
#include "components/InkTheme.h"
#endif

namespace {
// The caller owns RenderLock. The main-loop idle hook cannot acquire it while
// a foreground reader build is running (CrossPoint #4524). Call only between
// parser/build steps, after their storage locks have been released.
void idleReaderDisplayDuringBuild() {
#if FREEINK_DEVICE_EEGO_A4
  display.controllerIdle();
#endif
}

#if CROSSINK_TTS
// The open book, for ReadAloudPower.h. Set and cleared on the main loop (onEnter, onExit).
std::atomic<EpubReaderActivity*> readAloudBook{nullptr};
#endif

constexpr unsigned long TOUCH_DICTIONARY_LOOKUP_HOLD_MS = 1000;
// pagesPerRefresh now comes from SETTINGS.getRefreshFrequency()
constexpr uint16_t DEFAULT_AUTO_PAGE_TURN_INTERVAL_S = 30;
constexpr uint16_t MIN_AUTO_PAGE_TURN_INTERVAL_S = 5;
constexpr uint16_t MAX_AUTO_PAGE_TURN_INTERVAL_S = 120;
constexpr int MAX_PAGE_LOAD_RETRIES = 3;
constexpr uint8_t LEGACY_READER_SETTINGS_FILE_VERSION = 1;
constexpr uint8_t PRE_WORD_SPACING_READER_SETTINGS_FILE_VERSION = 2;
constexpr uint8_t PRE_INDEXING_METHOD_READER_SETTINGS_FILE_VERSION = 3;
constexpr uint8_t PRE_DICTIONARY_FONT_READER_SETTINGS_FILE_VERSION = 4;
constexpr uint8_t PRE_POINT_SIZE_READER_SETTINGS_FILE_VERSION = 5;
constexpr uint8_t PRE_DICTIONARY_FONT_SIZE_READER_SETTINGS_FILE_VERSION = 6;
constexpr uint8_t PRE_SPLIT_SCREEN_MARGIN_READER_SETTINGS_FILE_VERSION = 7;
constexpr uint8_t PRE_GLOBAL_DARK_MODE_READER_SETTINGS_FILE_VERSION = 8;
constexpr uint8_t PRE_FIELD_OVERRIDES_READER_SETTINGS_FILE_VERSION = 9;
constexpr uint8_t PRE_IMAGE_GRAYSCALE_READER_SETTINGS_FILE_VERSION = 10;
constexpr uint8_t PRE_CHARACTER_SPACING_READER_SETTINGS_FILE_VERSION = 11;
constexpr uint8_t PRE_PUBLISHER_FONTS_READER_SETTINGS_FILE_VERSION = 12;
constexpr uint8_t PRE_TEXT_DARKNESS_READER_SETTINGS_FILE_VERSION = 13;
constexpr uint8_t PRE_TWO_TONE_AA_READER_SETTINGS_FILE_VERSION = 14;
constexpr uint8_t PRE_RULED_LINES_READER_SETTINGS_FILE_VERSION = 15;
constexpr uint8_t PRE_WORD_HOLD_ACTION_READER_SETTINGS_FILE_VERSION = 16;
constexpr uint8_t PRE_AUTO_FIT_READER_SETTINGS_FILE_VERSION = 17;
constexpr uint8_t READER_SETTINGS_FILE_VERSION = 18;
constexpr uint8_t READER_SETTINGS_FLAG_CUSTOM = 1 << 0;
constexpr uint8_t READER_SETTINGS_FLAG_AUTO_PAGE_TURN = 1 << 1;
constexpr uint8_t READER_SETTINGS_FLAG_RENDER_MODE = 1 << 2;
constexpr uint8_t READER_SETTINGS_FLAG_DICTIONARY_FONT = 1 << 3;
constexpr uint8_t READER_SETTINGS_FLAG_SAFE_MODE = 1 << 4;
constexpr char READER_SETTINGS_FILE_NAME[] = "/reader_settings.bin";
constexpr unsigned long RENDER_MODE_TOAST_MS = 1500UL;
constexpr unsigned long MIN_MANUAL_PAGE_TURN_GAP_MS = 200UL;
// Shared dwell time for the transient bookmark/completed/tilt confirmations.
constexpr unsigned long TRANSIENT_FEEDBACK_MS = 1000UL;
constexpr unsigned long IDLE_SD_FONT_PREWARM_DELAY_MS = 400UL;
constexpr uint32_t IDLE_SD_FONT_PREWARM_MIN_FREE = 64U * 1024U;
constexpr uint32_t IDLE_SD_FONT_PREWARM_MIN_MAX_ALLOC = 40U * 1024U;
// Keeping the next page between turns on a reader without PSRAM: only with this much to spare
// (the X3's Bluetooth radio wants 80 KB free and a 48 KB block to start).
constexpr uint32_t IDLE_PAGE_READ_AHEAD_MIN_FREE_NO_PSRAM = 100U * 1024U;
constexpr uint32_t IDLE_PAGE_READ_AHEAD_MIN_MAX_ALLOC_NO_PSRAM = 56U * 1024U;
constexpr uint32_t IDLE_PAGE_READ_AHEAD_MIN_FREE_PSRAM = 512U * 1024U;
constexpr unsigned long MIN_READING_STATS_PAGE_MS = 2000UL;
constexpr uint32_t MIN_READING_PACE_SAMPLE_SECONDS = 2;
constexpr uint16_t FOOTNOTE_PREVIEW_MAX_PAGES = 3;
#if CROSSINK_APP_CAP_TOUCH
constexpr int TOUCH_FOOTNOTE_TARGET_SIZE = 48;
#endif
constexpr uint8_t PUBLISHER_PAGE_NUMBER_LEFT_MARGIN_MIN = 15;
constexpr int PUBLISHER_PAGE_NUMBER_X = 5;
constexpr uint16_t CLIP_ADVANCE_CODEPOINT_CAPACITY = 256;

int publisherPageNumberX(const GfxRenderer& renderer) {
#if (defined(FREEINK_DEVICE_X4PRO) && FREEINK_DEVICE_X4PRO) || \
    (defined(FREEINK_DEVICE_X4CLASSIC) && FREEINK_DEVICE_X4CLASSIC)
  if (renderer.getOrientation() == GfxRenderer::Orientation::LandscapeCounterClockwise) {
    return PUBLISHER_PAGE_NUMBER_X + 5;
  }
#endif

  return PUBLISHER_PAGE_NUMBER_X;
}

struct ClipAdvanceCollector {
  static constexpr uint8_t STYLE_COUNT = 4;
  uint32_t codepoints[STYLE_COUNT][CLIP_ADVANCE_CODEPOINT_CAPACITY]{};
  uint16_t counts[STYLE_COUNT]{};
  uint8_t truncatedStyles = 0;
  std::string rtlTokenScratch;
  std::string rtlVisualScratch;

  void reset() {
    std::fill(std::begin(counts), std::end(counts), 0);
    truncatedStyles = 0;
    rtlTokenScratch.clear();
    rtlVisualScratch.clear();
  }

  bool addCodepoint(const uint8_t style, const uint32_t codepoint) {
    auto& count = counts[style];
    auto* bucket = codepoints[style];
    if (std::find(bucket, bucket + count, codepoint) != bucket + count) return false;
    if (count >= CLIP_ADVANCE_CODEPOINT_CAPACITY) {
      truncatedStyles |= static_cast<uint8_t>(1U << style);
      return true;
    }
    bucket[count++] = codepoint;
    return false;
  }

  bool addLogicalText(const uint8_t style, const char* text) {
    const auto* p = reinterpret_cast<const unsigned char*>(text);
    uint32_t codepoint = 0;
    while ((codepoint = utf8NextCodepoint(&p))) {
      if (addCodepoint(style, codepoint)) return true;
    }
    return false;
  }
};

uint32_t pagesCentipages(const float pages) {
  if (pages <= 0.0f) {
    return 0;
  }
  if (pages >= static_cast<float>(UINT32_MAX) / 100.0f) {
    return UINT32_MAX;
  }
  return static_cast<uint32_t>(pages * 100.0f + 0.5f);
}

std::string confirmationHeading(const StrId actionLabelId) {
  return std::string(tr(STR_CONFIRM)) + ": " + std::string(I18N.get(actionLabelId));
}

EpubRenderMode normalizeRenderMode(const uint8_t rawMode) {
  return isValidEpubRenderMode(rawMode) ? static_cast<EpubRenderMode>(rawMode) : EpubRenderMode::CrossInkDefault;
}

uint8_t normalizeRenderModeRaw(const uint8_t rawMode) { return static_cast<uint8_t>(normalizeRenderMode(rawMode)); }

void getSyncPageAnchors(const Section& section, const int page, std::optional<uint16_t>& paragraphIndex,
                        std::optional<uint16_t>& listItemIndex) {
  if (page < 0 || page >= section.pageCount) {
    return;
  }

  const uint16_t sourcePage = static_cast<uint16_t>(page);
  if (const auto pIdx = section.getParagraphIndexForPage(sourcePage)) {
    paragraphIndex = *pIdx;
  }
  if (const auto liIdx = section.getListItemIndexForPage(sourcePage); liIdx.has_value() && *liIdx > 0) {
    listItemIndex = *liIdx;
  }
}

uint64_t hashFootnotePreviewAnchor(const std::string& anchor) {
  uint64_t hash = 1469598103934665603ULL;
  for (const char c : anchor) {
    hash ^= static_cast<uint8_t>(c);
    hash *= 1099511628211ULL;
  }
  return hash;
}

const char* labelForRenderModeToast(const EpubRenderMode renderMode) {
  switch (renderMode) {
    case EpubRenderMode::Balanced:
      return tr(STR_BALANCED_MODE);
    case EpubRenderMode::Light:
      return tr(STR_LIGHT_MODE);
    case EpubRenderMode::CrossInkDefault:
    default:
      return "";
  }
}

std::array<EpubRenderMode, 3> fallbackModesForSelection(const EpubRenderMode selectedMode, uint8_t& count) {
  switch (selectedMode) {
    case EpubRenderMode::Balanced:
      count = 2;
      return {EpubRenderMode::Balanced, EpubRenderMode::Light, EpubRenderMode::Light};
    case EpubRenderMode::Light:
      count = 1;
      return {EpubRenderMode::Light, EpubRenderMode::Light, EpubRenderMode::Light};
    case EpubRenderMode::CrossInkDefault:
    default:
      count = 3;
      return {EpubRenderMode::CrossInkDefault, EpubRenderMode::Balanced, EpubRenderMode::Light};
  }
}

struct SectionBuildProfile {
  EpubRenderMode renderMode;
  bool embeddedStyle;
  bool focusReadingEnabled;
  bool guideReadingEnabled;
  const char* label;
  bool safeMode;
};

const char* sectionBuildLabelForRenderMode(const EpubRenderMode renderMode) {
  switch (renderMode) {
    case EpubRenderMode::Balanced:
      return "balanced";
    case EpubRenderMode::Light:
      return "light";
    case EpubRenderMode::CrossInkDefault:
    default:
      return "primary";
  }
}

SectionBuildProfile buildProfileForRenderMode(const EpubRenderMode renderMode) {
  return SectionBuildProfile{renderMode,
                             SETTINGS.embeddedStyle != 0,
                             SETTINGS.focusReadingEnabled != 0,
                             SETTINGS.guideReadingEnabled != 0,
                             sectionBuildLabelForRenderMode(renderMode),
                             false};
}

bool shouldAttemptSafeModeFallback() {
  return SETTINGS.embeddedStyle != 0 || SETTINGS.focusReadingEnabled != 0 || SETTINGS.guideReadingEnabled != 0;
}

SectionBuildProfile safeModeBuildProfile() {
  return SectionBuildProfile{EpubRenderMode::Light, false, false, false, "safe", true};
}

struct SectionBuildAttempt {
  bool succeeded;
  bool lowMemory;
};

struct SectionFallbackResult {
  bool succeeded = false;
  bool lastAttemptLowMemory = false;
  bool usedSafeMode = false;
};

template <typename BuildFn, typename BeforeRetryFn>
SectionFallbackResult runSectionBuildFallbacks(const EpubRenderMode selectedMode, const bool allowSafeMode,
                                               BuildFn& build, BeforeRetryFn& beforeRetry,
                                               const SectionBuildAttempt* initialAttempt = nullptr) {
  SectionFallbackResult result;
  uint8_t fallbackCount = 0;
  const auto fallbackModes = fallbackModesForSelection(selectedMode, fallbackCount);
  uint8_t firstModeIndex = 0;
  if (initialAttempt) {
    result.succeeded = initialAttempt->succeeded;
    result.lastAttemptLowMemory = initialAttempt->lowMemory;
    firstModeIndex = 1;
  }
  for (uint8_t i = firstModeIndex; i < fallbackCount && !result.succeeded; ++i) {
    const SectionBuildProfile profile = buildProfileForRenderMode(fallbackModes[i]);
    if (i > 0) {
      if (!result.lastAttemptLowMemory) break;
      beforeRetry(profile);
    }
    const SectionBuildAttempt attempt = build(profile);
    result.succeeded = attempt.succeeded;
    result.lastAttemptLowMemory = attempt.lowMemory;
  }

  if (!result.succeeded && result.lastAttemptLowMemory && allowSafeMode) {
    const SectionBuildProfile profile = safeModeBuildProfile();
    beforeRetry(profile);
    const SectionBuildAttempt attempt = build(profile);
    result.succeeded = attempt.succeeded;
    result.lastAttemptLowMemory = attempt.lowMemory;
    result.usedSafeMode = attempt.succeeded;
  }
  return result;
}

ReaderRenderSpec readerRenderSpecForProfile(const int fontId, const uint16_t viewportWidth,
                                            const uint16_t viewportHeight, const SectionBuildProfile& profile) {
  ReaderRenderSpec spec = SETTINGS.readerRenderSpec(viewportWidth, viewportHeight, profile.renderMode);
  spec.fontId = fontId;
  spec.embeddedStyle = profile.embeddedStyle;
  if (!spec.embeddedStyle) spec.publisherFonts = PublisherFonts::Off;
#if CROSSINK_SCALABLE_FONTS
  if (spec.publisherFonts != PublisherFonts::Off) spec.publisherFontSignature = bookFontSystem.signature();
#endif
  spec.focusReadingEnabled = profile.focusReadingEnabled;
  spec.guideReadingEnabled = profile.guideReadingEnabled;
  return spec;
}

void ensureReaderSdFontLoaded(GfxRenderer& renderer, const Epub* epub) {
  const auto* css = epub ? epub->getCssParser() : nullptr;
  const bool useCssSizes =
      SETTINGS.embeddedStyle && normalizeRenderMode(SETTINGS.epubRenderMode) != EpubRenderMode::Light;
  sdFontSystem.setContentSizeScales(css && useCssSizes && SETTINGS.sdFontFamilyName[0]
                                        ? css->contentFontSizeScales()
                                        : std::array<uint16_t, 2>{512, 192});
  sdFontSystem.ensureLoaded(renderer);
  // S3 scalable faces are already kept in PSRAM. Keep their small catalog while
  // reading too, so opening Font Size does not rescan the SD card. Bitmap/C3
  // paths retain the previous heap-headroom behavior.
#if CROSSINK_SCALABLE_FONTS
  if (sdFontSystem.hasResidentScalableFamily(SETTINGS.sdFontFamilyName)) return;
#endif
  sdFontSystem.releaseRegistry();
}

void applySafeModeReaderSettings() {
  SETTINGS.epubRenderMode = static_cast<uint8_t>(EpubRenderMode::Light);
  SETTINGS.embeddedStyle = 0;
  SETTINGS.focusReadingEnabled = 0;
  SETTINGS.guideReadingEnabled = 0;
}

bool hasEmSpacePrefix(const char* text) {
  return text && static_cast<unsigned char>(text[0]) == 0xE2 && static_cast<unsigned char>(text[1]) == 0x80 &&
         static_cast<unsigned char>(text[2]) == 0x83;
}

bool hasEmSpacePrefix(const std::string& text) { return text.size() >= 3 && hasEmSpacePrefix(text.c_str()); }

bool hasVisibleWordText(const char* text) {
  const char* cursor = text + (hasEmSpacePrefix(text) ? 3 : 0);
  while (*cursor) {
    if (*cursor != ' ' && *cursor != '\t' && *cursor != '\r' && *cursor != '\n') return true;
    cursor++;
  }
  return false;
}

bool hasVisibleWordText(const std::string& text) { return hasVisibleWordText(text.c_str()); }

struct ClippingPageMatch {
  uint32_t sourceStart = UINT32_MAX;
  uint32_t sourceEnd = UINT32_MAX;
  uint16_t startWord = 0;
  uint16_t endWord = 0;
  uint16_t tableSelection = UINT16_MAX;
  bool startsAtClipStart = false;
  bool reachesClipEnd = false;
};

bool isUtf8SpaceAt(const char* cursor, size_t& advance) {
  const auto c = static_cast<unsigned char>(cursor[0]);
  if (c == 0xC2 && cursor[1] != '\0' && static_cast<unsigned char>(cursor[1]) == 0xA0) {
    advance = 2;
    return true;
  }
  if (c == 0xE2 && cursor[1] != '\0' && cursor[2] != '\0' && static_cast<unsigned char>(cursor[1]) == 0x80) {
    const auto c2 = static_cast<unsigned char>(cursor[2]);
    if (c2 == 0x83 || c2 == 0xAF) {
      advance = 3;
      return true;
    }
  }
  return false;
}

bool nextClipToken(const char*& cursor, const char*& tokenStart, size_t& tokenLen) {
  while (*cursor != '\0') {
    size_t advance = 0;
    if (std::isspace(static_cast<unsigned char>(*cursor)) || isUtf8SpaceAt(cursor, advance)) {
      cursor += advance > 0 ? advance : 1;
      continue;
    }
    break;
  }
  if (*cursor == '\0') {
    tokenStart = nullptr;
    tokenLen = 0;
    return false;
  }

  tokenStart = cursor;
  while (*cursor != '\0') {
    size_t advance = 0;
    if (std::isspace(static_cast<unsigned char>(*cursor)) || isUtf8SpaceAt(cursor, advance)) {
      break;
    }
    cursor++;
  }
  tokenLen = static_cast<size_t>(cursor - tokenStart);
  return true;
}

uint16_t countClipTokens(const std::string& text) {
  uint16_t count = 0;
  const char* cursor = text.c_str();
  const char* token = nullptr;
  size_t len = 0;
  while (nextClipToken(cursor, token, len) && count < UINT16_MAX) {
    count++;
  }
  return count;
}

bool advanceClipCursorToToken(const std::string& text, const uint16_t targetIndex, const char*& cursor,
                              const char*& tokenStart, size_t& tokenLen) {
  cursor = text.c_str();
  uint16_t index = 0;
  while (nextClipToken(cursor, tokenStart, tokenLen)) {
    if (index == targetIndex) {
      return true;
    }
    index++;
  }
  tokenStart = nullptr;
  tokenLen = 0;
  return false;
}

ClippingTextMatcher::TokenFragmentResult matchPageWordToToken(const TextBlock& block, const uint16_t wordIndex,
                                                              const char* token, const size_t tokenLen,
                                                              const size_t tokenOffset = 0) {
  const char* word = block.wordText(wordIndex);
  const char* visibleWord = word + (hasEmSpacePrefix(word) ? 3 : 0);
  return ClippingTextMatcher::matchTokenFragmentWithLength(visibleWord, block.wordEndsWithInsertedHyphen(wordIndex),
                                                           token, tokenLen, tokenOffset);
}

template <typename Pages, typename Callback>
bool forEachPageTextLine(const Pages& page, Callback&& callback) {
  using CallbackType = std::remove_reference_t<Callback>;
  return page.forEachTextLine(
      [](const PageTextLine& line, void* context) { return (*static_cast<CallbackType*>(context))(line); }, &callback);
}

template <typename Pages, typename Callback>
bool forEachVisiblePageWord(const Pages& page, Callback&& callback) {
  uint16_t wordIndex = 0;
  return forEachPageTextLine(page, [&](const PageTextLine& line) {
    const auto& block = *line.block;
    const uint16_t count = block.wordCount();
    for (uint16_t i = 0; i < count; ++i) {
      const char* word = block.wordText(i);
      const char* visibleWord = word + (hasEmSpacePrefix(word) ? 3 : 0);
      bool hasVisibleText = false;
      for (const char* p = visibleWord; *p != '\0'; ++p) {
        if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') {
          hasVisibleText = true;
          break;
        }
      }
      if (!hasVisibleText) continue;

      if (!callback(wordIndex, line, block, i)) {
        return false;
      }
      wordIndex++;
    }
    return true;
  });
}

template <typename Pages>
bool matchClipRunFromPageWord(const Pages& page, const std::string& clippingText, const uint16_t startPageWord,
                              const uint16_t startClipToken, const uint16_t minPartialMatch,
                              const uint8_t expectedTableColumn, ClippingPageMatch& match,
                              const bool allowShortBoundary = false) {
  const char* cursor = nullptr;
  const char* token = nullptr;
  size_t tokenLen = 0;
  if (!advanceClipCursorToToken(clippingText, startClipToken, cursor, token, tokenLen)) {
    return false;
  }

  uint16_t matchedTokens = 0;
  uint16_t lastWord = startPageWord;
  size_t tokenOffset = 0;
  bool reachedClipEnd = false;
  bool stoppedByMismatch = false;
  uint16_t tableSelection = UINT16_MAX;
  const bool tableColumnOnly = expectedTableColumn != UINT8_MAX;

  forEachVisiblePageWord(
      page, [&](const uint16_t wordIndex, const PageTextLine& line, const TextBlock& block, const size_t i) {
        if (wordIndex < startPageWord) {
          return true;
        }
        if (tableColumnOnly && wordIndex == startPageWord) {
          tableSelection = line.tableSelection;
          if (!ClippingHighlightGeometry::matchesTableColumn(
                  expectedTableColumn, static_cast<uint8_t>(tableSelection % TableFragmentRow::MAX_SERIALIZED_CELLS),
                  TableFragmentRow::MAX_SERIALIZED_CELLS)) {
            return false;
          }
        }
        if (tableColumnOnly && !ClippingHighlightGeometry::matchesTableSelection(tableSelection, line.tableSelection)) {
          return true;
        }

        const auto fragmentResult = matchPageWordToToken(block, static_cast<uint16_t>(i), token, tokenLen, tokenOffset);
        if (fragmentResult.match == ClippingTextMatcher::TokenFragmentMatch::MISMATCH) {
          stoppedByMismatch = true;
          return false;
        }

        lastWord = wordIndex;
        if (fragmentResult.match == ClippingTextMatcher::TokenFragmentMatch::CONTINUES_TOKEN) {
          tokenOffset += fragmentResult.tokenBytes;
          return true;
        }

        matchedTokens++;
        tokenOffset = 0;
        if (!nextClipToken(cursor, token, tokenLen)) {
          reachedClipEnd = true;
          return false;
        }
        return true;
      });

  if (matchedTokens == 0) {
    return false;
  }

  if (stoppedByMismatch) {
    return false;
  }

  if (!ClippingTextMatcher::isReliableRun(startClipToken, reachedClipEnd, matchedTokens, minPartialMatch) &&
      !(allowShortBoundary && (startClipToken == 0 || startPageWord == 0))) {
    return false;
  }

  match.startWord = startPageWord;
  match.endWord = lastWord;
  match.tableSelection = tableSelection;
  match.startsAtClipStart = startClipToken == 0;
  match.reachesClipEnd = reachedClipEnd;
  return true;
}

template <typename Pages>
bool findClippingTextInPages(const Pages& page, const std::string& clippingText, ClippingPageMatch& match,
                             bool* uniqueMatch = nullptr, const uint8_t expectedTableColumn = UINT8_MAX,
                             const bool allowShortBoundary = false, const uint16_t requiredBoundary = UINT16_MAX) {
  if (clippingText.empty()) return false;

  const uint16_t tokenCount = countClipTokens(clippingText);
  if (tokenCount == 0) return false;
  const uint16_t minPartialMatch = std::min<uint16_t>(tokenCount, 3);
  const bool tableColumnOnly = expectedTableColumn != UINT8_MAX;

  ClippingMatchTracker matches;

  forEachVisiblePageWord(
      page, [&](const uint16_t wordIndex, const PageTextLine& line, const TextBlock& block, const size_t i) {
        if (tableColumnOnly && (!ClippingHighlightGeometry::isTableColumnCandidate(line.tableSelection) ||
                                line.tableSelection % TableFragmentRow::MAX_SERIALIZED_CELLS != expectedTableColumn)) {
          return true;
        }
        const char* cursor = clippingText.c_str();
        const char* token = nullptr;
        size_t tokenLen = 0;
        uint16_t tokenIndex = 0;
        while (nextClipToken(cursor, token, tokenLen)) {
          if (tokenIndex >= tokenCount) {
            break;
          }
          ClippingPageMatch candidate;
          if (matchPageWordToToken(block, static_cast<uint16_t>(i), token, tokenLen).match !=
                  ClippingTextMatcher::TokenFragmentMatch::MISMATCH &&
              matchClipRunFromPageWord(page, clippingText, wordIndex, tokenIndex, minPartialMatch, expectedTableColumn,
                                       candidate, allowShortBoundary) &&
              (requiredBoundary == UINT16_MAX ||
               (candidate.startWord < requiredBoundary && candidate.endWord >= requiredBoundary))) {
            if (matches.record(candidate.startWord, candidate.endWord)) {
              match = candidate;
            }
            if (!uniqueMatch || !matches.unique()) {
              return false;
            }
          }
          tokenIndex++;
        }
        return true;
      });

  if (uniqueMatch) {
    *uniqueMatch = matches.unique();
  }
  return matches.found();
}

uint16_t countVisiblePageWords(const Page& page) {
  uint16_t count = 0;
  forEachVisiblePageWord(page, [&](const uint16_t, const PageTextLine&, const TextBlock&, const size_t) {
    if (count == UINT16_MAX) return false;
    count++;
    return true;
  });
  return count;
}

// A view over two already-loaded pages; words are visited without copying text.
struct AdjacentClippingPages {
  const Page& first;
  const Page& second;

  bool forEachTextLine(bool (*callback)(const PageTextLine&, void*), void* context) const {
    return first.forEachTextLine(callback, context) && second.forEachTextLine(callback, context);
  }
};

bool findClippingTextOnPage(Section& section, const Page& page, const std::string& clippingText,
                            ClippingPageMatch& match, bool* uniqueMatch = nullptr,
                            const uint8_t expectedTableColumn = UINT8_MAX) {
  if (findClippingTextInPages(page, clippingText, match, uniqueMatch, expectedTableColumn)) return true;

  // Only read a neighbor if this page has an otherwise plausible short fragment.
  // A coincidental trailing "and" must agree with text across the page break.
  ClippingPageMatch shortMatch;
  if (!findClippingTextInPages(page, clippingText, shortMatch, nullptr, expectedTableColumn, true)) return false;

  const uint16_t currentWordCount = countVisiblePageWords(page);
  if (currentWordCount == 0) return false;
  for (const int direction : {1, -1}) {
    const int neighborIndex = section.currentPage + direction;
    if (neighborIndex < 0 || neighborIndex >= section.pageCount) continue;
    // Keep at most one temporary neighboring page, and release it on each attempt.
    // loadPage scopes its reader or reuses the build handle; currentPage is unchanged.
    auto neighbor = section.loadPage(neighborIndex);
    if (!neighbor) {
      LOG_ERR("CLIP", "Could not verify clipping across page %d", neighborIndex);
      continue;
    }
    const bool nextPage = direction > 0;
    const uint16_t boundary = nextPage ? currentWordCount : countVisiblePageWords(*neighbor);
    if (boundary == 0) continue;
    const AdjacentClippingPages pages{nextPage ? page : *neighbor, nextPage ? *neighbor : page};
    if (!findClippingTextInPages(pages, clippingText, match, uniqueMatch, expectedTableColumn, false, boundary)) {
      continue;
    }
    if (nextPage) {
      match.endWord = currentWordCount - 1;
      match.reachesClipEnd = false;
    } else {
      match.startWord = 0;
      match.endWord -= boundary;
      match.startsAtClipStart = false;
    }
    return true;
  }
  return false;
}

bool findClippingStoredRangeOnPage(const Page& page, const Clipping& clipping, const uint16_t currentPage,
                                   const uint16_t currentPageCount, ClippingPageMatch& match) {
  if (clipping.wordCount == 0 || clipping.pageCount == 0 || currentPageCount == 0 || currentPage >= currentPageCount) {
    return false;
  }
  if (clipping.startPage > clipping.endPage || currentPage < clipping.startPage || currentPage > clipping.endPage) {
    return false;
  }

  const uint16_t pageWordCount = countVisiblePageWords(page);
  if (pageWordCount == 0) return false;

  uint16_t startWord = 0;
  uint16_t endWord = static_cast<uint16_t>(pageWordCount - 1);
  if (currentPage == clipping.startPage) {
    if (clipping.startWordIndex >= pageWordCount) return false;
    startWord = clipping.startWordIndex;
  }
  if (currentPage == clipping.endPage) {
    if (clipping.endWordIndex >= pageWordCount) return false;
    endWord = clipping.endWordIndex;
  }
  if (startWord > endWord) return false;

  match.startWord = startWord;
  match.endWord = endWord;
  match.tableSelection = clipping.tableSelection;
  return true;
}

// Visits a page's drawn words for SourcePageSearch.
constexpr auto eachSourceWord = [](const Page& page, auto&& visit) {
  forEachVisiblePageWord(page, [&](const uint16_t, const PageTextLine&, const TextBlock& block, const size_t i) {
    return visit(block.wordSourceRange(i), block.wordText(i));
  });
};

bool findClippingSourceRangeOnPage(const Section& section, const Page& page, const Clipping& clipping,
                                   ClippingPageMatch& match) {
  if (!clippingHasSourceRange(clipping)) return false;
  const auto range = ClippingOffsetUpgrade::rangeIn(section, clipping);
  const bool found = SourcePageSearch::pageHolds(page, range.start, range.end, eachSourceWord);
  if (found) {
    match.sourceStart = range.start;
    match.sourceEnd = range.end;
  }
  return found;
}

void cacheClippingSourceRangeOnPage(const Page& page, const size_t index, const Clipping& clipping,
                                    const uint16_t currentPage, const ClippingPageMatch& match) {
  if (clippingHasSourceRange(clipping) || clippingSourceRangeBlocked(clipping) ||
      (currentPage != clipping.startPage && currentPage != clipping.endPage))
    return;
  uint32_t start = UINT32_MAX, end = 0;
  bool complete = true;
  std::string_view prefix, suffix;
  forEachVisiblePageWord(
      page, [&](const uint16_t word, const PageTextLine& line, const TextBlock& block, const size_t i) {
        if (word < match.startWord || word > match.endWord ||
            !ClippingHighlightGeometry::matchesTableSelection(match.tableSelection, line.tableSelection))
          return true;
        const auto source = block.wordSourceRange(i);
        if (source.known() && !source.valid()) return true;
        if (!source.valid()) {
          complete = false;
          return false;
        }
        const char* text = block.wordText(i);
        size_t length = block.wordTextLen(i);
        if (hasEmSpacePrefix(text)) {
          text += 3;
          length -= 3;
        }
        if (block.wordEndsWithInsertedHyphen(i) && length && text[length - 1] == '-') --length;
        if (source.start < start) {
          start = source.start;
          prefix = std::string_view(text, length);
        }
        if (source.end > end) {
          end = source.end;
          suffix = std::string_view(text, length);
        }
        return true;
      });
  if (complete && start < end) {
    bool edgesMatch = false;
    if (!CLIPPINGS.clippingTextMatchesEdges(clipping, currentPage == clipping.startPage ? prefix : std::string_view{},
                                            currentPage == clipping.endPage ? suffix : std::string_view{}, edgesMatch))
      return;
    if (!edgesMatch) {
      CLIPPINGS.cacheSourceRange(index, UINT32_MAX, 0);
      return;
    }
    CLIPPINGS.cacheSourceRange(index, currentPage == clipping.startPage ? start : UINT32_MAX,
                               currentPage == clipping.endPage ? end : UINT32_MAX);
  }
}

uint16_t clampSectionPage(const uint32_t page, const uint16_t pageCount) {
  if (pageCount == 0) return 0;
  return static_cast<uint16_t>(std::min<uint32_t>(page, pageCount - 1));
}

uint16_t pageFromStoredProgress(const float progress, const uint16_t pageCount) {
  if (pageCount == 0 || progress <= 0.0f) return 0;
  if (progress >= 1.0f) return static_cast<uint16_t>(pageCount - 1);
  return clampSectionPage(static_cast<uint32_t>(progress * static_cast<float>(pageCount) + 0.001f), pageCount);
}

uint16_t approximateRelayoutPage(const Clipping& clipping, const uint16_t currentPageCount) {
  if (currentPageCount == 0) return 0;
  if (clipping.pageCount <= 1) return 0;

  const uint32_t oldLastPage = static_cast<uint32_t>(clipping.pageCount - 1);
  const uint32_t newLastPage = static_cast<uint32_t>(currentPageCount - 1);
  const uint32_t scaledPage =
      (static_cast<uint32_t>(clipping.startPage) * newLastPage + oldLastPage / 2U) / oldLastPage;
  return clampSectionPage(scaledPage, currentPageCount);
}

uint16_t resolveParagraphJumpPage(const Section& section, const uint16_t paragraphIndex, const uint16_t fallbackPage) {
  if (section.pageCount == 0 || paragraphIndex == UINT16_MAX) return fallbackPage;

  const uint16_t pageCount = static_cast<uint16_t>(section.pageCount);
  const uint16_t clampedFallback = clampSectionPage(fallbackPage, pageCount);
  const auto paragraphPage = section.getPageForParagraphIndex(paragraphIndex);
  if (!paragraphPage.has_value()) return clampedFallback;

  const uint16_t startPage = clampSectionPage(*paragraphPage, pageCount);
  if (clampedFallback < startPage) return startPage;

  if (paragraphIndex < UINT16_MAX - 1) {
    const auto nextParagraphPage = section.getPageForParagraphIndex(static_cast<uint16_t>(paragraphIndex + 1));
    if (nextParagraphPage.has_value() && *nextParagraphPage > startPage && clampedFallback >= *nextParagraphPage) {
      return static_cast<uint16_t>(*nextParagraphPage - 1);
    }
  }

  return clampedFallback;
}

uint8_t tableColumnForSelection(const uint16_t tableSelection) {
  return tableSelection == UINT16_MAX ? UINT8_MAX
                                      : static_cast<uint8_t>(tableSelection % TableFragmentRow::MAX_SERIALIZED_CELLS);
}

bool pageContainsClippingText(Section& section, const std::string& clippingText, const uint16_t page,
                              const uint8_t expectedTableColumn = UINT8_MAX) {
  section.currentPage = page;
  auto loadedPage = section.loadPage(page);
  if (!loadedPage) return false;

  ClippingPageMatch match;
  return findClippingTextOnPage(section, *loadedPage, clippingText, match, nullptr, expectedTableColumn);
}

bool findClippingPageNear(Section& section, const std::string& clippingText, const uint16_t center,
                          const uint16_t radius, uint16_t& outPage, const uint8_t expectedTableColumn = UINT8_MAX) {
  if (section.pageCount == 0) return false;

  const uint16_t pageCount = static_cast<uint16_t>(section.pageCount);
  const uint16_t clampedCenter = clampSectionPage(center, pageCount);
  if (pageContainsClippingText(section, clippingText, clampedCenter, expectedTableColumn)) {
    outPage = clampedCenter;
    return true;
  }

  for (uint16_t distance = 1; distance <= radius; ++distance) {
    if (clampedCenter >= distance) {
      const uint16_t before = static_cast<uint16_t>(clampedCenter - distance);
      if (pageContainsClippingText(section, clippingText, before, expectedTableColumn)) {
        outPage = before;
        return true;
      }
    }
    const uint32_t after = static_cast<uint32_t>(clampedCenter) + distance;
    if (after < pageCount &&
        pageContainsClippingText(section, clippingText, static_cast<uint16_t>(after), expectedTableColumn)) {
      outPage = static_cast<uint16_t>(after);
      return true;
    }
  }
  return false;
}

// A search hit's page: the nearest page around `center` whose folded text holds the folded query (the hit's
// position in the chapter is measured on the EPUB's text, so the laid-out page is close but not exact).
// A word broken by an inserted hyphen is joined again; a hit split across two pages is found on the first.
uint16_t resolveSearchPage(Section& section, const std::string& foldedQuery, const uint16_t center) {
  if (section.pageCount == 0 || foldedQuery.empty()) return center;
  const uint16_t pageCount = static_cast<uint16_t>(section.pageCount);
  const uint16_t clampedCenter = clampSectionPage(center, pageCount);
  std::string text;
  std::string folded;
  const auto pageHolds = [&](const uint16_t pageIndex) {
    text.clear();
    for (const uint16_t index : {pageIndex, static_cast<uint16_t>(pageIndex + 1)}) {
      if (index >= pageCount) break;
      auto page = section.loadPage(index);
      if (!page) return false;
      size_t words = 0;
      forEachVisiblePageWord(*page, [&](const uint16_t, const PageTextLine&, const TextBlock& block, const size_t i) {
        // The next page only lends its first words, for a hit across the page break.
        if (index != pageIndex && ++words > 12) return false;
        const char* word = block.wordText(static_cast<uint16_t>(i));
        if (hasEmSpacePrefix(word)) word += 3;
        text += word;
        if (block.wordEndsWithInsertedHyphen(static_cast<uint16_t>(i))) {
          if (!text.empty() && text.back() == '-') text.pop_back();
        } else {
          text.push_back(' ');
        }
        return true;
      });
      if (index == pageIndex) {
        library::foldInto(text, folded);
        if (folded.find(foldedQuery) != std::string::npos) return true;
      }
    }
    library::foldInto(text, folded);
    const size_t at = folded.find(foldedQuery);
    return at != std::string::npos;
  };
  constexpr uint16_t SEARCH_RADIUS = 12;
  if (pageHolds(clampedCenter)) return clampedCenter;
  for (uint16_t distance = 1; distance <= SEARCH_RADIUS; ++distance) {
    if (clampedCenter >= distance && pageHolds(static_cast<uint16_t>(clampedCenter - distance)))
      return static_cast<uint16_t>(clampedCenter - distance);
    const uint32_t after = static_cast<uint32_t>(clampedCenter) + distance;
    if (after < pageCount && pageHolds(static_cast<uint16_t>(after))) return static_cast<uint16_t>(after);
  }
  return clampedCenter;
}

// Page of a link's fragment in the chapter's anchor map.
std::optional<uint16_t> findLinkAnchor(const Section& section, const std::string& anchor) {
  return LinkAnchor::find(anchor, [&](const std::string& id) { return section.findAnchor(id); });
}

// Page of an anchor that the chapter's anchor map leaves out.
std::optional<uint16_t> resolveUnindexedAnchorPage(Section& section, const std::string& anchor) {
  const auto position =
      LinkAnchor::find(anchor, [&](const std::string& id) { return section.findUnindexedAnchor(id); });
  return position ? SourcePageSearch::anchorPage(section, *position, eachSourceWord) : std::nullopt;
}

void settleClippingOffsets(Section& section, const uint16_t spineIndex) {
  if (!section.isBuilding() && !section.isPartial())
    ClippingOffsetUpgrade::settle(section, CLIPPINGS, spineIndex, eachSourceWord);
}

uint16_t resolveClippingJumpPage(Section& section, const Clipping& clipping, const std::string& clippingText,
                                 const uint16_t fallbackPage) {
  settleClippingOffsets(section, clipping.spineIndex);
  if (ClippingOffsetUpgrade::hasPlaceIn(section, clipping)) {
    const auto range = ClippingOffsetUpgrade::rangeIn(section, clipping);
    const uint16_t center = approximateRelayoutPage(clipping, section.pageCount);
    // Source positions are separate from the older visible-text progress LUT.
    // Verify nearby pages by their actual word ranges, never by repeated text.
    return SourcePageSearch::pageNear(section, range.start, range.end, center, eachSourceWord)
        .value_or(fallbackPage);
  }
  constexpr uint16_t SEARCH_RADIUS = 8;
  if (section.pageCount == 0) return fallbackPage;

  const uint16_t pageCount = static_cast<uint16_t>(section.pageCount);
  const uint8_t expectedTableColumn = tableColumnForSelection(clipping.tableSelection);
  uint16_t resolvedPage = clampSectionPage(fallbackPage, pageCount);
  const uint16_t approximatePage = approximateRelayoutPage(clipping, pageCount);
  if (!clippingText.empty() &&
      findClippingPageNear(section, clippingText, approximatePage, SEARCH_RADIUS, resolvedPage, expectedTableColumn)) {
    return resolvedPage;
  }

  if (clipping.paragraphIndex != UINT16_MAX) {
    const auto paragraphPage = section.getPageForParagraphIndex(clipping.paragraphIndex);
    if (paragraphPage.has_value() && !clippingText.empty() &&
        findClippingPageNear(section, clippingText, clampSectionPage(*paragraphPage, pageCount), SEARCH_RADIUS,
                             resolvedPage, expectedTableColumn)) {
      return resolvedPage;
    }
  }

  if (!clippingText.empty()) {
    findClippingPageNear(section, clippingText, resolvedPage, SEARCH_RADIUS, resolvedPage, expectedTableColumn);
  }
  return resolvedPage;
}

ToastRect computeToastRect(const GfxRenderer& renderer, const char* msg) {
  constexpr int toastPadX = 20;
  constexpr int toastPadY = 12;
  const int msgW = renderer.getTextWidth(UI_10_FONT_ID, msg);
  const int msgH = renderer.getLineHeight(UI_10_FONT_ID);
  const int toastW = msgW + toastPadX * 2;
  const int toastH = msgH + toastPadY * 2;
  const int toastX = (renderer.getScreenWidth() - toastW) / 2;
  const int toastY = (renderer.getScreenHeight() - toastH) / 2;
  return {toastX, toastY, toastW, toastH};
}

void drawToastBuffer(const GfxRenderer& renderer, const char* msg) {
  constexpr int toastPadX = 20;
  constexpr int toastPadY = 12;
  const bool toastBackgroundBlack = ReaderUtils::readerForegroundBlack();
  const ToastRect toast = computeToastRect(renderer, msg);
  renderer.fillRect(toast.x, toast.y, toast.w, toast.h, toastBackgroundBlack);
  renderer.drawRect(toast.x, toast.y, toast.w, toast.h, !toastBackgroundBlack);
  renderer.drawText(UI_10_FONT_ID, toast.x + toastPadX, toast.y + toastPadY, msg, !toastBackgroundBlack);
}

void drawToast(const GfxRenderer& renderer, const char* msg) {
  drawToastBuffer(renderer, msg);
  renderer.displayBuffer();
}

void drawPublisherPageMarkers(const GfxRenderer& renderer, const Page& page, const int contentTop,
                              const int contentBottom, const bool foregroundBlack = true) {
  if (!SETTINGS.publisherPageNumbers || page.publisherPageMarkers.empty()) {
    return;
  }

  const int lineHeight = renderer.getLineHeight(SMALL_FONT_ID);
  const int lineStep = std::max(1, lineHeight - 2);
  const int availableHeight = contentBottom - contentTop;
  if (availableHeight <= lineHeight) {
    return;
  }

  for (const auto& marker : page.publisherPageMarkers) {
    const char* label = marker.label;
    if (!label || label[0] == '\0') {
      continue;
    }

    bool hasNonAscii = false;
    int labelLen = 0;
    int maxCharWidth = 0;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(label); *p != '\0'; p++) {
      if (*p >= 0x80) {
        hasNonAscii = true;
        break;
      }
      if (*p <= ' ') {
        continue;
      }
      const char ch[2] = {static_cast<char>(*p), '\0'};
      maxCharWidth = std::max(maxCharWidth, renderer.getTextWidth(SMALL_FONT_ID, ch));
      labelLen++;
    }

    if (labelLen == 0) {
      continue;
    }

    const int x = publisherPageNumberX(renderer);
    if (hasNonAscii) {
      const int textWidth = renderer.getTextWidth(SMALL_FONT_ID, label);
      const int maxY = contentBottom - lineHeight;
      const int y = maxY < contentTop ? contentTop : std::min(std::max(contentTop + marker.yPos, contentTop), maxY);
      renderer.drawTextRotated90CW(SMALL_FONT_ID, x, y + textWidth, label, foregroundBlack);
      continue;
    }

    const int markerHeight = lineHeight + (labelLen - 1) * lineStep;
    int y = contentTop + marker.yPos - lineHeight / 2;
    const int maxY = contentBottom - markerHeight;
    y = maxY < contentTop ? contentTop : std::min(std::max(y, contentTop), maxY);

    int row = 0;
    for (const char* p = label; *p != '\0'; p++) {
      if (static_cast<unsigned char>(*p) <= ' ') {
        continue;
      }
      const char ch[2] = {*p, '\0'};
      const int charWidth = renderer.getTextWidth(SMALL_FONT_ID, ch);
      renderer.drawText(SMALL_FONT_ID, x + (maxCharWidth - charWidth) / 2, y + row * lineStep, ch, foregroundBlack);
      row++;
    }
  }
}

uint8_t effectiveReaderLeftMargin() {
  return SETTINGS.publisherPageNumbers
             ? std::max<uint8_t>(SETTINGS.screenMarginHorizontal, PUBLISHER_PAGE_NUMBER_LEFT_MARGIN_MIN)
             : SETTINGS.screenMarginHorizontal;
}

struct ReaderViewportLayout {
  int marginTop;
  int marginRight;
  int marginBottom;
  int marginLeft;
  uint16_t viewportWidth;
  uint16_t viewportHeight;
};

#if !CROSSINK_APP_CAP_TOUCH
// Extra clearance beyond the calibrated bezel, ordered top/right/bottom/left.
// The native hints follow the physical buttons, not the logical reading edge.
std::array<int, 4> footnoteButtonHintInsets(const GfxRenderer& renderer, const Rect& safe) {
  const Rect base = UITheme::getInstance().getScreenSafeArea(renderer, false, false);
  return {safe.y - base.y, base.x + base.width - (safe.x + safe.width), base.y + base.height - (safe.y + safe.height),
          safe.x - base.x};
}
#endif

ReaderViewportLayout computeReaderViewportLayout(GfxRenderer& renderer, const bool automaticPageTurnActive,
                                                 const bool showFootnoteHeader = false) {
  ReaderViewportLayout layout{};
  renderer.getOrientedViewableTRBL(&layout.marginTop, &layout.marginRight, &layout.marginBottom, &layout.marginLeft);
  layout.marginLeft += effectiveReaderLeftMargin();
  layout.marginRight += SETTINGS.screenMarginHorizontal;

  const int topStatusBarReservedHeight = ReaderUtils::getTopStatusBarReservedHeight(renderer);
  if (topStatusBarReservedHeight > 0) {
    layout.marginTop += std::max(static_cast<int>(SETTINGS.screenMarginVertical),
                                 topStatusBarReservedHeight + ReaderUtils::TOP_STATUS_BAR_TEXT_PADDING);
  } else {
    layout.marginTop += SETTINGS.screenMarginVertical;
  }

#if CROSSINK_APP_CAP_TOUCH
  if (showFootnoteHeader) {
    const Rect header = TouchHeaderBackButton::compactHeaderRect(renderer);
    layout.marginTop =
        std::max(layout.marginTop, header.y + header.height + static_cast<int>(SETTINGS.screenMarginVertical));
  }
#else
  if (showFootnoteHeader) {
    const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    const auto reserve = footnoteButtonHintInsets(renderer, safe);
    layout.marginTop += reserve[0];
    layout.marginRight += reserve[1];
    layout.marginBottom += reserve[2];
    layout.marginLeft += reserve[3];
  }
#endif

  layout.marginBottom += ReaderUtils::getReaderFooterReservedHeight(renderer, automaticPageTurnActive);

  layout.viewportWidth = renderer.getScreenWidth() - layout.marginLeft - layout.marginRight;
  layout.viewportHeight = renderer.getScreenHeight() - layout.marginTop - layout.marginBottom;
  return layout;
}

bool releaseReaderSdFontCachesForLowMemory(const GfxRenderer& renderer, const char* tag, const char* reason) {
  // xteink-pokemon (PLAN 167, CrossPoint #4469): the built-in fonts' decompressed page slots and hot group stay on the
  // heap after a page is drawn and split it; a chapter build needs a 32 KB block for the ZIP. Layout measures with the
  // advance tables only, and the next page prewarms its glyphs again. (X3 / X4 decompress built-in fonts; the PSRAM
  // readers keep them inflated, so this frees nothing there.)
  if (auto* fontCache = renderer.getFontCacheManager()) {
    if (auto* decompressor = fontCache->getDecompressor()) decompressor->clearCache();
  }
  const int fontId = SETTINGS.getReaderFontId();
  if (!renderer.isSdCardFont(fontId)) {
    return false;
  }

#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  const auto before = MemoryBudget::snapshot();
#endif
  if (!renderer.releaseSdCardFontForLowMemory(fontId)) {
    return false;
  }
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  const auto after = MemoryBudget::snapshot();
  LOG_DBG(tag, "Released SD font caches after %s: free=%u->%u maxAlloc=%u->%u", reason, before.freeHeap, after.freeHeap,
          before.maxAllocHeap, after.maxAllocHeap);
#endif
  return true;
}

int clampPercent(int percent) {
  if (percent < 0) {
    return 0;
  }
  if (percent > 100) {
    return 100;
  }
  return percent;
}

float clampPercent(float percent) {
  if (percent < 0.0f) {
    return 0.0f;
  }
  if (percent > 100.0f) {
    return 100.0f;
  }
  return percent;
}

bool isSnippetWhitespace(const char* word) {
  if (!word || *word == '\0') return true;
  for (const char* cursor = word; *cursor != '\0'; ++cursor) {
    if (*cursor != ' ' && *cursor != '\r' && *cursor != '\n' && *cursor != '\t') {
      return false;
    }
  }
  return true;
}

void buildBookmarkSnippet(const Page& page, char* out, const size_t outSize) {
  if (!out || outSize == 0) return;
  out[0] = '\0';
  size_t len = 0;

  for (const auto& el : page.elements) {
    if (el->getTag() != TAG_PageLine) continue;
    const auto& line = static_cast<const PageLine&>(*el);
    if (!line.getBlock()) continue;
    const auto& block = *line.getBlock();
    for (uint16_t i = 0; i < block.wordCount(); ++i) {
      const char* word = block.wordText(i);
      if (isSnippetWhitespace(word)) continue;
      const size_t separatorLen = len > 0 ? 1 : 0;
      const size_t wordLen = std::strlen(word);
      if (len + separatorLen + wordLen >= outSize) return;
      if (separatorLen > 0) out[len++] = ' ';
      memcpy(out + len, word, wordLen);
      len += wordLen;
      out[len] = '\0';
    }
  }
}

uint16_t clampAutoPageTurnIntervalSeconds(const uint16_t seconds) {
  return std::clamp(seconds, MIN_AUTO_PAGE_TURN_INTERVAL_S, MAX_AUTO_PAGE_TURN_INTERVAL_S);
}

bool readExact(FsFile& file, void* data, const size_t size) { return file.read(data, size) == static_cast<int>(size); }

bool writeExact(FsFile& file, const void* data, const size_t size) { return file.write(data, size) == size; }

bool readU8(FsFile& file, uint8_t& value) { return readExact(file, &value, sizeof(value)); }

bool writeU8(FsFile& file, const uint8_t value) { return writeExact(file, &value, sizeof(value)); }

bool readU16(FsFile& file, uint16_t& value) {
  uint8_t data[2] = {};
  if (!readExact(file, data, sizeof(data))) return false;
  value = static_cast<uint16_t>(data[0]) | (static_cast<uint16_t>(data[1]) << 8);
  return true;
}

bool writeU16(FsFile& file, const uint16_t value) {
  const uint8_t data[2] = {static_cast<uint8_t>(value & 0xFF), static_cast<uint8_t>((value >> 8) & 0xFF)};
  return writeExact(file, data, sizeof(data));
}

bool readU32(FsFile& file, uint32_t& value) {
  uint8_t data[4] = {};
  if (!readExact(file, data, sizeof(data))) return false;
  value = static_cast<uint32_t>(data[0]) | (static_cast<uint32_t>(data[1]) << 8) |
          (static_cast<uint32_t>(data[2]) << 16) | (static_cast<uint32_t>(data[3]) << 24);
  return true;
}

bool writeU32(FsFile& file, const uint32_t value) {
  const uint8_t data[4] = {static_cast<uint8_t>(value), static_cast<uint8_t>(value >> 8),
                           static_cast<uint8_t>(value >> 16), static_cast<uint8_t>(value >> 24)};
  return writeExact(file, data, sizeof(data));
}

void captureReaderSettings(EpubReaderActivity::ReaderSettingsSnapshot& out) {
  out.fontFamily = SETTINGS.fontFamily;
  out.readerFontPointSize = SETTINGS.readerFontPointSize;
  out.lineHeightPercent = SETTINGS.lineHeightPercent;
  out.wordSpacing = SETTINGS.wordSpacing;
  out.characterSpacing = SETTINGS.characterSpacing;
  out.orientation = SETTINGS.orientation;
  out.screenMarginVertical = SETTINGS.screenMarginVertical;
  out.screenMarginHorizontal = SETTINGS.screenMarginHorizontal;
  out.publisherPageNumbers = SETTINGS.publisherPageNumbers;
  out.paragraphAlignment = SETTINGS.paragraphAlignment;
  out.embeddedStyle = SETTINGS.embeddedStyle;
  out.publisherFonts = SETTINGS.publisherFonts;
  out.hyphenationEnabled = SETTINGS.hyphenationEnabled;
  out.textAntiAliasing = SETTINGS.textAntiAliasing;
  out.twoToneTextAA = SETTINGS.twoToneTextAA;
  out.textDarkness = SETTINGS.textDarkness;
  out.ruledLines = SETTINGS.ruledLines;
  out.autoFitLineSpacing = SETTINGS.autoFitLineSpacing;
  out.imageRendering = SETTINGS.imageRendering;
  out.imageGrayscale = SETTINGS.imageGrayscale;
  out.extraParagraphSpacing = SETTINGS.extraParagraphSpacing;
  out.paragraphIndentation = SETTINGS.paragraphIndentation;
  out.focusReadingEnabled = SETTINGS.focusReadingEnabled;
  out.guideReadingEnabled = SETTINGS.guideReadingEnabled;
  out.epubRenderMode = normalizeRenderModeRaw(SETTINGS.epubRenderMode);
  out.indexingMethod = SETTINGS.indexingMethod;
  std::strncpy(out.sdFontFamilyName, SETTINGS.sdFontFamilyName, sizeof(out.sdFontFamilyName) - 1);
  out.sdFontFamilyName[sizeof(out.sdFontFamilyName) - 1] = '\0';
}

void applyReaderSettings(const EpubReaderActivity::ReaderSettingsSnapshot& in) {
  SETTINGS.fontFamily = in.fontFamily < CrossPointSettings::BUILTIN_FONT_COUNT ? in.fontFamily : SETTINGS.fontFamily;
  std::strncpy(SETTINGS.sdFontFamilyName, in.sdFontFamilyName, sizeof(SETTINGS.sdFontFamilyName) - 1);
  SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
  if (in.readerFontPointSize < CrossPointSettings::MIN_READER_FONT_POINT_SIZE) {
    if (in.sdFontFamilyName[0] != '\0') {
      SETTINGS.readerFontPointSize = sdFontSystem.resolveLegacySizeStep(in.sdFontFamilyName, in.readerFontPointSize);
    } else {
      SETTINGS.readerFontPointSize = CrossPointSettings::getReaderFontPointSize(
          static_cast<CrossPointSettings::FONT_SIZE>(in.readerFontPointSize));
    }
  } else {
    SETTINGS.readerFontPointSize = in.readerFontPointSize;
  }
  SETTINGS.lineHeightPercent = CrossPointSettings::clampedLineHeightPercent(in.lineHeightPercent);
  SETTINGS.wordSpacing = std::min<uint8_t>(in.wordSpacing, CrossPointSettings::MAX_WORD_SPACING);
  SETTINGS.characterSpacing = std::min<uint8_t>(in.characterSpacing, CrossPointSettings::MAX_CHARACTER_SPACING);
  SETTINGS.orientation = in.orientation < CrossPointSettings::ORIENTATION_COUNT ? in.orientation : SETTINGS.orientation;
  SETTINGS.screenMarginVertical = std::clamp<uint8_t>(in.screenMarginVertical, CrossPointSettings::MIN_SCREEN_MARGIN,
                                                      CrossPointSettings::MAX_SCREEN_MARGIN);
  SETTINGS.screenMarginHorizontal = std::clamp<uint8_t>(
      in.screenMarginHorizontal, CrossPointSettings::MIN_SCREEN_MARGIN, CrossPointSettings::MAX_SCREEN_MARGIN);
  SETTINGS.publisherPageNumbers = in.publisherPageNumbers ? 1 : 0;
  SETTINGS.paragraphAlignment = in.paragraphAlignment < CrossPointSettings::PARAGRAPH_ALIGNMENT_COUNT
                                    ? in.paragraphAlignment
                                    : SETTINGS.paragraphAlignment;
  SETTINGS.embeddedStyle = in.embeddedStyle ? 1 : 0;
  SETTINGS.publisherFonts = in.publisherFonts <= static_cast<uint8_t>(PublisherFonts::All) ? in.publisherFonts : 0;
  SETTINGS.hyphenationEnabled = in.hyphenationEnabled ? 1 : 0;
  SETTINGS.textAntiAliasing = in.textAntiAliasing ? 1 : 0;
  SETTINGS.twoToneTextAA = in.twoToneTextAA != 0;
  SETTINGS.textDarkness = in.textDarkness < textDarkness::SETTING_COUNT ? in.textDarkness : 0;
  SETTINGS.ruledLines = in.ruledLines < pageBackground::SETTING_COUNT ? in.ruledLines : 0;
  SETTINGS.autoFitLineSpacing = in.autoFitLineSpacing != 0;
  SETTINGS.imageRendering =
      in.imageRendering < CrossPointSettings::IMAGE_RENDERING_COUNT ? in.imageRendering : SETTINGS.imageRendering;
  SETTINGS.imageGrayscale = in.imageGrayscale ? 1 : 0;
  SETTINGS.extraParagraphSpacing = in.extraParagraphSpacing ? 1 : 0;
  SETTINGS.paragraphIndentation =
      in.paragraphIndentation < ParagraphIndent::COUNT ? in.paragraphIndentation : ParagraphIndent::AUTO;
  SETTINGS.focusReadingEnabled = in.focusReadingEnabled ? 1 : 0;
  SETTINGS.guideReadingEnabled = in.guideReadingEnabled ? 1 : 0;
  SETTINGS.epubRenderMode = normalizeRenderModeRaw(in.epubRenderMode);
  SETTINGS.indexingMethod = in.indexingMethod < CrossPointSettings::INDEXING_METHOD_COUNT
                                ? in.indexingMethod
                                : CrossPointSettings::INDEXING_FULL_SECTION;
}

using ReaderSettingsSnapshot = EpubReaderActivity::ReaderSettingsSnapshot;
constexpr std::array<uint8_t ReaderSettingsSnapshot::*, 25> READER_SETTING_FIELDS = {
    &ReaderSettingsSnapshot::fontFamily,
    &ReaderSettingsSnapshot::readerFontPointSize,
    &ReaderSettingsSnapshot::lineHeightPercent,
    &ReaderSettingsSnapshot::wordSpacing,
    &ReaderSettingsSnapshot::orientation,
    &ReaderSettingsSnapshot::screenMarginVertical,
    &ReaderSettingsSnapshot::screenMarginHorizontal,
    &ReaderSettingsSnapshot::publisherPageNumbers,
    &ReaderSettingsSnapshot::paragraphAlignment,
    &ReaderSettingsSnapshot::embeddedStyle,
    &ReaderSettingsSnapshot::hyphenationEnabled,
    &ReaderSettingsSnapshot::textAntiAliasing,
    &ReaderSettingsSnapshot::imageRendering,
    &ReaderSettingsSnapshot::extraParagraphSpacing,
    &ReaderSettingsSnapshot::paragraphIndentation,
    &ReaderSettingsSnapshot::focusReadingEnabled,
    &ReaderSettingsSnapshot::guideReadingEnabled,
    &ReaderSettingsSnapshot::indexingMethod,
    &ReaderSettingsSnapshot::imageGrayscale,
    &ReaderSettingsSnapshot::characterSpacing,
    &ReaderSettingsSnapshot::publisherFonts,
    &ReaderSettingsSnapshot::textDarkness,
    &ReaderSettingsSnapshot::twoToneTextAA,
    &ReaderSettingsSnapshot::ruledLines,
    &ReaderSettingsSnapshot::autoFitLineSpacing,
};
// Preserve the existing SD-family bit when appending the new field.
constexpr uint32_t SD_FONT_FAMILY_OVERRIDE = 1U << 19;
constexpr uint32_t CHARACTER_SPACING_OVERRIDE = 1U << 20;
constexpr uint32_t PUBLISHER_FONTS_OVERRIDE = 1U << 21;
constexpr uint32_t TEXT_DARKNESS_OVERRIDE = 1U << 22;
constexpr uint32_t TWO_TONE_TEXT_AA_OVERRIDE = 1U << 23;
constexpr uint32_t RULED_LINES_OVERRIDE = 1U << 24;
constexpr uint32_t AUTO_FIT_LINE_SPACING_OVERRIDE = 1U << 25;
constexpr uint32_t ALL_READER_SETTING_OVERRIDES = (AUTO_FIT_LINE_SPACING_OVERRIDE << 1) - 1;
constexpr uint32_t readerSettingBit(size_t index) { return 1U << (index < 19 ? index : index + 1); }
constexpr uint32_t READER_FONT_OVERRIDES = (1U << 0) | (1U << 1) | SD_FONT_FAMILY_OVERRIDE;
constexpr uint32_t IMAGE_GRAYSCALE_OVERRIDE = 1U << 18;
// Text AA and image grayscale change drawing, not saved line/page layout.
constexpr uint32_t READER_LAYOUT_SETTING_OVERRIDES =
    ALL_READER_SETTING_OVERRIDES &
    ~((1U << 11) | IMAGE_GRAYSCALE_OVERRIDE | TEXT_DARKNESS_OVERRIDE | TWO_TONE_TEXT_AA_OVERRIDE);
constexpr uint32_t SAFE_MODE_SETTING_OVERRIDES = (1U << 9) | (1U << 15) | (1U << 16);

uint32_t changedReaderSettingsMask(const ReaderSettingsSnapshot& current, const ReaderSettingsSnapshot& global) {
  uint32_t mask = 0;
  for (size_t i = 0; i < READER_SETTING_FIELDS.size(); ++i) {
    const auto field = READER_SETTING_FIELDS[i];
    if (current.*field != global.*field) mask |= readerSettingBit(i);
  }
  if (std::strcmp(current.sdFontFamilyName, global.sdFontFamilyName) != 0) mask |= SD_FONT_FAMILY_OVERRIDE;
  return mask;
}

void applyReaderSettingsOverrides(ReaderSettingsSnapshot& target, const ReaderSettingsSnapshot& book,
                                  const uint32_t mask) {
  for (size_t i = 0; i < READER_SETTING_FIELDS.size(); ++i) {
    if (mask & readerSettingBit(i)) {
      const auto field = READER_SETTING_FIELDS[i];
      target.*field = book.*field;
    }
  }
  if (mask & SD_FONT_FAMILY_OVERRIDE) {
    std::memcpy(target.sdFontFamilyName, book.sdFontFamilyName, sizeof(target.sdFontFamilyName));
  }
}

using BookReaderSettingsData = EpubReaderActivity::BookReaderSettingsData;

bool readReaderSettingsSnapshot(FsFile& file, EpubReaderActivity::ReaderSettingsSnapshot& out,
                                const bool includesWordSpacing, const bool includesIndexingMethod,
                                const bool includesSplitScreenMargins, const bool includesLegacyReaderDarkMode) {
  if (!(readU8(file, out.fontFamily) && readU8(file, out.readerFontPointSize) && readU8(file, out.lineHeightPercent) &&
        (!includesWordSpacing || readU8(file, out.wordSpacing)) && readU8(file, out.orientation))) {
    return false;
  }

  uint8_t legacyScreenMargin = CrossPointSettings::MIN_SCREEN_MARGIN;
  const bool marginsRead = includesSplitScreenMargins
                               ? readU8(file, out.screenMarginVertical) && readU8(file, out.screenMarginHorizontal)
                               : readU8(file, legacyScreenMargin);
  if (!includesSplitScreenMargins) {
    out.screenMarginVertical = legacyScreenMargin;
    out.screenMarginHorizontal = legacyScreenMargin;
  }
  // Versions 2-8 wrote a per-book Dark Mode byte. Consume it to preserve
  // their remaining reader settings, but never let one book change the
  // global display inversion setting.
  uint8_t discardedLegacyReaderDarkMode = 0;
  if (!(marginsRead && readU8(file, out.publisherPageNumbers) && readU8(file, out.paragraphAlignment) &&
        readU8(file, out.embeddedStyle) && readU8(file, out.hyphenationEnabled) && readU8(file, out.textAntiAliasing) &&
        (!includesLegacyReaderDarkMode || readU8(file, discardedLegacyReaderDarkMode)) &&
        readU8(file, out.imageRendering) && readU8(file, out.extraParagraphSpacing) &&
        readU8(file, out.paragraphIndentation) && readU8(file, out.focusReadingEnabled) &&
        readU8(file, out.guideReadingEnabled))) {
    return false;
  }
  if (!readU8(file, out.epubRenderMode)) {
    return false;
  }
  out.epubRenderMode = normalizeRenderModeRaw(out.epubRenderMode);
  if (includesIndexingMethod && !readU8(file, out.indexingMethod)) {
    return false;
  }
  return readExact(file, out.sdFontFamilyName, sizeof(out.sdFontFamilyName));
}

bool writeReaderSettingsSnapshot(FsFile& file, const EpubReaderActivity::ReaderSettingsSnapshot& in) {
  return writeU8(file, in.fontFamily) && writeU8(file, in.readerFontPointSize) && writeU8(file, in.lineHeightPercent) &&
         writeU8(file, std::min<uint8_t>(in.wordSpacing, CrossPointSettings::MAX_WORD_SPACING)) &&
         writeU8(file, in.orientation) && writeU8(file, in.screenMarginVertical) &&
         writeU8(file, in.screenMarginHorizontal) && writeU8(file, in.publisherPageNumbers) &&
         writeU8(file, in.paragraphAlignment) && writeU8(file, in.embeddedStyle) &&
         writeU8(file, in.hyphenationEnabled) && writeU8(file, in.textAntiAliasing) &&
         writeU8(file, in.imageRendering) && writeU8(file, in.extraParagraphSpacing) &&
         writeU8(file, in.paragraphIndentation) && writeU8(file, in.focusReadingEnabled) &&
         writeU8(file, in.guideReadingEnabled) && writeU8(file, normalizeRenderModeRaw(in.epubRenderMode)) &&
         writeU8(file, in.indexingMethod < CrossPointSettings::INDEXING_METHOD_COUNT
                           ? in.indexingMethod
                           : CrossPointSettings::INDEXING_FULL_SECTION) &&
         writeExact(file, in.sdFontFamilyName, sizeof(in.sdFontFamilyName));
}

BookReaderSettingsData loadBookReaderSettingsFile(const std::string& cachePath,
                                                  EpubReaderActivity::BookSettingsReadStatus* status = nullptr) {
  using ReadStatus = EpubReaderActivity::BookSettingsReadStatus;
  if (status) *status = ReadStatus::Invalid;
  BookReaderSettingsData data;
  captureReaderSettings(data.readerSettings);
  std::strncpy(data.dictionarySdFontFamilyName, SETTINGS.dictionarySdFontFamilyName,
               sizeof(data.dictionarySdFontFamilyName) - 1);
  data.dictionarySdFontFamilyName[sizeof(data.dictionarySdFontFamilyName) - 1] = '\0';
  data.dictionaryFontPointSize = SETTINGS.dictionaryFontPointSize;

  FsFile file;
  if (!Storage.openFileForRead("ERS", cachePath + READER_SETTINGS_FILE_NAME, file)) {
    if (status && !Storage.exists((cachePath + READER_SETTINGS_FILE_NAME).c_str())) *status = ReadStatus::Missing;
    return data;
  }

  uint8_t version = 0;
  if (!readU8(file, version)) {
    file.close();
    LOG_DBG("ERS", "Reader settings missing version, using defaults");
    return data;
  }

  if (version == LEGACY_READER_SETTINGS_FILE_VERSION) {
    uint16_t seconds = 0;
    const bool valid = readU16(file, seconds);
    if (valid && seconds != 0) {
      data.hasAutoPageTurnInterval = true;
      data.autoPageTurnSeconds = clampAutoPageTurnIntervalSeconds(seconds);
    }
    file.close();
    if (status) *status = valid ? ReadStatus::Loaded : ReadStatus::Invalid;
    return data;
  }

  if (version != PRE_WORD_SPACING_READER_SETTINGS_FILE_VERSION &&
      version != PRE_INDEXING_METHOD_READER_SETTINGS_FILE_VERSION &&
      version != PRE_DICTIONARY_FONT_READER_SETTINGS_FILE_VERSION &&
      version != PRE_POINT_SIZE_READER_SETTINGS_FILE_VERSION &&
      version != PRE_DICTIONARY_FONT_SIZE_READER_SETTINGS_FILE_VERSION &&
      version != PRE_SPLIT_SCREEN_MARGIN_READER_SETTINGS_FILE_VERSION &&
      version != PRE_GLOBAL_DARK_MODE_READER_SETTINGS_FILE_VERSION &&
      version != PRE_FIELD_OVERRIDES_READER_SETTINGS_FILE_VERSION &&
      version != PRE_IMAGE_GRAYSCALE_READER_SETTINGS_FILE_VERSION &&
      version != PRE_CHARACTER_SPACING_READER_SETTINGS_FILE_VERSION &&
      version != PRE_PUBLISHER_FONTS_READER_SETTINGS_FILE_VERSION &&
      version != PRE_TEXT_DARKNESS_READER_SETTINGS_FILE_VERSION &&
      version != PRE_TWO_TONE_AA_READER_SETTINGS_FILE_VERSION &&
      version != PRE_RULED_LINES_READER_SETTINGS_FILE_VERSION &&
      version != PRE_WORD_HOLD_ACTION_READER_SETTINGS_FILE_VERSION &&
      version != PRE_AUTO_FIT_READER_SETTINGS_FILE_VERSION && version != READER_SETTINGS_FILE_VERSION) {
    file.close();
    LOG_DBG("ERS", "Reader settings version mismatch, using defaults");
    return data;
  }

  uint8_t flags = 0;
  uint16_t seconds = 0;
  uint8_t renderMode = static_cast<uint8_t>(EpubRenderMode::CrossInkDefault);
  EpubReaderActivity::ReaderSettingsSnapshot snapshot;
  // Version 2 books inherit the current global indexing method instead of
  // silently changing modes when their older custom settings are loaded.
  snapshot.indexingMethod = data.readerSettings.indexingMethod;
  bool ok = readU8(file, flags) && readU16(file, seconds);
  if (ok) {
    ok = readU8(file, renderMode);
  }
  if (ok) {
    ok = readReaderSettingsSnapshot(file, snapshot, version >= PRE_INDEXING_METHOD_READER_SETTINGS_FILE_VERSION,
                                    version >= PRE_DICTIONARY_FONT_READER_SETTINGS_FILE_VERSION,
                                    version >= PRE_GLOBAL_DARK_MODE_READER_SETTINGS_FILE_VERSION,
                                    version <= PRE_GLOBAL_DARK_MODE_READER_SETTINGS_FILE_VERSION);
  }
  if (ok && version >= PRE_POINT_SIZE_READER_SETTINGS_FILE_VERSION) {
    ok = readExact(file, data.dictionarySdFontFamilyName, sizeof(data.dictionarySdFontFamilyName));
  }
  if (ok && version >= PRE_SPLIT_SCREEN_MARGIN_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, data.dictionaryFontPointSize);
  }
  uint32_t overrideMask = 0;
  if (ok && version >= PRE_IMAGE_GRAYSCALE_READER_SETTINGS_FILE_VERSION) {
    const uint32_t validMask = version == PRE_IMAGE_GRAYSCALE_READER_SETTINGS_FILE_VERSION     ? (1U << 19) - 1
                               : version == PRE_CHARACTER_SPACING_READER_SETTINGS_FILE_VERSION ? (1U << 20) - 1
                               : version == PRE_PUBLISHER_FONTS_READER_SETTINGS_FILE_VERSION   ? (1U << 21) - 1
                               : version == PRE_TEXT_DARKNESS_READER_SETTINGS_FILE_VERSION     ? (1U << 22) - 1
                               : version == PRE_TWO_TONE_AA_READER_SETTINGS_FILE_VERSION       ? (1U << 23) - 1
                               : version == PRE_RULED_LINES_READER_SETTINGS_FILE_VERSION       ? (1U << 24) - 1
                               : version <= PRE_AUTO_FIT_READER_SETTINGS_FILE_VERSION          ? (1U << 25) - 1
                                                                                         : ALL_READER_SETTING_OVERRIDES;
    ok = readU32(file, overrideMask) && (overrideMask & ~validMask) == 0;
    if (version == PRE_IMAGE_GRAYSCALE_READER_SETTINGS_FILE_VERSION) {
      // Version 10 used bit 18 for the SD font; the added field moves it to bit 19.
      const bool hasSdFontOverride = (overrideMask & (1U << 18)) != 0;
      overrideMask &= ~(1U << 18);
      if (hasSdFontOverride) overrideMask |= SD_FONT_FAMILY_OVERRIDE;
    }
  }
  if (ok && version >= PRE_CHARACTER_SPACING_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.imageGrayscale);
  }
  if (ok && version >= PRE_PUBLISHER_FONTS_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.characterSpacing) &&
         snapshot.characterSpacing <= CrossPointSettings::MAX_CHARACTER_SPACING;
  }
  if (ok && version >= PRE_TEXT_DARKNESS_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.publisherFonts) && snapshot.publisherFonts <= static_cast<uint8_t>(PublisherFonts::All);
  }
  if (ok && version >= PRE_TWO_TONE_AA_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.textDarkness) && snapshot.textDarkness < textDarkness::SETTING_COUNT;
  }
  if (ok && version >= PRE_RULED_LINES_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.twoToneTextAA) && snapshot.twoToneTextAA <= 1;
  }
  if (ok && version >= PRE_WORD_HOLD_ACTION_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.ruledLines) && snapshot.ruledLines < pageBackground::SETTING_COUNT;
  }
  uint8_t wordHoldAction = CrossPointSettings::WORD_HOLD_USE_GLOBAL;
  if (ok && version >= PRE_AUTO_FIT_READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, wordHoldAction);
  }
  if (ok && version >= READER_SETTINGS_FILE_VERSION) {
    ok = readU8(file, snapshot.autoFitLineSpacing) && snapshot.autoFitLineSpacing <= 1;
  }
  file.close();
  if (!ok) {
    LOG_ERR("ERS", "Reader settings file is truncated, using defaults");
    return data;
  }

  if ((flags & READER_SETTINGS_FLAG_AUTO_PAGE_TURN) && seconds != 0) {
    data.hasAutoPageTurnInterval = true;
    data.autoPageTurnSeconds = clampAutoPageTurnIntervalSeconds(seconds);
  }
  if (flags & READER_SETTINGS_FLAG_CUSTOM) {
    // Older records owned the entire snapshot. New records only own the fields
    // the reader actually changed, so unrelated global defaults still apply.
    data.readerSettingsOverrideMask =
        version < PRE_IMAGE_GRAYSCALE_READER_SETTINGS_FILE_VERSION
            ? ALL_READER_SETTING_OVERRIDES &
                  ~(IMAGE_GRAYSCALE_OVERRIDE | CHARACTER_SPACING_OVERRIDE | PUBLISHER_FONTS_OVERRIDE |
                    TEXT_DARKNESS_OVERRIDE | TWO_TONE_TEXT_AA_OVERRIDE | RULED_LINES_OVERRIDE |
                    AUTO_FIT_LINE_SPACING_OVERRIDE)
            : overrideMask;
    data.hasCustomReaderSettings = data.readerSettingsOverrideMask != 0;
    applyReaderSettingsOverrides(data.readerSettings, snapshot, data.readerSettingsOverrideMask);
  }
  data.hasSafeModeOverride = (flags & READER_SETTINGS_FLAG_SAFE_MODE) != 0;
  if (flags & READER_SETTINGS_FLAG_RENDER_MODE) {
    data.hasRenderModeOverride = true;
    data.renderMode = normalizeRenderModeRaw(renderMode);
  }
  if (flags & READER_SETTINGS_FLAG_DICTIONARY_FONT) {
    data.dictionarySdFontFamilyName[sizeof(data.dictionarySdFontFamilyName) - 1] = '\0';
    data.hasDictionaryFontOverride = data.dictionarySdFontFamilyName[0] != '\0';
  }
  if (!data.hasDictionaryFontOverride) {
    std::strncpy(data.dictionarySdFontFamilyName, SETTINGS.dictionarySdFontFamilyName,
                 sizeof(data.dictionarySdFontFamilyName) - 1);
    data.dictionarySdFontFamilyName[sizeof(data.dictionarySdFontFamilyName) - 1] = '\0';
    data.dictionaryFontPointSize = SETTINGS.dictionaryFontPointSize;
  }
  if (wordHoldAction <= CrossPointSettings::WORD_HOLD_ASK) data.wordHoldAction = wordHoldAction;
  if (status) *status = ReadStatus::Loaded;
  return data;
}

bool saveBookReaderSettingsFile(const std::string& cachePath, const BookReaderSettingsData& data) {
  FsFile file;
  if (!Storage.openFileForWrite("ERS", cachePath + READER_SETTINGS_FILE_NAME, file)) {
    LOG_ERR("ERS", "Could not open reader settings file for write");
    return false;
  }

  uint8_t flags = 0;
  if (data.readerSettingsOverrideMask != 0) flags |= READER_SETTINGS_FLAG_CUSTOM;
  if (data.hasSafeModeOverride) flags |= READER_SETTINGS_FLAG_SAFE_MODE;
  if (data.hasAutoPageTurnInterval) flags |= READER_SETTINGS_FLAG_AUTO_PAGE_TURN;
  if (data.hasRenderModeOverride) flags |= READER_SETTINGS_FLAG_RENDER_MODE;
  if (data.hasDictionaryFontOverride && data.dictionarySdFontFamilyName[0] != '\0') {
    flags |= READER_SETTINGS_FLAG_DICTIONARY_FONT;
  }
  const uint16_t clampedSeconds = clampAutoPageTurnIntervalSeconds(data.autoPageTurnSeconds);
  EpubReaderActivity::ReaderSettingsSnapshot normalizedReaderSettings = data.readerSettings;
  normalizedReaderSettings.epubRenderMode = normalizeRenderModeRaw(data.renderMode);
  // Write the oldest version that holds this book's own choices, so that older firmware reads it: 16 without a
  // long-press choice, 17 with one, 18 with its own Auto-fit Line Spacing.
  const bool hasWordHoldOverride = data.wordHoldAction <= CrossPointSettings::WORD_HOLD_ASK;
  const bool hasAutoFitOverride = (data.readerSettingsOverrideMask & AUTO_FIT_LINE_SPACING_OVERRIDE) != 0;
  const uint8_t version = hasAutoFitOverride    ? READER_SETTINGS_FILE_VERSION
                          : hasWordHoldOverride ? PRE_AUTO_FIT_READER_SETTINGS_FILE_VERSION
                                                : PRE_WORD_HOLD_ACTION_READER_SETTINGS_FILE_VERSION;
  const bool ok =
      writeU8(file, version) && writeU8(file, flags) && writeU16(file, clampedSeconds) &&
      writeU8(file, normalizeRenderModeRaw(data.renderMode)) &&
      writeReaderSettingsSnapshot(file, normalizedReaderSettings) &&
      writeExact(file, data.dictionarySdFontFamilyName, sizeof(data.dictionarySdFontFamilyName)) &&
      writeU8(file, data.dictionaryFontPointSize) &&
      writeU32(file, data.readerSettingsOverrideMask & ALL_READER_SETTING_OVERRIDES) &&
      writeU8(file, normalizedReaderSettings.imageGrayscale ? 1 : 0) &&
      writeU8(file, std::min<uint8_t>(normalizedReaderSettings.characterSpacing,
                                      CrossPointSettings::MAX_CHARACTER_SPACING)) &&
      writeU8(file, normalizedReaderSettings.publisherFonts) &&
      writeU8(file, normalizedReaderSettings.textDarkness < textDarkness::SETTING_COUNT
                        ? normalizedReaderSettings.textDarkness
                        : 0) &&
      writeU8(file, normalizedReaderSettings.twoToneTextAA != 0) &&
      writeU8(file, normalizedReaderSettings.ruledLines < pageBackground::SETTING_COUNT
                        ? normalizedReaderSettings.ruledLines
                        : 0) &&
      (version < PRE_AUTO_FIT_READER_SETTINGS_FILE_VERSION || writeU8(file, data.wordHoldAction)) &&
      (!hasAutoFitOverride || writeU8(file, normalizedReaderSettings.autoFitLineSpacing != 0));
  file.close();
  if (!ok) {
    LOG_ERR("ERS", "Short write saving reader settings");
  }
  return ok;
}

bool saveBookRenderModeForCache(const std::string& cachePath, const uint8_t renderMode) {
  BookReaderSettingsData data = loadBookReaderSettingsFile(cachePath);
  data.hasRenderModeOverride = true;
  data.renderMode = normalizeRenderModeRaw(renderMode);
  data.readerSettings.epubRenderMode = data.renderMode;
  return saveBookReaderSettingsFile(cachePath, data);
}

bool saveSafeModeReaderSettingsForCache(const std::string& cachePath) {
  BookReaderSettingsData data = loadBookReaderSettingsFile(cachePath);
  // Safe Mode only owns its reduced layout features. Keep every other field's
  // existing override mask so inherited fonts and margins can still change.
  data.hasSafeModeOverride = true;
  data.hasRenderModeOverride = true;
  data.renderMode = normalizeRenderModeRaw(SETTINGS.epubRenderMode);
  return saveBookReaderSettingsFile(cachePath, data);
}

class ScopedReaderSettingsRestore {
 public:
  ScopedReaderSettingsRestore() { captureReaderSettings(snapshot); }
  ~ScopedReaderSettingsRestore() { applyReaderSettings(snapshot); }

 private:
  EpubReaderActivity::ReaderSettingsSnapshot snapshot;
};

// SD card folder finished books are moved into. Single source of truth for the path.
constexpr char READ_FOLDER[] = "/Read";

// True if path is inside READ_FOLDER (starts with "<READ_FOLDER>/"). Non-allocating so
// it is cheap to call from loop(), and avoids reintroducing a separate "/Read/" literal.
bool isInReadFolder(const std::string& path) {
  constexpr size_t n = sizeof(READ_FOLDER) - 1;  // excludes NUL
  return path.size() > n && path.compare(0, n, READ_FOLDER) == 0 && path[n] == '/';
}

// Relocate a finished book into /Read/, then migrate path-keyed state such as
// cache files, bookmarks, recents, and resume path.
void moveFinishedBookToReadFolder(const std::string& srcPath, const std::string& dstPath,
                                  const std::string& oldCachePath, const std::string& title,
                                  const std::string& author) {
  LOG_INF("ERS", "Moving finished epub: %s -> %s", srcPath.c_str(), dstPath.c_str());
  if (!bookkey::moveFile(srcPath, dstPath)) {
    LOG_ERR("ERS", "Failed to move finished book to '/Read' folder");
    snprintf(APP_STATE.pendingAlertTitle, sizeof(APP_STATE.pendingAlertTitle), "%s", tr(STR_MOVE_TO_READ_FAILED_TITLE));
    snprintf(APP_STATE.pendingAlertBody, sizeof(APP_STATE.pendingAlertBody), tr(STR_MOVE_TO_READ_FAILED_BODY),
             title.c_str());
    APP_STATE.pendingAlertGoHomeOnBack.store(false, std::memory_order_relaxed);
    APP_STATE.hasPendingAlert.store(true, std::memory_order_release);
    return;
  }

  BookMoveUtils::migrateMovedEpubState(srcPath, dstPath, oldCachePath, title, author,
                                       !SETTINGS.removeReadBooksFromRecents);
}

}  // namespace

EpubReaderActivity::BookReaderSettingsData EpubReaderActivity::readBookReaderSettings(const Epub& epub) {
  return loadBookReaderSettingsFile(epub.getCachePath());
}

EpubReaderActivity::BookReaderSettingsData EpubReaderActivity::readBookReaderSettingsForSupport(
    const std::string& cachePath, BookSettingsReadStatus& status) {
  return loadBookReaderSettingsFile(cachePath, &status);
}

uint8_t EpubReaderActivity::loadBookRenderMode(const std::string& filePath) {
  Epub epub(filePath, "/.crosspoint");
  epub.setupCacheDir();
  return loadBookRenderMode(epub);
}

uint8_t EpubReaderActivity::loadBookRenderMode(const Epub& epub) {
  const BookReaderSettingsData data = loadBookReaderSettingsFile(epub.getCachePath());
  return data.hasRenderModeOverride ? normalizeRenderModeRaw(data.renderMode)
                                    : static_cast<uint8_t>(EpubRenderMode::CrossInkDefault);
}

bool EpubReaderActivity::saveBookRenderMode(const std::string& filePath, const uint8_t renderMode) {
  Epub epub(filePath, "/.crosspoint");
  epub.setupCacheDir();
  return saveBookRenderModeForCache(epub.getCachePath(), renderMode);
}

bool EpubReaderActivity::resetBookReaderSettings(const std::string& filePath) {
  Epub epub(filePath, "/.crosspoint");
  const std::string settingsPath = epub.getCachePath() + READER_SETTINGS_FILE_NAME;
  if (!Storage.exists(settingsPath.c_str())) {
    return true;
  }
  if (!Storage.remove(settingsPath.c_str())) {
    LOG_ERR("ERS", "Failed to reset reader settings: %s", settingsPath.c_str());
    return false;
  }
  LOG_INF("ERS", "Reset reader settings: %s", settingsPath.c_str());
  return true;
}

float EpubReaderActivity::getCurrentBookProgressPercent() const {
  const int totalPages = section ? section->estimatedTotalPages() : 0;
  if (activeFootnotePreview || !epub || !section || totalPages == 0 || epub->getBookSize() == 0) {
    return 0.0f;
  }

  const float chapterProgress = static_cast<float>(section->currentPage) / static_cast<float>(totalPages);
  return epub->calculateProgress(currentSpineIndex, chapterProgress) * 100.0f;
}

void EpubReaderActivity::pauseReadingPaceTimer(const char* reason) {
  if (!activeFootnotePreview) {
    recordCurrentPageReadingTime(reason);
  }
  pageShownAtMs = 0UL;
  paceSampleWarmupPending = true;
}

void EpubReaderActivity::commitReadingStatsSession() {
  if (!statsTrackingActive) return;
  recordCurrentPageReadingTime("session_commit");
  readingSessionJournal.flush();
  commitReadingSession(stats, globalStats, sessionReadingSeconds, &readingSessionDates);
  sessionReadingSeconds = 0;
  readingSessionDates.reset();
  statsCheckpointRevision = 0;
}

void EpubReaderActivity::saveReadingSpeed() {
  if (!epub || unsavedReadingSpeed.pages == 0) return;
  if (!reading_speed::add(epub->getCachePath(), unsavedReadingSpeed)) LOG_ERR("ERS", "Could not save the reading speed");
  unsavedReadingSpeed = {};
}

void EpubReaderActivity::finalizeReadingStatsOnExit() {
  syncStatsTrackingState();
  commitReadingStatsSession();
  if (!epub) return;
  saveReadingSpeed();
  const uint32_t previousEstimate = stats.estimatedTimeLeftSeconds;
  refreshCachedTimeLeftEstimate();
  if (statsTrackingActive || paceDirty || pendingStatsCommit || stats.estimatedTimeLeftSeconds != previousEstimate) {
    const bool bookSaved = stats.save(epub->getCachePath());
    const bool globalSaved = !(statsTrackingActive || pendingStatsCommit) || globalStats.save();
    if (bookSaved && globalSaved) {
      pendingSync.mark(epub->getPath(), SyncPending::STATS_BIT);
    } else {
      LOG_ERR("ERS", "Could not finish saving reading history on exit");
    }
  }
}

void EpubReaderActivity::syncStatsTrackingState() {
  const bool enabled = SETTINGS.shouldTrackReadingStats() && bookStatsEnabled;
  if (enabled == statsTrackingActive) return;
  if (statsTrackingActive && !enabled && epub) {
    commitReadingStatsSession();
    pendingStatsCommit = true;
    if (stats.save(epub->getCachePath()) && globalStats.save()) {
      pendingStatsCommit = false;
    }
  }
  statsTrackingActive = enabled;
  sessionReadingSeconds = 0;
  statsCheckpointRevision = 0;
  dailyReadingSession.reset();
  readingSessionDates.reset();
  pageShownAtMs = section && !activeFootnotePreview ? millis() : 0UL;
  startDailyReadingInterval();
  armReadingPaceWarmup("stats_toggle");
}

void EpubReaderActivity::resumeReadingPaceTimer(const char*) {
  if (activeFootnotePreview) {
    pageShownAtMs = 0UL;
    return;
  }
  if (section && section->pageCount > 0 && section->currentPage >= 0 && section->currentPage < section->pageCount) {
    pageShownAtMs = millis();
    startDailyReadingInterval();
  } else {
    pageShownAtMs = 0UL;
  }
}

void EpubReaderActivity::onInputLockChanged(const bool locked) {
  if (locked) {
    clearPendingManualPageTurns();
    pauseReadingPaceTimer("quick_lock");
    // notifyInputLockChanged also visits stacked readers; only the visible
    // reader may prepare the frame main.cpp will paint the lock badge onto.
    if (activityManager.isCurrentActivity(this)) restoreStalePageBufferForInputLock();
  } else {
    resumeReadingPaceTimer("quick_lock");
  }
}

void EpubReaderActivity::onUserInput() {
#if CROSSINK_TTS
  if (readAloudScreen.off()) return;
#endif
  cancelSilentPrefetchForInput();
}

bool EpubReaderActivity::handleQuickLockUnlock(const QuickLockTrigger trigger) {
  if (trigger == QuickLockTrigger::LongMenu) {
    if (longPressMenuHandled) {
      if (mappedInput.wasReleased(MappedInputManager::Button::Confirm) ||
          !mappedInput.isPressed(MappedInputManager::Button::Confirm)) {
        longPressMenuHandled = false;
      }
      return true;
    }
    if (SETTINGS.longPressMenuAction == CrossPointSettings::LONG_MENU_QUICK_LOCK &&
        mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
        mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs()) {
      longPressMenuHandled = true;
      handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongMenu);
      return true;
    }
    return false;
  }

  if (trigger == QuickLockTrigger::LongBack) {
    if (longPressBackHandled) {
      if (mappedInput.wasReleased(MappedInputManager::Button::Back) ||
          !mappedInput.isPressed(MappedInputManager::Button::Back)) {
        longPressBackHandled = false;
      }
      return true;
    }
    if (SETTINGS.longPressBackAction == CrossPointSettings::LONG_MENU_QUICK_LOCK &&
        mappedInput.isPressed(MappedInputManager::Button::Back) &&
        mappedInput.getHeldTime() >= ReaderUtils::backHoldMs()) {
      longPressBackHandled = true;
      mappedInput.suppressNextBackRelease();
      handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, QuickLockTrigger::LongBack);
      return true;
    }
    return false;
  }

  return false;
}

void EpubReaderActivity::armReadingPaceWarmup(const char*) { paceSampleWarmupPending = true; }

namespace {
// The words on the page for the reading speed, from the laid-out text in RAM. 0 for a page with a table or a script
// written without spaces.
uint32_t readingSpeedWords(const Page& page) {
  ReadingSpeedWordCounter counter;
  const bool complete = page.forEachTextLine(
      [](const PageTextLine& line, void* context) {
        if (line.isTableText) return false;
        auto& words = *static_cast<ReadingSpeedWordCounter*>(context);
        words.beginLine();
        const auto& block = *line.block;
        for (uint16_t i = 0; i < block.wordCount(); ++i) {
          if (block.wordHidden(i)) continue;
          const char* text = block.wordText(i);
          const auto* cursor = reinterpret_cast<const uint8_t*>(text);
          bool blank = *cursor != 0;
          while (*cursor) {
            const uint32_t cp = utf8NextCodepoint(&cursor);
            if (readingSpeedUnspacedScript(cp)) return false;
            blank &= cp <= ' ' || cp == 0x00A0 || (cp >= 0x2000 && cp <= 0x200A) || cp == 0x202F;
          }
          words.addPiece((i > 0 && block.wordHasSpaceBefore(i)) || blank, utf8ContainsLookupCharacter(text),
                         block.wordEndsWithInsertedHyphen(i));
        }
        return true;
      },
      &counter);
  return complete ? counter.words() : 0;
}
}  // namespace

bool EpubReaderActivity::forwardPageReadElapsed(uint32_t& seconds, const char*) const {
  seconds = 0;
  if (activeFootnotePreview || pageShownAtMs == 0UL) {
    return false;
  }

  const unsigned long elapsedMs = millis() - pageShownAtMs;
  if (elapsedMs < MIN_READING_STATS_PAGE_MS) {
    return false;
  }

  seconds = static_cast<uint32_t>(elapsedMs / 1000UL);
  return true;
}

bool EpubReaderActivity::currentPageReadingSecondsForStats(uint32_t& seconds, const char* source) const {
  seconds = 0;
  if (activeFootnotePreview || !statsTrackingActive || pageShownAtMs == 0UL) {
    return false;
  }

  return readingStatsIntervalSeconds(millis(), pageShownAtMs, SETTINGS.getReadingIdleTimeThresholdSeconds(), seconds);
}

void EpubReaderActivity::recordCurrentPageReadingTime(const char* source, const bool deferStorage) {
  // Shortcuts can reach this without a lock; rendering/page turns already hold it.
  std::optional<RenderLock> statsLock;
  if (!RenderLock::heldByCurrentTask()) statsLock.emplace(*this);
  // An unrendered turn must never overwrite the preceding accepted interval.
  flushDeferredReadingStats(!deferStorage);
  if (activeFootnotePreview) {
    pageShownAtMs = 0UL;
    return;
  }
  uint32_t seconds = 0;
  if (currentPageReadingSecondsForStats(seconds, source)) {
    sessionReadingSeconds = sessionReadingSeconds > UINT32_MAX - seconds ? UINT32_MAX : sessionReadingSeconds + seconds;
    ReadingStatsDateTime end;
    getCurrentLocalDailyReadingDateTime(end);
    readingSessionDates.accept(end, SETTINGS.clockUtcOffsetQ, seconds);
    deferredReadingStats = {end, seconds, SETTINGS.clockUtcOffsetQ};
    if (!deferStorage) flushDeferredReadingStats();
  }
  pageShownAtMs = 0UL;
}

void EpubReaderActivity::checkpointReadingStatsWhenIdle() {
  const uint32_t now = millis();
  RenderLock lock(RenderLock::Mode::Try);
  if (!lock.ownsLock() || mappedInput.hasPendingActivity() || pendingManualPageTurns.hasPending() ||
      deferredReadingStats.seconds != 0) {
    statsSaveDelay.defer(now);
    return;
  }
  if (!statsSaveDelay.ready(now) || (pageShownAtMs != 0 && uint32_t(now - pageShownAtMs) < 1000)) return;
  statsSaveDelay.defer(now);  // Failed writes retry at most once per quiet second.
  if (!readingSessionJournal.checkpointIfDue()) LOG_ERR("SessionStats", "Reading session checkpoint deferred");
  // A captured press during the journal write gets priority over the next file.
  if (mappedInput.hasPendingActivity()) {
    statsSaveDelay.defer(millis());
    return;
  }
  if (epub && readingSessionJournal.revision() != statsCheckpointRevision &&
      saveReadingSessionCheckpoint(stats, globalStats, sessionReadingSeconds, &readingSessionDates,
                                   epub->getCachePath())) {
    statsCheckpointRevision = readingSessionJournal.revision();
  }
  if (!DailyReadingStats::checkpointIfDue()) LOG_ERR("DailyStats", "Reading counters checkpoint deferred");
}

void EpubReaderActivity::flushDeferredReadingStats(const bool allowCheckpoint) {
  if (deferredReadingStats.seconds == 0) return;
  const auto interval = deferredReadingStats;
  deferredReadingStats = {};
  const unsigned long startedAt = millis();
  if (epub && !readingSessionJournal.accept(epub->getPath().c_str(), interval.end, interval.utcOffset, interval.seconds,
                                            allowCheckpoint)) {
    LOG_ERR("SessionStats", "Reading session checkpoint deferred");
  }
  if (allowCheckpoint && epub && readingSessionJournal.revision() != statsCheckpointRevision &&
      saveReadingSessionCheckpoint(stats, globalStats, sessionReadingSeconds, &readingSessionDates,
                                   epub->getCachePath())) {
    statsCheckpointRevision = readingSessionJournal.revision();
  }
  if (!dailyReadingSession.accept(interval.end, interval.utcOffset, interval.seconds, sessionReadingSeconds,
                                  allowCheckpoint)) {
    LOG_ERR("DailyStats", "Cannot record accepted reading interval");
  }
  const unsigned long duration = millis() - startedAt;
  if (duration >= 20) LOG_DBG("SessionStats", "Reading stats storage took %lu ms", duration);
}

void EpubReaderActivity::recordForwardPagePaceSample(uint32_t seconds, const char* source) {
  if (paceSampleWarmupPending) {
    paceSampleWarmupPending = false;
    return;
  }

  if (seconds < MIN_READING_PACE_SAMPLE_SECONDS) {
    return;
  }

  const uint32_t maxReadingPaceSampleSeconds = SETTINGS.getReadingIdleTimeThresholdSeconds();
  if (seconds > maxReadingPaceSampleSeconds) {
    return;
  }

  if (sessionPaceSampleCount < UINT16_MAX && sessionPaceSampleSeconds <= UINT32_MAX - static_cast<uint32_t>(seconds)) {
    sessionPaceSampleSeconds += seconds;
    sessionPaceSampleCount++;
  }

  stats.recordForwardPageRead(seconds);
  const uint32_t paceMillis = ReadingPace::estimateMillis(sessionStartPaceMillis, sessionStartPaceSampleCount,
                                                          sessionPaceSampleSeconds, sessionPaceSampleCount);
  // Persist the same gradual estimate the status bar uses, including short sessions.
  if (paceMillis > 0) stats.setAverageForwardPageMillis(paceMillis);
  paceDirty = true;
}

bool EpubReaderActivity::getTimeLeftPaceSeconds(float& avgSeconds, const char*& source, uint16_t& sampleCount) const {
  const uint32_t millis = ReadingPace::estimateMillis(sessionStartPaceMillis, sessionStartPaceSampleCount,
                                                      sessionPaceSampleSeconds, sessionPaceSampleCount);
  avgSeconds = static_cast<float>(millis) / 1000.0f;
  sampleCount = sessionPaceSampleCount > 0 ? sessionPaceSampleCount : sessionStartPaceSampleCount;
  source = millis == 0 ? "none" : sessionPaceSampleCount == 0 ? "stored_pace" : "blended_session_pace";
  return millis > 0;
}

void EpubReaderActivity::refreshBookPageEstimate() {
  if (!epub || !section || activeFootnotePreview) return;
  const size_t previous = currentSpineIndex > 0 ? epub->getCumulativeSpineItemSize(currentSpineIndex - 1) : 0;
  const size_t cumulative = epub->getCumulativeSpineItemSize(currentSpineIndex);
  if (cumulative <= previous) return;
  bookPageEstimate.observe(currentSpineIndex, static_cast<uint32_t>(cumulative - previous),
                           section->estimatedTotalPages(), section->pageCount, section->currentPage,
                           !section->isBuilding() && !section->isPartial());
}

bool EpubReaderActivity::estimateRemainingTimeLeftPages(const bool bookEstimate, float& remainingPages) const {
  remainingPages = 0.0f;
  const int totalPages = section ? section->estimatedTotalPages() : 0;
  if (!epub || !section || totalPages == 0) {
    return false;
  }

  if (!bookEstimate) {
    int groupedCurrentPage = section->currentPage + 1;
    int groupedPageCount = totalPages;
    float groupedProgress = 0.0f;
    bool groupedEstimated = false;
    resolveChapterGroupPageProgress(groupedCurrentPage, groupedPageCount, groupedProgress, groupedEstimated);
    const int remainingChapterPages = groupedPageCount - groupedCurrentPage;
    if (remainingChapterPages <= 0) {
      return false;
    }
    remainingPages = static_cast<float>(remainingChapterPages);
  } else {
    const size_t bookSize = epub->getBookSize();
    if (bookSize == 0) {
      return false;
    }

    const size_t prevChapterSize = currentSpineIndex >= 1 ? epub->getCumulativeSpineItemSize(currentSpineIndex - 1) : 0;
    if (prevChapterSize >= bookSize) {
      return false;
    }
    if (currentSpineIndex == epub->getSpineItemsCount() - 1 && !section->isBuilding() && !section->isPartial()) {
      remainingPages = static_cast<float>(std::max(0, totalPages - section->currentPage));
    } else {
      remainingPages =
          bookPageEstimate.remainingPages(bookSize - prevChapterSize, section->currentPage, section->pageCount);
    }
  }

  return remainingPages > 0.0f;
}

void EpubReaderActivity::refreshStableTextProgress() {
  hasStableTextPosition = false;
  if (!epub || !section || activeFootnotePreview || section->currentPage < 0 || !epub->hasStablePageNumbers()) {
    pendingStableReadSeconds = 0;
    return;
  }
  uint32_t textLength = 0;
  const auto offset = section->getReferenceTextOffsetForPage(section->currentPage, textLength);
  hasStableTextPosition = offset && epub->resolveReferenceTextProgress(currentSpineIndex, *offset, textLength,
                                                                       stableTextPosition, stableTextTotal);
  stableTextSpine = currentSpineIndex;
  stableTextPage = section->currentPage;
  if (pendingStableReadSeconds > 0 && hasStableTextPosition && currentSpineIndex == pendingStableReadSpine &&
      section->currentPage == pendingStableReadPage) {
    stableReadingPace.record(pendingStableReadSeconds, stableTextPosition - pendingStableReadStart);
  }
  pendingStableReadSeconds = 0;
}

bool EpubReaderActivity::estimateTimeLeftSeconds(const bool bookEstimate, uint32_t& seconds) const {
  seconds = 0;
  // Both distance and pace use the manifest's source units. Incremental layout,
  // font size and the number of screenfuls in a chapter cannot change this ETA.
  if (bookEstimate && hasStableTextPosition && !activeFootnotePreview && section &&
      stableTextSpine == currentSpineIndex && stableTextPage == section->currentPage) {
    if (stableReadingPace.estimate(stableTextTotal - stableTextPosition, seconds)) {
      lastBookTimeLeftSeconds = seconds;
      return true;
    }
    // Reopening starts text-pace learning again. Keep the previous estimate
    // visible until it is ready instead of repeatedly showing Calculating.
    if (lastBookTimeLeftSeconds > 0) {
      seconds = lastBookTimeLeftSeconds;
      return true;
    }
  }
  float paceSeconds = 0;
  const char* paceSource = "none";
  uint16_t paceSampleCount = 0;
  float remainingPages = 0;
  if (getTimeLeftPaceSeconds(paceSeconds, paceSource, paceSampleCount) &&
      estimateRemainingTimeLeftPages(bookEstimate, remainingPages)) {
    const double estimate = static_cast<double>(remainingPages) * paceSeconds;
    seconds = estimate >= UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(estimate + 0.5);
  }
  if (bookEstimate) {
    if (seconds > 0)
      lastBookTimeLeftSeconds = seconds;
    else
      seconds = lastBookTimeLeftSeconds;
  }
  return seconds > 0;
}

bool EpubReaderActivity::formatTimeLeftLabel(char* buf, const size_t len, const bool bookEstimate) const {
  if (!buf || len == 0) {
    return false;
  }
  uint32_t seconds = 0;
  if (estimateTimeLeftSeconds(bookEstimate, seconds)) {
    formatCompactReadingDuration(seconds, buf, len);
    return true;
  }

  float paceSeconds = 0;
  const char* paceSource = "none";
  uint16_t paceSampleCount = 0;
  if ((bookEstimate && hasStableTextPosition) || !getTimeLeftPaceSeconds(paceSeconds, paceSource, paceSampleCount) ||
      (bookEstimate && bookPageEstimate.pagesPerByte() <= 0)) {
    float remainingPages = 0.0f;
    if (!estimateRemainingTimeLeftPages(bookEstimate, remainingPages) &&
        !(bookEstimate && section && section->pageCount > 0)) {
      return false;
    }
    snprintf(buf, len, "%s", tr(STR_TIME_LEFT_CALCULATING));
    return true;
  }

  return false;
}

void EpubReaderActivity::refreshCachedTimeLeftEstimate() {
  uint32_t seconds = 0;
  stats.estimatedTimeLeftSeconds = (!stats.isCompleted && estimateTimeLeftSeconds(true, seconds)) ? seconds : 0;
}

// The stats screen can edit dates/completion using a preview copy that includes
// current-session time, so keep live counters in memory and import only edits.
void EpubReaderActivity::applyBookStatsEditsFromDisk() {
  if (epub) {
    importBookStatsEdits(stats, BookReadingStats::load(epub->getCachePath()));
  }

  const GlobalReadingStats diskGlobalStats = GlobalReadingStats::load();
  globalStats.completedBooks = diskGlobalStats.completedBooks;
}

void EpubReaderActivity::handleBookStatsReturn(const bool returnToReaderMenu) {
  applyBookStatsEditsFromDisk();
  completionPromptShown = stats.isCompleted;
  if (stats.isCompleted && SETTINGS.moveFinishedToReadFolder && epub && !isInReadFolder(epub->getPath())) {
    pendingReadFolderMove = true;
  } else if (!stats.isCompleted) {
    pendingReadFolderMove = false;
  }
  resumeReadingPaceTimer("book_stats_return");
  // Sync Reading Stats from the stats screen replaces the reader right after this.
  if (returnToReaderMenu && !activityManager.hasDeferredReplace()) {
    openReaderMenu();
  } else {
    requestUpdate();
  }
}

void EpubReaderActivity::initializeCompletionPromptTrigger() {
  completionTriggerSpineIndex = -1;
  completionTriggerSpineProgress = 1.0f;
  completionPromptQueued = false;
  completionPromptShown = stats.isCompleted;
  completionTriggerSeenBelow = false;
  completionTriggerCrossed = false;
  lastAtOrPastCompletionTrigger = false;

  if (!epub) {
    return;
  }

  const size_t bookSize = epub->getBookSize();
  const int spineCount = epub->getSpineItemsCount();
  if (bookSize == 0 || spineCount <= 0) {
    return;
  }

  int locationSpineIndex = 0;
  float locationSpineProgress = 0.0f;
  if (epub->resolveLocationPercentToSpineProgress(99, locationSpineIndex, locationSpineProgress)) {
    completionTriggerSpineIndex = locationSpineIndex;
    completionTriggerSpineProgress = locationSpineProgress;
    return;
  }

  size_t targetSize = (bookSize / 100) * 99 + (bookSize % 100) * 99 / 100;
  if (targetSize >= bookSize) {
    targetSize = bookSize - 1;
  }

  const int targetSpineIndex =
      findSpineForSize(spineCount, targetSize, [this](int index) { return epub->getCumulativeSpineItemSize(index); });
  const size_t prevCumulative = targetSpineIndex > 0 ? epub->getCumulativeSpineItemSize(targetSpineIndex - 1) : 0;

  const size_t cumulative = epub->getCumulativeSpineItemSize(targetSpineIndex);
  const size_t spineSize = (cumulative > prevCumulative) ? (cumulative - prevCumulative) : 0;

  completionTriggerSpineIndex = targetSpineIndex;
  completionTriggerSpineProgress =
      (spineSize == 0) ? 0.0f : static_cast<float>(targetSize - prevCumulative) / static_cast<float>(spineSize);

  if (completionTriggerSpineProgress < 0.0f) {
    completionTriggerSpineProgress = 0.0f;
  } else if (completionTriggerSpineProgress > 1.0f) {
    completionTriggerSpineProgress = 1.0f;
  }
}

bool EpubReaderActivity::isAtOrPastCompletionTrigger() const {
  const int totalPages = section ? section->estimatedTotalPages() : 0;
  if (!epub || !section || totalPages == 0 || completionTriggerSpineIndex < 0) {
    return false;
  }

  if (currentSpineIndex > completionTriggerSpineIndex) {
    return true;
  }
  if (currentSpineIndex < completionTriggerSpineIndex) {
    return false;
  }

  const float chapterProgress = static_cast<float>(section->currentPage) / static_cast<float>(totalPages);
  return chapterProgress >= completionTriggerSpineProgress;
}

bool EpubReaderActivity::shouldQueueCompletionPromptOnChapterExit() const {
  if (completionPromptShown || completionPromptQueued || stats.isCompleted || activeFootnotePreview ||
      !pendingFootnotePreviewAnchor.empty() || !completionTriggerCrossed || !epub || !section ||
      section->pageCount == 0 || completionTriggerSpineIndex < 0 || section->isBuilding() || section->isPartial()) {
    return false;
  }

  if (currentSpineIndex != completionTriggerSpineIndex) {
    return false;
  }

  return section->currentPage >= section->pageCount - 1;
}

void EpubReaderActivity::queueCompletionPromptIfNeeded() {
  if (completionPromptShown || completionPromptQueued || stats.isCompleted || activeFootnotePreview ||
      !pendingFootnotePreviewAnchor.empty()) {
    return;
  }

  const bool atOrPastTrigger = isAtOrPastCompletionTrigger();

  if (!atOrPastTrigger) {
    completionTriggerSeenBelow = true;
  }

  if (completionTriggerSeenBelow && !lastAtOrPastCompletionTrigger && atOrPastTrigger) {
    completionTriggerCrossed = true;
  }

  lastAtOrPastCompletionTrigger = atOrPastTrigger;
}

void EpubReaderActivity::captureGlobalReaderSettings() {
  captureReaderSettings(globalReaderSettingsBeforeBook);
  restoreGlobalReaderSettingsOnExit = true;
}

void EpubReaderActivity::restoreGlobalReaderSettings() {
  if (!restoreGlobalReaderSettingsOnExit) {
    return;
  }
  // Home/sleep can discard the stack without the Settings result callback.
  // SETTINGS already contains the edited globals while the book is suspended.
  if (bookReaderSettingsSuspendedForGlobalEdit) {
    captureReaderSettings(globalReaderSettingsBeforeBook);
    bookReaderSettingsSuspendedForGlobalEdit = false;
  }
  applyReaderSettings(globalReaderSettingsBeforeBook);
  restoreGlobalReaderSettingsOnExit = false;
}

void EpubReaderActivity::loadBookReaderSettings() {
  bookHasCustomReaderSettings = false;
  bookHasAutoPageTurnInterval = false;
  lastAutoPageTurnIntervalSeconds = DEFAULT_AUTO_PAGE_TURN_INTERVAL_S;

  if (!epub) {
    return;
  }

  const auto& data = initialBookReaderSettings;
  bookHasCustomReaderSettings = data.hasCustomReaderSettings;
  bookHasAutoPageTurnInterval = data.hasAutoPageTurnInterval;
  bookHasRenderModeOverride = data.hasRenderModeOverride;
  lastAutoPageTurnIntervalSeconds =
      data.hasAutoPageTurnInterval ? data.autoPageTurnSeconds : DEFAULT_AUTO_PAGE_TURN_INTERVAL_S;
  if (data.hasCustomReaderSettings) {
    applyReaderSettings(data.readerSettings);
  }
  if (data.hasSafeModeOverride) {
    applySafeModeReaderSettings();
  }
  SETTINGS.epubRenderMode = data.hasRenderModeOverride ? normalizeRenderModeRaw(data.renderMode)
                                                       : static_cast<uint8_t>(EpubRenderMode::CrossInkDefault);
  captureReaderSettings(initialBookReaderSettings.readerSettings);
}

bool EpubReaderActivity::saveCurrentBookReaderSettings() {
  if (!epub) {
    return false;
  }

  ReaderSettingsSnapshot currentSettings;
  captureReaderSettings(currentSettings);
  const uint32_t editedMask = changedReaderSettingsMask(currentSettings, initialBookReaderSettings.readerSettings);
  const bool renderModeEdited =
      currentSettings.epubRenderMode != initialBookReaderSettings.readerSettings.epubRenderMode;
  if (editedMask == 0 && !renderModeEdited) {
    return true;
  }

  if (section && section->isBuilding()) {
    // The incremental parser and section writer keep SD handles open. Release
    // them before reader_settings.bin is read/written; the build reopens both
    // lazily on its next chunk.
    section->releaseBuildFile();
  }

  BookReaderSettingsData data = loadBookReaderSettingsFile(epub->getCachePath());
  const bool keepSafeMode = initialBookReaderSettings.hasSafeModeOverride &&
                            (editedMask & SAFE_MODE_SETTING_OVERRIDES) == 0 && !renderModeEdited;
  const uint32_t priorMask = data.readerSettingsOverrideMask;
  const ReaderSettingsSnapshot priorSettings = data.readerSettings;
  if (initialBookReaderSettings.hasSafeModeOverride && !keepSafeMode) {
    // Leaving Safe Mode restores its other temporary values from this book's
    // saved choices, or from global settings when the book does not own them.
    for (size_t i = 0; i < READER_SETTING_FIELDS.size(); ++i) {
      const uint32_t bit = 1U << i;
      if ((SAFE_MODE_SETTING_OVERRIDES & bit) && !(editedMask & bit)) {
        const auto field = READER_SETTING_FIELDS[i];
        currentSettings.*field = (priorMask & bit) ? priorSettings.*field : globalReaderSettingsBeforeBook.*field;
      }
    }
    SETTINGS.embeddedStyle = currentSettings.embeddedStyle;
    SETTINGS.focusReadingEnabled = currentSettings.focusReadingEnabled;
    SETTINGS.guideReadingEnabled = currentSettings.guideReadingEnabled;
  }
  data.readerSettings = currentSettings;
  data.readerSettingsOverrideMask =
      (priorMask & ~editedMask) |
      (changedReaderSettingsMask(currentSettings, globalReaderSettingsBeforeBook) & editedMask);
  if (keepSafeMode) {
    // Save the underlying choices, not Safe Mode's temporary values.
    applyReaderSettingsOverrides(data.readerSettings, priorSettings, priorMask & SAFE_MODE_SETTING_OVERRIDES);
  }
  data.hasCustomReaderSettings = data.readerSettingsOverrideMask != 0;
  data.hasSafeModeOverride = keepSafeMode;
  data.hasAutoPageTurnInterval = bookHasAutoPageTurnInterval;
  data.autoPageTurnSeconds = lastAutoPageTurnIntervalSeconds;
  data.hasRenderModeOverride = currentSettings.epubRenderMode != static_cast<uint8_t>(EpubRenderMode::CrossInkDefault);
  data.renderMode = currentSettings.epubRenderMode;
  if (!saveBookReaderSettingsFile(epub->getCachePath(), data)) return false;

  bookHasCustomReaderSettings = data.hasCustomReaderSettings;
  bookHasRenderModeOverride = data.hasRenderModeOverride;
  initialBookReaderSettings.hasAutoPageTurnInterval = bookHasAutoPageTurnInterval;
  initialBookReaderSettings.autoPageTurnSeconds = lastAutoPageTurnIntervalSeconds;
  initialBookReaderSettings.hasCustomReaderSettings = data.hasCustomReaderSettings;
  initialBookReaderSettings.readerSettingsOverrideMask = data.readerSettingsOverrideMask;
  initialBookReaderSettings.hasSafeModeOverride = data.hasSafeModeOverride;
  initialBookReaderSettings.hasRenderModeOverride = data.hasRenderModeOverride;
  initialBookReaderSettings.renderMode = data.renderMode;
  initialBookReaderSettings.readerSettings = currentSettings;
  return true;
}

// The book's own reader settings become the defaults, and the book follows the defaults again (its render mode, auto
// page turn, dictionary font and word hold action stay its own).
bool EpubReaderActivity::promoteBookReaderSettingsToGlobal() {
  if (!epub || !restoreGlobalReaderSettingsOnExit || bookReaderSettingsSuspendedForGlobalEdit ||
      !saveCurrentBookReaderSettings()) {
    return false;
  }
  if (section && section->isBuilding()) section->releaseBuildFile();
  BookReaderSettingsData data = loadBookReaderSettingsFile(epub->getCachePath());
  if (!data.hasCustomReaderSettings) return false;

  // The saved mask holds the reader's own choices, also in Safe Mode.
  const ReaderSettingsSnapshot previousGlobals = globalReaderSettingsBeforeBook;
  applyReaderSettingsOverrides(globalReaderSettingsBeforeBook, data.readerSettings, data.readerSettingsOverrideMask);
  if (!saveGlobalSettingsPreservingBookOverrides()) {
    globalReaderSettingsBeforeBook = previousGlobals;
    return false;
  }

  // The book's copy goes only once the defaults are on the card; if that fails it stays and this can be tried again.
  data.readerSettingsOverrideMask = 0;
  data.hasCustomReaderSettings = false;
  if (!saveBookReaderSettingsFile(epub->getCachePath(), data)) return false;
  initialBookReaderSettings.readerSettingsOverrideMask = 0;
  initialBookReaderSettings.hasCustomReaderSettings = false;
  captureReaderSettings(initialBookReaderSettings.readerSettings);
  bookHasCustomReaderSettings = false;
  return true;
}

void EpubReaderActivity::saveDictionaryFontForBook(const char* familyName, const uint8_t pointSize) {
  if (!epub) return;

  if (section && section->isBuilding()) {
    section->releaseBuildFile();
  }

  BookReaderSettingsData data = loadBookReaderSettingsFile(epub->getCachePath());
  if (familyName && familyName[0] != '\0') {
    std::strncpy(data.dictionarySdFontFamilyName, familyName, sizeof(data.dictionarySdFontFamilyName) - 1);
    data.dictionarySdFontFamilyName[sizeof(data.dictionarySdFontFamilyName) - 1] = '\0';
    data.hasDictionaryFontOverride = true;
  } else {
    data.dictionarySdFontFamilyName[0] = '\0';
    data.hasDictionaryFontOverride = false;
    data.dictionaryFontPointSize = 0;
  }
  if (data.hasDictionaryFontOverride) data.dictionaryFontPointSize = pointSize;
  saveBookReaderSettingsFile(epub->getCachePath(), data);
}

void EpubReaderActivity::persistReaderSdFontSettings() {
  const uint32_t mask = initialBookReaderSettings.readerSettingsOverrideMask;
  bool globalChanged = false;
  if (!(mask & (1U << 1)) && globalReaderSettingsBeforeBook.readerFontPointSize != SETTINGS.readerFontPointSize) {
    globalReaderSettingsBeforeBook.readerFontPointSize = SETTINGS.readerFontPointSize;
    globalChanged = true;
  }
  if (!(mask & SD_FONT_FAMILY_OVERRIDE) &&
      std::strcmp(globalReaderSettingsBeforeBook.sdFontFamilyName, SETTINGS.sdFontFamilyName) != 0) {
    std::strncpy(globalReaderSettingsBeforeBook.sdFontFamilyName, SETTINGS.sdFontFamilyName,
                 sizeof(globalReaderSettingsBeforeBook.sdFontFamilyName) - 1);
    globalReaderSettingsBeforeBook.sdFontFamilyName[sizeof(globalReaderSettingsBeforeBook.sdFontFamilyName) - 1] = '\0';
    globalChanged = true;
  }
  if (globalChanged && !saveGlobalSettingsPreservingBookOverrides()) return;
  if (mask & READER_FONT_OVERRIDES) {
    saveCurrentBookReaderSettings();
  } else if (globalChanged) {
    captureReaderSettings(initialBookReaderSettings.readerSettings);
  }
}

bool EpubReaderActivity::saveGlobalSettingsPreservingBookOverrides() {
  if (!restoreGlobalReaderSettingsOnExit || bookReaderSettingsSuspendedForGlobalEdit) {
    return SETTINGS.saveToFile();
  }

  ReaderSettingsSnapshot activeReaderSettings;
  captureReaderSettings(activeReaderSettings);
  applyReaderSettings(globalReaderSettingsBeforeBook);
  const bool saved = SETTINGS.saveToFile();
  applyReaderSettings(activeReaderSettings);
  return saved;
}

bool EpubReaderActivity::beginGlobalSettingsEdit() {
  if (bookReaderSettingsSuspendedForGlobalEdit || !restoreGlobalReaderSettingsOnExit) {
    return false;
  }
  captureReaderSettings(suspendedBookReaderSettings);
  applyReaderSettings(globalReaderSettingsBeforeBook);
  bookReaderSettingsSuspendedForGlobalEdit = true;
  return true;
}

void EpubReaderActivity::endGlobalSettingsEdit() {
  uint32_t effectiveChanges = 0;
  const bool restoreBookFont = bookReaderSettingsSuspendedForGlobalEdit;
  if (restoreBookFont) {
    // Global Settings is editing SETTINGS while the book-specific reader values
    // are suspended. Retain every edited reader default before restoring this
    // book, otherwise the stale snapshot is written back on a later save or
    // when the reader exits.
    captureReaderSettings(globalReaderSettingsBeforeBook);
    // Only fields this book actually owns need the pre-edit snapshot restored,
    // so its own look survives an unrelated global edit. A book that just
    // inherits the global font has nothing of its own to protect there, and
    // restoring the whole snapshot would revert the edit the user just made
    // for the rest of this reading session. Render mode is tracked separately
    // (a build fallback can set it without hasCustomReaderSettings), so it is
    // restored on its own whenever this book owns it.
    ReaderSettingsSnapshot effectiveSettings = globalReaderSettingsBeforeBook;
    applyReaderSettingsOverrides(effectiveSettings, suspendedBookReaderSettings,
                                 initialBookReaderSettings.readerSettingsOverrideMask);
    applyReaderSettings(effectiveSettings);
    if (initialBookReaderSettings.hasSafeModeOverride) {
      applySafeModeReaderSettings();
    }
    if (bookHasRenderModeOverride) {
      SETTINGS.epubRenderMode = normalizeRenderModeRaw(suspendedBookReaderSettings.epubRenderMode);
    }
    captureReaderSettings(initialBookReaderSettings.readerSettings);
    effectiveChanges = changedReaderSettingsMask(initialBookReaderSettings.readerSettings, suspendedBookReaderSettings);
    if ((initialBookReaderSettings.readerSettings.ruledLines != 0) == (suspendedBookReaderSettings.ruledLines != 0))
      effectiveChanges &= ~RULED_LINES_OVERRIDE;
    bookReaderSettingsSuspendedForGlobalEdit = false;
  }

  RenderLock lock(*this);
  // The global font picker may have unloaded this book's SD font even when
  // its override kept the effective font setting unchanged.
  if (restoreBookFont) ensureReaderSdFontLoaded(renderer, epub.get());
  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);
  const ReaderViewportLayout layout = computeReaderViewportLayout(
      renderer, automaticPageTurnActive, activeFootnotePreview || !pendingFootnotePreviewAnchor.empty());
  // Reflow only when this book's effective layout changed. Its per-book fields
  // stay protected, while inherited global fields and status-bar space update.
  if (section && ((effectiveChanges & READER_LAYOUT_SETTING_OVERRIDES) || layout.viewportWidth != buildViewportWidth ||
                  layout.viewportHeight != buildViewportHeight)) {
    const bool statusBarOnly = !(effectiveChanges & READER_LAYOUT_SETTING_OVERRIDES) &&
                               layout.viewportWidth == buildViewportWidth && !activeFootnotePreview;
    if (statusBarOnly) {
      if (!pendingRelayoutReposition &&
          (statusBarRelayoutSpine != currentSpineIndex || statusBarRelayoutPage != section->currentPage))
        statusBarRelayoutOffset.reset();
      if (!statusBarRelayoutOffset)
        statusBarRelayoutOffset = section->getVisibleTextOffsetForPage(section->currentPage);
      statusBarRelayoutSpine = currentSpineIndex;
      statusBarRelayoutPage = section->currentPage;
    }
    prepareCurrentSectionForRelayout(statusBarOnly);
    section.reset();
  }
}

bool EpubReaderActivity::saveReaderOptionsForBook(void* ctx) {
  if (!ctx) return false;
  auto& reader = *static_cast<EpubReaderActivity*>(ctx);
  reader.saveCurrentBookReaderSettings();
  return reader.bookHasCustomReaderSettings;
}

void EpubReaderActivity::saveDictionaryFontForBookReader(void* ctx, const char* familyName, const uint8_t pointSize) {
  if (!ctx) return;
  static_cast<EpubReaderActivity*>(ctx)->saveDictionaryFontForBook(familyName, pointSize);
}

void EpubReaderActivity::persistReaderSdFontSettingsForBook(void* ctx) {
  if (!ctx) return;
  static_cast<EpubReaderActivity*>(ctx)->persistReaderSdFontSettings();
}

void EpubReaderActivity::saveGlobalSettingsForBookReader(void* ctx) {
  if (!ctx) {
    return;
  }
  static_cast<EpubReaderActivity*>(ctx)->saveGlobalSettingsPreservingBookOverrides();
}

void EpubReaderActivity::beginGlobalSettingsEditForBookReader(void* ctx) {
  if (!ctx) {
    return;
  }
  static_cast<EpubReaderActivity*>(ctx)->beginGlobalSettingsEdit();
}

void EpubReaderActivity::endGlobalSettingsEditForBookReader(void* ctx) {
  if (!ctx) {
    return;
  }
  static_cast<EpubReaderActivity*>(ctx)->endGlobalSettingsEdit();
}

bool EpubReaderActivity::usesMenuButtonOrientation() const {
  return quickActionsPopup.isActive() || (epub && currentSpineIndex >= epub->getSpineItemsCount() &&
                                          endOfBookMenuActive.load(std::memory_order_relaxed));
}

void EpubReaderActivity::onEnter() {
  Activity::onEnter();
#if CROSSINK_TTS
  readAloudBook = this;
#endif
  pageLoadRetryCount = 0;
  touchReaderDrawerState = initialReaderDrawerState(mappedInput.hasTouchHardware());

  MemoryBudget::logEpubHeapPools("reader enter");

  // epub is a required collaborator: ReaderActivity dereferences it before handing it
  // over, and onExit() unconditionally tears down the setup below. Returning early here
  // instead would leave reader mode and the bookmark/clipping stores unbalanced.
  captureGlobalReaderSettings();
  loadBookReaderSettings();
  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);
  showOpeningFeedback();
  epub->setupCacheDir();
  {
    GfxRenderer::FrameBufferLoan loan(renderer);
    epub->ensureOptimizerImageIndex();
  }
  showOpeningFeedback();
  sdFontSystem.setSettingsPersistenceCallback(persistReaderSdFontSettingsForBook, this);
  ensureReaderSdFontLoaded(renderer, epub.get());
  showOpeningFeedback();
  ImageBlock::clearSessionRenderFailures();
  ImageBlock::setExtractor(
      epub.get(),
      [](void* context, const char* source, const char* destination) {
        return static_cast<Epub*>(context)->extractItemToFile(source, destination);
      },
      [](void* context, const char* source, const int width, const int height, const char* destination) {
        return static_cast<Epub*>(context)->seedOptimizerImageCache(source, width, height, destination);
      },
      [](void* context, const char* source, size_t& size) {
        return static_cast<Epub*>(context)->readItemToPsram(source, size);
      });

  // Activate reader-specific front button mapping (if configured).
  mappedInput.setReaderMode(true);

  BookmarkSync::applyIncoming(epub);  // what the last sync brought
  BOOKMARKS.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub");
  CLIPPINGS.loadForBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), "epub");
  showOpeningFeedback();

  uint16_t restartPageBuildSpine = UINT16_MAX;
  uint16_t restartPageBuildTarget = 0;
  bool resumeAutoPageTurnAfterRestart = false;
  const bool resumePageBuildAfterRestart = consumeSilentRestartReaderPageBuild(
      epub->getPath(), restartPageBuildSpine, restartPageBuildTarget, resumeAutoPageTurnAfterRestart);

  bool progressLoaded = false;
  bool progressUnreadable = false;
  if (APP_STATE.pendingBookmarkSpine != UINT16_MAX && APP_STATE.pendingBookmarkProgress >= 0.0f) {
    // Resume from a bookmark selected on the Home screen
    currentSpineIndex = APP_STATE.pendingBookmarkSpine;
    pendingSpineProgress = APP_STATE.pendingBookmarkProgress;
    pendingParagraphIndex = APP_STATE.pendingBookmarkParagraphIndex;
    pendingClippingIndex = APP_STATE.pendingClippingIndex;
    pendingPercentJump = true;
    cachedSpineIndex = currentSpineIndex;

    // Clear the pending jump
    APP_STATE.pendingBookmarkSpine = UINT16_MAX;
    APP_STATE.pendingBookmarkProgress = -1.0f;
    APP_STATE.pendingBookmarkParagraphIndex = UINT16_MAX;
    APP_STATE.pendingClippingIndex = UINT16_MAX;
    APP_STATE.saveToFile();
  } else {
    EpubReaderUtils::Progress progress;
    const auto read = EpubReaderUtils::readProgressPath(epub->getCachePath() + "/progress.bin", progress);
    progressUnreadable = read == EpubReaderUtils::ProgressRead::Unreadable;
    if (read == EpubReaderUtils::ProgressRead::Loaded) {
      progressLoaded = true;
      currentSpineIndex = progress.spineIndex;
      nextPageNumber = progress.pageNumber;
      cachedSpineIndex = currentSpineIndex;
      if (progress.hasPageCount) {
        cachedChapterPageNumber = progress.pageNumber;
        cachedChapterTotalPageCount = progress.pageCount;
      }
      if (progress.hasVisibleTextOffset) {
        cachedVisibleTextOffset = progress.visibleTextOffset;
        cachedOffsetCountsImageText = progress.offsetCountsImageText;
        // A content position may come from another device whose page count does not
        // match this layout.  Let the section builder resolve it before showing a page.
        pendingRelayoutReposition = true;
      }
    }
  }
  // Only a first open follows the guide; a saved position in spine 0 is intentional.
  if (!progressLoaded && currentSpineIndex == 0 && !pendingPercentJump) {
    int textSpineIndex = epub->getSpineIndexForTextReference();
    if (textSpineIndex != 0) {
      currentSpineIndex = textSpineIndex;
    }
  }
  if (progressUnreadable) {
    LOG_ERR("ERS", "Saved position unreadable: kept until the reader moves");
    progressSaveDebouncer.protectFallback(static_cast<uint32_t>(currentSpineIndex) << 16);
  }
  if (progressLoaded) {
    openedSpine = currentSpineIndex;
    openedPage = nextPageNumber;
  }
  coverPageAvailable = epub->hasCoverImage();
  // A first open starts on the virtual cover page; a forward turn shows the page chosen above.
  if (coverPageAvailable && !progressLoaded && !pendingPercentJump && !resumePageBuildAfterRestart) {
    onCoverPage = true;
    coverReturnSpine = currentSpineIndex;
    coverReturnPage = 0;
  }

  if (resumePageBuildAfterRestart) {
    if (static_cast<int>(restartPageBuildSpine) < epub->getSpineItemsCount()) {
      currentSpineIndex = restartPageBuildSpine;
      nextPageNumber = restartPageBuildTarget;
      cachedSpineIndex = currentSpineIndex;
      pendingPageJump = restartPageBuildTarget;
      pendingPercentJump = false;
      pendingParagraphIndex = UINT16_MAX;
      pendingClippingIndex = UINT16_MAX;
      lowMemoryPartialRestartAttempted = true;
      LOG_INF("ERS", "Resuming low-memory partial build after silent restart: spine=%u target=%u",
              restartPageBuildSpine, restartPageBuildTarget);
      if (resumeAutoPageTurnAfterRestart) {
        const uint16_t seconds = getAutoPageTurnIntervalSeconds();
        lastPageTurnTime = millis();
        pageTurnDuration = static_cast<unsigned long>(seconds) * 1000UL;
        automaticPageTurnActive = true;
        LOG_INF("ERS", "Restored Auto Page Turn after silent restart: interval=%u", seconds);
      }
    } else {
      LOG_ERR("ERS", "Ignoring invalid low-memory partial restart target: spine=%u target=%u", restartPageBuildSpine,
              restartPageBuildTarget);
    }
  }

  // Look up a kept remote position now, before the first page renders: a
  // binary-matching id may need the book's bytes, and the render task must not
  // be reading the EPUB meanwhile. Nothing kept costs one failed file open.
  {
    KeptPosition::Offer offer;
    if (KeptPosition::find(epub->getPath(), offer)) {
      keptOffer = makeUniqueNoThrow<KeptPosition::Offer>(std::move(offer));
      if (!keptOffer) LOG_ERR("ERS", "OOM: kept position offer");
    }
  }

  loadLinkStack();

  // Load reading stats and record session start time.
  // Session count and reading time are committed on exit, or when tracking is
  // turned off, once thresholds are met.
  stats = BookReadingStats::load(epub->getCachePath());
  lastBookTimeLeftSeconds = stats.isCompleted ? 0 : stats.estimatedTimeLeftSeconds;
  sessionStartPaceMillis = stats.averageForwardPageMillis();
  sessionStartPaceSampleCount = stats.paceSampleCount;
  bookStatsEnabled = BookStatsTracking::isBookEnabled(epub->getCachePath());
  statsTrackingActive = SETTINGS.shouldTrackReadingStats() && bookStatsEnabled;
  paceDirty = false;
  pendingStatsCommit = false;
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  const uint32_t cumulativeAvgSeconds =
      stats.totalPagesTurned > 0 ? stats.totalReadingSeconds / stats.totalPagesTurned : 0;
  LOG_DBG("ERS",
          "Reading stats loaded: totalReadingSeconds=%lu totalPagesTurned=%lu avg=%u samples=%u cumulativeAvg=%lu",
          static_cast<unsigned long>(stats.totalReadingSeconds), static_cast<unsigned long>(stats.totalPagesTurned),
          stats.avgSecondsPerForwardPage, stats.paceSampleCount, static_cast<unsigned long>(cumulativeAvgSeconds));
#endif
  armReadingPaceWarmup("reader_open");
  sessionReadingSeconds = 0;
  statsCheckpointRevision = 0;
  dailyReadingSession.reset();
  readingSessionDates.reset();

  globalStats = GlobalReadingStats::load();

  reading_companions::beginSession(getCurrentBookPath(), getCurrentBookTitle());

  initializeCompletionPromptTrigger();

  // Save current epub as last opened epub and add to recent books
  APP_STATE.openEpubPath = epub->getPath();
  APP_STATE.saveToFile();
  const RecentBook::CoverState coverState =
      epub->hasCoverImage() ? RecentBook::CoverState::Unknown : RecentBook::CoverState::Missing;
  // Looks for every recent book on the card and writes the list: after the first page where the RAM allows it.
  recentBookUpdatePending = !skipRecentBookUpdateOnEntry;
  if (!cover_worker::enabled()) flushRecentBookUpdate();

  showOpeningFeedback();
  // The Library / Today / Carousel cover, made now if missing: before the first page is laid out the heap has its
  // largest blocks, which the X3 rarely has on those screens. The X4 Pro / Plus leave it to the background task (a big
  // cover took 26 s on the Plus before the first page).
  cover_cache::logRam("reader", "open");
  if (coverState != RecentBook::CoverState::Missing && !cover_worker::enabled()) {
    cover_cache::make(epub->getPath(), epub->getThumbBmpPath(), renderer, "reader", epub.get());
  }
  // Trigger first update
  requestUpdate();
}

void EpubReaderActivity::flushRecentBookUpdate() {
  if (!recentBookUpdatePending || !epub) return;
  recentBookUpdatePending = false;
  const bool hasCover = epub->hasCoverImage();
  RECENT_BOOKS.addOrUpdateBook(epub->getPath(), epub->getTitle(), epub->getAuthor(),
                               hasCover ? epub->getThumbBmpPath() : "",
                               hasCover ? RecentBook::CoverState::Unknown : RecentBook::CoverState::Missing);
}

void EpubReaderActivity::onExit() {
  flushRecentBookUpdate();
#if CROSSINK_TTS
  // However the book closes, the screen-off mode ends and gives the light back.
  if (readAloudScreen.turnOn()) Frontlight.setOn(true);
  if (readAloudBook == this) readAloudBook = nullptr;
  // Leaving the book is what ends reading aloud. stop() only waits for the speech tasks, which never take the
  // render lock.
  readAloud.stop();
#endif
  sdFontSystem.setContentSizeScales({512, 192});
  sdFontSystem.setSettingsPersistenceCallback(nullptr, nullptr);
  // Drop the scalable-family catalog retained during reading. The active font
  // and its PSRAM face lifetime remain managed by SdCardFontSystem.
  sdFontSystem.releaseRegistry();
  clearPendingManualPageTurns(/*requestRecoveryRedraw=*/false);
  mappedInput.setReaderTouchscreenOverride(false);

  // The image callbacks hold the Epub as a raw context pointer.
  ImageBlock::setExtractor(nullptr, nullptr, nullptr);
  releaseGrayscaleStripScratch(true);
  ImageBlock::releaseSessionPixelCache();

  // SD-font caches live in the renderer singleton and can fragment the Home heap.
  // Release every rebuildable cache, including fonts used before the current one.
  if (auto* fontCache = renderer.getFontCacheManager()) {
    fontCache->releaseSdFontCaches();
  }
  MemoryBudget::logEpubHeapPools("reader exit after caches");
  Activity::onExit();

  // Deactivate reader-specific front button mapping.
  mappedInput.setReaderMode(false);

  if (!saveReadingProgress()) {
    LOG_ERR("ERS", "Failed to flush debounced reader progress on exit");
  }
  pluginEvents.exit(getCurrentBookPath(), getScreenshotInfo().progressPercent);

  // Reset orientation back to portrait for the rest of the UI
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);

  APP_STATE.readerActivityLoadCount = 0;
  APP_STATE.saveToFile();

  if (epub) {
    const bool atEndOfBook = currentSpineIndex > 0 && currentSpineIndex >= epub->getSpineItemsCount();
    pendingReadFolderMove = confirmReadFolderMove(pendingReadFolderMove, stats.isCompleted, atEndOfBook,
                                                  [this] { return setBookCompleted(true); });
  }

  finalizeReadingStatsOnExit();

  // Independent of the reading-stats tracking setting - that only controls
  // CrossInk's own reading-stats feature, not Pokemon crediting. Flushes any
  // not-yet-checkpointed credited minutes so a normal exit loses nothing.
  reading_companions::flushOnExit(millis());
  flushPendingSyncMark();  // before a Read-folder move below renames the entry

  BOOKMARKS.unload();
  CLIPPINGS.unload();
#if CROSSINK_SCALABLE_FONTS
  bookFontSystem.close();
#endif
  section.reset();
  if (epub && !saveLinkStack()) {
    LOG_ERR("ERS", "Failed to save link return stack on exit");
  }

  std::string closedPath = epub ? epub->getPath() : std::string{};
  if (pendingReadFolderMove && epub) {
    const std::string srcPath = epub->getPath();
    const std::string oldCachePath = epub->getCachePath();
    const std::string title = epub->getTitle();
    const std::string author = epub->getAuthor();
    const std::string dstPath = BookMoveUtils::buildReadFolderDestination(srcPath);
    epub.reset();  // release the Epub (and any open handles) before renaming on the SD card
    moveFinishedBookToReadFolder(srcPath, dstPath, oldCachePath, title, author);
    if (!Storage.exists(srcPath.c_str())) closedPath = dstPath;
  } else {
    epub.reset();
  }
  if (!closedPath.empty()) autosync::bookClosed(closedPath);

  restoreGlobalReaderSettings();
}

void EpubReaderActivity::openReaderMenu() {
  flushRecentBookUpdate();  // the screens behind the menu read the list
  clearPendingManualPageTurns();
  int chapterPage = 0;
  int chapterPageCount = 0;
  bool chapterPageCountEstimated = false;
  int totalPages = 0;
  float bookProgress = 0.0f;
  uint16_t bmSpine;
  float bmProgress = 0.0f;
  int bookmarkPageCount = 1;
  uint32_t stableCurrentPage = 0;
  uint32_t stablePageCount = 0;
  bool isBookCompleted;
  bool previewActive = false;
  bool canZoomImage = false;
  // Only the button menu has a book header to show it in.
  const bool showChapterTitle = !mappedInput.hasTouchHardware();
  std::string chapterTitle;
  {
    // Serialize EPUB metadata/file access with the render task.
    RenderLock lock(*this);
    previewActive = activeFootnotePreview;
    totalPages = section ? section->estimatedTotalPages() : 0;
    chapterPageCount = totalPages;
    chapterPage = section ? section->currentPage + 1 : 0;
    chapterPageCountEstimated = section && (section->isBuilding() || section->isPartial());
    if (section && !previewActive) {
      float chapterProgress = 0.0f;
      resolveChapterGroupPageProgress(chapterPage, chapterPageCount, chapterProgress, chapterPageCountEstimated);
    }
    bmSpine = static_cast<uint16_t>(currentSpineIndex);
    bmProgress = (section && totalPages > 0) ? static_cast<float>(section->currentPage) / totalPages : 0.0f;
    bookmarkPageCount = totalPages > 0 ? totalPages : 1;
    const float sectionProgress =
        (section && totalPages > 0) ? static_cast<float>(section->currentPage) / totalPages : 0.0f;
    if (!previewActive && epub) {
      stablePageCount = epub->getReferencePageCount();
      stableCurrentPage = stablePageCount > 0 ? 1 : 0;
      uint32_t resolvedPageCount = 0;
      epub->resolveReferencePage(currentSpineIndex, sectionProgress, stableCurrentPage, resolvedPageCount);
    }
    canZoomImage = zoomTargetAt() != nullptr;
    isBookCompleted = stats.isCompleted;
    bookProgress = getCurrentBookProgressPercent();
    if (showChapterTitle && !previewActive) chapterTitle = currentChapterTitle();
  }
  pauseReadingPaceTimer("reader_menu");
  const BookReaderSettingsData bookSettings = loadBookReaderSettingsFile(epub->getCachePath());
  std::unique_ptr<EpubReaderPreviewModel> buttonPreviewModel;
#if CROSSINK_APP_READER_SAMPLE_PREVIEW
  // Owned for the menu lifetime: too large for the task stack, but under 3 KiB
  // instead of a captured book page plus its larger preview model.
  buttonPreviewModel = makeUniqueNoThrow<EpubReaderPreviewModel>();
  if (!buttonPreviewModel || !buttonPreviewModel->captureParagraph(READER_PREVIEW_PARAGRAPH)) {
    LOG_ERR("ERDM", "Could not prepare sample reader preview");
    buttonPreviewModel.reset();
  }
#endif
  auto menuActivity = makeUniqueNoThrow<EpubReaderDrawerActivity>(
      renderer, mappedInput, epub,
#if CROSSINK_APP_CAP_TOUCH
      touchReaderPreviewModel.get(),
#else
      nullptr,
#endif
      bookProgress, static_cast<uint32_t>(chapterPage), static_cast<uint32_t>(chapterPageCount),
      chapterPageCountEstimated, !previewActive && !currentPageFootnotes.empty(),
      !previewActive && Dictionary::exists(epub->getCachePath().c_str()), !BOOKMARKS.getBookmarks().empty(),
      CLIPPINGS.hasClippings(), !previewActive && BOOKMARKS.hasBookmarkForPage(bmSpine, bmProgress, bookmarkPageCount),
      isBookCompleted,
      (SETTINGS.topReaderStatusBar.contains(ReaderStatusBarItem::TimeLeftBook) ||
       SETTINGS.topReaderStatusBar.contains(ReaderStatusBarItem::TimeLeftChapter) ||
       SETTINGS.bottomReaderStatusBar.contains(ReaderStatusBarItem::TimeLeftBook) ||
       SETTINGS.bottomReaderStatusBar.contains(ReaderStatusBarItem::TimeLeftChapter)),
      SETTINGS.shouldTrackReadingStats(), bookStatsEnabled, stableCurrentPage, stablePageCount,
      getAutoPageTurnIntervalSeconds(), automaticPageTurnActive, saveReaderOptionsForBook, this,
      saveGlobalSettingsForBookReader, this, beginGlobalSettingsEditForBookReader, this,
      endGlobalSettingsEditForBookReader, this, bookSettings.dictionarySdFontFamilyName,
      bookSettings.dictionaryFontPointSize, bookSettings.hasDictionaryFontOverride, saveDictionaryFontForBookReader,
      this, touchReaderDrawerState, std::move(buttonPreviewModel), bookHasCustomReaderSettings);
  if (!menuActivity) {
    LOG_ERR("ERS", "Could not allocate reader drawer");
    resumeReadingPaceTimer("reader_menu_oom");
    requestUpdate();
    return;
  }
  menuActivity->setBookWordHoldAction(bookSettings.wordHoldAction, [](void* context, const uint8_t action) {
    auto& reader = *static_cast<EpubReaderActivity*>(context);
    if (reader.section && reader.section->isBuilding()) reader.section->releaseBuildFile();
    const auto& cachePath = reader.epub->getCachePath();
    auto data = loadBookReaderSettingsFile(cachePath);
    data.wordHoldAction = action;
    return saveBookReaderSettingsFile(cachePath, data);
  });
  menuActivity->setChapterTitle(std::move(chapterTitle));
  menuActivity->setCanZoomImage(canZoomImage);
#if CROSSINK_TTS
  menuActivity->setReadAloudFollowing(!readAloud.active() || readAloud.following());
#endif
#if CROSSINK_SCALABLE_FONTS
  menuActivity->setPublisherBodyFontProbe(
      [](void* context) -> uint32_t {
        auto* reader = static_cast<EpubReaderActivity*>(context);
        return reader->section && !reader->activeFootnotePreview ? reader->section->publisherBodyFontFamily() : 0;
      },
      this);
#endif
  startActivityForResult(std::move(menuActivity), [this](const ActivityResult& result) {
#if !CROSSINK_APP_CAP_TOUCH
    const auto heapAfterMenu = MemoryBudget::snapshot();
    LOG_DBG("ERDM", "Button drawer returned: free=%u maxAlloc=%u", heapAfterMenu.freeHeap, heapAfterMenu.maxAllocHeap);
#endif
    if (const auto* chapter = std::get_if<ChapterResult>(&result.data)) {
      touchReaderDrawerState = chapter->drawerState;
      applyOrientation(chapter->orientation);
      if (chapter->settingsChanged) {
        ensureReaderSdFontLoaded(renderer, epub.get());
        RenderLock lock(*this);
        prepareCurrentSectionForRelayout();
        section.reset();
      }
      {
        RenderLock lock(*this);
        clearFootnotePreviewState();
        currentSpineIndex = chapter->spineIndex;
        pendingAnchor = chapter->anchor;
        nextPageNumber = 0;
        section.reset();
      }
      armReadingPaceWarmup("chapter_jump");
      pauseReadingPaceTimer("chapter_jump");
      requestUpdate();
      return;
    }
    if (const auto* clipping = std::get_if<ClippingJumpResult>(&result.data)) {
      applyOrientation(clipping->orientation);
      if (clipping->settingsChanged) {
        ensureReaderSdFontLoaded(renderer, epub.get());
        RenderLock lock(*this);
        prepareCurrentSectionForRelayout();
        section.reset();  // Force re-layout with changed reader settings
      }
      handleClippingJump(*clipping);
      requestUpdate();
      return;
    }

    // Always apply orientation change even if the menu was cancelled
    const auto* menu = std::get_if<MenuResult>(&result.data);
    if (menu == nullptr) {
      resumeReadingPaceTimer("reader_menu_return");
      requestUpdate();
      return;
    }
    touchReaderDrawerState =
        menu->reopenDrawer ? menu->drawerState : initialReaderDrawerState(mappedInput.hasTouchHardware());
    applyOrientation(menu->orientation);
    if (menu->settingsChanged && hasReaderSettingsChange(menu->changeMask, ReaderSettingsChangeMask::Relayout)) {
      ensureReaderSdFontLoaded(renderer, epub.get());
      RenderLock lock(*this);
      prepareCurrentSectionForRelayout();
      section.reset();  // Force re-layout with changed reader settings
    }
    resumeReadingPaceTimer("reader_menu_return");
    if (!result.isCancelled) {
      if (menu->action == static_cast<int>(EpubReaderMenuAction::GO_TO_PERCENT) && menu->drawerValue >= 0) {
        // The touch drawer's Percent pane reports centipercent (see EpubReaderDrawerActivity::percent).
        jumpToPercent(static_cast<float>(menu->drawerValue) / 100.0f);
        return;
      }
      if (menu->action == static_cast<int>(EpubReaderMenuAction::GO_TO_STABLE_PAGE) && menu->drawerPage > 0) {
        jumpToStablePage(menu->drawerPage);
        return;
      }
      if (menu->action == static_cast<int>(EpubReaderMenuAction::AUTO_PAGE_TURN) && menu->drawerValue >= 0) {
        setAutoPageTurnIntervalSeconds(static_cast<uint16_t>(menu->drawerValue));
        return;
      }
      const auto action = static_cast<EpubReaderMenuAction>(menu->action);
      const bool returnToReaderMenu = menu->reopenDrawer;
      if (action == EpubReaderMenuAction::SYNC || action == EpubReaderMenuAction::NEARBY_POSITION_SYNC ||
          action == EpubReaderMenuAction::SEND_NEARBY_BOOK) {
        PendingOverlayResume resume;
        resume.origin = PendingOverlayOrigin::Reader;
        resume.overlay = PendingOverlayType::ReaderDrawer;
        resume.tab = static_cast<uint8_t>(menu->drawerState.tab);
        resume.pane = static_cast<uint8_t>(menu->drawerState.pane);
        resume.selectedIndex = menu->drawerState.selectedIndex;
        resume.scrollPosition = menu->drawerState.pane == ReaderDrawerPane::Root
                                    ? menu->drawerState.rootTopIndex[static_cast<size_t>(menu->drawerState.tab)]
                                    : menu->drawerState.paneTopIndex;
        resume.bookPath = epub->getPath();
        onReaderMenuConfirm(action, returnToReaderMenu, &resume);
      } else {
        onReaderMenuConfirm(action, returnToReaderMenu);
      }
      if (menu->reopenDrawer &&
          (action == EpubReaderMenuAction::BOOKMARK_TOGGLE || action == EpubReaderMenuAction::TOGGLE_COMPLETED ||
           action == EpubReaderMenuAction::RESET_READING_PACE ||
           action == EpubReaderMenuAction::TOGGLE_BOOK_STATS_TRACKING)) {
        openReaderMenu();
      }
    }
  });
}

void EpubReaderActivity::showBuildPopup() {
  if (!buildPopupPending || !renderer.hasFrameBuffer()) return;
#if CROSSINK_TTS
  if (readAloudScreen.off()) return;
#endif
  // drawPopup() already refreshes the panel with a FAST waveform.
  openingFeedback.showIndexing(renderer);
  pagesUntilFullRefresh = 1;
  buildPopupPending = false;
}

void EpubReaderActivity::invalidatePageBufferAfterBuild(const uint32_t loansBefore) {
  if (renderer.frameBufferLoanCount() == loansBefore) return;
#if CROSSINK_TTS
  if (readAloudScreen.off()) return;  // nothing shows the buffer until the page is drawn whole again
#endif
  pageBufferStale.store(true, std::memory_order_relaxed);
  // This runs under RenderLock. Recompose in RAM before releasing it: global
  // badges, sleep overlays and dictionary selection can reuse the frame before
  // a deferred render is dispatched. The panel already holds this same page.
  if (restoreCurrentPageBufferAfterSilentIndex()) {
    pageBufferStale.store(false, std::memory_order_relaxed);
  } else {
    // A storage failure must not expose the returned white frame to overlays.
    renderer.clearScreen(ReaderUtils::readerBackgroundColor());
    GUI.drawPopup(renderer, tr(STR_PAGE_LOAD_ERROR));
    requestUpdate();
  }
}

void EpubReaderActivity::restoreStalePageBufferForInputLock() {
  if (!pageBufferStale.load(std::memory_order_relaxed)) return;
  // Outside RenderLock: consume the pending recovery render before main.cpp
  // snapshots and refreshes the badge. A failed recovery already has an error
  // frame from invalidatePageBufferAfterBuild(), rather than blank storage.
  (void)requestUpdateAndWait();
  {
    RenderLock lock(*this);
    // A render can return after scheduling another SD/page-load retry. It may
    // have cleared the buffer without composing anything the badge can reuse.
    if (pageBufferStale.load(std::memory_order_relaxed)) {
      renderer.clearScreen(ReaderUtils::readerBackgroundColor());
      GUI.drawPopup(renderer, tr(STR_PAGE_LOAD_ERROR));
    }
  }
  pauseReadingPaceTimer("quick_lock");
}

bool EpubReaderActivity::renderQuickActionsPopup() {
  return !pageBufferStale.load(std::memory_order_relaxed) && quickActionsPopup.processRender(renderer, mappedInput);
}

bool EpubReaderActivity::backgroundBuildCanUsePageBuffer() const {
  // Drawers are child activities and suspend this loop. In-reader popups and
  // toast region restores paint in place and must retain their composed base.
#if CROSSINK_TTS
  if (readAloudScreen.off()) return true;  // nothing is painted: a toast waiting must not hold up the chapter
#endif
  return !pageBufferStale.load(std::memory_order_relaxed) && !quickActionsPopup.isActive() && !pendingRenderModeToast &&
         !pendingSafeModeToast && !pendingFontDamagedToast;
}

bool EpubReaderActivity::finishesChapterWhileIdle() const {
  if (activeFootnotePreview || automaticPageTurnActive || lastRenderCompleteMs == 0) return false;
#if CROSSINK_TTS
  // Speech needs the CPU; the window keeps enough pages ahead of it.
  if (READ_ALOUD.isActive() && !READ_ALOUD.isPaused()) return false;
#endif
  const unsigned long stoodMs = millis() - lastRenderCompleteMs;
  return stoodMs >= FINISH_CHAPTER_IDLE_MS && stoodMs < FINISH_CHAPTER_MAX_MS;
}

bool EpubReaderActivity::backgroundSectionBuildHasHeap() {
  auto heap = MemoryBudget::snapshot();
  if (backgroundBuildMemoryGuard.shouldReclaim(heap)) {
    // Both callers hold RenderLock, between layout ticks. Drop only rebuildable
    // pixel/decompression caches and inactive SD fonts, never the active font's
    // advance tables, section/parser state, page buffer, or durable SD caches.
    const auto before = heap;
    ImageBlock::releaseSessionPixelCache();
    if (auto* fontCache = renderer.getFontCacheManager()) {
      fontCache->releaseInactiveSdFontCaches(activeSectionFontId != 0 ? activeSectionFontId
                                                                      : SETTINGS.getReaderFontId());
    }
    heap = MemoryBudget::snapshot();
    LOG_DBG("ERS", "Background pressure reclaim: free=%u->%u maxAlloc=%u->%u", before.freeHeap, heap.freeHeap,
            before.maxAllocHeap, heap.maxAllocHeap);
  }
  if (BackgroundBuildMemoryGuard::hasHeap(heap)) {
    backgroundBuildPausedForLowMemory = false;
    return true;
  }

  if (!backgroundBuildPausedForLowMemory) {
    LOG_DBG("ERS", "Pausing background section build: low heap (free=%u, maxAlloc=%u, need %u/%u)", heap.freeHeap,
            heap.maxAllocHeap, MemoryBudget::EPUB_TEXT_LAYOUT_MIN_FREE, MemoryBudget::EPUB_TEXT_LAYOUT_MIN_MAX_ALLOC);
  }
  backgroundBuildPausedForLowMemory = true;
  return false;
}

void EpubReaderActivity::idlePrewarmNextPage() {
  RenderLock lock(*this, RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;

#if CROSSINK_SCALABLE_FONTS
  const int ttfFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
  if (auto* manager = renderer.getFontCacheManager(); manager && manager->isScalableFont(ttfFontId)) {
    idlePrewarmTtf(ttfFontId, *manager);
#if CROSSINK_PAGE_AHEAD
    if (idleTtfOffset > 1) drawNextPageAhead();  // the next page's glyphs are ready
#endif
    return;
  }
#endif

#if CROSSINK_PAGE_AHEAD
  if (section && section->isBuilding()) {
    drawNextPageAhead();  // a long chapter is laid out a few pages ahead of the reader and waits there
    return;
  }
#endif
  if (!section || section->isBuilding() || activeFootnotePreview || automaticPageTurnActive ||
      !renderer.hasFrameBuffer() || lastRenderCompleteMs == 0 ||
      (millis() - lastRenderCompleteMs) < IDLE_SD_FONT_PREWARM_DELAY_MS) {
    return;
  }

  const int renderFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
  const int nextPage = section->currentPage + 1;
  if (nextPage >= section->pageCount) {
    return;
  }

  const auto heap = MemoryBudget::snapshot();
  const bool fontPrewarmDue = renderer.isSdCardFont(renderFontId) &&
                              !(idlePrewarmSpine == currentSpineIndex && idlePrewarmPage == section->currentPage &&
                                idlePrewarmFontId == renderFontId) &&
                              MemoryBudget::hasHeap(heap, IDLE_SD_FONT_PREWARM_MIN_FREE,
                                                    IDLE_SD_FONT_PREWARM_MIN_MAX_ALLOC);
  // Read the next page ahead too, so the next turn draws without an SD read. The page then stays
  // in RAM between turns: in PSRAM where there is some (X4 Pro, Plus: CROSSINK_EXTMEM_MALLOC_BYTES),
  // and on readers without it (X3/X4) only with internal RAM to spare.
  const auto psram = MemoryBudget::psramSnapshot();
  const bool pageReadAheadDue =
      !section->isPartial() && !section->hasPrefetchedPage(nextPage) &&
      !(idleReadAheadSpine == currentSpineIndex && idleReadAheadPage == section->currentPage) &&
      (psram.totalHeap > 0 ? psram.freeHeap >= IDLE_PAGE_READ_AHEAD_MIN_FREE_PSRAM
                           : MemoryBudget::hasHeap(heap, IDLE_PAGE_READ_AHEAD_MIN_FREE_NO_PSRAM,
                                                   IDLE_PAGE_READ_AHEAD_MIN_MAX_ALLOC_NO_PSRAM));
  const bool hadReadAhead = section->hasPrefetchedPage(nextPage);
  if (!fontPrewarmDue && !pageReadAheadDue) {
#if CROSSINK_PAGE_AHEAD
    drawNextPageAhead();
#endif
    return;
  }

  // The scan loads one serialized page and may grow persistent SD-font mini buffers. Keep it
  // behind both free-heap and contiguous-block gates, and run it once per visible page/font.
  if (fontPrewarmDue) {
    idlePrewarmSpine = currentSpineIndex;
    idlePrewarmPage = section->currentPage;
    idlePrewarmFontId = renderFontId;
  }
  if (pageReadAheadDue) {
    idleReadAheadSpine = currentSpineIndex;
    idleReadAheadPage = section->currentPage;
  }

  const unsigned long loadStartedAt = millis();
  auto page = section->loadPage(nextPage);
  if (!page) {
    LOG_DBG("ERS", "Idle next-page read skipped: failed to load spine=%d page=%d", currentSpineIndex, nextPage);
    return;
  }
  const unsigned long loadMs = millis() - loadStartedAt;

  if (fontPrewarmDue) {
    if (auto* fcm = renderer.getFontCacheManager()) {
      const unsigned long startedAt = millis();
      auto scope = fcm->createPrewarmScope();
      page->renderText(renderer, renderFontId, 0, 0);
      scope.endScanAndPrewarm();
      LOG_DBG("ERS", "Idle SD font prewarm: spine=%d page=%d in %lums", currentSpineIndex, nextPage,
              millis() - startedAt);
    } else {
      LOG_DBG("ERS", "Idle SD font prewarm skipped: no font cache manager");
    }
  }

  if (pageReadAheadDue || hadReadAhead) {
    section->keepPrefetchedPage(nextPage, std::move(page));
    LOG_DBG("ERS", "Next page read ahead: spine=%d page=%d in %lums", currentSpineIndex, nextPage, loadMs);
  }
}

#if CROSSINK_PAGE_AHEAD
#if !CROSSINK_GRAY_PAIR
#error "CROSSINK_PAGE_AHEAD draws both gray planes at once: turn it off together with CROSSINK_GRAY_PAIR"
#endif
PageAhead::Key EpubReaderActivity::pageAheadKey(const int page) const {
  PageAhead::Key key;
  key.section = section.get();
  key.spine = currentSpineIndex;
  key.page = page;
  key.layout = section->layoutSignature();
  key.font = shownPageLayout.font;
  key.left = shownPageLayout.left;
  key.top = shownPageLayout.top;
  key.orientation = static_cast<uint8_t>(renderer.getOrientation());
  key.textDarkness = SETTINGS.textDarkness;
  key.background = ReaderUtils::readerBackgroundColor();
  key.inverted = renderer.isDisplayInverted();
  key.foregroundBlack = ReaderUtils::readerForegroundBlack();
  return key;
}

void EpubReaderActivity::drawNextPageAhead() {
  // Called with RenderLock held and the page on screen for a while. One step a call, so the lock is free between them:
  // the page and room for its planes, its glyphs, its text, both gray planes. A key stops a plane between two lines of
  // text; a page that is done or refused costs a comparison from then on.
  if (!section || sectionBuildWantsTick() || activeFootnotePreview || automaticPageTurnActive || onCoverPage ||
      !renderer.hasFrameBuffer() || pageBufferStale.load(std::memory_order_relaxed) || shownPageLayout.font == 0 ||
      lastRenderCompleteMs == 0 || (millis() - lastRenderCompleteMs) < IDLE_SD_FONT_PREWARM_DELAY_MS) {
    return;
  }
#if CROSSINK_TTS
  // Every sentence's highlight repaints the page and drops the one drawn ahead: it would be drawn again and again
  // while the voice needs the CPU.
  if (READ_ALOUD.isActive() && !READ_ALOUD.isPaused()) return;
#endif
  // A turn moves on before its render runs: the page drawn for it must still be here then.
  if (shownPageLayout.spine != currentSpineIndex || shownPageLayout.page != section->currentPage) return;
  const int nextPage = section->currentPage + 1;
  // Ruled lines look at the ink already in the frame, so they cannot be drawn elsewhere.
  if (nextPage >= section->pageCount || pageBackground::enabled(SETTINGS.ruledLines)) return;
  const auto key = pageAheadKey(nextPage);
  // Only a turn that shows gray at once can use gray planes; a cleanup turn draws its own.
  const bool gray = shownPageLayout.gray && pagesUntilFullRefresh > 1;
  auto step = pageAhead.nextStep(key, gray);
  if (step == PageAhead::Step::Settled) return;
  const auto inputPending = [](void* context) {
#ifndef SIMULATOR
    if (InputWake::hasPendingEdge() || InputWake::hasPendingButtons()) return true;
#else
    if (PageAhead::simulatedKey()) return true;
#endif
    return static_cast<EpubReaderActivity*>(context)->mappedInput.hasPendingActivity();
  };
  if (inputPending(this)) return;

  auto* fcm = renderer.getFontCacheManager();
  const auto giveUp = [&] {
#if CROSSINK_PAGE_AHEAD_CHECK
    const auto heap = MemoryBudget::snapshot();
    LOG_INF("AHEAD", "Page %d not drawn ahead: refused in step %u (internal free=%u max=%u)", nextPage,
            static_cast<unsigned>(step), heap.freeHeap, heap.maxAllocHeap);
#endif
    pageAhead.refuse(key, gray);
    if (pageAheadPage) section->keepPrefetchedPage(nextPage, std::move(pageAheadPage));
  };
  if (step == PageAhead::Step::Prepare || !pageAheadPage) {
    const size_t planeBytes = static_cast<size_t>(renderer.getDisplayWidthBytes()) * renderer.getDisplayHeight();
    pageAheadPage = section->loadPage(nextPage);
    if (!pageAheadPage || !fcm || pageAheadPage->hasImages() || planeBytes != renderer.getBufferSize() ||
        !pageAhead.prepare(key, gray, pageAheadPage->hasText(), planeBytes)) {
      giveUp();
    }
    return;
  }

  const unsigned long startedAt = millis();
  const HalPowerManager::Lock fullSpeed;
  const GfxRenderer::TextDarknessScope darkness(renderer, SETTINGS.textDarkness);
  const auto drawText = [&] {
    return pageAheadPage->renderText(renderer, key.font, key.left, key.top, key.foregroundBlack, inputPending, this);
  };
  if (step == PageAhead::Step::Glyphs && renderer.isSdCardFont(key.font) &&
      !MemoryBudget::hasHeap(MemoryBudget::snapshot(), IDLE_SD_FONT_PREWARM_MIN_FREE,
                             IDLE_SD_FONT_PREWARM_MIN_MAX_ALLOC)) {
    giveUp();
    return;
  }
  auto glyphs = fcm->createPrewarmScope();
  if (!drawText()) return;
  // Reads what is missing from the card in the Glyphs step only: later steps find it in RAM.
  if (!glyphs.endScanAndPrewarm()) {
    giveUp();
    return;
  }
  if (step != PageAhead::Step::Glyphs) {
    if (inputPending(this)) return;
    const bool text = step == PageAhead::Step::Text;
    renderer.setRenderMode(text ? GfxRenderer::BW : GfxRenderer::GRAYSCALE_LSB);
    if (text) {
      renderer.beginStripTarget(pageAhead.bw(), 0, renderer.getDisplayHeight());
    } else {
      renderer.beginGrayPairTarget(pageAhead.lsb(), pageAhead.msb());
    }
    renderer.clearScreen(text ? key.background : 0x00);
    const bool drawn = drawText();
    renderer.endStripTarget();
    renderer.setRenderMode(GfxRenderer::BW);
    if (!drawn) return;
#if CROSSINK_PAGE_AHEAD_CHECK
    ++PageAhead::planesDrawn;
#endif
  }
#if CROSSINK_PAGE_AHEAD_CHECK && !defined(SIMULATOR)
  // The least this task ever had left, so far. A TTF font is the worst case.
  LOG_INF("AHEAD", "Page %d step %u in %lu ms; stack of %s: %u bytes never used", nextPage,
          static_cast<unsigned>(step), millis() - startedAt, pcTaskGetName(nullptr),
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
#endif
  pageAhead.advance();
  step = pageAhead.nextStep(key, gray);
  LOG_DBG("ERS", "Next page ahead: spine=%d page=%d next step=%u in %lums", currentSpineIndex, nextPage,
          static_cast<unsigned>(step), millis() - startedAt);
  // The turn needs the page's notes and words; a chapter still laid out reads them again, as before.
  if (step == PageAhead::Step::Settled) section->keepPrefetchedPage(nextPage, std::move(pageAheadPage));
}
#endif

#if CROSSINK_SCALABLE_FONTS
namespace {
bool idleFontInputWakePending() {
#ifndef SIMULATOR
  return InputWake::hasPendingEdge() || InputWake::hasPendingButtons();
#else
  // The simulator injects input via MappedInputManager rather than hardware IRQs.
  return false;
#endif
}
}  // namespace
void EpubReaderActivity::idlePrewarmTtf(const int fontId, FontCacheManager& manager) {
  // Called with RenderLock held after foreground input handling. No font/page
  // pointers in the job are borrowed across ticks; every render starts a new job.
  if (!idleTtfReady.load(std::memory_order_relaxed) || !section || section.get() != idleTtfSection ||
      currentSpineIndex != idleTtfSpine || section->currentPage != idleTtfVisiblePage || fontId != idleTtfFont ||
      section->isBuilding() || activeFootnotePreview || automaticPageTurnActive || !renderer.hasFrameBuffer() ||
      pageBufferStale.load(std::memory_order_relaxed) || idleTtfOffset > 5 ||
      idleTtfVisiblePage + idleTtfOffset >= section->pageCount)
    return;

  struct Slice {
    EpubReaderActivity* reader;
    unsigned long started;
  } slice{this, millis()};
  const auto inputPending = [](void* context) {
    const auto* reader = static_cast<Slice*>(context)->reader;
    return idleFontInputWakePending() || reader->mappedInput.hasPendingActivity() ||
           !reader->idleTtfReady.load(std::memory_order_relaxed);
  };
  const auto shouldYield = [](void* context) {
    const auto& slice = *static_cast<Slice*>(context);
    return millis() - slice.started >= 8 || idleFontInputWakePending() ||
           slice.reader->mappedInput.hasPendingActivity() ||
           !slice.reader->idleTtfReady.load(std::memory_order_relaxed);
  };
  if (shouldYield(&slice)) return;
  const auto heap = MemoryBudget::snapshot();
  if (!MemoryBudget::hasHeap(heap, IDLE_SD_FONT_PREWARM_MIN_FREE, IDLE_SD_FONT_PREWARM_MIN_MAX_ALLOC)) return;

  if (idleTtfJob.count == 0) {
    // Reuse the existing bounded page loader once per lookahead page, release
    // its allocation before cold rasterization, and never retain its section.
    auto page = section->loadPage(idleTtfVisiblePage + idleTtfOffset);
    if (!page) {
      LOG_DBG("ERS", "Idle TTF lookahead stopped: page load failed");
      idleTtfReady.store(false, std::memory_order_relaxed);
      return;
    }
    // Even a slow cold page load must make progress. Scan once, then the time
    // budget prevents any raster work in this tick; input remains unconsumed.
    HalScalableFont::IdlePrewarmScope admission;
    auto scope = manager.createPrewarmScope(FontCacheManager::PreparationPolicy::IdleScalable);
    if (!page->renderText(renderer, fontId, 0, 0, true, inputPending, &slice)) return;
    scope.endScanForIdle(idleTtfJob);
  }
  const auto result = manager.prewarmIdleSlice(idleTtfJob, shouldYield, &slice, 16, inputPending);
  if (result == FontCacheManager::IdleResult::Failed) {
    LOG_DBG("ERS", "Idle TTF lookahead stopped: glyph preparation failed");
    idleTtfReady.store(false, std::memory_order_relaxed);
    idleTtfJob.reset();
  } else if (result == FontCacheManager::IdleResult::Complete) {
    LOG_DBG("ERS", "Idle TTF lookahead ready: spine=%d page=%d", idleTtfSpine, idleTtfVisiblePage + idleTtfOffset);
    ++idleTtfOffset;
    idleTtfJob.reset();
  }
}
#endif

// One dismissal rule for every transient reader confirmation: it clears when its
// dwell time elapses or the reader presses a navigation button.
bool EpubReaderActivity::transientFeedbackDismissed(const unsigned long showTimeMs) const {
  if ((millis() - showTimeMs) >= TRANSIENT_FEEDBACK_MS) {
    return true;
  }
  return mappedInput.wasReleased(MappedInputManager::Button::Left) ||
         mappedInput.wasReleased(MappedInputManager::Button::Right) ||
         mappedInput.wasReleased(MappedInputManager::Button::Up) ||
         mappedInput.wasReleased(MappedInputManager::Button::Down);
}

bool EpubReaderActivity::checkHyphenationPack() {
  char code[3];
  {
    RenderLock lock(*this, RenderLock::Mode::Try);
    if (!lock.ownsLock() || hyphenationPackChecked || !epub || pageShownAtMs == 0) return false;
    hyphenationPackChecked = true;
    if (!SETTINGS.hyphenationEnabled || !Hyphenator::primaryLanguageTag(epub->getLanguage(), code)) return false;
    const auto* language = findLanguageEntry(code);
    if (!language || language->hyphenator || HyphenationPackStore::isInstalled(code)) return false;
  }
  auto confirmation = makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_HYPHENATION_PACKS),
                                                              tr(STR_HYPHENATION_MISSING), false, true);
  if (!confirmation) {
    LOG_ERR("HYPH", "OOM: missing pack prompt");
    return false;
  }
  {
    RenderLock lock(*this);
    pauseReadingPaceTimer("hyphenation_prompt");
  }
  startActivityForResult(std::move(confirmation), [this, wanted = std::string(code)](const ActivityResult& result) {
    if (result.isCancelled) {
      RenderLock lock(*this);
      resumeReadingPaceTimer("hyphenation_prompt_cancel");
      requestUpdate();
      return;
    }
    if (!saveProgressBeforeRestart()) {
      resumeReadingPaceTimer("restart_save_failed");
      requestUpdate();
      return;
    }
    if (auto manager = makeUniqueNoThrow<HyphenationManagerActivity>(renderer, mappedInput, wanted.c_str())) {
      startActivityForResult(std::move(manager), [this](const ActivityResult&) {
        RenderLock lock(*this);
        resumeReadingPaceTimer("hyphenation_manager_return");
        requestUpdate();
      });
    } else {
      LOG_ERR("HYPH", "OOM: hyphenation manager");
      RenderLock lock(*this);
      resumeReadingPaceTimer("hyphenation_manager_oom");
      requestUpdate();
    }
  });
  return true;
}

bool EpubReaderActivity::offerKeptPosition() {
  float local = 0.0f;
  {
    RenderLock lock(*this, RenderLock::Mode::Try);
    if (!lock.ownsLock() || !epub || !section || activeFootnotePreview || pageShownAtMs == 0) return false;
    local = getCurrentBookProgressPercent() / 100.0f;
  }
  keptOfferShown = true;
  const float remote = keptOffer->entry.percentage;
  const auto action = AutoSyncDecision::onOpen(local, keptOffer->bothMoved, remote);
  if (action == AutoSyncDecision::Action::InSync || action == AutoSyncDecision::Action::Upload) {
    // This reader is already there or further along: nothing to offer. When
    // ahead, queue its position so the next sync sends it.
    KeptPosition::resolve(epub->getPath(), *keptOffer, action == AutoSyncDecision::Action::Upload);
    keptOffer.reset();
    return false;
  }

  char body[128] = "";
  char details[256] = "";
  const char* device = keptOffer->entry.device[0] ? keptOffer->entry.device : tr(STR_SYNC_REMOTE_TITLE);
  const int remotePercent = static_cast<int>(remote * 100.0f + 0.5f);
  if (keptOffer->bothMoved) {
    snprintf(details, sizeof(details), tr(STR_BOTH_MOVED_FORMAT), device, static_cast<int>(local * 100.0f + 0.5f),
             remotePercent);
  } else {
    snprintf(body, sizeof(body), tr(STR_KEPT_POSITION_FORMAT), remotePercent, device);
  }
  auto confirmation =
      makeUniqueNoThrow<ConfirmationActivity>(renderer, mappedInput, tr(STR_PROGRESS_FOUND), body, false, true);
  if (!confirmation) {
    // Kept for the next open or sync.
    LOG_ERR("ERS", "OOM: kept position prompt");
    keptOffer.reset();
    return false;
  }
  confirmation->setDetails(details);
  confirmation->setOptionLabels(StrId::STR_STAY_HERE, StrId::STR_CONTINUE);
  {
    RenderLock lock(*this);
    pauseReadingPaceTimer("kept_position_prompt");
  }
  startActivityForResult(std::move(confirmation), [this](const ActivityResult& result) {
    const auto offer = std::move(keptOffer);
    if (!offer || !epub) return;
    if (!result.isCancelled) {
      applyKeptPosition(*offer);
      return;
    }
    // Declined (Stay here, Back, or a tap outside): this reader's position wins.
    KeptPosition::resolve(epub->getPath(), *offer, true);
    RenderLock lock(*this);
    resumeReadingPaceTimer("kept_position_declined");
    requestUpdate();
  });
  return true;
}

void EpubReaderActivity::applyKeptPosition(const KeptPosition::Offer& offer) {
  clearPendingManualPageTurns(/*requestRecoveryRedraw=*/false);
  RenderLock lock(*this);
  resumeReadingPaceTimer("kept_position_applied");
  // Mapping reads section caches: free a still-building section's file first.
  if (section && section->isBuilding()) section->releaseBuildFile();
  const int localPages = section ? std::max(1, static_cast<int>(section->estimatedTotalPages())) : 1;
  const CrossPointPosition position =
      KOReaderSyncActivity::mapRemotePosition(epub, renderer, offer.entry.toProgress(offer.document),
                                              KOREADER_STORE.getMatchMethod(), currentSpineIndex, localPages);
  if (!position.valid || position.spineIndex < 0 || position.spineIndex >= epub->getSpineItemsCount()) {
    // Left kept: Sync Book reports why it can't be applied (re-optimize the EPUB).
    LOG_ERR("ERS", "Cannot map kept position for %s", epub->getPath().c_str());
    requestUpdate();
    return;
  }

  const int pageCount = std::max(position.totalPages, position.pageNumber + 1);
  const std::optional<uint32_t> visibleTextOffset =
      position.hasVisibleTextOffset ? std::optional<uint32_t>(position.visibleTextOffset) : std::nullopt;
  section.reset();
  if (EpubReaderUtils::saveProgress(*epub, position.spineIndex, position.pageNumber, pageCount, visibleTextOffset)) {
    if (progressSaveDebouncer.hasUnreadableProgress()) {
      // Leaving before the new page is drawn must not save the start of the book over it.
      progressSaveDebouncer = {};
      progressSaveDebouncer.markPersisted(
          (static_cast<uint32_t>(position.spineIndex) << 16) | static_cast<uint16_t>(position.pageNumber),
          static_cast<uint32_t>(pageCount));
    }
    RecentBookProgress::saveCachedEpubPercent(*epub, position.spineIndex, position.pageNumber, pageCount);
  } else {
    LOG_ERR("ERS", "Cannot save kept position; the reader saves it on the next page turn");
  }
  KeptPosition::resolve(epub->getPath(), offer, false);
  LOG_INF("ERS", "Applied kept position: spine=%d page=%d/%d", position.spineIndex, position.pageNumber, pageCount);

  // Reopen at the new position exactly as onEnter() resumes saved progress,
  // which is what Sync Book's apply-and-reopen does.
  clearFootnotePreviewState();
  pendingPercentJump = false;
  pendingPageJump.reset();
  pendingParagraphIndex = UINT16_MAX;
  pendingClippingIndex = UINT16_MAX;
  pendingAnchor.clear();
  currentSpineIndex = position.spineIndex;
  nextPageNumber = position.pageNumber;
  cachedSpineIndex = currentSpineIndex;
  cachedChapterPageNumber = position.pageNumber;
  cachedChapterTotalPageCount = pageCount;
  cachedVisibleTextOffset = visibleTextOffset;
  cachedOffsetCountsImageText = false;
  cachedPageParagraphIndex = UINT16_MAX;
  cachedPageParagraphOffset = 0;
  cachedPageParagraphSpan = 0;
  pendingRelayoutReposition = visibleTextOffset.has_value();
  armReadingPaceWarmup("kept_position");
  requestUpdate();
}

void EpubReaderActivity::pollAutoSync() {
  if (!KOREADER_STORE.getSyncOnOpenClose() || !epub || keptOffer) return;
  if (!autoSyncAsked) {
    RenderLock lock(*this, RenderLock::Mode::Try);
    if (!lock.ownsLock() || !section || activeFootnotePreview || pageShownAtMs == 0) return;
    autoSyncAsked = true;
    autosync::bookOpened(epub->getPath(), getCurrentBookProgressPercent() / 100.0f);
    return;
  }
  // The question comes between two page turns, not on top of one.
  if (mappedInput.hasPendingActivity() || millis() - pageShownAtMs < 1500) return;
  keptOffer = autosync::takeOffer(epub->getPath());
  if (keptOffer) keptOfferShown = false;
}

void EpubReaderActivity::flushPendingSyncMark() {
  if (!pendingSyncDue.exchange(false, std::memory_order_relaxed) || !epub) return;
  // Reading moves the position and, only with tracking on, the book's stats.
  const uint8_t bits = (positionMoved.load(std::memory_order_relaxed) ? SyncPending::PROGRESS_BIT : 0) |
                       (statsTrackingActive ? SyncPending::STATS_BIT : 0);
  if (bits) pendingSync.mark(epub->getPath(), bits);
}

// Main loop: one step of the chapter build behind the reader. True when loop() must end this pass here.
inline __attribute__((always_inline)) bool EpubReaderActivity::tickBackgroundBuild() {
  // Lazily resume a partial's extension build once the reader nears its watermark. Far from it the
  // rebuild is all cost (whole-chapter re-layout from page 0) and no benefit this session.
  {
    RenderLock lock(*this, RenderLock::Mode::Try);
    if (lock.ownsLock() && backgroundBuildCanUsePageBuffer() &&
        !backgroundBuildYieldForInput.load(std::memory_order_relaxed) && section && !section->isBuilding() &&
        section->isPartial() && buildViewportWidth > 0 && !partialRebuildStartFailed &&
        !partialRebuildAbortedForLowMemory && backgroundBuildFailedSpine != currentSpineIndex &&
        section->currentPage + PARTIAL_REBUILD_START_MARGIN >= static_cast<int>(section->pageCount)) {
      releaseGrayscaleStripScratch();
      if (backgroundSectionBuildHasHeap()) {
        const int renderFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
        const SectionBuildProfile profile = buildProfileForRenderMode(normalizeRenderMode(SETTINGS.epubRenderMode));
        const uint32_t loansBefore = renderer.frameBufferLoanCount();
        const bool started = section->startBuild(
            readerRenderSpecForProfile(renderFontId, buildViewportWidth, buildViewportHeight, profile));
        invalidatePageBufferAfterBuild(loansBefore);
        if (!started) {
          partialRebuildStartFailed = true;
          LOG_ERR("ERS", "Failed to start deferred partial extension build");
        } else {
          LOG_DBG("ERS", "Reader near partial watermark (%d/%d), resuming extension build", section->currentPage,
                  section->pageCount);
        }
      }
    }
  }

  // Drive any in-progress incremental section build forward, off the page-turn critical path,
  // but only within a small window ahead of the reader: an unbounded build monopolized the
  // RenderLock and locked out page turns. The build follows the reader instead, and instant
  // reopen comes from suspendBuild() persisting the laid-out pages as a partial on exit.
  // Try the render mutex before inspecting section state; skip optional work
  // while rendering so input can be polled again without waiting for the lock.
  // While extending a partial, pageCount is pinned at the partial watermark until the rebuild
  // catches up, so keep ticking it even before activeBuildHasCaughtReadablePages() turns true;
  // the window check below would compare against the pinned watermark and stall the catch-up.
  // Once the extension has caught up, the window applies again: without that, a resumed partial
  // rebuilt its whole chapter in one hot-loop burst instead of following the reader. The rest of the
  // chapter follows while the reader stays on a page (finishesChapterWhileIdle()).
  // sectionBuildWantsTick() holds the catch-up/window logic and is shared with
  // skipLoopDelay(), so the loop only runs hot while a tick can actually happen.
  {
    RenderLock lock(*this, RenderLock::Mode::Try);
    if (lock.ownsLock() && backgroundBuildCanUsePageBuffer() &&
        !backgroundBuildYieldForInput.load(std::memory_order_relaxed) && sectionBuildWantsTick() &&
        (section->isPartial() || section->activeBuildHasCaughtReadablePages())) {
      releaseGrayscaleStripScratch();
      const auto prewarm = [this] {
#if CROSSINK_PAGE_AHEAD_CHECK
        const bool unpacking = section->stagedRestPending();
        const unsigned long startedAt = millis();
        const bool more = section->prewarmSomeMore();
        if (unpacking) LOG_INF("AHEAD", "Part of the chapter unpacked in %lu ms", millis() - startedAt);
        return more;
#else
        return section->prewarmSomeMore();
#endif
      };
      const bool layoutHasHeap = backgroundSectionBuildHasHeap();
      // Too little RAM to lay out is enough to unpack: a chapter not unpacked to its end keeps nothing when it is left,
      // and would be started from nothing at every opening.
      const bool unpackOnly = !layoutHasHeap && section->stagedRestPending() &&
                              BackgroundBuildMemoryGuard::canUnpack(MemoryBudget::snapshot());
      if (unpackOnly) {
        // The loop is not kept hot for this, so the idle clock may be down already.
        const HalPowerManager::Lock fullSpeed;
        prewarm();
      } else if (layoutHasHeap) {
        // The idle clock may be down already (IDLE_POWER_SAVING_MS); the main loop raises it only after this pass.
        const HalPowerManager::Lock fullSpeed;
        const uint32_t loansBefore = renderer.frameBufferLoanCount();
        // Keep two ready pages ahead before spending a tick on optional font work.
        const bool prewarmed = section->activeBuildHasCaughtReadablePages() &&
                               static_cast<int>(section->pageCount) > section->currentPage + 2 &&
                               prewarm();
        const bool built = prewarmed || section->buildSomeMore(BACKGROUND_BUILD_PAGES_PER_TICK);
        invalidatePageBufferAfterBuild(loansBefore);
        if (!built) {
          LOG_ERR("ERS", "Background section build failed");
          backgroundBuildFailedSpine = currentSpineIndex;
          if (section->lastBuildLayoutAbortedForLowMemory() && section->pageCount > 0) {
            partialRebuildAbortedForLowMemory = true;
            LOG_ERR("ERS", "Background section build suspended for low heap; not retrying for this section");
            return true;
          }
          // render() lays the same pages out again: come back to this one, not to where the chapter was entered.
          nextPageNumber = section->currentPage;
          section.reset();
          requestUpdate();
          return true;
        }
        if (section->isBuildComplete()) {
          const bool repositioned = applyDeferredReposition();
          if (repositioned || progressSaveRequiredAfterRelayout) {
            requestUpdate();
          }
        }
      }
    }
  }
  return false;
}

void EpubReaderActivity::loop() {
  // Checked every loop iteration (not just on page turns) so credited time
  // accrues, and gets checkpointed to disk, even across a long stretch of
  // reading without an actual page turn in between.
  reading_companions::checkpointIfDue(millis());
  if (mappedInput.hasPendingActivity() || RenderLock::peek()) statsSaveDelay.defer(millis());
  if (recentBookUpdatePending && lastRenderCompleteMs != 0 && millis() - lastRenderCompleteMs >= RECENTS_IDLE_MS &&
      !mappedInput.hasPendingActivity()) {
    RenderLock lock(*this, RenderLock::Mode::Try);
    if (lock.ownsLock()) {
      // The idle clock may be down already, and this looks every recent book up in its folder.
      const HalPowerManager::Lock fullSpeed;
      flushRecentBookUpdate();
    }
  }
  pluginEvents.pollWhenIdle(getCurrentBookPath());
  flushPendingSyncMark();
#if CROSSINK_TTS
  if (readAloudScreen.off()) {
    screenOffLoop();
    return;
  }
#endif
  if (keptOffer && !keptOfferShown && offerKeptPosition()) return;
  pollAutoSync();
  if (!hyphenationPackChecked && checkHyphenationPack()) return;
  syncStatsTrackingState();
  if (pendingTtfRenderRelayout && epub) {
    relayoutAfterTtfRenderChange();
    requestUpdate();
  }
  bool rawTouchInput = false;
#if CROSSINK_APP_CAP_TOUCH
  int touchDownX = 0;
  int touchDownY = 0;
  rawTouchInput = mappedInput.wasScreenTouchDown(touchDownX, touchDownY) || mappedInput.wasScreenTouchReleased();
#endif
  const bool rawReaderInput = mappedInput.wasAnyPressed() || mappedInput.wasAnyReleased() || rawTouchInput;
  if (rawReaderInput) {
    // This only cancels Full Section's optional next-chapter work. The input
    // itself remains available to the normal reader routing below.
    cancelSilentPrefetchForInput();
  }

  if (quickActionsPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (!epub) {
    // Should never happen
    finish();
    return;
  }

#if CROSSINK_APP_CAP_TOUCH
  if (handlePinchFontResize()) {
    // A live two-finger gesture is reader input, so background indexing yields
    // just as it does for a page turn or normal tap.
    backgroundBuildYieldForInput.store(true, std::memory_order_relaxed);
    return;
  }
#endif

  const auto touch = ReaderUtils::detectTouchPageTurn(renderer, mappedInput,
                                                      epub && ReaderUtils::isRtlBookLanguage(epub->getLanguage()),
                                                      /*hasMenu=*/true);
  const int bottomTapHeight =
      SETTINGS.readerStatusBar(ReaderStatusBarPosition::Bottom).hidden ? 0
      : automaticPageTurnActive
          ? std::max(UITheme::getStatusBarHeight(renderer),
                     UITheme::getProgressBarHeight() + UITheme::getReaderStatusBarTextHeight(renderer))
          : UITheme::getStatusBarHeight(renderer);
  if (SETTINGS.tapToHideStatusBar && touch.tapped &&
      (ReaderUtils::isBottomStatusBarTap(renderer, touch.y, bottomTapHeight) ||
       ReaderUtils::isTopStatusBarTap(renderer, touch.y,
                                      UITheme::getReaderStatusBarHeight(ReaderStatusBarPosition::Top, renderer)))) {
    statusBarVisible = !statusBarVisible;
    requestUpdate();
    return;
  }
  // A popup selection suppresses the Confirm release that follows its press.
  // Read it once: wasReleased() consumes that suppression, and a second read
  // in this loop would otherwise turn the same release into a reader-menu open.
  const bool confirmReleased = mappedInput.wasReleased(MappedInputManager::Button::Confirm);
  // Returning from status settings suppresses its Back release. Background
  // indexing and normal navigation can both inspect it in this loop, so keep
  // the first result instead of consuming the suppression twice.
  std::optional<bool> backRelease;
  const auto wasBackReleased = [&] {
    if (!backRelease) backRelease = mappedInput.wasReleased(MappedInputManager::Button::Back);
    return *backRelease;
  };
  const bool userInputPending = rawReaderInput || touch.tapped || touch.prev || touch.next;
  if (userInputPending) {
    // Do not tear down the parser: suspending here would write a partial cache and
    // make the next build replay from page 0. Yield until the requested render starts.
    backgroundBuildYieldForInput.store(true, std::memory_order_relaxed);
  }

  if (goHomeAfterBuildCancel.load(std::memory_order_relaxed) && !RenderLock::peek()) {
    goHomeAfterBuildCancel.store(false, std::memory_order_relaxed);
    sectionBuildCancelRequested.store(false, std::memory_order_relaxed);
    onGoHome();
    return;
  }

  if (deferredFootnoteBackDepth > 0) {
    // A new explicit long Back shortcut keeps its ordinary priority.
    if (mappedInput.isPressed(MappedInputManager::Button::Back) &&
        mappedInput.getHeldTime() >= ReaderUtils::backHoldMs()) {
      deferredFootnoteBackDepth = 0;
    } else {
      if (restoreSavedPosition(deferredFootnoteBackDepth)) deferredFootnoteBackDepth = 0;
      return;
    }
  }

  if (RenderLock::peek() && !touch.prev && !touch.next && wasBackReleased() &&
      mappedInput.getHeldTime() < ReaderUtils::backHoldMs()) {
    const int depth = footnoteDepth.load(std::memory_order_relaxed);
    if (depth > 0 && !longPressBackHandled) {
      // The lock can be held by a redraw (e.g. after closing the drawer), not
      // just indexing. A note return should never turn into an exit to Home.
      deferredFootnoteBackDepth = depth;
      automaticPageTurnActive = false;
      return;
    }
    sectionBuildCancelRequested.store(true, std::memory_order_relaxed);
    goHomeAfterBuildCancel.store(true, std::memory_order_relaxed);
    automaticPageTurnActive = false;
    LOG_DBG("ERS", "Back requested while EPUB indexing is busy; cancelling build");
    return;
  }

#if CROSSINK_APP_CAP_TOUCH
  if (activeFootnotePreview && touch.tapped && !RenderLock::peek() &&
      TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
    restoreSavedPosition();
    return;
  }
#endif

  if (tickBackgroundBuild()) return;

#if CROSSINK_TTS
  readAloudTick(/*covered=*/false);
#endif

  if (completionPromptQueued) {
    completionPromptQueued = false;
    completionPromptShown = true;
    pauseReadingPaceTimer("completion_prompt");
    startActivityForResult(
        std::make_unique<ConfirmationActivity>(renderer, mappedInput, std::string(tr(STR_MARK_FINISHED)) + "?",
                                               tr(STR_MARK_FINISHED_PROMPT_BODY)),
        [this](const ActivityResult& result) {
          resumeReadingPaceTimer("completion_prompt_return");
          if (!result.isCancelled) {
            setBookCompleted(true);
            showCompletedFeedback(true);
          }
          requestUpdate();
        });
    return;
  }

  if (pendingBookmarkFeedback && transientFeedbackDismissed(bookmarkFeedbackShowTime)) {
    pendingBookmarkFeedback = false;
    requestUpdate();
    return;
  }

  if (pendingCompletedFeedback && transientFeedbackDismissed(completedFeedbackShowTime)) {
    pendingCompletedFeedback = false;
    requestUpdate();
    return;
  }
  if (pendingTiltPageTurnFeedback && transientFeedbackDismissed(tiltPageTurnFeedbackShowTime)) {
    pendingTiltPageTurnFeedback = false;
    homeButtonInReaderFeedback = false;
    requestUpdate();
    return;
  }
  if ((pendingRenderModeToast || pendingSafeModeToast || pendingFontDamagedToast) &&
      (millis() - renderModeToastShowTime) >= RENDER_MODE_TOAST_MS) {
    bool toastRegionRestored = false;
    if (renderModeToastRegionSaved) {
      if (RenderLock::peek()) {
        return;
      }
      RenderLock lock(*this);
      toastRegionRestored = restoreRenderModeToastRegion();
    }
    pendingRenderModeToast = false;
    pendingSafeModeToast = false;
    pendingFontDamagedToast = false;
    if (!toastRegionRestored) {
      requestUpdate();
    }
    return;
  }

  // End-of-Book screen reached (currentSpineIndex == spine count) means the book is
  // finished. Two independent finished-book features key off this same condition.
  const bool atEndOfBook = currentSpineIndex > 0 && currentSpineIndex >= epub->getSpineItemsCount();
  if (atEndOfBook) {
    clearPendingManualPageTurns();
  }

  // Paged back into the book: release the end screen app and its theme tokens.
  if (!atEndOfBook && endOfBookOptions) {
    RenderLock lock(*this);
    endOfBookOptions.reset();
    endOfBookMenuActive.store(false, std::memory_order_relaxed);
  }

  // The render task is asynchronous. Prepare suggestions before an input can
  // leave the reader and move this EPUB into /Read/, while still allocating
  // this UI state only when the end screen is reached.
  if (atEndOfBook) {
    RenderLock lock(*this);
    if (!endOfBookOptions) {
      endOfBookOptions = makeUniqueNoThrow<EndOfBookOptions>(renderer);
      if (!endOfBookOptions) {
        LOG_ERR("ERS", "OOM: EndOfBookOptions (%u bytes)", static_cast<unsigned>(sizeof(EndOfBookOptions)));
      }
    }
    if (endOfBookOptions) {
      endOfBookOptions->loadOnce(epub->getPath());
      endOfBookMenuActive.store(endOfBookOptions->menuActive(), std::memory_order_relaxed);
      mappedInput.setMenuMode(endOfBookOptions->menuActive());
    }
  }

  // Drop this book from the Recent Books list; if the reader then pages back into the book,
  // re-add it. So removal only sticks if the reader leaves while still on the End-of-Book
  // screen. Acts only on the transition (guarded by recentsEntryRemoved), no per-frame writes.
  if (SETTINGS.removeReadBooksFromRecents) {
    if (atEndOfBook && !recentsEntryRemoved) {
      recentBookUpdatePending = false;
      recentsEntryRemoved = RECENT_BOOKS.removeByPath(epub->getPath());
    } else if (!atEndOfBook && recentsEntryRemoved) {
      RECENT_BOOKS.addOrUpdateBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), epub->getThumbBmpPath());
      recentsEntryRemoved = false;
    }
  }

  // Arm the move here so any exit path relocates the book into /Read/.
  // setBookCompleted() also arms this when the user marks a book finished before
  // the End-of-Book screen.
  if (atEndOfBook) {
    pendingReadFolderMove = SETTINGS.moveFinishedToReadFolder && !isInReadFolder(epub->getPath());
  } else if (!stats.isCompleted) {
    pendingReadFolderMove = false;
  }

  // The suggestion menu owns Confirm/Back/navigation before automatic page
  // turning and reader shortcuts. This keeps a hold from placing a bookmark
  // or opening dictionary selection behind the menu.
  const bool endOfBookMenuOpen = atEndOfBook && endOfBookOptions && endOfBookOptions->menuActive();
  if (endOfBookMenuOpen) {
    longPressMenuHandled = false;
    lastPageTurnTime = millis();
    std::string openPath;
    switch (endOfBookOptions->handleMenuInput(mappedInput, &openPath)) {
      case EndOfBookOptions::Action::OpenBook:
        activityManager.goToReader(openPath);
        return;
      case EndOfBookOptions::Action::GoHome:
        onGoHome();
        return;
      case EndOfBookOptions::Action::LastPage:
        currentSpineIndex = std::max(epub->getSpineItemsCount() - 1, 0);
        nextPageNumber = 0;
        pendingPageJump = std::numeric_limits<uint16_t>::max();
        requestUpdate();
        return;
      case EndOfBookOptions::Action::Redraw:
        requestUpdate();
        return;
      case EndOfBookOptions::Action::None:
        break;
    }
  }

  if (automaticPageTurnActive && !endOfBookMenuOpen) {
    if (confirmReleased || (!touch.prev && !touch.next && wasBackReleased()) ||
        touch.menu || ReaderUtils::isTouchMenuGesture(mappedInput)) {
      automaticPageTurnActive = false;
      // updates chapter title space to indicate page turn disabled
      requestUpdate();
      return;
    }

    if (!section) {
      requestUpdate();
      return;
    }

    // Skips page turn if renderingMutex is busy
    if (RenderLock::peek()) {
      lastPageTurnTime = millis();
      return;
    }

    if ((millis() - lastPageTurnTime) >= pageTurnDuration) {
      pageTurn(true, "auto");
      return;
    }
  }

#if CROSSINK_APP_CAP_TOUCH
  if (!atEndOfBook && touch.tapped && handleTouchFootnoteLink(touch.x, touch.y)) {
    return;
  }
#endif

  // Long-press Confirm: execute the configured reader action without opening the menu.
  // The end-of-book menu receives the same input first and keeps this shortcut inert.
  if (!endOfBookMenuOpen && longPressMenuHandled) {
    if (confirmReleased || !mappedInput.isPressed(MappedInputManager::Button::Confirm)) {
      longPressMenuHandled = false;
    }
    return;
  }

  if (!endOfBookMenuOpen && confirmReleased) {
    if (SETTINGS.longPressMenuAction != CrossPointSettings::LONG_MENU_OFF &&
        mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs()) {
      const auto action = static_cast<CrossPointSettings::LONG_PRESS_MENU_ACTION>(SETTINGS.longPressMenuAction);
      if (action == CrossPointSettings::LONG_MENU_LIBRARY || ReaderUtils::isNavigationLongPressAction(action))
        mappedInput.suppressNextConfirmRelease();
      executeReaderQuickAction(action);
      return;
    }
  }

  if (!endOfBookMenuOpen && SETTINGS.longPressMenuAction != CrossPointSettings::LONG_MENU_OFF &&
      mappedInput.isPressed(MappedInputManager::Button::Confirm) &&
      mappedInput.getHeldTime() >= ReaderUtils::keyHoldMs()) {
    longPressMenuHandled = true;
    const auto action = static_cast<CrossPointSettings::LONG_PRESS_MENU_ACTION>(SETTINGS.longPressMenuAction);
    if (action == CrossPointSettings::LONG_MENU_LIBRARY || ReaderUtils::isNavigationLongPressAction(action))
      mappedInput.suppressNextConfirmRelease();
    executeReaderQuickAction(action);
    return;
  }

  // Enter reader menu activity.
  if (!endOfBookMenuOpen && (confirmReleased || touch.menu || ReaderUtils::isTouchMenuGesture(mappedInput))) {
    openReaderMenu();
  }

  if (!endOfBookMenuOpen && handleTouchDictionaryLookup()) {
    return;
  }

  if (longPressBackHandled) {
    if (wasBackReleased() || !mappedInput.isPressed(MappedInputManager::Button::Back)) {
      longPressBackHandled = false;
    }
    return;
  }

  if (!longPressBackHandled && mappedInput.isPressed(MappedInputManager::Button::Back) &&
      mappedInput.getHeldTime() >= ReaderUtils::backHoldMs()) {
    longPressBackHandled = true;
    const auto action = static_cast<CrossPointSettings::LONG_PRESS_MENU_ACTION>(SETTINGS.longPressBackAction);
    if (action == CrossPointSettings::LONG_MENU_CREATE_CLIPPING) {
      startClipSelection(nullptr, /*ignoreInitialBackRelease=*/true);
    } else {
      mappedInput.suppressNextBackRelease();
      executeReaderQuickAction(action, true, QuickLockTrigger::LongBack);
    }
    return;
  }

  // Short press BACK goes directly to home (or restores position if viewing footnote)
  if (!touch.prev && !touch.next && wasBackReleased() && mappedInput.getHeldTime() < ReaderUtils::backHoldMs()) {
    const int depth = footnoteDepth.load(std::memory_order_relaxed);
    if (depth > 0) {
      if (!restoreSavedPosition(depth)) deferredFootnoteBackDepth = depth;
      return;
    }
    onGoHome();
    return;
  }

  const auto side = readerButtonShortcuts.update(mappedInput, mappedInput.buttonSampleTime());
  if (ReaderButtonShortcuts::shouldConsume(side, mappedInput)) {
    if (side.triggered) {
      if (side.longPress) {
        if (side.front)
          mappedInput.suppressNextFrontRelease(side.up ? MappedInputManager::Button::Left
                                                       : MappedInputManager::Button::Right);
        else
          mappedInput.suppressNextSideRelease(side.up ? MappedInputManager::Button::Up
                                                      : MappedInputManager::Button::Down);
      }
      switch (side.action) {
        case CrossPointSettings::SIDE_PREVIOUS_CHAPTER:
        case CrossPointSettings::SIDE_NEXT_CHAPTER: {
          const bool next = side.action == CrossPointSettings::SIDE_NEXT_CHAPTER;
          if (handleEndOfBookPageTurn(next)) break;
          clearPendingManualPageTurns();
          if (!next && isAtBookStart()) break;
          if (!side.front && !next && section && section->currentPage > 0) {
            section->currentPage = 0;
          } else {
            RenderLock lock(*this);
            nextPageNumber = 0;
            if (next)
              currentSpineIndex++;
            else if (currentSpineIndex > 0)
              currentSpineIndex--;
            section.reset();
          }
          requestUpdate();
          break;
        }
        case CrossPointSettings::SIDE_INCREASE_FONT:
        case CrossPointSettings::SIDE_DECREASE_FONT:
          if (ReaderUtils::changeReaderFontSizeWithFeedback(renderer,
                                                            side.action == CrossPointSettings::SIDE_INCREASE_FONT))
            reindexCurrentSection();
          break;
        case CrossPointSettings::SIDE_ROTATE_COUNTERCLOCKWISE:
        case CrossPointSettings::SIDE_ROTATE_CLOCKWISE:
          applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation,
                                                           side.action == CrossPointSettings::SIDE_ROTATE_CLOCKWISE));
          requestUpdate();
          break;
        case CrossPointSettings::SIDE_ROTATE_FLIP:
          applyOrientation(ReaderUtils::flippedOrientation(SETTINGS.orientation));
          requestUpdate();
          break;
        case CrossPointSettings::IGNORE:
          break;
        default: {
          const auto action = static_cast<CrossPointSettings::SHORT_PWRBTN>(side.action);
          if (action == CrossPointSettings::QUICK_LOCK)
            handleGlobalPowerButtonAction(action, ReaderButtonShortcuts::quickLockTrigger(side));
          else if (!handleShortcutAction(action))
            handleGlobalPowerButtonAction(action);
          break;
        }
      }
    }
    if (!side.triggered) drainPendingManualPageTurn();
    return;
  }

  if (consumeLongPowerButtonRelease()) {
    return;
  }
  if (executeShortPowerButtonAction()) {
    return;
  }
  if (executeLongPowerButtonAction()) {
    // Reader long-press actions execute while Power is still held. Consume its
    // later release so the app-wide shortcut dispatcher cannot run it again.
    mappedInput.suppressNextPowerRelease();
    return;
  }

  auto [prevTriggered, nextTriggered, fromSideBtn, fromTilt] = ReaderUtils::detectPageTurn(mappedInput);
  prevTriggered = prevTriggered || touch.prev;
  nextTriggered = nextTriggered || touch.next;
  const bool powerReleased = mappedInput.wasReleased(MappedInputManager::Button::Power);
  const bool shortPowerTurn = SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN && powerReleased &&
                              mappedInput.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration();
  const bool shortPowerPrevious = SETTINGS.shortPwrBtn == CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE &&
                                  powerReleased &&
                                  mappedInput.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration();
  const bool releasedLongPowerTurn = SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN &&
                                     powerReleased &&
                                     mappedInput.getHeldTime() >= SETTINGS.getPowerButtonLongPressDuration();
  const bool releasedLongPowerPrevious = SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE &&
                                         powerReleased &&
                                         mappedInput.getHeldTime() >= SETTINGS.getPowerButtonLongPressDuration();
  bool heldLongPowerTurn = false;
  if (SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN && consumeLongPowerButtonHold()) {
    nextTriggered = true;
    fromSideBtn = false;
    fromTilt = false;
    heldLongPowerTurn = true;
  }
  if (SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE && consumeLongPowerButtonHold()) {
    prevTriggered = true;
    fromSideBtn = false;
    fromTilt = false;
    heldLongPowerTurn = true;
  }
  prevTriggered = prevTriggered || shortPowerPrevious || releasedLongPowerPrevious;
  if (!prevTriggered && !nextTriggered) {
    if (drainPendingManualPageTurn()) {
      return;
    }
    checkpointReadingStatsWhenIdle();
    idlePrewarmNextPage();
    return;
  }

  if (nextTriggered) {
    // Tilt page turns do not produce a raw button or touch edge, but should
    // still win over optional next-chapter indexing.
    cancelSilentPrefetchForInput();
  }

  if (handleEndOfBookPageTurn(nextTriggered)) return;

  const bool fromTouch = touch.prev || touch.next;

  // No current section, attempt to rerender the book
  if (!section) {
    clearPendingManualPageTurns();
    requestUpdate();
    return;
  }

  const char* pageTurnSource = fromTouch ? "touch" : (fromTilt ? "tilt" : (fromSideBtn ? "side" : "front"));
  if (shortPowerTurn || shortPowerPrevious || releasedLongPowerTurn || releasedLongPowerPrevious || heldLongPowerTurn) {
    pageTurnSource = "power";
  }
  requestManualPageTurn(!prevTriggered, pageTurnSource);
}

bool EpubReaderActivity::handleTwoFingerSwipeAction(const CrossPointSettings::TWO_FINGER_SWIPE_ACTION action) {
  if (!epub) return false;

  switch (action) {
    case CrossPointSettings::TWO_FINGER_SWIPE_SELECT_CHAPTER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SELECT_CHAPTER);
      return true;
    case CrossPointSettings::TWO_FINGER_SWIPE_INCREASE_FONT_SIZE:
      if (ReaderUtils::changeReaderFontSizeWithFeedback(renderer, /*larger=*/true, FontSizeStepMode::Clamp))
        reindexCurrentSection();
      return true;
    case CrossPointSettings::TWO_FINGER_SWIPE_DECREASE_FONT_SIZE:
      if (ReaderUtils::changeReaderFontSizeWithFeedback(renderer, /*larger=*/false, FontSizeStepMode::Clamp))
        reindexCurrentSection();
      return true;
    case CrossPointSettings::TWO_FINGER_SWIPE_NEXT_CHAPTER:
    case CrossPointSettings::TWO_FINGER_SWIPE_PREVIOUS_CHAPTER: {
      const int direction = action == CrossPointSettings::TWO_FINGER_SWIPE_NEXT_CHAPTER ? 1 : -1;
      int firstSpineIndex = currentSpineIndex;
      int lastSpineIndex = currentSpineIndex;
      epub->resolveChapterGroupRange(currentSpineIndex, firstSpineIndex, lastSpineIndex);
      int targetSpine = direction > 0 ? lastSpineIndex + 1 : firstSpineIndex - 1;
      if (direction < 0 && targetSpine >= 0) {
        int previousChapterFirstSpineIndex = targetSpine;
        int previousChapterLastSpineIndex = targetSpine;
        epub->resolveChapterGroupRange(targetSpine, previousChapterFirstSpineIndex, previousChapterLastSpineIndex);
        targetSpine = previousChapterFirstSpineIndex;
      }
      if (activeFootnotePreview || targetSpine < 0 || targetSpine >= epub->getSpineItemsCount()) return true;
      clearPendingManualPageTurns();
      {
        RenderLock lock(*this);
        nextPageNumber = 0;
        currentSpineIndex = targetSpine;
        section.reset();
      }
      armReadingPaceWarmup("two_finger_chapter");
      requestUpdate();
      return true;
    }
    default:
      return false;
  }
}

// Translate an absolute percent into a spine index plus a normalized position
// within that spine so we can jump after the section is loaded.
void EpubReaderActivity::jumpToPercent(float percent) {
  pageLoadRetryCount = 0;
  if (!epub) {
    return;
  }

  clearPendingManualPageTurns();

  // BookMetadataCache uses a shared seek-based FsFile for spine metadata lookups.
  // Hold the render/file mutex for the full jump calculation so menu-driven jumps
  // cannot race render/status-bar reads of the same cache file.
  RenderLock lock(*this);

  const size_t bookSize = epub->getBookSize();
  if (bookSize == 0) {
    return;
  }

  // Normalize input to 0-100 to avoid invalid jumps.
  percent = clampPercent(percent);

  int locationSpineIndex = 0;
  float locationSpineProgress = 0.0f;
  if (epub->resolveLocationPercentToSpineProgress(percent, locationSpineIndex, locationSpineProgress)) {
    clearFootnotePreviewState();
    currentSpineIndex = locationSpineIndex;
    pendingSpineProgress = locationSpineProgress;
    nextPageNumber = 0;
    pendingPercentJump = true;
    section.reset();
    armReadingPaceWarmup("percent_jump");
    return;
  }

  // Convert percent into a byte-like absolute position across the spine sizes.
  // Not a hot path (one user action), so a double intermediate is simplest and has
  // far more precision than a byte offset into a book needs.
  size_t targetSize = static_cast<size_t>(static_cast<double>(bookSize) * static_cast<double>(percent) / 100.0);
  if (percent >= 100.0f) {
    // Ensure the final percent lands inside the last spine item.
    targetSize = bookSize - 1;
  }

  const int spineCount = epub->getSpineItemsCount();
  if (spineCount == 0) {
    return;
  }

  const int targetSpineIndex =
      findSpineForSize(spineCount, targetSize, [this](int index) { return epub->getCumulativeSpineItemSize(index); });
  const size_t prevCumulative = targetSpineIndex > 0 ? epub->getCumulativeSpineItemSize(targetSpineIndex - 1) : 0;

  const size_t cumulative = epub->getCumulativeSpineItemSize(targetSpineIndex);
  const size_t spineSize = (cumulative > prevCumulative) ? (cumulative - prevCumulative) : 0;
  // Store a normalized position within the spine so it can be applied once loaded.
  pendingSpineProgress =
      (spineSize == 0) ? 0.0f : static_cast<float>(targetSize - prevCumulative) / static_cast<float>(spineSize);
  if (pendingSpineProgress < 0.0f) {
    pendingSpineProgress = 0.0f;
  } else if (pendingSpineProgress > 1.0f) {
    pendingSpineProgress = 1.0f;
  }

  // Reset state so render() reloads and repositions on the target spine.
  clearFootnotePreviewState();
  currentSpineIndex = targetSpineIndex;
  nextPageNumber = 0;
  pendingPercentJump = true;
  section.reset();
  armReadingPaceWarmup("percent_jump");
}

void EpubReaderActivity::jumpToStablePage(const uint32_t page) {
  pageLoadRetryCount = 0;
  if (!epub) return;

  clearPendingManualPageTurns();
  RenderLock lock(*this);

  int targetSpineIndex = 0;
  float targetSpineProgress = 0.0f;
  uint32_t targetSpineUnitOffset = 0;
  uint32_t targetSpineUnitCount = 0;
  bool targetUsesCharacters = false;
  if (!epub->resolveReferencePageTarget(page, targetSpineIndex, targetSpineProgress, targetSpineUnitOffset,
                                        targetSpineUnitCount, targetUsesCharacters)) {
    LOG_ERR("ERS", "Could not resolve stable page %lu", static_cast<unsigned long>(page));
    return;
  }

  clearFootnotePreviewState();
  currentSpineIndex = targetSpineIndex;
  pendingSpineProgress = targetSpineProgress;
  pendingReferenceUnitOffset = targetSpineUnitOffset;
  pendingReferenceUnitCount = targetSpineUnitCount;
  pendingReferenceUnitsAreCharacters = targetUsesCharacters;
  pendingResolvedReferencePage.reset();
  nextPageNumber = 0;
  pendingPercentJump = true;
  section.reset();
  armReadingPaceWarmup("stable_page_jump");
}

void EpubReaderActivity::handleClippingJump(const ClippingJumpResult& clipping) {
  clearPendingManualPageTurns();
  RenderLock lock(*this);
  clearFootnotePreviewState();
  currentSpineIndex = clipping.spineIndex;
  pendingPageJump = clipping.page;
  pendingParagraphIndex = clipping.paragraphIndex;
  pendingClippingIndex = clipping.clippingIndex;
  section.reset();
  armReadingPaceWarmup("clipping_jump");
  pauseReadingPaceTimer("clipping_jump");
}

#if CROSSINK_APP_CAP_TOUCH
bool EpubReaderActivity::handlePinchFontResize() {
  if (!SETTINGS.pinchFontResizeEnabled || !mappedInput.supportsMultiTouch()) {
    resetPinchFontGesture();
    return false;
  }

  int x1 = 0;
  int y1 = 0;
  int x2 = 0;
  int y2 = 0;
  if (!mappedInput.getTwoFingerTouch(x1, y1, x2, y2)) {
    resetPinchFontGesture();
    return false;
  }

  const auto action = pinchFontGesture.update(x1, y1, x2, y2);

  if (action == ReaderPinchGesture::Action::Increase) {
    mappedInput.suppressCurrentTouchContact();
    if (ReaderUtils::changeReaderFontSizeWithFeedback(renderer, /*larger=*/true, FontSizeStepMode::Clamp))
      reindexCurrentSection();
  } else if (action == ReaderPinchGesture::Action::Decrease) {
    mappedInput.suppressCurrentTouchContact();
    if (ReaderUtils::changeReaderFontSizeWithFeedback(renderer, /*larger=*/false, FontSizeStepMode::Clamp))
      reindexCurrentSection();
  }
  return true;
}

void EpubReaderActivity::resetPinchFontGesture() { pinchFontGesture.reset(); }
#endif

bool EpubReaderActivity::handleTwoFingerRotation(const bool clockwise) {
  applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, clockwise));
  requestUpdate();
  return true;
}

bool EpubReaderActivity::handleAutoOrientation(const uint8_t orientation) {
#if CROSSINK_TTS
  if (readAloudScreen.off()) return false;
#endif
  if (orientation >= CrossPointSettings::ORIENTATION_COUNT || orientation == SETTINGS.orientation) return false;
  applyOrientation(orientation);
  requestUpdate();
  return true;
}

bool EpubReaderActivity::handleTouchDictionaryLookup() {
  // The cover page has no words to look up.
  if (!mappedInput.hasTouch() || RenderLock::peek() || activeFootnotePreview || !epub || onCoverPage) {
    return false;
  }

  int touchX = 0;
  int touchY = 0;
  unsigned long heldMs = 0;
  if (!mappedInput.isScreenTouchTapCandidate(touchX, touchY, heldMs)) {
    touchDictionaryLookupHandled = false;
    return false;
  }
  if (touchDictionaryLookupHandled || heldMs < TOUCH_DICTIONARY_LOOKUP_HOLD_MS) {
    return false;
  }

  touchDictionaryLookupHandled = true;
  // A picture has no word to look up: holding it enlarges it.
  if (openImageZoom(touchX, touchY)) return true;
  openWordSelect(/*framebufferContainsPage=*/true, touchX, touchY, /*autoLookupInitialWord=*/true);
  return true;
}

void EpubReaderActivity::collectZoomTargets(const Page& page, const int left, const int top) {
  zoomTargetCount = 0;
  zoomTargetSpine = currentSpineIndex;
  zoomTargetPage = section ? section->currentPage : -1;
  if (activeFootnotePreview || SETTINGS.imageRendering != CrossPointSettings::IMAGES_DISPLAY || !page.hasImages()) return;
  // Ornaments and pictures within a line are not worth a screen of their own.
  const int smallest = std::min(renderer.getScreenWidth(), renderer.getScreenHeight()) / 8;
  for (size_t i = 0; i < page.elements.size() && i <= UINT16_MAX; ++i) {
    if (page.elements[i]->getTag() != TAG_PageImage) continue;
    const auto& item = static_cast<const PageImage&>(*page.elements[i]);
    const auto& image = item.getImageBlock();
    const std::string& path = image.getImagePath();
    if (item.isInlineImage() || std::min(image.getWidth(), image.getHeight()) < smallest) continue;
    if (!FsHelpers::hasJpgExtension(path) && !FsHelpers::hasPngExtension(path)) continue;
    if (zoomTargetCount == zoomTargets.size()) break;
    zoomTargets[zoomTargetCount++] = {static_cast<int16_t>(left + item.xPos), static_cast<int16_t>(top + item.yPos),
                                      image.getWidth(), image.getHeight(), static_cast<uint16_t>(i)};
  }
}

const EpubReaderActivity::ZoomTarget* EpubReaderActivity::zoomTargetAt(const int x, const int y) const {
  if (!section || onCoverPage || activeFootnotePreview || zoomTargetSpine != currentSpineIndex ||
      zoomTargetPage != section->currentPage) {
    return nullptr;
  }
  const ZoomTarget* found = nullptr;
  for (size_t i = 0; i < zoomTargetCount; ++i) {
    const auto& target = zoomTargets[i];
    if (x >= 0 && (x < target.x || x >= target.x + target.width || y < target.y || y >= target.y + target.height)) {
      continue;
    }
    if (!found || target.width * target.height > found->width * found->height) found = &target;
  }
  return found;
}

bool EpubReaderActivity::openImageZoom(const int touchX, const int touchY) {
  const bool held = touchX >= 0;
  std::unique_ptr<EpubImageZoomActivity> viewer;
  {
    RenderLock lock(*this);
    const ZoomTarget* target = zoomTargetAt(touchX, touchY);
    if (!target) return false;
    const auto page = section->loadPageFromSectionFile();
    if (!page || target->element >= page->elements.size() ||
        page->elements[target->element]->getTag() != TAG_PageImage) {
      return false;
    }
    const auto& image = static_cast<const PageImage&>(*page->elements[target->element]).getImageBlock();
    const int anchorX = held ? (touchX - target->x) * 1000 / target->width : 500;
    const int anchorY = held ? (touchY - target->y) * 1000 / target->height : 500;
    // From the menu the frame buffer holds the menu, not the page.
    const bool screenIsPage = held && !pageBufferStale.load(std::memory_order_relaxed);
    viewer = makeUniqueNoThrow<EpubImageZoomActivity>(renderer, mappedInput, image, SETTINGS.imageGrayscale != 0,
                                                      screenIsPage, anchorX, anchorY);
  }
  if (!viewer) {
    LOG_ERR("ERS", "Could not allocate the picture zoom");
    return false;
  }
  if (held) mappedInput.suppressCurrentTouchContact();
  pauseReadingPaceTimer("image_zoom");
  startActivityForResult(std::move(viewer), [this](const ActivityResult&) {
    resumeReadingPaceTimer("image_zoom_return");
    lastPageTurnTime = millis();
    pagesUntilFullRefresh = 1;
    requestUpdate();
  });
  return true;
}

std::unique_ptr<Page> EpubReaderActivity::reloadDictionaryLookupPage(const int pageOffset) {
  if (!section || pageOffset < 0 || section->currentPage + pageOffset >= section->pageCount) return nullptr;
  // A Page is variable-sized and can reach tens of KB, so it must remain a
  // fallible heap object. It exists only while rebuilding the parent selection
  // or a rare full-screen modal background, then is released immediately.
  const int savedPage = section->currentPage;
  section->currentPage = savedPage + pageOffset;
  auto page = section->loadPageFromSectionFile();
  section->currentPage = savedPage;
  return page;
}

std::unique_ptr<Page> EpubReaderActivity::reloadDictionaryLookupPageCallback(void* context, const int pageOffset) {
  return static_cast<EpubReaderActivity*>(context)->reloadDictionaryLookupPage(pageOffset);
}

void EpubReaderActivity::openWordSelect(bool framebufferContainsPage, int initialTouchX, int initialTouchY,
                                        bool autoLookupInitialWord) {
  std::unique_ptr<Page> pageForLookup;
  ReaderViewportLayout layout{};
  std::string bookCachePath;
  std::string nextPageFirstWord;
  bool hasNextPageForLookup = false;

  {
    RenderLock lock(*this);
    framebufferContainsPage = framebufferContainsPage && !pageBufferStale.load(std::memory_order_relaxed);
    if (!section || !epub) {
      requestUpdate();
      return;
    }

    pageForLookup = section->loadPageFromSectionFile();
    if (!pageForLookup) {
      requestUpdate();
      return;
    }

    layout = computeReaderViewportLayout(renderer, automaticPageTurnActive);
    bookCachePath = epub->getCachePath();

    if (section->currentPage < section->pageCount - 1) {
      const int savedPage = section->currentPage;
      section->currentPage = savedPage + 1;
      auto nextPage = section->loadPageFromSectionFile();
      section->currentPage = savedPage;
      if (nextPage) {
        hasNextPageForLookup = true;
        const auto it = std::find_if(nextPage->elements.begin(), nextPage->elements.end(),
                                     [](const auto& element) { return element->getTag() == TAG_PageLine; });
        if (it != nextPage->elements.end()) {
          const auto* firstLine = static_cast<const PageLine*>(it->get());
          if (firstLine->getBlock() && !firstLine->getBlock()->isEmpty()) {
            nextPageFirstWord = firstLine->getBlock()->wordText(0);
          }
        }
      }
    }
  }

  pauseReadingPaceTimer("dictionary_lookup");
  if (SETTINGS.saveVocabulary && epub) {
    // PLAN 166: the book, chapter and page a saved word comes from (src/util/VocabularyLog).
    vocabulary_log::setPlace(epub->getTitle(), epub->getAuthor(), currentChapterTitle(),
                             section ? section->currentPage + 1 : -1);
  }
  const BookReaderSettingsData bookSettings = loadBookReaderSettingsFile(bookCachePath);
  // The activity outlives this call, so it must be heap-owned; make the fixed-size
  // object allocation fallible instead of aborting the firmware when memory is tight.
  auto wordSelect = makeUniqueNoThrow<DictionaryWordSelectActivity>(
      renderer, mappedInput, std::move(pageForLookup), layout.marginLeft, layout.marginTop, std::move(bookCachePath),
      std::move(nextPageFirstWord), hasNextPageForLookup, framebufferContainsPage, layout.marginBottom, initialTouchX,
      initialTouchY, autoLookupInitialWord, bookSettings.dictionarySdFontFamilyName,
      bookSettings.dictionaryFontPointSize, this, &EpubReaderActivity::reloadDictionaryLookupPageCallback,
      bookSettings.wordHoldAction == CrossPointSettings::WORD_HOLD_USE_GLOBAL ? SETTINGS.wordHoldAction
                                                                              : bookSettings.wordHoldAction);
  if (!wordSelect) {
    LOG_ERR("DICT", "OOM allocating DictionaryWordSelectActivity (%u bytes)",
            static_cast<unsigned>(sizeof(DictionaryWordSelectActivity)));
    resumeReadingPaceTimer("dictionary_lookup_alloc_failed");
    drawToast(renderer, tr(STR_MEMORY_ERROR));
    delay(1000);
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(wordSelect), [this](const ActivityResult& result) {
    if (const auto* request = std::get_if<DictionaryClippingRequest>(&result.data)) {
      resumeReadingPaceTimer("dictionary_lookup_to_clip");
#if CROSSINK_AI
      // The selection toolbar's Ask AI: the range becomes text, then the Ask AI list for that passage.
      if (request->intent == DictionaryClippingRequest::Intent::AskAi) pendingAiTask = kAiPassageMenu;
#endif
      startClipSelection(request);
      return;
    }
    resumeReadingPaceTimer("dictionary_lookup_return");
    MemoryBudget::logHeapShape("dict.child_destroyed");
    // Dictionary lookup warms multiple SD-font styles and large definition glyph
    // sets. The child activity has been destroyed before this callback runs, so
    // release those renderer-owned caches before the reader rebuilds its page cache.
    releaseReaderSdFontCachesForLowMemory(renderer, "DICT", "dictionary lookup exit");
    MemoryBudget::logHeapShape("dict.after_font_release");
    pendingHeapShapeReaderRedrawStages.fetch_or(HEAP_SHAPE_REDRAW_DICT, std::memory_order_relaxed);
    requestUpdate();
  });
}

void EpubReaderActivity::onReaderMenuConfirm(EpubReaderMenuAction action, const bool returnToReaderMenu,
                                             const PendingOverlayResume* replacementResume) {
  switch (action) {
    case EpubReaderMenuAction::STATUS_BAR_SETTINGS: {
      auto statusBar = makeUniqueNoThrow<StatusBarSettingsActivity>(renderer, mappedInput, true,
                                                                    epub && epub->getReferencePageCount() > 0);
      if (!statusBar) {
        LOG_ERR("ERS", "Could not allocate status bar settings");
        requestUpdate();
        break;
      }
      beginGlobalSettingsEdit();
      startActivityForResult(std::move(statusBar), [this, returnToReaderMenu](const ActivityResult&) {
        saveGlobalSettingsPreservingBookOverrides();
        endGlobalSettingsEdit();
        if (returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
      });
      break;
    }
    case EpubReaderMenuAction::SEND_NEARBY_BOOK: {
      if (!epub) break;
      const int page = section ? section->currentPage : nextPageNumber;
      const int pageCount = section ? section->estimatedTotalPages() : cachedChapterTotalPageCount;
      if (!saveProgress(currentSpineIndex, page, pageCount)) {
        LOG_ERR("NBOOK", "Could not save EPUB progress before transfer");
        drawToast(renderer, tr(STR_SAVE_PROGRESS_FAILED));
        delay(1200);
        requestUpdate();
        break;
      }
      if (activityManager.goToNearbyBookSend(epub->getPath(), true) && replacementResume) {
        APP_STATE.setPendingOverlayResume(*replacementResume);
      }
      return;
    }
    case EpubReaderMenuAction::SELECT_CHAPTER: {
      int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
      {
        RenderLock lock(*this);
        if (section)
          tocIndex = section->getTocIndexForPage(section->currentPage);
        else if (pendingRelayoutReposition && cachedSpineIndex == currentSpineIndex && cachedTocIndex >= 0)
          tocIndex = cachedTocIndex;
      }
      const std::string path = epub->getPath();
      auto chapterSelection =
          makeUniqueNoThrow<EpubReaderChapterSelectionActivity>(renderer, mappedInput, epub, path, tocIndex);
      if (!chapterSelection) {
        LOG_ERR("ERE", "OOM: chapter selection activity");
        requestUpdate();
        break;
      }
      pauseReadingPaceTimer("chapter_selection");
      startActivityForResult(std::move(chapterSelection), [this, returnToReaderMenu](const ActivityResult& result) {
        if (!result.isCancelled) {
          const auto& chapterResult = std::get<ChapterResult>(result.data);
          RenderLock lock(*this);

          clearFootnotePreviewState();
          currentSpineIndex = chapterResult.spineIndex;

          // If anchor is not empty, it will be used later to calculate the page number.
          pendingAnchor = chapterResult.anchor;

          // Otherwise page 0 will be used.
          nextPageNumber = 0;

          section.reset();
          armReadingPaceWarmup("chapter_jump");
          pauseReadingPaceTimer("chapter_jump");
        } else if (returnToReaderMenu) {
          openReaderMenu();
        } else {
          requestUpdate();
        }
      });
      break;
    }
    case EpubReaderMenuAction::FOOTNOTES: {
      openFootnoteSelect(returnToReaderMenu);
      break;
    }
    case EpubReaderMenuAction::GO_TO_PERCENT: {
      float bookProgress = 0.0f;
      {
        // Serialize EPUB metadata/file access with the render task.
        RenderLock lock(*this);
        bookProgress = getCurrentBookProgressPercent();
      }
      pauseReadingPaceTimer("percent_selection");
      startActivityForResult(std::make_unique<EpubReaderPercentSelectionActivity>(renderer, mappedInput, bookProgress),
                             [this, returnToReaderMenu](const ActivityResult& result) {
                               if (!result.isCancelled) {
                                 jumpToPercent(std::get<PercentResult>(result.data).percent);
                               } else if (returnToReaderMenu) {
                                 openReaderMenu();
                               } else {
                                 requestUpdate();
                               }
                             });
      break;
    }
    case EpubReaderMenuAction::GO_TO_STABLE_PAGE: {
      uint32_t page = 0;
      uint32_t count = 0;
      {
        RenderLock lock(*this);
        count = epub ? epub->getReferencePageCount() : 0;
        if (count > 0 && section) {
          const int total = section->estimatedTotalPages();
          const float progress = total > 0 ? static_cast<float>(section->currentPage) / total : 0.0f;
          epub->resolveReferencePage(currentSpineIndex, progress, page, count);
        }
      }
      auto selector = makeUniqueNoThrow<EpubReaderPercentSelectionActivity>(renderer, mappedInput, page, count);
      if (!selector) {
        LOG_ERR("ERS", "Could not allocate stable page selector");
        requestUpdate();
        break;
      }
      pauseReadingPaceTimer("stable_page_selection");
      startActivityForResult(std::move(selector), [this, returnToReaderMenu](const ActivityResult& result) {
        if (!result.isCancelled) {
          jumpToStablePage(std::get<PageResult>(result.data).page);
        } else if (returnToReaderMenu) {
          openReaderMenu();
        } else {
          requestUpdate();
        }
      });
      break;
    }
    case EpubReaderMenuAction::ZOOM_IMAGE:
      if (!openImageZoom()) requestUpdate();
      break;
    case EpubReaderMenuAction::DISPLAY_QR: {
      if (section && section->currentPage >= 0 && section->currentPage < section->pageCount) {
        auto p = section->loadPage(section->currentPage);
        if (p) {
          std::string fullText;
          for (const auto& el : p->elements) {
            if (el->getTag() == TAG_PageLine) {
              const auto& line = static_cast<const PageLine&>(*el);
              if (line.getBlock()) {
                const auto& block = *line.getBlock();
                for (uint16_t i = 0; i < block.wordCount(); ++i) {
                  if (!fullText.empty()) fullText += " ";
                  fullText += block.wordText(i);
                }
              }
            }
          }
          if (!fullText.empty()) {
            pauseReadingPaceTimer("qr_display");
            startActivityForResult(std::make_unique<QrDisplayActivity>(renderer, mappedInput, fullText),
                                   [this, returnToReaderMenu](const ActivityResult&) {
                                     if (returnToReaderMenu)
                                       openReaderMenu();
                                     else
                                       requestUpdate();
                                   });
            break;
          }
        }
      }
      // If no text or page loading failed, just close menu
      requestUpdate();
      break;
    }
    case EpubReaderMenuAction::SAVE_CLIPPING: {
      startClipSelection();
      break;
    }
    case EpubReaderMenuAction::ASK_AI: {
#if CROSSINK_ASK_AI
      openAskAiMenu(returnToReaderMenu);
#elif CROSSINK_AI_VOICE
      (void)returnToReaderMenu;
      openAiAssistant(std::string());  // the row is "AI assistant" without Ask AI
#else
      requestUpdate();
#endif
      break;
    }
#if CROSSINK_TTS
    case EpubReaderMenuAction::READ_ALOUD_PLAY:
      toggleReadAloud();
      break;
    case EpubReaderMenuAction::READ_ALOUD_STOP:
      stopReadAloud();
      break;
    case EpubReaderMenuAction::READ_ALOUD_GO_TO_POSITION:
      goToReadingPosition();
      break;
    case EpubReaderMenuAction::READ_ALOUD_SETTINGS:
      openReadAloudSettings();
      break;
#endif
    case EpubReaderMenuAction::SEARCH_BOOK:
      openBookSearch(returnToReaderMenu);
      break;
    case EpubReaderMenuAction::LOOKUP: {
      if (!Dictionary::exists(epub->getCachePath().c_str())) {
        DictionaryNotice::show(renderer);
        if (returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
        break;
      }
      openWordSelect(/*framebufferContainsPage=*/false);
      break;
    }
    case EpubReaderMenuAction::LOOKUP_HISTORY: {
      pauseReadingPaceTimer("lookup_history");
      const BookReaderSettingsData bookSettings = loadBookReaderSettingsFile(epub->getCachePath());
      startActivityForResult(std::make_unique<LookedUpWordsActivity>(renderer, mappedInput, epub->getCachePath(),
                                                                     bookSettings.dictionarySdFontFamilyName,
                                                                     bookSettings.dictionaryFontPointSize),
                             [this, returnToReaderMenu](const ActivityResult&) {
                               resumeReadingPaceTimer("lookup_history_return");
                               if (returnToReaderMenu)
                                 openReaderMenu();
                               else
                                 requestUpdate();
                             });
      break;
    }
    case EpubReaderMenuAction::SET_BOOK_DICTIONARY: {
      pauseReadingPaceTimer("dictionary_select");
      startActivityForResult(std::make_unique<DictionarySelectActivity>(renderer, mappedInput, epub->getCachePath()),
                             [this, returnToReaderMenu](const ActivityResult&) {
                               resumeReadingPaceTimer("dictionary_select_return");
                               if (returnToReaderMenu)
                                 openReaderMenu();
                               else
                                 requestUpdate();
                             });
      break;
    }
    case EpubReaderMenuAction::GO_HOME: {
      onGoHome();
      return;
    }
    case EpubReaderMenuAction::DELETE_STATS: {
      if (!statsTrackingActive) break;
      pauseReadingPaceTimer("delete_stats_confirm");
      startActivityForResult(std::make_unique<ConfirmationActivity>(renderer, mappedInput,
                                                                    confirmationHeading(StrId::STR_DELETE_BOOK_STATS),
                                                                    epub ? epub->getTitle() : std::string{}),
                             [this, returnToReaderMenu](const ActivityResult& result) {
                               bool statsDeleted = false;
                               if (!result.isCancelled) {
                                 {
                                   RenderLock lock(*this);
                                   if (epub) {
                                     statsDeleted = BookReadingStats::remove(epub->getCachePath());
                                     if (statsDeleted) {
                                       resetCurrentBookStatsAfterDelete();
                                     }
                                   }
                                 }
                                 if (statsDeleted) {
                                   drawToast(renderer, tr(STR_BOOK_STATS_DELETED));
                                   delay(1000);
                                 } else {
                                   LOG_ERR("ERS", "Failed to delete book stats");
                                 }
                               }
                               resumeReadingPaceTimer("delete_stats_return");
                               if (result.isCancelled && returnToReaderMenu)
                                 openReaderMenu();
                               else
                                 requestUpdate();
                             });
      break;
    }
    case EpubReaderMenuAction::DELETE_CACHE: {
      pauseReadingPaceTimer("delete_cache_confirm");
      startActivityForResult(
          std::make_unique<ConfirmationActivity>(renderer, mappedInput, confirmationHeading(StrId::STR_DELETE_CACHE),
                                                 epub ? epub->getTitle() : std::string{}, false, true),
          [this, returnToReaderMenu](const ActivityResult& result) {
            if (result.isCancelled) {
              resumeReadingPaceTimer("delete_cache_cancel");
              if (returnToReaderMenu)
                openReaderMenu();
              else
                requestUpdate();
              return;
            }

            bool cacheDeleted = false;
            {
              RenderLock lock(*this);
              if (epub && section) {
                uint16_t backupSpine = currentSpineIndex;
                uint16_t backupPage = section->currentPage;
                const int backupPageCount = section->estimatedTotalPages();
                if (!saveProgress(backupSpine, backupPage, backupPageCount)) {
                  LOG_ERR("ERS", "Failed to save progress before cache clear");
                }
                stats.save(epub->getCachePath());
                section.reset();
                cacheDeleted = clearBookCachePreservingUserState(epub->getPath());
                epub->setupCacheDir();
                if (cacheDeleted) {
                  drawToast(renderer, tr(STR_BOOK_CACHE_DELETED));
                }
              }
            }
            if (cacheDeleted) {
              delay(1000);
            } else {
              LOG_ERR("ERS", "Failed to delete book cache");
            }
            onGoHome();
          });
      break;
    }
    case EpubReaderMenuAction::RESET_READING_PACE: {
      resetReadingPaceData();
      drawToast(renderer, tr(STR_READING_PACE_RESET));
      delay(1000);
      requestUpdate();
      break;
    }
    case EpubReaderMenuAction::RESET_BOOK_READER_SETTINGS: {
      pauseReadingPaceTimer("reset_reader_settings_confirm");
      auto confirmation = makeUniqueNoThrow<ConfirmationActivity>(
          renderer, mappedInput, confirmationHeading(StrId::STR_RESET_BOOK_READER_SETTINGS),
          epub ? epub->getTitle() : std::string{}, false, true);
      if (!confirmation) {
        LOG_ERR("ERS", "Could not allocate reader settings reset confirmation");
        resumeReadingPaceTimer("reset_reader_settings_alloc_failed");
        if (returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
        break;
      }
      startActivityForResult(std::move(confirmation), [this, returnToReaderMenu](const ActivityResult& result) {
        if (result.isCancelled) {
          resumeReadingPaceTimer("reset_reader_settings_cancelled");
          if (returnToReaderMenu)
            openReaderMenu();
          else
            requestUpdate();
          return;
        }

        bool settingsReset = false;
        if (epub) {
          {
            RenderLock lock(*this);
            settingsReset = resetBookReaderSettings(epub->getPath());
            if (settingsReset) {
              if (section) prepareCurrentSectionForRelayout();
              applyReaderSettings(globalReaderSettingsBeforeBook);
              initialBookReaderSettings = ActiveBookReaderSettingsData{};
              loadBookReaderSettings();
              if (automaticPageTurnActive) {
                lastPageTurnTime = millis();
                pageTurnDuration = static_cast<unsigned long>(getAutoPageTurnIntervalSeconds()) * 1000UL;
              }
              ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);
              section.reset();
            }
          }

          if (settingsReset) {
            ensureReaderSdFontLoaded(renderer, epub.get());
            drawToast(renderer, tr(STR_BOOK_READER_SETTINGS_RESET));
            delay(1000);
          } else {
            LOG_ERR("ERS", "Failed to reset reader settings for current book");
          }
        } else {
          LOG_ERR("ERS", "Could not reset reader settings without an open book");
        }
        resumeReadingPaceTimer("reset_reader_settings_return");
        if (!settingsReset && returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
      });
      break;
    }
    case EpubReaderMenuAction::SET_BOOK_READER_SETTINGS_AS_DEFAULT: {
      pauseReadingPaceTimer("reader_defaults_confirm");
      const auto back = [this, returnToReaderMenu] {
        resumeReadingPaceTimer("reader_defaults_return");
        if (returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
      };
      auto confirmation = makeUniqueNoThrow<ConfirmationActivity>(
          renderer, mappedInput, confirmationHeading(StrId::STR_SET_BOOK_READER_SETTINGS_AS_DEFAULT),
          epub ? epub->getTitle() : std::string{}, false, true);
      if (!confirmation) {
        LOG_ERR("ERS", "Could not allocate reader defaults confirmation");
        back();
        break;
      }
      startActivityForResult(std::move(confirmation), [this, back](const ActivityResult& result) {
        if (result.isCancelled) {
          back();
          return;
        }
        bool saved = false;
        {
          RenderLock lock(*this);
          saved = promoteBookReaderSettingsToGlobal();
        }
        if (!saved) LOG_ERR("ERS", "Could not finish saving the default reader settings");
        drawToast(renderer,
                  saved ? tr(STR_SAVED_AS_DEFAULT_READER_SETTINGS) : tr(STR_SAVE_DEFAULT_READER_SETTINGS_FAILED));
        delay(1000);
        if (!saved) {
          back();
          return;
        }
        resumeReadingPaceTimer("reader_defaults_return");
        requestUpdate();
      });
      break;
    }
    case EpubReaderMenuAction::SCREENSHOT: {
      {
        RenderLock lock(*this);
        pendingScreenshot = true;
      }
      requestUpdate();
      break;
    }
    case EpubReaderMenuAction::READING_STATS: {
      if (!statsTrackingActive) break;
      // Include elapsed time from the current session in the display stats.
      BookReadingStats displayStats = stats;
      if (statsTrackingActive) {
        uint32_t currentPageSeconds = 0;
        displayStats.totalReadingSeconds = displayStats.totalReadingSeconds > UINT32_MAX - sessionReadingSeconds
                                               ? UINT32_MAX
                                               : displayStats.totalReadingSeconds + sessionReadingSeconds;
        if (currentPageReadingSecondsForStats(currentPageSeconds, "book_stats_preview")) {
          displayStats.totalReadingSeconds = displayStats.totalReadingSeconds > UINT32_MAX - currentPageSeconds
                                                 ? UINT32_MAX
                                                 : displayStats.totalReadingSeconds + currentPageSeconds;
        }
      }
      uint32_t estimatedTimeLeftSeconds = 0;
      const bool hasEstimatedTimeLeft = estimateTimeLeftSeconds(true, estimatedTimeLeftSeconds);
      displayStats.estimatedTimeLeftSeconds = hasEstimatedTimeLeft ? estimatedTimeLeftSeconds : 0;
      const bool hasSyncedStats = GlobalReadingStats::hasSyncedStats();
      const GlobalReadingStats displayAllDevicesStats =
          hasSyncedStats ? GlobalReadingStats::loadAggregated(globalStats) : GlobalReadingStats{};
      pauseReadingPaceTimer("book_stats");
      auto statsActivity =
          hasSyncedStats
              ? std::make_unique<BookStatsActivity>(renderer, mappedInput, epub->getTitle(), epub->getCachePath(),
                                                    displayStats, getCurrentBookProgressPercent(), hasEstimatedTimeLeft,
                                                    estimatedTimeLeftSeconds, globalStats, displayAllDevicesStats)
              : std::make_unique<BookStatsActivity>(renderer, mappedInput, epub->getTitle(), epub->getCachePath(),
                                                    displayStats, getCurrentBookProgressPercent(), hasEstimatedTimeLeft,
                                                    estimatedTimeLeftSeconds, globalStats);
      statsActivity->setSyncBookPath(epub->getPath());
      statsActivity->addReadingSpeed(unsavedReadingSpeed);
      startActivityForResult(std::move(statsActivity), [this, returnToReaderMenu](const ActivityResult&) {
        handleBookStatsReturn(returnToReaderMenu);
      });
      break;
    }
    case EpubReaderMenuAction::TOGGLE_BOOK_STATS_TRACKING: {
      if (!epub || !SETTINGS.shouldTrackReadingStats()) break;
      const bool enabled = !bookStatsEnabled;
      if (!BookStatsTracking::setBookEnabled(epub->getCachePath(), enabled)) {
        const std::string error = std::string(tr(STR_TRACK_READING_STATS)) + " " + tr(STR_FAILED_LOWER);
        drawToast(renderer, error.c_str());
      }
      bookStatsEnabled = BookStatsTracking::isBookEnabled(epub->getCachePath());
      syncStatsTrackingState();
      requestUpdate();
      break;
    }
    case EpubReaderMenuAction::TOGGLE_COMPLETED: {
      const bool markCompleted = !stats.isCompleted;
      setBookCompleted(markCompleted);
      showCompletedFeedback(markCompleted);
      requestUpdate();
      break;
    }
    case EpubReaderMenuAction::SYNC: {
      if (!KOREADER_STORE.hasCredentials()) {
        pauseReadingPaceTimer("koreader_settings");
        if (!saveProgressBeforeRestart()) {
          resumeReadingPaceTimer("restart_save_failed");
          requestUpdate();
          return;
        }
        startActivityForResult(std::make_unique<KOReaderSettingsActivity>(renderer, mappedInput),
                               [this, returnToReaderMenu](const ActivityResult&) {
                                 resumeReadingPaceTimer("koreader_settings_return");
                                 saveGlobalSettingsPreservingBookOverrides();
                                 if (returnToReaderMenu)
                                   openReaderMenu();
                                 else
                                   requestUpdate();
                               });
      } else {
        // Persist current position so the reader resumes at the right page on return.
        // goToReader() depends on this file, so abort the sync if the write fails.
        const bool saved = saveProgressBeforeRestart();
        if (!saved) {
          LOG_ERR("KOSync", "Aborting sync because current progress could not be saved");
          pendingSyncSaveError = true;
          requestUpdate();
          return;
        }

        // ActivityManager owns this one-shot handoff across deferred reader teardown.
        auto restartActivity = makeUniqueNoThrow<KOReaderSyncActivity>(renderer, mappedInput, SETTINGS.orientation);
        if (!restartActivity) {
          LOG_ERR("KOSync", "OOM: restart handoff (free=%u maxAlloc=%u)", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
          drawToast(renderer, tr(STR_KOREADER_SYNC_LOW_MEMORY));
          delay(1200);
          requestUpdate();
          break;
        }

        if (replacementResume) APP_STATE.setPendingOverlayResume(*replacementResume);
        pauseReadingPaceTimer("sync_progress");
        activityManager.replaceActivity(std::move(restartActivity));
      }
      break;
    }
    case EpubReaderMenuAction::NEARBY_POSITION_SYNC: {
      const int currentPage = section ? section->currentPage : nextPageNumber;
      const int totalPages = section ? section->estimatedTotalPages() : std::max(1, cachedChapterTotalPageCount);
      std::optional<uint16_t> paragraphIndex;
      std::optional<uint16_t> listItemIndex;
      if (section) {
        getSyncPageAnchors(*section, currentPage, paragraphIndex, listItemIndex);
      }

      CrossPointPosition localPos = {currentSpineIndex, currentPage, totalPages};
      if (section && currentPage >= 0 && currentPage < section->pageCount) {
        if (const auto offset = section->getVisibleTextOffsetForPage(static_cast<uint16_t>(currentPage))) {
          localPos.visibleTextOffset = *offset;
          localPos.hasVisibleTextOffset = true;
        }
      }
      if (paragraphIndex.has_value()) {
        localPos.paragraphIndex = *paragraphIndex;
        localPos.hasParagraphIndex = true;
      }
      if (listItemIndex.has_value()) {
        localPos.liIndex = *listItemIndex;
        localPos.hasLiIndex = true;
      }
      const DocumentMatchMethod matchMethod = KOREADER_STORE.getMatchMethod();
      const PositionCoordinateSpace coordinateSpace = matchMethod == DocumentMatchMethod::FILENAME
                                                          ? PositionCoordinateSpace::SourceDocument
                                                          : PositionCoordinateSpace::CurrentDocument;
      KOReaderPosition localKoPos = ProgressMapper::toKOReader(epub, localPos, coordinateSpace);
      if (!localKoPos.valid) {
        LOG_ERR("NBPS", "Cannot resolve nearby sync position (needs re-optimization=%d)",
                localKoPos.needsReoptimization);
        drawToast(renderer,
                  localKoPos.needsReoptimization ? tr(STR_SYNC_REOPTIMIZE_REQUIRED) : tr(STR_SYNC_FAILED_MSG));
        delay(1200);
        requestUpdate();
        break;
      }
      const int tocIdx = epub->getTocIndexForSpineIndex(currentSpineIndex);
      std::string localChapterName = (tocIdx >= 0) ? epub->getTocItem(tocIdx).title : "";
      const std::string savedEpubPath = epub->getPath();

      if (progressSaveDebouncer.preservesFallback((static_cast<uint32_t>(currentSpineIndex) << 16) |
                                                  static_cast<uint16_t>(currentPage)) ||
          !saveProgress(currentSpineIndex, currentPage, totalPages)) {
        LOG_ERR("NBPS", "Aborting nearby position sync because current progress could not be saved");
        pendingSyncSaveError = true;
        requestUpdate();
        return;
      }

      LOG_DBG("NBPS", "Releasing section for nearby position sync (heap before: %u)", (unsigned)ESP.getFreeHeap());
      {
        RenderLock lock(*this);
        if (section) {
          nextPageNumber = section->currentPage;
        }
        section.reset();
      }
      LOG_DBG("NBPS", "Section released for nearby position sync (heap after: %u)", (unsigned)ESP.getFreeHeap());

      auto syncActivity = makeUniqueNoThrow<NearbyBookPositionSyncActivity>(
          renderer, mappedInput, epub, savedEpubPath, currentSpineIndex, currentPage, totalPages, std::move(localKoPos),
          std::move(localChapterName), matchMethod, paragraphIndex, listItemIndex);
      if (!syncActivity) {
        LOG_ERR("NBPS", "OOM opening nearby position sync");
        requestUpdate();
        break;
      }
      if (replacementResume) APP_STATE.setPendingOverlayResume(*replacementResume);
      pauseReadingPaceTimer("nearby_position_sync");
      activityManager.replaceActivity(std::move(syncActivity));
      break;
    }
    case EpubReaderMenuAction::BOOKMARK_TOGGLE: {
      const int bookmarkPageCount = section ? section->estimatedTotalPages() : 0;
      if (activeFootnotePreview || !section || bookmarkPageCount == 0 || section->pageCount == 0) break;
      const uint16_t spine = static_cast<uint16_t>(currentSpineIndex);
      const float progress = static_cast<float>(section->currentPage) / static_cast<float>(bookmarkPageCount);

      if (BOOKMARKS.hasBookmarkForPage(spine, progress, bookmarkPageCount)) {
        BOOKMARKS.removeBookmarkForPage(spine, progress, bookmarkPageCount);
        bookmarkFeedbackType = BookmarkFeedbackType::Removed;
      } else {
        const char* chapterTitle = nullptr;
        std::string titleStr;
        const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
        if (tocIndex != -1) {
          titleStr = epub->getTocItem(tocIndex).title;
          chapterTitle = titleStr.c_str();
        }
        uint16_t paragraphIndex = UINT16_MAX;
        if (const auto pIdx = section->getParagraphIndexForPage(static_cast<uint16_t>(section->currentPage))) {
          paragraphIndex = *pIdx;
        }
        char snippet[BOOKMARK_SNIPPET_MAX] = {};
        if (auto page = section->loadPage(section->currentPage)) {
          buildBookmarkSnippet(*page, snippet, sizeof(snippet));
        }
        const auto addResult =
            BOOKMARKS.addBookmark(spine, progress, bookmarkPageCount, chapterTitle, paragraphIndex, snippet);
        bookmarkFeedbackType = addResult == BookmarkStore::AddResult::Added ? BookmarkFeedbackType::Added
                               : addResult == BookmarkStore::AddResult::LimitReached
                                   ? BookmarkFeedbackType::LimitReached
                                   : BookmarkFeedbackType::Unavailable;
      }
      pendingBookmarkFeedback = true;
      bookmarkFeedbackShowTime = millis();
      requestUpdate();
      break;
    }
    case EpubReaderMenuAction::VIEW_BOOKMARKS: {
      auto bookmarkList = makeUniqueNoThrow<EpubReaderBookmarkListActivity>(renderer, mappedInput);
      if (!bookmarkList) {
        LOG_ERR("ERS", "OOM: bookmark list activity (%u bytes)",
                static_cast<unsigned>(sizeof(EpubReaderBookmarkListActivity)));
        requestUpdate();
        break;
      }
      pauseReadingPaceTimer("bookmark_list");
      startActivityForResult(std::move(bookmarkList), [this, returnToReaderMenu](const ActivityResult& result) {
        if (!result.isCancelled) {
          const auto& bm = std::get<BookmarkResult>(result.data);
          RenderLock lock(*this);
          clearFootnotePreviewState();
          if (section && currentSpineIndex == bm.spineIndex) {
            bool resolved = false;
            const uint16_t fallbackPage =
                pageFromStoredProgress(bm.progress, static_cast<uint16_t>(section->estimatedTotalPages()));
            if (bm.paragraphIndex != UINT16_MAX) {
              section->currentPage = resolveParagraphJumpPage(*section, bm.paragraphIndex, fallbackPage);
              resolved = true;
              LOG_DBG("ERS", "Resolved bookmark paragraph %u to page %d", bm.paragraphIndex, section->currentPage);
            }
            if (!resolved) {
              section->currentPage = fallbackPage;
            }
            nextPageNumber = section->currentPage;
            pendingPercentJump = false;
            pendingParagraphIndex = UINT16_MAX;
          } else {
            currentSpineIndex = bm.spineIndex;
            pendingSpineProgress = bm.progress;
            pendingParagraphIndex = bm.paragraphIndex;
            pendingPercentJump = true;
            section.reset();
          }
          armReadingPaceWarmup("bookmark_jump");
          pauseReadingPaceTimer("bookmark_jump");
        } else {
          resumeReadingPaceTimer("bookmark_list_cancel");
          if (returnToReaderMenu) {
            openReaderMenu();
            return;
          }
        }
        requestUpdate();
      });
      break;
    }
    case EpubReaderMenuAction::VIEW_CLIPPINGS: {
      pauseReadingPaceTimer("clipping_list");
      startActivityForResult(std::make_unique<EpubReaderClippingListActivity>(renderer, mappedInput),
                             [this, returnToReaderMenu](const ActivityResult& result) {
                               if (!result.isCancelled) {
                                 const auto& clipping = std::get<ClippingJumpResult>(result.data);
                                 handleClippingJump(clipping);
                               } else {
                                 resumeReadingPaceTimer("clipping_list_cancel");
                                 if (returnToReaderMenu) {
                                   openReaderMenu();
                                   return;
                                 }
                               }
                               requestUpdate();
                             });
      break;
    }
    case EpubReaderMenuAction::DELETE_BOOKMARKS: {
      pauseReadingPaceTimer("delete_bookmarks_confirm");
      startActivityForResult(
          std::make_unique<ConfirmationActivity>(renderer, mappedInput,
                                                 confirmationHeading(StrId::STR_DELETE_BOOKMARKS),
                                                 epub ? epub->getTitle() : std::string{}),
          [this, returnToReaderMenu](const ActivityResult& result) {
            if (!result.isCancelled) {
              BOOKMARKS.clearAll();
            }
            resumeReadingPaceTimer(result.isCancelled ? "delete_bookmarks_cancel" : "delete_bookmarks_return");
            if (result.isCancelled && returnToReaderMenu)
              openReaderMenu();
            else
              requestUpdate();
          });
      break;
    }
    case EpubReaderMenuAction::AUTO_PAGE_TURN:
      openAutoPageTurnIntervalPicker(false, returnToReaderMenu);
      break;
    case EpubReaderMenuAction::CONTROLS_OPTIONS: {
      auto controls = makeUniqueNoThrow<ControlsOptionsActivity>(renderer, mappedInput);
      if (!controls) {
        LOG_ERR("ERS", "Could not allocate controls settings");
        requestUpdate();
        break;
      }
      beginGlobalSettingsEdit();
      startActivityForResult(std::move(controls), [this, returnToReaderMenu](const ActivityResult&) {
        endGlobalSettingsEdit();
        if (returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
      });
      break;
    }
    case EpubReaderMenuAction::ROTATE_SCREEN:
    case EpubReaderMenuAction::READER_OPTIONS:
      break;
  }
}

std::unique_ptr<Activity> EpubReaderActivity::createFrontlightReadingStatsActivity() {
  if (!statsTrackingActive) return {};
  if (!epub) return {};

  BookReadingStats displayStats = stats;
  if (statsTrackingActive) {
    displayStats.totalReadingSeconds = displayStats.totalReadingSeconds > UINT32_MAX - sessionReadingSeconds
                                           ? UINT32_MAX
                                           : displayStats.totalReadingSeconds + sessionReadingSeconds;
    uint32_t currentPageSeconds = 0;
    if (currentPageReadingSecondsForStats(currentPageSeconds, "frontlight_stats_preview")) {
      displayStats.totalReadingSeconds = displayStats.totalReadingSeconds > UINT32_MAX - currentPageSeconds
                                             ? UINT32_MAX
                                             : displayStats.totalReadingSeconds + currentPageSeconds;
    }
  }

  uint32_t estimatedTimeLeftSeconds = 0;
  const bool hasEstimatedTimeLeft = estimateTimeLeftSeconds(true, estimatedTimeLeftSeconds);
  displayStats.estimatedTimeLeftSeconds = hasEstimatedTimeLeft ? estimatedTimeLeftSeconds : 0;
  const bool hasSyncedStats = GlobalReadingStats::hasSyncedStats();
  auto statsActivity =
      hasSyncedStats
          ? makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, epub->getTitle(), epub->getCachePath(),
                                                 displayStats, getCurrentBookProgressPercent(), hasEstimatedTimeLeft,
                                                 estimatedTimeLeftSeconds, globalStats,
                                                 GlobalReadingStats::loadAggregated(globalStats))
          : makeUniqueNoThrow<BookStatsActivity>(renderer, mappedInput, epub->getTitle(), epub->getCachePath(),
                                                 displayStats, getCurrentBookProgressPercent(), hasEstimatedTimeLeft,
                                                 estimatedTimeLeftSeconds, globalStats);
  if (statsActivity) {
    statsActivity->setSyncBookPath(epub->getPath());
    statsActivity->addReadingSpeed(unsavedReadingSpeed);
  }
  return statsActivity;
}

bool EpubReaderActivity::getFrontlightPanelBookDetails(FrontlightPanelBookDetails& details) {
  RenderLock lock(*this);
  if (!epub) return false;

  details.title = epub->getTitle();
  details.author = epub->getAuthor();
  // A footnote preview moves the spine to the notes file; don't title it as a chapter.
  details.chapter = activeFootnotePreview ? std::string{} : currentChapterTitle();
  details.progressPercent = clampPercent(static_cast<int>(getCurrentBookProgressPercent() + 0.5f));
  int chapterPage = section ? section->currentPage + 1 : 0;
  int chapterPageCount = section ? section->estimatedTotalPages() : 0;
  bool chapterPageCountEstimated = section && (section->isBuilding() || section->isPartial());
  if (section && !activeFootnotePreview) {
    float chapterProgress = 0.0f;
    resolveChapterGroupPageProgress(chapterPage, chapterPageCount, chapterProgress, chapterPageCountEstimated);
  }
  details.chapterPage = static_cast<uint32_t>(chapterPage);
  details.chapterPageCount = static_cast<uint32_t>(chapterPageCount);
  details.chapterPageCountEstimated = chapterPageCountEstimated;
  return true;
}

std::string EpubReaderActivity::currentChapterTitle() const {
  if (!epub) return {};
  int titleSpineIndex = currentSpineIndex;
  int groupLastSpineIndex = currentSpineIndex;
  epub->resolveChapterGroupRange(currentSpineIndex, titleSpineIndex, groupLastSpineIndex);
  const int tocIndex = epub->getTocIndexForSpineIndex(titleSpineIndex);
  if (tocIndex < 0 || tocIndex >= epub->getTocItemsCount()) return {};
  return epub->getTocItem(tocIndex).title;
}

void EpubReaderActivity::onFrontlightPanelOpened() {
  clearPendingManualPageTurns();
  pauseReadingPaceTimer("frontlight_panel");
  saveProgressBeforeRestart();
  globalStatsResetRevisionAtPanelOpen = GlobalReadingStats::localResetRevision();
  ttfRenderGenerationAtPanelOpen = sdFontSystem.scalableRenderOptionsGeneration();
}

void EpubReaderActivity::onFrontlightPanelClosed() {
  // Keep live counters: the drawer stats screen may have saved a preview that
  // already includes the pending session.
  if (epub) importBookStatsEdits(stats, BookReadingStats::load(epub->getCachePath()));
  refreshGlobalStatsAfterOverlay(globalStats, globalStatsResetRevisionAtPanelOpen);
  // A shortcut can unwind the drawer without its result, so detect TTF reloads
  // directly instead of relying only on FrontlightPanelResult.
  if (sdFontSystem.scalableRenderOptionsGeneration() != ttfRenderGenerationAtPanelOpen) {
    pendingTtfRenderRelayout = true;
  }
  resumeReadingPaceTimer("frontlight_panel_return");
  requestUpdate();
}

void EpubReaderActivity::relayoutAfterTtfRenderChange() {
  pendingTtfRenderRelayout = false;
  clearPendingManualPageTurns();
  ensureReaderSdFontLoaded(renderer, epub.get());
  RenderLock lock(*this);
  prepareCurrentSectionForRelayout();
  section.reset();
}

bool EpubReaderActivity::handleFrontlightPanelResult(const FrontlightPanelResult& result) {
  if (!epub) return false;
  bool handled = false;
  if (result.ttfRenderingChanged || pendingTtfRenderRelayout) {
    relayoutAfterTtfRenderChange();
    handled = true;
  }
  if (result.action == FrontlightPanelAction::None) return handled;
  if (result.action == FrontlightPanelAction::RotateClockwise) {
    applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, true));
    requestUpdate();
    return true;
  }
  if (result.action != FrontlightPanelAction::SyncProgress &&
      result.action != FrontlightPanelAction::NearbyPositionSync &&
      result.action != FrontlightPanelAction::SendNearbyBook) {
    return false;
  }

  PendingOverlayResume resume;
  resume.origin = PendingOverlayOrigin::Reader;
  resume.overlay = PendingOverlayType::FrontlightDrawer;
  resume.selectedIndex = result.state.selectedAction;
  resume.bookPath = epub->getPath();
  if (result.action == FrontlightPanelAction::SyncProgress) {
    if (!KOREADER_STORE.hasCredentials()) return startGlobalSyncProgress();
    resume.readerOrientation = SETTINGS.orientation;
    resume.preserveReaderOrientation = true;
    // Use the reader's save-and-handoff path; a direct network restart skips onExit().
    onReaderMenuConfirm(EpubReaderMenuAction::SYNC, false, &resume);
    return true;
  }
  if (result.action == FrontlightPanelAction::NearbyPositionSync) {
    onReaderMenuConfirm(EpubReaderMenuAction::NEARBY_POSITION_SYNC, false, &resume);
    return true;
  }
  if (!activityManager.goToNearbyBookSend(epub->getPath(), true)) return false;
  APP_STATE.setPendingOverlayResume(std::move(resume));
  return true;
}

bool EpubReaderActivity::handleExternalReaderMenuAction(const uint8_t action) {
  // READING_STATS: a sync started there returns to that screen.
  if (action != static_cast<uint8_t>(EpubReaderMenuAction::NEARBY_POSITION_SYNC) &&
      action != static_cast<uint8_t>(EpubReaderMenuAction::READING_STATS))
    return false;
  onReaderMenuConfirm(static_cast<EpubReaderMenuAction>(action));
  return true;
}

bool EpubReaderActivity::restorePendingOverlay(const PendingOverlayResume& resume) {
  if (!epub || resume.overlay != PendingOverlayType::ReaderDrawer || resume.bookPath != epub->getPath()) return false;
  touchReaderDrawerState.tab =
      static_cast<ReaderDrawerTab>(std::min<uint8_t>(resume.tab, static_cast<uint8_t>(ReaderDrawerTab::Count) - 1));
  touchReaderDrawerState.pane = static_cast<ReaderDrawerPane>(resume.pane);
  touchReaderDrawerState.selectedIndex = resume.selectedIndex;
  restoreReaderDrawerScroll(touchReaderDrawerState, resume.scrollPosition);
  openReaderMenu();
  return true;
}

void EpubReaderActivity::reindexCurrentSection() {
  clearPendingManualPageTurns();
  const bool restorePreviewPosition = activeFootnotePreview;
  {
    RenderLock lock(*this);
    // Saving releases the incremental parser's SD handle. Serialize that close
    // with parseStep() so the render task cannot read a just-closed HalFile.
    saveCurrentBookReaderSettings();
    ensureReaderSdFontLoaded(renderer, epub.get());
    if (!restorePreviewPosition) {
      openingFeedback.showIndexing(renderer);
      prepareCurrentSectionForRelayout();
      section.reset();
      // The newly selected SD font can still hold glyph and advance-table caches from
      // the previous page. Release them before the relayout so the parser gets a
      // contiguous allocation window instead of reporting a memory failure as an
      // invalid book. The renderer reloads the active font lazily while parsing.
      releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "reader setting reindex");
    }
  }
  if (restorePreviewPosition) {
    restoreSavedPosition();
    return;
  }
  requestUpdate();
}

void EpubReaderActivity::openFileTransfer() {
  clearPendingManualPageTurns();
  pauseReadingPaceTimer("file_transfer");
  saveProgressBeforeRestart();

  activityManager.goToFileTransfer(epub ? epub->getPath() : std::string{});
}

void EpubReaderActivity::openAutoPageTurnIntervalPicker(const bool ignoreInitialConfirmRelease,
                                                        const bool returnToReaderMenu) {
  clearPendingManualPageTurns();
  pauseReadingPaceTimer("auto_turn_interval");
  startActivityForResult(
      std::make_unique<IntervalSelectionActivity>(
          renderer, mappedInput, "EpubReaderAutoPageTurnInterval", StrId::STR_AUTO_TURN_INTERVAL_SECONDS,
          getAutoPageTurnIntervalSeconds(), MIN_AUTO_PAGE_TURN_INTERVAL_S, MAX_AUTO_PAGE_TURN_INTERVAL_S, 1, 5,
          StrId::STR_NONE_OPT, /*readerActivity=*/true,
          /*allowPowerAsConfirm=*/true, ignoreInitialConfirmRelease,
          /*showPercentValue=*/false, StrId::STR_NONE_OPT,
          /*overrideDisabledReaderTouchscreen=*/true,
          /*showTouchHeaderBackButton=*/false, /*valueFormatter=*/nullptr, /*tapStep=*/5),
      [this, returnToReaderMenu](const ActivityResult& result) {
        if (!result.isCancelled) {
          setAutoPageTurnIntervalSeconds(static_cast<uint16_t>(std::get<IntervalResult>(result.data).value));
        } else {
          resumeReadingPaceTimer("auto_turn_interval_cancel");
        }
        if (returnToReaderMenu)
          openReaderMenu();
        else
          requestUpdate();
      });
}

void EpubReaderActivity::startClipSelection(const DictionaryClippingRequest* dictionaryRequest,
                                            const bool ignoreInitialBackRelease) {
  if (!section || !epub) {
    requestUpdate();
    return;
  }

  ReaderViewportLayout layout{};
  ClipWordStore wordStore;
  int readerFontId = 0;
  int startPage = 0;
  std::string bookTitle;
  std::string author;
  std::string chapterTitle;
  std::unique_ptr<ClipAdvanceCollector> advanceCollector;
  uint8_t clipAdvanceCapLoggedStyles = 0;
  uint32_t clippingLayoutSignature = 0;

  MemoryBudget::logHeapShape("clip.before");

  {
    RenderLock lock(*this);
    if (!section || !epub) {
      requestUpdate();
      return;
    }

    clippingLayoutSignature = clippingWordLayoutSignature(section->layoutSignature());
    layout = computeReaderViewportLayout(renderer, automaticPageTurnActive);
    readerFontId = activeSectionFontId > 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
    startPage = section->currentPage;
    if (renderer.isSdCardFont(readerFontId)) {
      // Four 256-entry buckets (~4.2 KB plus reusable RTL strings) cannot fit
      // on the reader task stack. They live only while clipping pages are scanned.
      advanceCollector = makeUniqueNoThrow<ClipAdvanceCollector>();
      if (!advanceCollector) {
        LOG_ERR("CLIP", "OOM: clipping advance collector (%u bytes)",
                static_cast<unsigned>(sizeof(ClipAdvanceCollector)));
        section->currentPage = startPage;
#if CROSSINK_AI
        pendingAiTask = -1;
#endif
        drawToast(renderer, tr(STR_MEMORY_ERROR));
        requestUpdate();
        return;
      }
    }
    const int lineHeight = renderer.getLineHeight(readerFontId);
    const int pagesToLoad = std::min(3, section->pageCount - startPage);
    static constexpr size_t MAX_CLIP_SELECTION_WORDS = 240;
    static constexpr uint32_t CLIP_SELECTION_WORD_RESERVE_HEADROOM = 16U * 1024U;
    static constexpr size_t CLIP_SELECTION_INITIAL_TEXT_RESERVE = 4U * 1024U;
    // Page density varies with font size and layout. Keep the fixed memory cap,
    // but do not mistake the old 80-words-per-page reserve estimate for a limit.
    const size_t maxSelectableWords = pagesToLoad > 0 ? MAX_CLIP_SELECTION_WORDS : 0;
    const uint32_t wordReserveBytes = static_cast<uint32_t>(maxSelectableWords * sizeof(WordRef));
    const auto heapBeforeWords = MemoryBudget::snapshot();
    // xteink-pokemon: readers with PSRAM send these allocations there (CROSSINK_EXTMEM_MALLOC_BYTES), so its largest
    // block counts too. On the Metalio Plus internal RAM alone sat just under the mark after an AI answer (25.5 KB
    // largest block) and the selection toolbar's Ask AI did nothing.
    uint32_t largestBlock = heapBeforeWords.maxAllocHeap;
#if defined(ARDUINO_ARCH_ESP32) && !defined(SIMULATOR)
    if (psramHeapAvailable()) {
      largestBlock =
          std::max<uint32_t>(largestBlock, static_cast<uint32_t>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)));
    }
#endif
    if (largestBlock < wordReserveBytes + CLIP_SELECTION_WORD_RESERVE_HEADROOM) {
      LOG_ERR("CLIP", "Low heap for clipping selection (%u free, %u max alloc, need block %u); skipping",
              heapBeforeWords.freeHeap, heapBeforeWords.maxAllocHeap,
              wordReserveBytes + CLIP_SELECTION_WORD_RESERVE_HEADROOM);
      section->currentPage = startPage;
#if CROSSINK_AI
      pendingAiTask = -1;
#endif
      drawToast(renderer, tr(STR_MEMORY_ERROR));  // said, not silently skipped
      requestUpdate();
      return;
    }
    wordStore.words.reserve(maxSelectableWords);
    wordStore.textPool.reserve(CLIP_SELECTION_INITIAL_TEXT_RESERVE);
    bool wordLimitLogged = false;
    bool textPoolLimitLogged = false;
    bool textPoolFull = false;

    for (int pageIdx = 0; pageIdx < pagesToLoad; ++pageIdx) {
      if (textPoolFull) break;
      section->currentPage = startPage + pageIdx;
      auto page = section->loadPage(section->currentPage);
      if (!page) break;

      if (advanceCollector) {
        advanceCollector->reset();
        forEachPageTextLine(*page, [&](const PageTextLine& line) {
          const auto& block = *line.block;
          for (uint16_t i = 0; i < block.wordCount(); ++i) {
            const uint8_t style = static_cast<uint8_t>(block.wordStyle(i)) & 0x03;
            const char* wordText = block.wordText(i);
            advanceCollector->addLogicalText(style, wordText);
            if ((advanceCollector->truncatedStyles & static_cast<uint8_t>(1U << style)) == 0) {
              if (renderer.collectSdCardFontShapedRtlCodepoints(
                      wordText, advanceCollector->codepoints[style], advanceCollector->counts[style],
                      CLIP_ADVANCE_CODEPOINT_CAPACITY, advanceCollector->rtlTokenScratch,
                      advanceCollector->rtlVisualScratch)) {
                advanceCollector->truncatedStyles |= static_cast<uint8_t>(1U << style);
              }
            }
          }
          return true;
        });
        for (uint8_t style = 0; style < ClipAdvanceCollector::STYLE_COUNT; ++style) {
          if ((advanceCollector->truncatedStyles & static_cast<uint8_t>(1U << style)) &&
              (clipAdvanceCapLoggedStyles & static_cast<uint8_t>(1U << style)) == 0) {
            LOG_ERR("CLIP", "SD-font advance bucket cap hit for style %u; using glyph-miss fallback", style);
            clipAdvanceCapLoggedStyles |= static_cast<uint8_t>(1U << style);
          }
          if (advanceCollector->counts[style] > 0) {
            renderer.ensureSdCardFontReady(readerFontId, advanceCollector->codepoints[style],
                                           advanceCollector->counts[style], false, false,
                                           static_cast<uint8_t>(1U << style));
          }
        }
        MemoryBudget::logHeapShape("clip.after_advance_batch");
      }

      // The pool keeps each word NUL-terminated, so estimate the page once
      // and grow once before collecting it instead of reallocating per word.
      // If the current page alone exceeds the selection cap, retain a bounded
      // window around its middle instead of the leading words. That keeps the
      // initial cursor aligned with button-driven dictionary selection.
      size_t pageTextBytes = 0;
      const size_t remainingWords = maxSelectableWords - wordStore.words.size();
      size_t pageSelectableWords = 0;
      forEachPageTextLine(*page, [&](const PageTextLine& line) {
        const auto& block = *line.block;
        for (uint16_t i = 0; i < block.wordCount(); ++i) {
          const char* wordText = block.wordText(i);
          if (!hasVisibleWordText(wordText)) continue;
          if (pageWordGeometry(renderer, readerFontId, line, block, i).width > 0) ++pageSelectableWords;
        }
        return true;
      });
      size_t firstWordToKeep = 0;
      size_t wordsToKeep = 0;
      if (dictionaryRequest) {
        // Dictionary requests name stable page-local word ordinals. Retain the
        // requested interval instead of the leading page words, so a dense
        // first page cannot evict a valid endpoint on the following page.
        const bool pageIsInRequestedRange =
            pageIdx >= dictionaryRequest->firstPageOffset && pageIdx <= dictionaryRequest->lastPageOffset;
        if (pageIsInRequestedRange) {
          firstWordToKeep = pageIdx == dictionaryRequest->firstPageOffset ? dictionaryRequest->firstPageWordOrdinal : 0;
          const size_t endWordExclusive = pageIdx == dictionaryRequest->lastPageOffset
                                              ? static_cast<size_t>(dictionaryRequest->lastPageWordOrdinal) + 1U
                                              : pageSelectableWords;
          if (firstWordToKeep < pageSelectableWords && firstWordToKeep < endWordExclusive) {
            const size_t requestedWords = std::min(endWordExclusive, pageSelectableWords) - firstWordToKeep;
            wordsToKeep = std::min(remainingWords, requestedWords);
          }
        }
      } else {
        firstWordToKeep =
            pageIdx == 0 && pageSelectableWords > remainingWords ? (pageSelectableWords - remainingWords) / 2 : 0;
        wordsToKeep = std::min(remainingWords, pageSelectableWords - firstWordToKeep);
      }
      size_t selectableWordIndex = 0;
      size_t estimatedWords = 0;
      forEachPageTextLine(*page, [&](const PageTextLine& line) {
        if (estimatedWords >= wordsToKeep) return false;
        const auto& block = *line.block;
        for (uint16_t i = 0; i < block.wordCount() && estimatedWords < wordsToKeep; ++i) {
          const char* wordText = block.wordText(i);
          if (!hasVisibleWordText(wordText)) continue;
          if (pageWordGeometry(renderer, readerFontId, line, block, i).width <= 0) continue;
          if (selectableWordIndex++ < firstWordToKeep) continue;

          const size_t wordBytes = strlen(wordText) + 1;
          if (wordBytes > ClipWordStore::MAX_TEXT_POOL_BYTES - pageTextBytes) {
            pageTextBytes = ClipWordStore::MAX_TEXT_POOL_BYTES;
            break;
          }
          pageTextBytes += wordBytes;
          estimatedWords++;
        }
        return estimatedWords < wordsToKeep;
      });
      const size_t remainingTextBytes = ClipWordStore::MAX_TEXT_POOL_BYTES - wordStore.textPool.size();
      wordStore.textPool.reserve(wordStore.textPool.size() + std::min(pageTextBytes, remainingTextBytes));

      size_t pageWordIndex = 0;
      forEachPageTextLine(*page, [&](const PageTextLine& line) {
        if (textPoolFull) return false;
        const auto& block = *line.block;
        const uint16_t count = block.wordCount();
        bool hasSpaceBefore = false;
        bool hasWordInBlock = false;
        const auto trackingJoinSlack =
            static_cast<uint8_t>((std::clamp<int>(block.getCharacterSpacing(), 0, 5) + 1) / 2);
        for (uint16_t i = 0; i < count; ++i) {
          const char* wordText = block.wordText(i);
          // The first word of a wrapped line can still have an authored preceding space.
          hasSpaceBefore |= block.wordHasSpaceBefore(i);
          if (!hasVisibleWordText(wordText)) {
            // Nonbreaking spaces are separate layout tokens, but cannot be selected.
            hasSpaceBefore |= *wordText != '\0';
            continue;
          }

          const auto textStyle = static_cast<EpdFontFamily::Style>(block.wordStyle(i) & ~EpdFontFamily::UNDERLINE);
          const PageWordGeometry geometry = pageWordGeometry(renderer, readerFontId, line, block, i);
          if (geometry.width <= 0) continue;
          const bool wordHasSpaceBefore = std::exchange(hasSpaceBefore, false);
          const bool followsWordInBlock = std::exchange(hasWordInBlock, true);
          const size_t wordIndexOnPage = pageWordIndex++;
          if (wordIndexOnPage < firstWordToKeep) continue;
          if (wordIndexOnPage >= firstWordToKeep + wordsToKeep) break;
          if (wordStore.words.size() >= maxSelectableWords) {
            if (!wordLimitLogged) {
              LOG_ERR("CLIP", "Selectable word cap hit (%u words); clipping range truncated",
                      static_cast<unsigned>(maxSelectableWords));
              wordLimitLogged = true;
            }
            break;
          }

          WordRef word;
          word.x = layout.marginLeft + line.xPos + geometry.xOffset;
          word.y = layout.marginTop + line.yPos;
          word.w = geometry.width;
          word.h = line.lineHeight > 0 ? line.lineHeight : lineHeight;
          // Auto-fit Line Spacing stores a height for each line; with tight spacing it is less than the letters' own.
          if (SETTINGS.autoFitLineSpacing && !SETTINGS.ruledLines && !line.isTableText) {
            word.h = std::max<int>(word.h, lineHeight);
          }
          word.pageIdx = pageIdx;
          word.pageWordIndex = static_cast<uint16_t>(wordIndexOnPage);
          word.tableSelection = line.tableSelection;
          const auto source = block.wordSourceRange(i);
          word.sourceStart = source.start;
          word.sourceEnd = source.end;
          if (!wordStore.appendText(word, wordText)) {
            if (!textPoolLimitLogged) {
              LOG_ERR("CLIP", "Selectable text pool reached its 64 KB limit; clipping range truncated");
              textPoolLimitLogged = true;
            }
            textPoolFull = true;
            break;
          }
          word.style = textStyle;
          word.endsWithInsertedHyphen = block.wordEndsWithInsertedHyphen(i);
          word.lineIsRtl = block.getBlockStyle().isRtl;
          word.hasSpaceBefore = wordHasSpaceBefore;
          word.followsWordInBlock = followsWordInBlock;
          word.trackingJoinSlack = trackingJoinSlack;
          wordStore.words.push_back(word);
        }
        return !textPoolFull && wordStore.words.size() < maxSelectableWords;
      });
      MemoryBudget::logHeapShape("clip.after_word_store");
    }

    section->currentPage = startPage;

    auto endsWithHyphen = [&wordStore](const WordRef& word) {
      const char* text = wordStore.text(word);
      return word.textLength > 0 && text[word.textLength - 1] == '-';
    };
    const int indentThreshold = renderer.getLineHeight(readerFontId) / 2;
    int previousLineFirstIdx = -1;
    for (int i = 0; i < static_cast<int>(wordStore.words.size()); ++i) {
      const bool newLine = i == 0 || wordStore.words[i].pageIdx != wordStore.words[i - 1].pageIdx ||
                           wordStore.words[i].y != wordStore.words[i - 1].y;
      if (!newLine) continue;

      const bool byEmSpace = hasEmSpacePrefix(wordStore.text(wordStore.words[i]));
      const bool byIndent = !byEmSpace && previousLineFirstIdx >= 0 &&
                            wordStore.words[i].x > wordStore.words[previousLineFirstIdx].x + indentThreshold &&
                            !endsWithHyphen(wordStore.words[i - 1]);
      if (byEmSpace || byIndent) {
        wordStore.words[i].paragraphStart = true;
      }
      previousLineFirstIdx = i;
    }

    const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
    if (tocIndex >= 0) {
      chapterTitle = epub->getTocItem(tocIndex).title;
    }
    bookTitle = epub->getTitle();
    author = epub->getAuthor();
  }

  if (wordStore.words.empty()) {
    LOG_ERR("CLIP", "No selectable words on current EPUB page");
    requestUpdate();
    return;
  }
  if (dictionaryRequest) {
    const auto hasRequestedWord = [&wordStore](const uint8_t pageOffset, const uint16_t wordOrdinal) {
      return std::any_of(wordStore.words.begin(), wordStore.words.end(),
                         [pageOffset, wordOrdinal](const WordRef& word) {
                           return word.pageIdx == pageOffset && word.pageWordIndex == wordOrdinal;
                         });
    };
    if (!hasRequestedWord(dictionaryRequest->firstPageOffset, dictionaryRequest->firstPageWordOrdinal) ||
        !hasRequestedWord(dictionaryRequest->lastPageOffset, dictionaryRequest->lastPageWordOrdinal)) {
      LOG_ERR("CLIP", "Dictionary clipping range exceeded selection storage (%u:%u..%u:%u)",
              static_cast<unsigned>(dictionaryRequest->firstPageOffset),
              static_cast<unsigned>(dictionaryRequest->firstPageWordOrdinal),
              static_cast<unsigned>(dictionaryRequest->lastPageOffset),
              static_cast<unsigned>(dictionaryRequest->lastPageWordOrdinal));
      drawToast(renderer, tr(STR_CLIPPING_FAILED));
      requestUpdate();
      return;
    }
  }

  advanceCollector.reset();
  pauseReadingPaceTimer("clip_selection");
  auto clipSelection = makeUniqueNoThrow<ClipSelectionActivity>(
      renderer, mappedInput, std::move(wordStore), readerFontId, *section, startPage, layout.marginTop,
      layout.marginLeft, dictionaryRequest, ignoreInitialBackRelease);
  if (!clipSelection) {
    LOG_ERR("CLIP", "OOM: failed to allocate clip selection activity");
    resumeReadingPaceTimer("clip_selection_alloc_failed");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(clipSelection), [this, bookTitle = std::move(bookTitle), author = std::move(author),
                                                    chapterTitle = std::move(chapterTitle),
                                                    clippingLayoutSignature](const ActivityResult& result) {
    MemoryBudget::logHeapShape("clip.child_destroyed");
#if CROSSINK_AI
    if (pendingAiTask >= 0) {  // a passage for Ask AI, not a clipping
      const int task = pendingAiTask;
      pendingAiTask = -1;
      resumeReadingPaceTimer("ai_selection_return");
      const auto* clip = result.isCancelled ? nullptr : std::get_if<ClippingResult>(&result.data);
      if (clip && !clip->memoryError && !clip->text.empty()) {
#if CROSSINK_ASK_AI
        if (task == kAiPassageMenu) {
          openAiPassageMenu(clip->text, clip->sectionPage);
        } else {
          askAi(task, clip->text, clip->sectionPage);
        }
#elif CROSSINK_AI_VOICE
        (void)task;
        openAiAssistant(clip->text);
#else
        (void)task;
        requestUpdate();
#endif
      } else {
        requestUpdate();
      }
      return;
    }
#endif
    const char* clippingFeedback = nullptr;
    bool saved = false;
    if (!result.isCancelled) {
      const auto& clip = std::get<ClippingResult>(result.data);
      if (clip.memoryError) {
        clippingFeedback = tr(STR_MEMORY_ERROR);
      } else if (!clip.text.empty()) {
        const size_t clippingIndex = CLIPPINGS.clippingCount();
        const auto addResult = CLIPPINGS.addClipping(
            static_cast<uint16_t>(currentSpineIndex), clip.sectionPage, clip.endSectionPage, clip.sectionPageCount,
            clip.startPageWordIndex, clip.endPageWordIndex, clip.wordCount, chapterTitle.c_str(), clip.paragraphIndex,
            clip.text, clip.tableSelection, clippingLayoutSignature, clip.sourceStart, clip.sourceEnd);
        bool exported = false;
        if (addResult == ClippingStore::AddResult::Added) {
          exported = ClippingsManager::saveClipping(bookTitle, author, chapterTitle,
                                                    static_cast<int>(clip.sectionPage) + 1, clip.text);
          if (!exported && !CLIPPINGS.removeClippingAt(clippingIndex)) {
            LOG_ERR("CLIP", "Failed to roll back clipping after export failure");
          }
        }
        saved = addResult == ClippingStore::AddResult::Added && exported;
        clippingFeedback = addResult == ClippingStore::AddResult::LimitReached ? tr(STR_CLIPPING_LIMIT_REACHED)
                           : saved                                             ? tr(STR_CLIPPING_SAVED)
                                                                               : tr(STR_CLIPPING_FAILED);
      }
    }
    resumeReadingPaceTimer("clip_selection_return");
    releaseReaderSdFontCachesForLowMemory(renderer, "CLIP", "clipping selection exit");
    MemoryBudget::logHeapShape("clip.after_font_release");
    pendingHeapShapeReaderRedrawStages.fetch_or(HEAP_SHAPE_REDRAW_CLIP, std::memory_order_relaxed);
    if (clippingFeedback) {
#if CROSSINK_APP_CAP_TOUCH
      if (saved && mappedInput.hasTouchHardware() && requestUpdateAndWait() != RequestUpdateResult::Rendered) {
        LOG_ERR("CLIP", "Could not render saved highlight before clipping toast");
      }
#endif
      {
        RenderLock lock(*this);
        drawToast(renderer, clippingFeedback);
      }
      delay(1000);
    }
    requestUpdate();
  });
}

void EpubReaderActivity::resetReadingPaceData() {
  stableReadingPace = {};
  lastBookTimeLeftSeconds = 0;
  pendingStableReadSeconds = 0;
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  const uint16_t oldAvg = stats.avgSecondsPerForwardPage;
  const uint16_t oldCount = stats.paceSampleCount;
#endif
  stats.setAverageForwardPageMillis(0);
  stats.paceSampleCount = 0;
  stats.estimatedTimeLeftSeconds = 0;
  sessionPaceSampleSeconds = 0;
  sessionPaceSampleCount = 0;
  sessionStartPaceMillis = 0;
  sessionStartPaceSampleCount = 0;
  armReadingPaceWarmup("reading_pace_reset");
  sessionReadingSpeed = {};
  unsavedReadingSpeed = {};
  if (epub) {
    epub->setupCacheDir();
    const std::string speedPath = epub->getCachePath() + reading_speed_file::NAME;
    if (Storage.exists(speedPath.c_str())) Storage.remove(speedPath.c_str());
    stats.save(epub->getCachePath());
  }
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  LOG_DBG("ERS", "Reading pace reset: avg=%u->%u samples=%u->%u totalReadingSeconds=%lu totalPagesTurned=%lu", oldAvg,
          stats.avgSecondsPerForwardPage, oldCount, stats.paceSampleCount,
          static_cast<unsigned long>(stats.totalReadingSeconds), static_cast<unsigned long>(stats.totalPagesTurned));
#endif
}

void EpubReaderActivity::resetCurrentBookStatsAfterDelete() {
  readingSessionJournal.flush();
  // remove() already published the new counter identity with the empty snapshot.
  stats = epub ? BookReadingStats::load(epub->getCachePath()) : BookReadingStats{};
  stableReadingPace = {};
  lastBookTimeLeftSeconds = 0;
  pendingStableReadSeconds = 0;
  sessionReadingSeconds = 0;
  statsCheckpointRevision = 0;
  dailyReadingSession.reset();
  sessionPaceSampleSeconds = 0;
  sessionPaceSampleCount = 0;
  sessionStartPaceMillis = 0;
  sessionStartPaceSampleCount = 0;
  pendingReadFolderMove = false;
  readingSessionDates.reset();
  armReadingPaceWarmup("book_stats_delete");
  sessionReadingSpeed = {};
  unsavedReadingSpeed = {};
  initializeCompletionPromptTrigger();
}

void EpubReaderActivity::executeReaderQuickAction(CrossPointSettings::LONG_PRESS_MENU_ACTION action,
                                                  const bool dictionaryLookupFramebufferContainsPage,
                                                  const QuickLockTrigger quickLockTrigger) {
  clearPendingManualPageTurns();
  if (ReaderUtils::dispatchNavigationLongPressAction(action)) return;
  switch (action) {
    case CrossPointSettings::LONG_MENU_SLEEP:
#if CROSSINK_TTS
      if (readaloud::claimPowerPress(CrossPointSettings::SHORT_PWRBTN::SLEEP)) break;
#endif
      enterDeepSleep();
      break;
    case CrossPointSettings::LONG_MENU_CHANGE_FONT: {
      const uint8_t pointSize = closestBuiltinReaderPointSize(SETTINGS.readerFontPointSize);
      SETTINGS.fontFamily = (SETTINGS.fontFamily + 1) % CrossPointSettings::FONT_FAMILY_COUNT;
      SETTINGS.sdFontFamilyName[0] = '\0';
      SETTINGS.readerFontPointSize = pointSize;
      reindexCurrentSection();
      break;
    }
    case CrossPointSettings::LONG_MENU_TOGGLE_GUIDE_DOTS:
      SETTINGS.guideReadingEnabled = !SETTINGS.guideReadingEnabled;
      reindexCurrentSection();
      break;
    case CrossPointSettings::LONG_MENU_TOGGLE_FOCUS:
      SETTINGS.focusReadingEnabled = !SETTINGS.focusReadingEnabled;
      reindexCurrentSection();
      break;
    case CrossPointSettings::LONG_MENU_TOGGLE_BOOKMARK:
      onReaderMenuConfirm(EpubReaderMenuAction::BOOKMARK_TOGGLE);
      break;
    case CrossPointSettings::LONG_MENU_REFRESH_SCREEN:
      prepareManualRefresh();
      requestUpdate();
      break;
    case CrossPointSettings::LONG_MENU_SYNC_PROGRESS:
      onReaderMenuConfirm(EpubReaderMenuAction::SYNC);
      break;
    case CrossPointSettings::LONG_MENU_MARK_FINISHED: {
      const bool newCompleted = !stats.isCompleted;
      setBookCompleted(newCompleted);
      showCompletedFeedback(newCompleted);
    }
      requestUpdate();
      break;
    case CrossPointSettings::LONG_MENU_READING_STATS:
      onReaderMenuConfirm(EpubReaderMenuAction::READING_STATS);
      break;
    case CrossPointSettings::LONG_MENU_SCREENSHOT:
      onReaderMenuConfirm(EpubReaderMenuAction::SCREENSHOT);
      break;
    case CrossPointSettings::LONG_MENU_CYCLE_PAGE_TURN:
      openAutoPageTurnIntervalPicker(mappedInput.isPressed(MappedInputManager::Button::Confirm));
      break;
    case CrossPointSettings::LONG_MENU_FILE_TRANSFER:
      openFileTransfer();
      break;
    case CrossPointSettings::LONG_MENU_CALIBRE_WIRELESS:
      if (!saveProgressBeforeRestart()) {
        resumeReadingPaceTimer("restart_save_failed");
        requestUpdate();
        break;
      }
      activityManager.goToCalibreWireless(epub ? epub->getPath() : "");
      break;
    case CrossPointSettings::LONG_MENU_JOIN_NETWORK:
      if (!saveProgressBeforeRestart()) {
        resumeReadingPaceTimer("restart_save_failed");
        requestUpdate();
        break;
      }
      activityManager.goToJoinNetworkFileTransfer(epub ? epub->getPath() : "");
      break;
    case CrossPointSettings::LONG_MENU_CREATE_HOTSPOT:
      if (!saveProgressBeforeRestart()) {
        resumeReadingPaceTimer("restart_save_failed");
        requestUpdate();
        break;
      }
      activityManager.goToHotspotFileTransfer(epub ? epub->getPath() : "");
      break;
    case CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN:
      if (halTiltSensor.isAvailable()) {
        SETTINGS.tiltPageTurn = SETTINGS.tiltPageTurn == CrossPointSettings::TILT_OFF ? CrossPointSettings::TILT_ON
                                                                                      : CrossPointSettings::TILT_OFF;
        saveGlobalSettingsPreservingBookOverrides();
        halTiltSensor.clearPendingEvents();
        showTiltPageTurnFeedback(SETTINGS.tiltPageTurn != CrossPointSettings::TILT_OFF);
        requestUpdate();
      }
      break;
    case CrossPointSettings::LONG_MENU_TOGGLE_DARK_MODE: {
      {
        RenderLock lock(*this);
        SETTINGS.screenInverted = !SETTINGS.screenInverted;
        saveGlobalSettingsPreservingBookOverrides();
      }
      requestUpdate();
      break;
    }
    case CrossPointSettings::LONG_MENU_FOOTNOTES:
      executeFootnoteQuickAction();
      break;
    case CrossPointSettings::LONG_MENU_FILE_BROWSER:
      activityManager.goToFileBrowser(epub ? epub->getPath() : "");
      break;
    case CrossPointSettings::LONG_MENU_ROTATE_FLIP:
      applyOrientation(ReaderUtils::flippedOrientation(SETTINGS.orientation));
      requestUpdate();
      break;
    case CrossPointSettings::LONG_MENU_TOGGLE_PAGE_TURN_GESTURES:
      handleGlobalPowerButtonAction(CrossPointSettings::TOGGLE_PAGE_TURN_GESTURES);
      break;
    case CrossPointSettings::LONG_MENU_SELECT_CHAPTER:
      if (epub) {
        mappedInput.suppressNextConfirmRelease();
        suppressPowerShortcutRelease();
        onReaderMenuConfirm(EpubReaderMenuAction::SELECT_CHAPTER);
      }
      break;
    case CrossPointSettings::LONG_MENU_LIBRARY:
      activityManager.goToLibrary();
      break;
    case CrossPointSettings::LONG_MENU_CREATE_CLIPPING:
      startClipSelection();
      break;
    case CrossPointSettings::LONG_MENU_LOOKUP_WORD:
      if (epub && Dictionary::exists(epub->getCachePath().c_str())) {
        openWordSelect(dictionaryLookupFramebufferContainsPage);
      } else {
        DictionaryNotice::show(renderer);
        requestUpdate();
      }
      break;
    case CrossPointSettings::LONG_MENU_QUICK_ACTIONS:
      openQuickActionsPopup();
      break;
    case CrossPointSettings::LONG_MENU_QUICK_LOCK:
      handleGlobalPowerButtonAction(CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK, quickLockTrigger);
      break;
    case CrossPointSettings::LONG_MENU_OFF:
    default:
      break;
  }
}

bool EpubReaderActivity::handleShortcutAction(const uint8_t rawAction) {
  const auto action = static_cast<CrossPointSettings::SHORT_PWRBTN>(rawAction);
  switch (action) {
    case CrossPointSettings::SHORT_PWRBTN::IGNORE:
      return true;
    case CrossPointSettings::SHORT_PWRBTN::PAGE_TURN:
      requestManualPageTurn(true, "home_button");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE:
      requestManualPageTurn(false, "home_button");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::NEARBY_POSITION_SYNC:
      onReaderMenuConfirm(EpubReaderMenuAction::NEARBY_POSITION_SYNC);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_FLIP:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_ROTATE_FLIP);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, true));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CCW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, false));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SELECT_CHAPTER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SELECT_CHAPTER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FONT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CHANGE_FONT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_GUIDE_DOTS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_GUIDE_DOTS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FOCUS_READING:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_FOCUS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_BOOKMARK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_BOOKMARK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SYNC_PROGRESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::MARK_FINISHED:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_MARK_FINISHED);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::READING_STATS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_READING_STATS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SCREENSHOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SCREENSHOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CYCLE_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CYCLE_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_TRANSFER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CALIBRE_WIRELESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_JOIN_NETWORK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_HOTSPOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TILT_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_DARK_MODE);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FOOTNOTES:
      executeFootnoteQuickAction();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_BROWSER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_BROWSER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_CLIPPING:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_CLIPPING);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LOOKUP_WORD:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_LOOKUP_WORD);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_HOME_BUTTON_IN_READER:
      toggleHomeButtonInReader();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::QUICK_ACTIONS:
      openQuickActionsPopup();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::BACK_HOME:
    case CrossPointSettings::SHORT_PWRBTN::HOME_READER:
      return dispatchShortcutAction(action);
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
      return handleGlobalPowerButtonAction(action);
    case CrossPointSettings::SHORT_PWRBTN::QUICK_LOCK:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_PAGE_TURN_GESTURES:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN:
      return handleGlobalPowerButtonAction(action);
    case CrossPointSettings::SHORT_PWRBTN::SLEEP:
    case CrossPointSettings::SHORT_PWRBTN::SLEEP_ONLY:
    case CrossPointSettings::SHORT_PWRBTN::WAKE_ONLY:
    case CrossPointSettings::SHORT_PWRBTN::FORCE_REFRESH:
    case CrossPointSettings::SHORT_PWRBTN::SHORT_PWRBTN_COUNT:
      return false;
  }
  return false;
}

bool EpubReaderActivity::handleShortcutAction(const CrossPointSettings::SHORT_PWRBTN action) {
  if (action == CrossPointSettings::SHORT_PWRBTN::HOME_READER || action == CrossPointSettings::SHORT_PWRBTN::BACK_HOME)
    return dispatchShortcutAction(action);
  switch (action) {
    case CrossPointSettings::SHORT_PWRBTN::PAGE_TURN:
      requestManualPageTurn(true, "shortcut");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE:
      requestManualPageTurn(false, "shortcut");
      return true;
    case CrossPointSettings::SHORT_PWRBTN::NEARBY_POSITION_SYNC:
      onReaderMenuConfirm(EpubReaderMenuAction::NEARBY_POSITION_SYNC);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_FLIP:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_ROTATE_FLIP);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, true));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CCW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, false));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SELECT_CHAPTER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SELECT_CHAPTER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FONT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CHANGE_FONT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_GUIDE_DOTS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_GUIDE_DOTS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FOCUS_READING:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_FOCUS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_BOOKMARK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_BOOKMARK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SYNC_PROGRESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::MARK_FINISHED:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_MARK_FINISHED);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::READING_STATS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_READING_STATS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SCREENSHOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SCREENSHOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CYCLE_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CYCLE_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_TRANSFER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TILT_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_DARK_MODE);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_BROWSER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_BROWSER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CALIBRE_WIRELESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_JOIN_NETWORK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_HOTSPOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_CLIPPING:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_CLIPPING);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LOOKUP_WORD:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_LOOKUP_WORD);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FOOTNOTES:
      executeFootnoteQuickAction();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_HOME_BUTTON_IN_READER:
      toggleHomeButtonInReader();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::QUICK_ACTIONS:
      openQuickActionsPopup();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
      return handleGlobalPowerButtonAction(action);
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_PAGE_TURN_GESTURES:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN:
      return handleGlobalPowerButtonAction(action);
    default:
      return false;
  }
}

void EpubReaderActivity::openQuickActionsPopup() {
  clearPendingManualPageTurns();
  QuickActions::showConfiguredPopup(
      quickActionsPopup, [this] { requestUpdate(); },
      [this](const auto action) {
        mappedInput.setReaderTouchscreenOverride(false);
        if (action == CrossPointSettings::SHORT_PWRBTN::LOOKUP_WORD) {
          // The popup was the most recent render, so word selection must redraw
          // the reader page instead of reusing the popup framebuffer.
          executeReaderQuickAction(CrossPointSettings::LONG_MENU_LOOKUP_WORD,
                                   /*dictionaryLookupFramebufferContainsPage=*/false);
          return;
        }
        if (action == CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS) {
          onReaderMenuConfirm(EpubReaderMenuAction::SYNC);
          return;
        }
        dispatchShortcutAction(action);
      },
      [this](const auto action) {
        return action != CrossPointSettings::SHORT_PWRBTN::READING_STATS || statsTrackingActive;
      });
  if (quickActionsPopup.isActive()) {
    mappedInput.setReaderTouchscreenOverride(true);
    quickActionsPopup.setCancelCallback([this] { mappedInput.setReaderTouchscreenOverride(false); });
  }
}

void EpubReaderActivity::openFootnoteSelect(const bool returnToReaderMenu) {
  if (currentPageFootnotes.empty()) return;
  if (currentPageFootnotes.size() == 1) {
    navigateToHref(currentPageFootnotes[0].href, true);
    requestUpdate();
    return;
  }

  std::unique_ptr<Page> page;
  FootnoteLinkTargets targets{};
  ReaderViewportLayout layout{};
  const int fontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
  {
    RenderLock lock(*this);
    if (section) {
      page = section->loadPageFromSectionFile();
      if (page) {
        layout = computeReaderViewportLayout(renderer, automaticPageTurnActive);
        targets =
            buildFootnoteLinkTargets(*page, page->footnotes, renderer, fontId, layout.marginTop, layout.marginLeft);
      }
    }
  }

  pauseReadingPaceTimer("footnotes");
  const auto onResult = [this, returnToReaderMenu](const ActivityResult& result) {
    if (result.isCancelled) {
      if (returnToReaderMenu) {
        openReaderMenu();
      } else {
        resumeReadingPaceTimer("footnotes_cancel");
        requestUpdate();
      }
      return;
    }
    const auto* selected = std::get_if<FootnoteResult>(&result.data);
    if (selected) {
      navigateToHref(selected->href, true);
    } else {
      resumeReadingPaceTimer("footnotes_invalid_result");
    }
    requestUpdate();
  };

  bool allTargetsVisible =
      page && page->footnotes.size() == currentPageFootnotes.size() && page->footnotes.size() <= targets.size();
  if (allTargetsVisible) {
    for (size_t i = 0; i < page->footnotes.size(); ++i) {
      if (targets[i].width <= 0 || targets[i].height <= 0) {
        allTargetsVisible = false;
        break;
      }
    }
  }
  if (allTargetsVisible) {
    auto selector = makeUniqueNoThrow<EpubReaderFootnoteSelectActivity>(renderer, mappedInput, std::move(page), targets,
                                                                        fontId, layout.marginLeft, layout.marginTop);
    if (selector) {
      startActivityForResult(std::move(selector), onResult);
      return;
    }
    LOG_ERR("FNS", "OOM allocating footnote selector; falling back to list");
  }

  // Older or malformed page records can lack a drawable link ID. Keep every
  // destination reachable through the existing list in that case.
  auto list = makeUniqueNoThrow<EpubReaderFootnotesActivity>(renderer, mappedInput, currentPageFootnotes);
  if (list) {
    startActivityForResult(std::move(list), onResult);
  } else {
    LOG_ERR("FNS", "OOM allocating footnote fallback list");
    if (returnToReaderMenu) {
      openReaderMenu();
    } else {
      resumeReadingPaceTimer("footnotes_alloc_failed");
      requestUpdate();
    }
  }
}

void EpubReaderActivity::executeFootnoteQuickAction(const bool suppressInitialPowerRelease) {
  clearPendingManualPageTurns();
  if (footnoteDepth > 0 && SETTINGS.pwrBtnFootnoteBack) {
    restoreSavedPosition();
    return;
  }
  if (currentPageFootnotes.size() > 1 && suppressInitialPowerRelease) suppressPowerShortcutRelease();
  openFootnoteSelect(false);
}

bool EpubReaderActivity::executeShortPowerButtonAction() {
  if (!mappedInput.wasReleased(MappedInputManager::Button::Power) ||
      mappedInput.getHeldTime() >= SETTINGS.getPowerButtonLongPressDuration()) {
    return false;
  }

  switch (SETTINGS.shortPwrBtn) {
    case CrossPointSettings::SHORT_PWRBTN::NEARBY_POSITION_SYNC:
      onReaderMenuConfirm(EpubReaderMenuAction::NEARBY_POSITION_SYNC);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_FLIP:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_ROTATE_FLIP);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, true));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CCW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, false));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SELECT_CHAPTER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SELECT_CHAPTER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FONT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CHANGE_FONT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_GUIDE_DOTS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_GUIDE_DOTS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FOCUS_READING:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_FOCUS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_BOOKMARK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_BOOKMARK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SYNC_PROGRESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::MARK_FINISHED:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_MARK_FINISHED);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::READING_STATS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_READING_STATS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SCREENSHOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SCREENSHOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CYCLE_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CYCLE_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_TRANSFER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CALIBRE_WIRELESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_JOIN_NETWORK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_HOTSPOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TILT_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_DARK_MODE);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FOOTNOTES:
      executeFootnoteQuickAction();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_BROWSER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_BROWSER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_CLIPPING:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_CLIPPING);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LOOKUP_WORD:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_LOOKUP_WORD);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_HOME_BUTTON_IN_READER:
      toggleHomeButtonInReader();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::QUICK_ACTIONS:
      openQuickActionsPopup();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
      return handleGlobalPowerButtonAction(static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.shortPwrBtn));
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FRONTLIGHT:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_PAGE_TURN_GESTURES:
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TOUCHSCREEN:
      // The global dispatcher pauses briefly after wake, so retain the reader
      // fallback for that first release and use the configured short action.
      return handleGlobalPowerButtonAction(static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.shortPwrBtn));
    default:
      return false;
  }
}

bool EpubReaderActivity::consumeLongPowerButtonRelease() {
  if (!longPowerButtonHandled) {
    return false;
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Power) ||
      !mappedInput.isPressed(MappedInputManager::Button::Power)) {
    longPowerButtonHandled = false;
    return true;
  }

  return false;
}

bool EpubReaderActivity::consumeLongPowerButtonHold() {
  if (longPowerButtonHandled || !mappedInput.isPressed(MappedInputManager::Button::Power) ||
      mappedInput.getHeldTime() < SETTINGS.getPowerButtonLongPressDuration()) {
    return false;
  }

  longPowerButtonHandled = true;
  return true;
}

bool EpubReaderActivity::executeLongPowerButtonAction() {
  if ((SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PAGE_TURN ||
       SETTINGS.longPwrBtn == CrossPointSettings::SHORT_PWRBTN::PREVIOUS_PAGE) ||
      !consumeLongPowerButtonHold()) {
    return false;
  }

  switch (SETTINGS.longPwrBtn) {
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_FLIP:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_ROTATE_FLIP);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, true));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::ROTATE_CCW:
      applyOrientation(ReaderUtils::rotatedOrientation(SETTINGS.orientation, false));
      requestUpdate();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SELECT_CHAPTER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SELECT_CHAPTER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FONT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CHANGE_FONT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_GUIDE_DOTS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_GUIDE_DOTS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_FOCUS_READING:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_FOCUS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_BOOKMARK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_BOOKMARK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SYNC_PROGRESS:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SYNC_PROGRESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::NEARBY_POSITION_SYNC:
      mappedInput.suppressNextPowerConfirmRelease();
      onReaderMenuConfirm(EpubReaderMenuAction::NEARBY_POSITION_SYNC);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::MARK_FINISHED:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_MARK_FINISHED);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::READING_STATS:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_READING_STATS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::SCREENSHOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_SCREENSHOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CYCLE_PAGE_TURN:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CYCLE_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_TRANSFER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_TRANSFER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CALIBRE_WIRELESS:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CALIBRE_WIRELESS);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::JOIN_NETWORK:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_JOIN_NETWORK);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_HOTSPOT:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_HOTSPOT);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_TILT_PAGE_TURN:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_TILT_PAGE_TURN);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_DARK_MODE:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_TOGGLE_DARK_MODE);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FOOTNOTES:
      executeFootnoteQuickAction(/*suppressInitialPowerRelease=*/true);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::FILE_BROWSER:
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_FILE_BROWSER);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::CREATE_CLIPPING:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_CREATE_CLIPPING);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LOOKUP_WORD:
      mappedInput.suppressNextPowerConfirmRelease();
      executeReaderQuickAction(CrossPointSettings::LONG_MENU_LOOKUP_WORD);
      return true;
    case CrossPointSettings::SHORT_PWRBTN::TOGGLE_HOME_BUTTON_IN_READER:
      toggleHomeButtonInReader();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::QUICK_ACTIONS:
      openQuickActionsPopup();
      return true;
    case CrossPointSettings::SHORT_PWRBTN::LIBRARY:
      return handleGlobalPowerButtonAction(static_cast<CrossPointSettings::SHORT_PWRBTN>(SETTINGS.longPwrBtn));
    default:
      return false;
  }
}

void EpubReaderActivity::suppressPowerShortcutRelease() {
  mappedInput.suppressNextPowerRelease();
  mappedInput.suppressNextPowerConfirmRelease();
}

bool EpubReaderActivity::setBookCompleted(bool isCompleted) {
  if (stats.isCompleted == isCompleted) {
    return true;
  }

  stats.isCompleted = isCompleted;
  if (isCompleted && statsTrackingActive && !stats.finishedDateManual) {
    ReadingStatsDateTime now;
    if (getCurrentLocalReadingStatsDateTime(now)) {
      stats.finishedDate = now.date;
    }
  }
  if (isCompleted) {
    completionPromptShown = true;
    if (SETTINGS.removeReadBooksFromRecents) {
      recentBookUpdatePending = false;
      RECENT_BOOKS.removeByPath(epub->getPath());
    }
    if (SETTINGS.moveFinishedToReadFolder && !isInReadFolder(epub->getPath())) {
      pendingReadFolderMove = true;
    }
  } else {
    if (SETTINGS.removeReadBooksFromRecents) {
      RECENT_BOOKS.addOrUpdateBook(epub->getPath(), epub->getTitle(), epub->getAuthor(), epub->getThumbBmpPath());
    }
    recentsEntryRemoved = false;
    pendingReadFolderMove = false;
  }
  refreshCachedTimeLeftEstimate();
  if (!stats.save(epub->getCachePath())) return false;
  pendingSync.mark(epub->getPath(), SyncPending::STATS_BIT);
  BookSyncFile::onFinishedChanged(epub->getPath(), isCompleted);
  if (statsTrackingActive) {
    if (isCompleted) {
      globalStats.completedBooks++;
    } else if (globalStats.completedBooks > 0) {
      globalStats.completedBooks--;
    }
    globalStats.save();
  }
  return true;
}

void EpubReaderActivity::showCompletedFeedback(bool isCompleted) {
  completedFeedbackIsFinished = isCompleted;
  pendingCompletedFeedback = true;
  completedFeedbackShowTime = millis();
}

void EpubReaderActivity::showTiltPageTurnFeedback(bool enabled) {
  tiltPageTurnFeedbackEnabled = enabled;
  homeButtonInReaderFeedback = false;
  pendingTiltPageTurnFeedback = true;
  tiltPageTurnFeedbackShowTime = millis();
}

void EpubReaderActivity::toggleHomeButtonInReader() {
  if (!gpio.hasHomeKey()) return;
  SETTINGS.homeButtonInReaderEnabled = SETTINGS.homeButtonInReaderEnabled ? 0 : 1;
  if (!saveGlobalSettingsPreservingBookOverrides()) {
    LOG_ERR("ERS", "Failed to save Home button reader setting");
  }
  mappedInput.clearDeferredHomeGesture();
  tiltPageTurnFeedbackEnabled = SETTINGS.homeButtonInReaderEnabled;
  homeButtonInReaderFeedback = true;
  pendingTiltPageTurnFeedback = true;
  tiltPageTurnFeedbackShowTime = millis();
  requestUpdate();
}

void EpubReaderActivity::showRenderModeToast(const uint8_t renderMode) {
  if (normalizeRenderMode(renderMode) == EpubRenderMode::CrossInkDefault) {
    return;
  }
  renderModeToastMode = normalizeRenderModeRaw(renderMode);
  pendingRenderModeToast = true;
  pendingSafeModeToast = false;
  renderModeToastShown = true;
  renderModeToastShowTime = millis();
}

void EpubReaderActivity::showSafeModeToast() {
  pendingSafeModeToast = true;
  pendingRenderModeToast = false;
  safeModeToastShown = true;
  renderModeToastShown = true;
  renderModeToastShowTime = millis();
}

bool EpubReaderActivity::storeRenderModeToastRegion(const char* msg) {
  renderModeToastRegionSaved = false;
  const ToastRect toast = computeToastRect(renderer, msg);
  const size_t needed = renderer.getRegionByteSize(toast.x, toast.y, toast.w, toast.h);
  if (needed == 0) {
    return false;
  }
  if (!renderModeToastRegionBuffer || renderModeToastRegionBufferSize < needed) {
    renderModeToastRegionBuffer = makeUniqueNoThrow<uint8_t[]>(needed);
    if (!renderModeToastRegionBuffer) {
      renderModeToastRegionBufferSize = 0;
      LOG_ERR("ERS", "OOM: render-mode toast region backup (%u bytes)", static_cast<unsigned>(needed));
      return false;
    }
    renderModeToastRegionBufferSize = needed;
  }
  if (!renderer.copyRegionToBuffer(toast.x, toast.y, toast.w, toast.h, renderModeToastRegionBuffer.get(),
                                   renderModeToastRegionBufferSize)) {
    return false;
  }
  renderModeToastRegion = toast;
  renderModeToastRegionSaved = true;
  return true;
}

void EpubReaderActivity::drawRenderModeToastBuffer(const char* msg) {
  storeRenderModeToastRegion(msg);
  drawToastBuffer(renderer, msg);
}

bool EpubReaderActivity::restoreRenderModeToastRegion() {
  if (!renderModeToastRegionSaved || !renderModeToastRegionBuffer) {
    return false;
  }
  if (darkImagePagePresented) {
    // The frame buffer holds this page with dots for its grays: have the caller draw the page again.
    renderModeToastRegionSaved = false;
    renderModeToastRegionBuffer.reset();
    renderModeToastRegionBufferSize = 0;
    return false;
  }
  const bool restored = renderer.copyBufferToRegion(renderModeToastRegion.x, renderModeToastRegion.y,
                                                    renderModeToastRegion.w, renderModeToastRegion.h,
                                                    renderModeToastRegionBuffer.get(), renderModeToastRegionBufferSize);
  renderModeToastRegionSaved = false;
  renderModeToastRegionBuffer.reset();
  renderModeToastRegionBufferSize = 0;
  if (!restored) {
    return false;
  }
  renderer.displayBuffer(HalDisplay::FAST_REFRESH);
  return true;
}

void EpubReaderActivity::applyOrientation(const uint8_t orientation) {
  const auto targetOrientation = ReaderUtils::toRendererOrientation(orientation);
  const bool settingsChanged = SETTINGS.orientation != orientation;
  const bool rendererChanged = renderer.getOrientation() != targetOrientation;

  // No-op only when both the persisted setting and the live renderer already match.
  if (!settingsChanged && !rendererChanged) {
    return;
  }

  clearPendingManualPageTurns();

  {
    RenderLock lock(*this);

    // Preserve current reading position only when we need a live re-layout.
    if (rendererChanged && section) {
      prepareCurrentSectionForRelayout();
    }

    if (settingsChanged) {
      // Persist the selection for this book without changing global reader defaults.
      SETTINGS.orientation = orientation;
      saveCurrentBookReaderSettings();
    }

    if (rendererChanged) {
      // Update renderer orientation to match the new logical coordinate system.
      renderer.setOrientation(targetOrientation);

      // Reset section to force re-layout in the new orientation.
      section.reset();
    }
  }
}

uint16_t EpubReaderActivity::getAutoPageTurnIntervalSeconds() const {
  if (lastAutoPageTurnIntervalSeconds == 0) {
    return DEFAULT_AUTO_PAGE_TURN_INTERVAL_S;
  }
  return clampAutoPageTurnIntervalSeconds(lastAutoPageTurnIntervalSeconds);
}

void EpubReaderActivity::setAutoPageTurnIntervalSeconds(uint16_t seconds) {
  clearPendingManualPageTurns();
  if (seconds == 0) {
    automaticPageTurnActive = false;
    return;
  }

  seconds = clampAutoPageTurnIntervalSeconds(seconds);
  lastAutoPageTurnIntervalSeconds = seconds;
  bookHasAutoPageTurnInterval = true;
  if (epub) {
    BookReaderSettingsData data = loadBookReaderSettingsFile(epub->getCachePath());
    data.hasAutoPageTurnInterval = true;
    data.autoPageTurnSeconds = seconds;
    if (saveBookReaderSettingsFile(epub->getCachePath(), data)) {
      initialBookReaderSettings.hasAutoPageTurnInterval = true;
      initialBookReaderSettings.autoPageTurnSeconds = seconds;
    }
  }
  lastPageTurnTime = millis();
  pageTurnDuration = static_cast<unsigned long>(seconds) * 1000UL;
  automaticPageTurnActive = true;

  // Reserve a text lane for the auto-turn label when the configured bottom bar has none.
  if (!ReaderUtils::bottomStatusBarHasTextLane()) {
    // Preserve current reading position so we can restore after reflow.
    RenderLock lock(*this);
    prepareCurrentSectionForRelayout();
    section.reset();
  }
}

bool EpubReaderActivity::handleEndOfBookPageTurn(const bool isForwardTurn) {
  if (!epub || currentSpineIndex <= 0 || currentSpineIndex < epub->getSpineItemsCount()) return false;

  RenderLock lock(*this);
  clearPendingManualPageTurns();
  // The suggestion menu owns navigation until it is dismissed.
  if (endOfBookOptions && endOfBookOptions->menuActive()) return true;

  if (isForwardTurn) {
    onGoHome();
  } else {
    currentSpineIndex = epub->getSpineItemsCount() - 1;
    nextPageNumber = 0;
    pendingPageJump = std::numeric_limits<uint16_t>::max();
    requestUpdate();
  }
  return true;
}

void EpubReaderActivity::requestManualPageTurn(const bool isForwardTurn, const char* source) {
  if (handleEndOfBookPageTurn(isForwardTurn)) return;
  finishManualPageTurnBrakeIfReady();
  const ManualPageTurnRequest request{isForwardTurn, source};
  if (pendingManualPageTurns.dispatchedDirectionOpposes(isForwardTurn)) {
    // The previous turn has already changed the page but is still rendering.
    // Queue the reversal so it executes once the render lock is released.
    pendingManualPageTurns.queueReversalOfDispatched(request);
    queuedTurnRendering.cancelDeferred();
    return;
  }
  const auto enqueueManualTurn = [this, request]() {
    if (pendingManualPageTurns.enqueue(request) == ManualPageTurnQueue::EnqueueResult::Cancelled) {
      // A reversal needs a redraw only if the render task already committed to
      // deferring quality work for the page that has now become final again.
      if (queuedTurnRendering.cancelDeferred()) {
        requestUpdate();
      }
    }
  };
  if (pendingManualPageTurns.hasPending()) {
    enqueueManualTurn();
    return;
  }

  if (RenderLock::peek() || (millis() - lastPageTurnTime) < MIN_MANUAL_PAGE_TURN_GAP_MS) {
    enqueueManualTurn();
    return;
  }

  pageTurn(isForwardTurn, source);
}

bool EpubReaderActivity::drainPendingManualPageTurn() {
  finishManualPageTurnBrakeIfReady();
  if (!pendingManualPageTurns.hasPending() || RenderLock::peek() ||
      (millis() - lastPageTurnTime) < MIN_MANUAL_PAGE_TURN_GAP_MS) {
    return false;
  }

  ManualPageTurnRequest request;
  if (!pendingManualPageTurns.takeNext(request)) return false;
  if (request.isForward) cancelSilentNextChapterPrefetchForForwardTurn();
  // This successor replaces the currently displayed page, so a prior deferred
  // quality pass no longer needs recovery.
  queuedTurnRendering.clear();
  pendingManualPageTurns.markDispatched(request);
  pageTurn(request.isForward, request.source);
  return true;
}

void EpubReaderActivity::clearPendingManualPageTurns(const bool requestRecoveryRedraw) {
  pendingManualPageTurns.clear();
  if (queuedTurnRendering.cancelDeferred() && requestRecoveryRedraw) {
    requestUpdate();
  }
}

void EpubReaderActivity::finishManualPageTurnBrakeIfReady() {
  if (pendingManualPageTurns.hasDispatched() && !RenderLock::peek() &&
      (millis() - lastPageTurnTime) >= MIN_MANUAL_PAGE_TURN_GAP_MS) {
    pendingManualPageTurns.finishDispatched();
  }
}

void EpubReaderActivity::cancelSilentNextChapterPrefetchForForwardTurn() {
  if (!silentPrefetchBuildActive.load(std::memory_order_relaxed)) return;

  // The visible turn takes precedence over speculative next-chapter indexing.
  // The prefetch build sees this at its next parser checkpoint and leaves no
  // partial .bin behind.
  silentPrefetchCancelRequested.store(true, std::memory_order_relaxed);
  LOG_DBG("ERS", "Forward page turn requested while silent next-chapter indexing is busy; cancelling prefetch");
}

bool EpubReaderActivity::isAtBookStart() const {
  return !activeFootnotePreview && section && currentSpineIndex == 0 && section->currentPage == 0;
}

bool EpubReaderActivity::renderVirtualCoverPage() {
  if (!epub) return false;
  // The same uncropped cover BMP the sleep screen's Fit mode uses (no filter): generated once, then reused.
  const ImageToneProfile toneProfile = imageToneProfile(renderer.supportsAbsoluteGrayscale());
  const std::string coverPath = epub->getCoverBmpPath(/*cropped=*/false, toneProfile);
  if (!Storage.exists(coverPath.c_str()) && !epub->generateCoverBmp(/*cropped=*/false, nullptr, 0, toneProfile)) {
    return false;
  }
  FsFile file;
  if (!Storage.openFileForRead("ERS", coverPath, file)) return false;
  const bool useImageLevels = toneProfile != ImageToneProfile::Legacy;
  Bitmap bitmap(file, useImageLevels, imageToneProfile(useImageLevels));
  if (bitmap.parseHeaders() != BmpReaderError::Ok || bitmap.getWidth() <= 0 || bitmap.getHeight() <= 0) {
    file.close();
    return false;
  }

  // Contain: scale down to fit, centred, white margins (as SleepActivity::prepareSleepBitmap's Fit mode).
  const int pageWidth = renderer.getScreenWidth();
  const int pageHeight = renderer.getScreenHeight();
  if (bitmap.getWidth() > pageWidth || bitmap.getHeight() > pageHeight) {
    const float scale = std::min(static_cast<float>(pageWidth) / bitmap.getWidth(),
                                 static_cast<float>(pageHeight) / bitmap.getHeight());
    const int targetWidth = static_cast<int>(std::floor((bitmap.getWidth() - 1) * scale)) + 1;
    const int targetHeight = static_cast<int>(std::floor((bitmap.getHeight() - 1) * scale)) + 1;
    bitmap.setDitheredOutputSize(targetWidth, targetHeight);
  }
  int x = 0;
  int y = 0;
  if (bitmap.getWidth() > pageWidth || bitmap.getHeight() > pageHeight) {
    const float ratio = static_cast<float>(bitmap.getWidth()) / static_cast<float>(bitmap.getHeight());
    const float screenRatio = static_cast<float>(pageWidth) / static_cast<float>(pageHeight);
    if (ratio > screenRatio) {
      y = static_cast<int>(std::round((static_cast<float>(pageHeight) - static_cast<float>(pageWidth) / ratio) / 2));
    } else {
      x = static_cast<int>(std::round((static_cast<float>(pageWidth) - static_cast<float>(pageHeight) * ratio) / 2));
    }
  } else {
    x = (pageWidth - bitmap.getWidth()) / 2;
    y = (pageHeight - bitmap.getHeight()) / 2;
  }

  openingFeedback.finish();
  const auto drawCover = [&](bool, bool) {
    if (bitmap.rewindToData() != BmpReaderError::Ok) return false;
    return renderer.drawBitmap(bitmap, x, y, pageWidth, pageHeight);
  };
  bool drawn = false;
  if (bitmap.hasGreyscale()) {
    drawn = renderImageViewerGrayscale(renderer, drawCover);
  } else {
    renderer.setRenderMode(GfxRenderer::BW);
    renderer.clearScreen();
    drawn = drawCover(false, true);
    if (drawn) {
      renderer.cleanupGrayscaleWithFrameBuffer();
      renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    }
  }
  file.close();
  renderer.setRenderMode(GfxRenderer::BW);
  if (!drawn) return false;

  // The cover is not a page: no footnotes or words to tap, no reading time, no progress save.
  currentPageFootnotes.clear();
#if CROSSINK_APP_CAP_TOUCH
  currentPageFootnoteTouchTargets.fill({});
#endif
  pageShownAtMs = 0UL;
  // The page after the cover gets a clean (HALF) refresh, as after the opening feedback.
  pagesUntilFullRefresh = 0;
  pageBufferStale.store(false, std::memory_order_relaxed);
  lastRenderCompleteMs = millis();
  return true;
}

void EpubReaderActivity::pageTurn(bool isForwardTurn, const char* source) {
  // Keep the chapter alive while the render task can replace it during loading.
  RenderLock lock(*this);
  if (onCoverPage && !activeFootnotePreview) {
    // Nothing comes before the cover; forward shows the page it stands in front of.
    clearPendingManualPageTurns();
    if (isForwardTurn) {
      onCoverPage = false;
      lastPageTurnTime = millis();
      requestUpdate();
    }
    return;
  }
  if (!activeFootnotePreview) statusBarRelayoutOffset.reset();
  if (!section) {
    clearPendingManualPageTurns();
    requestUpdate();
    return;
  }
  if (!isForwardTurn && isAtBookStart()) {
    clearPendingManualPageTurns();
    if (coverPageAvailable) {
      recordCurrentPageReadingTime(source, /*deferStorage=*/true);
      onCoverPage = true;
      coverReturnSpine = currentSpineIndex;
      coverReturnPage = section->currentPage;
      lastPageTurnTime = millis();
      requestUpdate();
    }
    return;
  }
  pageLoadRetryCount = 0;
  pendingPageWipeTurn = isForwardTurn ? 1 : -1;  // xteink-pokemon: Metalio Plus page-turn wipe
  if (activeFootnotePreview) {
    if (isForwardTurn) {
      if (section && section->currentPage < section->pageCount - 1) {
        section->currentPage++;
      }
    } else {
      armReadingPaceWarmup("preview_back_page");
      if (section && section->currentPage > 0) {
        section->currentPage--;
      } else if (source && strcmp(source, "touch") == 0) {
        lock.unlock();
        restoreSavedPosition();
        return;
      }
    }
    lastPageTurnTime = millis();
    requestUpdate();
    return;
  }
  if (isForwardTurn) {
    refreshBookPageEstimate();
    const bool hadStablePosition =
        hasStableTextPosition && stableTextSpine == currentSpineIndex && stableTextPage == section->currentPage;
    const double stableStart = stableTextPosition;
    const bool paceWarmup = paceSampleWarmupPending;
    uint32_t forwardReadSeconds = 0;
    const bool shouldRecordForwardRead = forwardPageReadElapsed(forwardReadSeconds, source);
    recordCurrentPageReadingTime(source, /*deferStorage=*/true);
    const bool exitingChapter =
        section && !section->isBuilding() && section->pageCount > 0 && section->currentPage >= section->pageCount - 1;
    // Advance within the section while there are (or may still be) more pages: either a built
    // page ahead, or the section is still building (windowed), in which case more pages exist
    // beyond the current watermark and render()'s ensure-built pump will lay them out. Only when
    // the section is fully built AND we're on its last page do we move to the next spine -- using
    // the live pageCount alone would mistake the build watermark for the end of a giant spine.
    if (section->currentPage < section->pageCount - 1 || section->isBuilding() || section->isPartial()) {
      section->currentPage++;
#if CROSSINK_PAGE_AHEAD
      pendingForwardTurn = true;
#endif
    } else {
      if (shouldQueueCompletionPromptOnChapterExit()) {
        clearPendingManualPageTurns();
        completionPromptQueued = true;
        requestUpdate();
        return;
      }

      nextPageNumber = 0;
      currentSpineIndex++;
      section.reset();
    }
    hasStableTextPosition = false;
    pendingStableReadSeconds = 0;
    if (hadStablePosition && shouldRecordForwardRead && !paceWarmup &&
        forwardReadSeconds >= MIN_READING_PACE_SAMPLE_SECONDS &&
        forwardReadSeconds <= SETTINGS.getReadingIdleTimeThresholdSeconds()) {
      pendingStableReadStart = stableStart;
      pendingStableReadSeconds = forwardReadSeconds;
      pendingStableReadSpine = currentSpineIndex;
      pendingStableReadPage = section ? section->currentPage : nextPageNumber;
    }
    bool readByReader = !(source && strcmp(source, "auto") == 0);
#if CROSSINK_TTS
    readByReader &= !READ_ALOUD.isActive();
#endif
    // The last page of a chapter counts too, unlike for the time left.
    if (statsTrackingActive && readByReader && shouldRecordForwardRead && !paceWarmup &&
        forwardReadSeconds >= MIN_READING_PACE_SAMPLE_SECONDS &&
        forwardReadSeconds <= SETTINGS.getReadingIdleTimeThresholdSeconds()) {
      sessionReadingSpeed.record(shownPageWords, forwardReadSeconds);
      unsavedReadingSpeed.record(shownPageWords, forwardReadSeconds);
    }
    shownPageWords = 0;  // until the next page is on screen
    pluginEvents.noteTurn(true);
    if (shouldRecordForwardRead) {
      if (!exitingChapter) {
        recordForwardPagePaceSample(forwardReadSeconds, source);
      }
      if (statsTrackingActive) {
        stats.totalPagesTurned++;
        globalStats.totalPagesTurned++;
      }
    }
  } else {
    recordCurrentPageReadingTime(source, /*deferStorage=*/true);
    pluginEvents.noteTurn(false);
    hasStableTextPosition = false;
    pendingStableReadSeconds = 0;
    armReadingPaceWarmup("back_page");
    if (section->currentPage > 0) {
      section->currentPage--;
    } else if (currentSpineIndex > 0) {
      nextPageNumber = 0;
      pendingPageJump = std::numeric_limits<uint16_t>::max();
      currentSpineIndex--;
      section.reset();
    }
  }
  // Auto-page-turn is not the player actively reading - excluded from credit,
  // matching docs/development/pokemon-mechanics.md's anti-cheat design.
  if (reading_companions::anyActive() && !(source && strcmp(source, "auto") == 0)) {
    reading_companions::pageTurned(
        static_cast<uint8_t>(clampPercent(static_cast<int>(getCurrentBookProgressPercent() + 0.5f))), millis());
  }
  lastPageTurnTime = millis();
  requestUpdate();
}

// Caller holds RenderLock and has settled section->currentPage.
inline __attribute__((always_inline)) void EpubReaderActivity::savePlaceAndPrepareNext(const uint16_t viewportWidth,
                                                                                       const uint16_t viewportHeight) {
  if (!activeFootnotePreview) {
    const int totalPages = section->estimatedTotalPages();
    // render() also runs on menu/bookmark/screenshot re-renders. Avoid repeating
    // the same progress.bin write unless the rendered position or estimated total changed.
    const uint32_t positionKey =
        (static_cast<uint32_t>(currentSpineIndex) << 16) | static_cast<uint16_t>(section->currentPage);
    if (progressSaveRequiredAfterRelayout ||
        !progressSaveDebouncer.settledAt(positionKey, static_cast<uint32_t>(totalPages))) {
      if (!queueProgressSave(currentSpineIndex, section->currentPage, totalPages, progressSaveRequiredAfterRelayout)) {
        pendingSyncSaveError = true;
      } else if (progressSaveRequiredAfterRelayout) {
        progressSaveRequiredAfterRelayout = false;
      }
    }
    silentIndexNextChapterIfNeeded(viewportWidth, viewportHeight);
    queueCompletionPromptIfNeeded();
  }
}

// TODO: Failure handling
void EpubReaderActivity::render(RenderLock&& lock) {
#if CROSSINK_SCALABLE_FONTS
  idleTtfReady.store(false, std::memory_order_relaxed);
  idleTtfJob.reset();
#endif
  // Also drain on error/end screens and early returns, while the render lock
  // still protects the session. Normal pages drain before starting their timer.
  struct FlushStatsOnReturn {
    EpubReaderActivity& reader;
    ~FlushStatsOnReturn() { reader.flushDeferredReadingStats(false); }
  } flushStats{*this};
#if CROSSINK_PAGE_AHEAD
  // A page drawn ahead serves the render right after the turn to it. Any other repaint - a setting, a highlight, a
  // jump, a return from a menu - drops it.
  renderFollowsTurn = std::exchange(pendingForwardTurn, false);
  if (!renderFollowsTurn || !section) pageAhead.drop();
  // Not finished: the turn still need not read the page again. Two turns before this render ask for another page.
  if (auto page = std::move(pageAheadPage);
      page && renderFollowsTurn && section && pageAhead.isFor(section.get(), section->currentPage)) {
    section->keepPrefetchedPage(section->currentPage, std::move(page));
  }
  const ScopedCleanup dropPageAhead{[this] {
    renderFollowsTurn = false;
    pageAhead.drop();
  }};
#endif
  // xteink-pokemon (Metalio Plus): only the render that follows a turn wipes its page in.
  renderPageWipeTurn = pendingPageWipeTurn;
  pendingPageWipeTurn = 0;
#if CROSSINK_TTS
  // Read aloud with the screen off: this render loads, builds and saves as always and draws nothing after the lock
  // screen. Popups on the way ask screenHidden() again, so one that starts with the page shown falls silent too.
  const auto screenPaint = readAloudScreen.beginRender();
  const bool hiddenFromStart = screenPaint == readaloud::ScreenOffState::Paint::LockScreen ||
                               screenPaint == readaloud::ScreenOffState::Paint::Nothing;
  const auto screenHidden = [this, hiddenFromStart] { return hiddenFromStart || readAloudScreen.off(); };
  if (screenPaint == readaloud::ScreenOffState::Paint::LockScreen) {
    drawScreenOffLock();
  } else if (screenPaint == readaloud::ScreenOffState::Paint::CleanPage) {
    // The lock screen is still on the panel. Its time counts for the page being read before the page's clock restarts.
    recordCurrentPageReadingTime("screen_on", /*deferStorage=*/true);
    readAloudHighlightPaint = false;
    pagesUntilFullRefresh = 1;
    cleanImageBasePending = true;
  }
  // Only the read aloud highlight moved: a fast refresh that leaves the cleanup cycle and the page's reading time
  // as they were (the guard puts both back).
  struct HighlightPaintGuard {
    EpubReaderActivity& reader;
    const bool active;
    const int pagesUntilFullRefresh;
    const unsigned long pageShownAtMs;
    const int spine;
    const int page;
    ~HighlightPaintGuard() {
      if (!active) return;
      reader.pagesUntilFullRefresh = pagesUntilFullRefresh;
      // A page turn that came with it starts its own reading time.
      if (reader.section && reader.currentSpineIndex == spine && reader.section->currentPage == page) {
        reader.pageShownAtMs = pageShownAtMs;
      }
    }
  } highlightPaintGuard{*this,         readAloudHighlightPaint.exchange(false),
                        pagesUntilFullRefresh, pageShownAtMs,
                        currentSpineIndex,     section ? section->currentPage : -1};
  if (highlightPaintGuard.active) pagesUntilFullRefresh = INT_MAX / 2;
  readAloudHighlightDeferred = false;  // this paint shows the sentence being read
#endif

#if CROSSINK_SCALABLE_FONTS
  if (epub)
    bookFontSystem.ensure(
        *epub, renderer,
        SETTINGS.readerRenderSpec(0, 0, static_cast<EpubRenderMode>(SETTINGS.epubRenderMode)).publisherFonts !=
            PublisherFonts::Off);
#endif
  showOpeningFeedback();
  // The render task now owns the mutex requested by the input action. Background
  // indexing may resume only after this render releases it.
  backgroundBuildYieldForInput.store(false, std::memory_order_relaxed);
  if (!epub) {
    return;
  }
  // A dictionary swap can restore fewer optional SD sizes under low memory.
  // Its new identity invalidates disk caches; reconcile the live section too.
  // A registered built-in safe-mode fallback remains usable.
  if (section && activeSectionFontId && !renderer.getFontMap().count(activeSectionFontId)) {
    LOG_INF("ERS", "Reader font set changed; rebuilding section at the current position");
    prepareCurrentSectionForRelayout();
    section.reset();
    activeSectionFontId = 0;
  }
  if (renderQuickActionsPopup()) {
    return;
  }

  const auto showPendingSyncSaveError = [this]() {
    if (!pendingSyncSaveError) return;
    pendingSyncSaveError = false;
    GUI.drawPopup(renderer, tr(STR_SAVE_PROGRESS_FAILED));
  };

  const auto queueLowMemoryLayoutAlert = [this](const bool goHomeOnBack) {
    snprintf(APP_STATE.pendingAlertTitle, sizeof(APP_STATE.pendingAlertTitle), "%s", tr(STR_EPUB_LAYOUT_MEMORY_TITLE));
    snprintf(APP_STATE.pendingAlertBody, sizeof(APP_STATE.pendingAlertBody), "%s", tr(STR_EPUB_LAYOUT_MEMORY_BODY));
    APP_STATE.pendingAlertGoHomeOnBack.store(goHomeOnBack, std::memory_order_relaxed);
    APP_STATE.hasPendingAlert.store(true, std::memory_order_release);
  };

  const auto showLowMemoryLayoutError = [&]() {
    openingFeedback.finish();
    queueLowMemoryLayoutAlert(true);
#if CROSSINK_TTS
    if (screenHidden()) return;
#endif
    GUI.drawPopup(renderer, tr(STR_EPUB_LAYOUT_MEMORY_TITLE));
  };

  // A section build failure (e.g. an invalid/corrupt EPUB that fails XML parsing) leaves the
  // "Indexing" popup on screen with no way forward. Surface an explicit error instead of hanging.
  // clearScreen first so the error popup doesn't overlay the stale "Indexing" popup.
  const auto showBuildError = [&]() {
    openingFeedback.finish();
#if CROSSINK_TTS
    if (screenHidden()) return;  // turning the screen on tries again and shows it then
#endif
    renderer.clearScreen(ReaderUtils::readerBackgroundColor());
    GUI.drawPopup(renderer, tr(STR_INDEX_FAILED));
    pageBufferStale.store(false, std::memory_order_relaxed);
    automaticPageTurnActive = false;
  };

  const auto showIndexingPopup = [&]() {
#if CROSSINK_TTS
    if (screenHidden()) return;
#endif
    // drawPopup() already refreshes the panel with a FAST waveform. A second
    // refresh of the identical frame cost ~0.55-0.7 s before every index build.
    openingFeedback.showIndexing(renderer);
    pagesUntilFullRefresh = 1;
  };

  bool buildCancelledForBack = false;
  const auto cancelBuildForBack = [this, &buildCancelledForBack]() {
    if (!sectionBuildCancelRequested.load(std::memory_order_relaxed)) {
      return false;
    }
    if (section && section->isBuilding()) {
      section->suspendBuild();
    }
    buildCancelledForBack = true;
    automaticPageTurnActive = false;
    LOG_DBG("ERS", "EPUB section build cancelled by Back");
    return true;
  };

  // A freshly restarted reader has a less fragmented heap than one that has just
  // built and displayed several pages. Try that once before changing layout modes;
  // the RTC token marks the resumed attempt so it proceeds through the fallbacks.
  const auto restartForLowMemoryLayout = [this](const int targetPage, const int savedPage, const int pageCount,
                                                const char* stage) {
    if (lowMemoryPartialRestartAttempted || targetPage < 0 || targetPage >= std::numeric_limits<uint16_t>::max() ||
        currentSpineIndex < 0 || currentSpineIndex > std::numeric_limits<uint16_t>::max()) {
      return false;
    }
    LOG_ERR("ERS", "Low heap during %s; silent restarting to retry page %d (spine=%d)", stage, targetPage,
            currentSpineIndex);
    if (!saveProgress(currentSpineIndex, std::max(0, savedPage), std::max(0, pageCount))) {
      LOG_ERR("ERS", "Skipping silent restart because progress save failed");
      return false;
    }
    if (!checkpointReadingStatsBeforeRestart()) {
      LOG_ERR("ERS", "Skipping silent restart because reading stats could not be saved");
      return false;
    }
#if CROSSINK_TTS
    // The restart ends the voice and shows the page: with the light it had (the restart keeps the light as it is).
    if (readAloudScreen.turnOn()) Frontlight.setOn(true);
    requestUpdate();  // in case the restart does not happen
#endif
    armSilentRestartReaderPageBuild(epub->getPath(), static_cast<uint16_t>(currentSpineIndex),
                                    static_cast<uint16_t>(targetPage), automaticPageTurnActive);
    lowMemoryPartialRestartAttempted = true;
    return silentRestartToReader();
  };

  // edge case handling for sub-zero spine index
  if (currentSpineIndex < 0) {
    currentSpineIndex = 0;
  }
  // based bounds of book, show end of book screen
  if (currentSpineIndex > epub->getSpineItemsCount()) {
    currentSpineIndex = epub->getSpineItemsCount();
  }

  // Show end of book screen
  if (currentSpineIndex == epub->getSpineItemsCount()) {
#if CROSSINK_TTS
    if (screenHidden()) return;  // screenOffLoop() moves the view to the speech
#endif
    if (!endOfBookOptions) {
      endOfBookOptions = makeUniqueNoThrow<EndOfBookOptions>(renderer);
      if (!endOfBookOptions) {
        LOG_ERR("ERS", "OOM: EndOfBookOptions (%u bytes)", static_cast<unsigned>(sizeof(EndOfBookOptions)));
      }
    }
    renderer.clearScreen();
    if (endOfBookOptions) {
      endOfBookOptions->loadOnce(epub->getPath());
      endOfBookMenuActive.store(endOfBookOptions->menuActive(), std::memory_order_relaxed);
      mappedInput.setMenuMode(endOfBookOptions->menuActive());
      endOfBookOptions->render(renderer, mappedInput);
    }
    openingFeedback.finish();
    renderer.displayBuffer();
    pageBufferStale.store(false, std::memory_order_relaxed);
    automaticPageTurnActive = false;
    showPendingSyncSaveError();
    return;
  }

  const ReaderViewportLayout layout = computeReaderViewportLayout(
      renderer, automaticPageTurnActive, activeFootnotePreview || !pendingFootnotePreviewAnchor.empty());
  const uint16_t viewportWidth = layout.viewportWidth;
  const uint16_t viewportHeight = layout.viewportHeight;
  buildViewportWidth = viewportWidth;
  buildViewportHeight = viewportHeight;

  if (!section) {
    preparedNextSpineIndex = -1;
    // Section loading/indexing can need a large contiguous block. Return the
    // render-only strip before starting that work.
    releaseGrayscaleStripScratch();
    const auto filepath = epub->getSpineItem(currentSpineIndex).href;
    LOG_DBG("ERS", "Loading file: %s, index: %d (free=%u, maxAlloc=%u)", filepath.c_str(), currentSpineIndex,
            ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    const int readerFontId = SETTINGS.getReaderFontId();
    const EpubRenderMode selectedRenderMode = normalizeRenderMode(SETTINGS.epubRenderMode);
    const bool fullSectionIndexing = SETTINGS.indexingMethod == CrossPointSettings::INDEXING_FULL_SECTION;
    EpubRenderMode usedRenderMode = selectedRenderMode;
    const bool buildingFootnotePreview = !pendingFootnotePreviewAnchor.empty();
    bool loadedSection = false;
    bool safeModeBuildSucceeded = false;
    partialRebuildStartFailed = false;
    partialRebuildAbortedForLowMemory = false;
    auto loadSectionWithFont = [&](const int fontId, const EpubRenderMode renderMode) {
      const std::string cacheSuffix = buildingFootnotePreview
                                          ? footnotePreviewCacheSuffix(renderMode, pendingFootnotePreviewAnchor)
                                          : std::string(sectionCacheSuffixForRenderMode(renderMode));
      section = makeUniqueNoThrow<Section>(epub, currentSpineIndex, renderer, cacheSuffix.c_str());
      if (!section) {
        LOG_ERR("ERS", "Failed to allocate section for spine %d (font=%d, free=%u, maxAlloc=%u)", currentSpineIndex,
                fontId, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
        return false;
      }
      const ReaderRenderSpec spec =
          readerRenderSpecForProfile(fontId, viewportWidth, viewportHeight, buildProfileForRenderMode(renderMode));
      if (!section->loadSectionFile(spec)) {
        section.reset();
        return false;
      }
      activeSectionFontId = fontId;
      usedRenderMode = renderMode;
      return true;
    };

    loadedSection = loadSectionWithFont(readerFontId, selectedRenderMode);
    showOpeningFeedback();
    if (loadedSection && pendingReferenceUnitOffset) {
      // A finalized cache knows where rendered pages start, but it does not retain
      // the source-unit mapping needed to resolve an exact stable-page target.
      // Rebuild this section with the reference target attached instead of treating
      // the source fraction as a rendered-page fraction.
      LOG_DBG("ERS", "Rebuilding cached section %d to resolve stable-page target", currentSpineIndex);
      section.reset();
      loadedSection = false;
    }
    if (loadedSection && !pendingRelayoutReposition) {
      cachedChapterTotalPageCount = 0;
    }
    const bool partialCacheLoaded = loadedSection && section && section->isPartial();

    if (!loadedSection || partialCacheLoaded) {
      if (!loadedSection) {
        // Font selection previews can leave glyph and advance-table caches resident.
        // Drop them before allocating a replacement layout after a render-spec mismatch.
        releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "uncached section build");
      }
      if (partialCacheLoaded) {
        LOG_DBG("ERS", "Partial cache found (%u pages), resuming build... (free=%u, maxAlloc=%u)", section->pageCount,
                ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      } else {
        LOG_DBG("ERS", "Cache not found, building... (free=%u, maxAlloc=%u)", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      }

      const auto popupFn = [&]() {
#if CROSSINK_TTS
        if (screenHidden()) return;
#endif
        if (renderer.hasFrameBuffer()) {
          openingFeedback.showIndexing(renderer);
        }
      };

      bool layoutAbortedForLowMemory = false;
      bool fallbackBuildSucceeded = false;
      bool usedReadablePartialFallback = false;
      EpubRenderMode lastAttemptedRenderMode = selectedRenderMode;
      bool lastAttemptUsedSafeMode = false;
      std::unique_ptr<Section> readablePartialFallback;
      if (fullSectionIndexing && partialCacheLoaded) {
        // Keep the known-readable partial alive until its full replacement has
        // been built and atomically promoted. A failed full build must not turn
        // a mode change or reopen into an invalid-book dead end.
        readablePartialFallback = std::move(section);
      }
      auto buildSectionWithProfile = [&](const int fontId, const SectionBuildProfile& profile) {
        lastAttemptedRenderMode = profile.renderMode;
        lastAttemptUsedSafeMode = profile.safeMode;
        const std::string cacheSuffix =
            buildingFootnotePreview ? footnotePreviewCacheSuffix(profile.renderMode, pendingFootnotePreviewAnchor)
                                    : std::string(sectionCacheSuffixForRenderMode(profile.renderMode));
        const bool reuseLoadedPartial = !fullSectionIndexing && section && section->isPartial() &&
                                        fontId == activeSectionFontId && profile.renderMode == usedRenderMode;
        if (!reuseLoadedPartial) {
          section.reset();
          section = makeUniqueNoThrow<Section>(epub, currentSpineIndex, renderer, cacheSuffix.c_str());
          if (!section) {
            LOG_ERR("ERS", "Failed to allocate %s section builder for spine %d (free=%u, maxAlloc=%u)", profile.label,
                    currentSpineIndex, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
            layoutAbortedForLowMemory = true;
            return false;
          }
        }

        bool attemptLayoutAbortedForLowMemory = false;
        uint16_t resolvedReferencePage = 0;
        SectionBuildOptions buildOptions{
            buildingFootnotePreview ? pendingFootnotePreviewAnchor.c_str() : nullptr,
            static_cast<uint16_t>(buildingFootnotePreview ? FOOTNOTE_PREVIEW_MAX_PAGES : 0)};
#if FREEINK_DEVICE_EEGO_A4
        buildOptions.onBuildCheckpoint = idleReaderDisplayDuringBuild;
#endif
        if (pendingReferenceUnitOffset) {
          buildOptions.referenceUnitOffset = *pendingReferenceUnitOffset;
          buildOptions.referenceUnitCount = pendingReferenceUnitCount;
          buildOptions.referenceUnitsAreCharacters = pendingReferenceUnitsAreCharacters;
          buildOptions.resolvedReferencePage = &resolvedReferencePage;
        }
        const ReaderRenderSpec spec = readerRenderSpecForProfile(fontId, viewportWidth, viewportHeight, profile);
        const bool needsFullBuild = fullSectionIndexing || buildingFootnotePreview || pendingPercentJump ||
                                    pendingClippingIndex != UINT16_MAX || pendingParagraphIndex != UINT16_MAX;
        bool buildSucceeded = false;
        if (needsFullBuild) {
          showIndexingPopup();
          {
            GfxRenderer::FrameBufferLoan loan(renderer);
            buildSucceeded =
                section->createSectionFile(spec, popupFn, nullptr, &attemptLayoutAbortedForLowMemory, buildOptions);
            if (buildSucceeded && pendingReferenceUnitOffset) {
              pendingResolvedReferencePage = resolvedReferencePage;
            }
          }
        } else {
          const int target = pendingPageJump.has_value() ? *pendingPageJump : (nextPageNumber < 0 ? 0 : nextPageNumber);
          const size_t spineBytes =
              epub->getCumulativeSpineItemSize(currentSpineIndex) -
              (currentSpineIndex > 0 ? epub->getCumulativeSpineItemSize(currentSpineIndex - 1) : 0);
          const bool willInflate = !section->hasHtmlCache();
          const bool anchorJump = !pendingAnchor.empty();
          const auto anchorPageReady = [&]() {
            const auto page = findLinkAnchor(*section, pendingAnchor);
            return page.has_value() &&
                   (static_cast<int>(*page) < static_cast<int>(section->pageCount) || section->isBuildComplete());
          };
          const bool deferPartialBuild =
              section->isPartial() &&
              (anchorJump ? anchorPageReady()
                          : target + PARTIAL_REBUILD_START_MARGIN < static_cast<int>(section->pageCount));
          if (deferPartialBuild) {
            LOG_DBG("ERS", "Partial covers target %d of %d; deferring extension build", target, section->pageCount);
            buildSucceeded = true;
          } else {
            bool showPopup = false;
            if (anchorJump) {
              showPopup = !anchorPageReady() && spineBytes > BUILD_POPUP_BYTE_THRESHOLD;
            } else {
              const bool targetAvailable = target < static_cast<int>(section->pageCount);
              showPopup = !targetAvailable && ((spineBytes > BUILD_POPUP_BYTE_THRESHOLD && willInflate) ||
                                               target > BUILD_POPUP_PAGE_THRESHOLD);
            }
            const bool willDefer = !anchorJump && !pendingRelayoutReposition;
            // The chapter's first page is what is waited for: unpack only what it needs (readers with PSRAM). That is
            // quick enough to come without an Indexing notice, unless BUILD_POPUP_DEADLINE_MS says otherwise.
            buildOptions.stageChapter = willDefer && target == 0 && willInflate && !buildOptions.isPreview() &&
                                        Section::canStageChapter(spineBytes);
            showPopup = showPopup && !buildOptions.stageChapter;
            if (showPopup) {
              showIndexingPopup();
            }
            buildPopupPending = !showPopup;
            buildOptions.deferAdvancePrewarm = willDefer &&
                                               target != std::numeric_limits<uint16_t>::max() &&
                                               !buildOptions.isPreview();
            const unsigned long buildStartMs = millis();
            bool started;
            {
              GfxRenderer::FrameBufferLoan loan(renderer);
              started = section->startBuild(spec, buildOptions, [&] {
                if (!buildOptions.stageChapter || millis() - buildStartMs >= BUILD_POPUP_DEADLINE_MS) showBuildPopup();
              });
            }
            if (started) {
              bool buildFailed = false;
              while (!section->isBuildComplete() &&
                     (anchorJump                  ? !anchorPageReady()
                      : pendingRelayoutReposition ? !isRelayoutCatchUpComplete()
                                                  : static_cast<int>(section->pageCount) <= target)) {
                if (cancelBuildForBack()) {
                  break;
                }
                if (buildPopupPending && millis() - buildStartMs >= BUILD_POPUP_DEADLINE_MS) {
                  showBuildPopup();
                }
                idleReaderDisplayDuringBuild();
                if (!section->buildSomeMore(INTERACTIVE_BUILD_PAGES_PER_CHUNK)) {
                  LOG_ERR("ERS", "Failed during incremental section build");
                  buildFailed = true;
                  break;
                }
              }
              if (!buildFailed && pendingRelayoutReposition && section->isBuilding() && isRelayoutCatchUpComplete()) {
                LOG_DBG("ERS", "Incremental relayout reached reading position: pages=%u target=%d", section->pageCount,
                        cachedChapterPageNumber);
              }
              attemptLayoutAbortedForLowMemory =
                  attemptLayoutAbortedForLowMemory || section->lastBuildLayoutAbortedForLowMemory();
              const bool requestedPageAvailable = anchorJump ? anchorPageReady()
                                                  : pendingRelayoutReposition
                                                      ? isRelayoutCatchUpComplete()
                                                      : target >= 0 && target < static_cast<int>(section->pageCount);
              if (buildCancelledForBack) {
                buildFailed = false;
              }
              if (buildFailed && attemptLayoutAbortedForLowMemory && requestedPageAvailable) {
                LOG_ERR("ERS", "Incremental section build paused for low heap after reaching requested page");
                attemptLayoutAbortedForLowMemory = false;
                buildFailed = false;
              }
              buildSucceeded =
                  buildCancelledForBack || (!buildFailed && (section->pageCount > 0 || section->isBuildComplete()));
            } else {
              attemptLayoutAbortedForLowMemory =
                  attemptLayoutAbortedForLowMemory || section->lastBuildLayoutAbortedForLowMemory();
            }
            buildPopupPending = false;
          }
        }
        layoutAbortedForLowMemory = attemptLayoutAbortedForLowMemory;
        if (buildSucceeded) {
          activeSectionFontId = fontId;
          usedRenderMode = profile.renderMode;
          safeModeBuildSucceeded = profile.safeMode;
          LOG_DBG("ERS",
                  "%s section cache built: spine=%d font=%d mode=%u embedded=%u focus=%u guide=%u pages=%u free=%u "
                  "maxAlloc=%u building=%u",
                  profile.label, currentSpineIndex, fontId, static_cast<unsigned>(profile.renderMode),
                  static_cast<unsigned>(profile.embeddedStyle), static_cast<unsigned>(profile.focusReadingEnabled),
                  static_cast<unsigned>(profile.guideReadingEnabled), section->pageCount, ESP.getFreeHeap(),
                  ESP.getMaxAllocHeap(), section->isBuilding() ? 1U : 0U);
        }
        return buildSucceeded;
      };

      auto buildWithFallback = [&](const SectionBuildProfile& profile) {
        layoutAbortedForLowMemory = false;
        const bool succeeded = buildSectionWithProfile(readerFontId, profile);
        return SectionBuildAttempt{succeeded, layoutAbortedForLowMemory};
      };
      auto beforeFallbackRetry = [&](const SectionBuildProfile& profile) {
        if (profile.safeMode) {
          LOG_ERR("ERS", "EPUB section layout aborted for low heap; retrying Safe Mode");
          releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "safe mode section rebuild");
          return;
        }
        LOG_ERR("ERS", "EPUB section layout aborted for low heap; retrying mode %u",
                static_cast<unsigned>(profile.renderMode));
        releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "fallback section rebuild");
      };
      const SectionBuildAttempt initialAttempt = buildWithFallback(buildProfileForRenderMode(selectedRenderMode));
      const bool canRestartInitialLayout = !buildingFootnotePreview && !pendingPercentJump && pendingAnchor.empty() &&
                                           pendingClippingIndex == UINT16_MAX && pendingParagraphIndex == UINT16_MAX;
      if (!initialAttempt.succeeded && initialAttempt.lowMemory && canRestartInitialLayout) {
        const int target = pendingPageJump.has_value() ? *pendingPageJump : std::max(0, nextPageNumber);
        const int savedPage =
            section && section->pageCount > 0 ? std::min(target, static_cast<int>(section->pageCount) - 1) : target;
        const int estimatedPages = section ? section->estimatedTotalPages() : 0;
        if (restartForLowMemoryLayout(target, savedPage, estimatedPages, "initial EPUB layout")) {
          return;
        }
      }
      const SectionFallbackResult fallbackResult = runSectionBuildFallbacks(
          selectedRenderMode, shouldAttemptSafeModeFallback(), buildWithFallback, beforeFallbackRetry, &initialAttempt);
      fallbackBuildSucceeded = fallbackResult.succeeded;
      layoutAbortedForLowMemory = fallbackResult.lastAttemptLowMemory;

      if (buildCancelledForBack) {
        return;
      }

      if (!fallbackBuildSucceeded && readablePartialFallback && !buildingFootnotePreview && !pendingPercentJump &&
          pendingClippingIndex == UINT16_MAX && pendingParagraphIndex == UINT16_MAX && !pendingRelayoutReposition) {
        const int target = pendingPageJump.has_value() ? *pendingPageJump : std::max(0, nextPageNumber);
        bool targetAvailable = target < static_cast<int>(readablePartialFallback->pageCount);
        if (!pendingAnchor.empty()) {
          const auto anchorPage = findLinkAnchor(*readablePartialFallback, pendingAnchor);
          targetAvailable = anchorPage.has_value() && *anchorPage < readablePartialFallback->pageCount;
        }
        if (targetAvailable) {
          LOG_ERR("ERS", "Full-section build failed; retaining readable partial cache (%u pages)",
                  readablePartialFallback->pageCount);
          section.reset();
          section = std::move(readablePartialFallback);
          fallbackBuildSucceeded = true;
          usedReadablePartialFallback = true;
          layoutAbortedForLowMemory = false;
        }
      }

      if (!fallbackBuildSucceeded && layoutAbortedForLowMemory && section && section->isPartial() &&
          section->pageCount > 0 && !buildingFootnotePreview && !pendingPercentJump && pendingAnchor.empty() &&
          pendingClippingIndex == UINT16_MAX && pendingParagraphIndex == UINT16_MAX && !pendingRelayoutReposition) {
        LOG_ERR("ERS", "Incremental build stopped for low heap; retaining readable partial cache (%u pages)",
                section->pageCount);
        fallbackBuildSucceeded = true;
        usedReadablePartialFallback = true;
        partialRebuildAbortedForLowMemory = true;
        activeSectionFontId = readerFontId;
        usedRenderMode = lastAttemptedRenderMode;
        safeModeBuildSucceeded = lastAttemptUsedSafeMode;
        queueLowMemoryLayoutAlert(false);
      }

      if (!fallbackBuildSucceeded) {
        if (layoutAbortedForLowMemory) {
          LOG_ERR("ERS", "EPUB section layout aborted for low heap; chapter exceeds safe layout memory");
        }
        if (!layoutAbortedForLowMemory) {
          LOG_ERR("ERS", "Failed to persist page data to SD");
        }
        const bool shouldRestoreFootnoteOrigin = buildingFootnotePreview && footnoteDepth > 0;
        section.reset();
        if (buildingFootnotePreview) {
          pendingFootnotePreviewAnchor.clear();
          activeFootnotePreview = false;
        }
        if (shouldRestoreFootnoteOrigin) {
          const int depth = footnoteDepth.load(std::memory_order_relaxed) - 1;
          const SavedPosition& origin = savedPositions[depth];
          footnoteDepth.store(depth, std::memory_order_relaxed);
          LOG_ERR("ERS", "Footnote preview build failed; restoring origin spine %d page %d", origin.spineIndex,
                  origin.pageNumber);
          pendingAnchor.clear();
          pendingPageJump.reset();
          currentSpineIndex = origin.spineIndex;
          nextPageNumber = origin.pageNumber;
          armReadingPaceWarmup("footnote_preview_failed_restore");
          requestUpdate();
          return;
        }
        if (layoutAbortedForLowMemory) {
          showLowMemoryLayoutError();
        } else {
          showBuildError();
        }
        return;
      }
      if (!section->isBuilding()) {
        releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "section cache build");
      }
      if (usedReadablePartialFallback) {
        LOG_DBG("ERS", "Continuing from readable partial cache after failed build: pages=%u free=%u maxAlloc=%u",
                section->pageCount, ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      } else {
        LOG_DBG("ERS", "Cache build complete: pages=%u font=%d mode=%u free=%u maxAlloc=%u", section->pageCount,
                activeSectionFontId, static_cast<unsigned>(usedRenderMode), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      }

      if (!buildingFootnotePreview && safeModeBuildSucceeded) {
        applySafeModeReaderSettings();
        initialBookReaderSettings.hasSafeModeOverride = true;
        bookHasRenderModeOverride = true;
        if (!saveSafeModeReaderSettingsForCache(epub->getCachePath())) {
          LOG_ERR("ERS", "Failed to save Safe Mode reader settings");
        }
        captureReaderSettings(initialBookReaderSettings.readerSettings);
      }

    } else {
      LOG_DBG("ERS", "Cache found, skipping build... (pages=%u, font=%d mode=%u free=%u, maxAlloc=%u)",
              section->pageCount, activeSectionFontId, static_cast<unsigned>(usedRenderMode), ESP.getFreeHeap(),
              ESP.getMaxAllocHeap());
    }

    activeFootnotePreview = buildingFootnotePreview;

    if (!buildingFootnotePreview && usedRenderMode != selectedRenderMode && !safeModeBuildSucceeded) {
      SETTINGS.epubRenderMode = static_cast<uint8_t>(usedRenderMode);
      bookHasRenderModeOverride = true;
      saveBookRenderModeForCache(epub->getCachePath(), SETTINGS.epubRenderMode);
    }
    const bool renderModeChangedDuringLoad = usedRenderMode != selectedRenderMode;
    if (!buildingFootnotePreview && safeModeBuildSucceeded && !safeModeToastShown) {
      showSafeModeToast();
    } else if (!buildingFootnotePreview && renderModeChangedDuringLoad &&
               usedRenderMode != EpubRenderMode::CrossInkDefault && !renderModeToastShown) {
      showRenderModeToast(static_cast<uint8_t>(usedRenderMode));
    }

    if (!section) {
      LOG_ERR("ERS", "Section load/build did not produce a section");
      showPendingSyncSaveError();
      return;
    }

    if (pendingPageJump.has_value()) {
      section->currentPage = *pendingPageJump;
      if (pendingClippingIndex != UINT16_MAX && pendingClippingIndex < CLIPPINGS.clippingCount()) {
        const Clipping* clipping = CLIPPINGS.clippingAt(pendingClippingIndex);
        const uint16_t fallbackPage = static_cast<uint16_t>(std::max(0, section->currentPage));
        std::string clippingText;
        clippingText.reserve(CLIPPING_TEXT_MAX);
        if (clipping) CLIPPINGS.readClippingText(*clipping, clippingText);
        section->currentPage =
            clipping ? resolveClippingJumpPage(*section, *clipping, clippingText, fallbackPage) : fallbackPage;
        LOG_DBG("ERS", "Resolved clipping %u to page %d", pendingClippingIndex, section->currentPage);
      } else if (pendingParagraphIndex != UINT16_MAX) {
        const uint16_t fallbackPage = static_cast<uint16_t>(std::max(0, section->currentPage));
        section->currentPage = resolveParagraphJumpPage(*section, pendingParagraphIndex, fallbackPage);
        LOG_DBG("ERS", "Resolved paragraph %u to page %d", pendingParagraphIndex, section->currentPage);
      }
      pendingClippingIndex = UINT16_MAX;
      pendingParagraphIndex = UINT16_MAX;
      pendingPageJump.reset();
    } else {
      section->currentPage = nextPageNumber;
      if (section->currentPage < 0) {
        section->currentPage = 0;
      }
    }

    if (!pendingAnchor.empty()) {
      // Resolve from the pages laid out so far and/or the on-disk map (finalized or partial).
      auto page = findLinkAnchor(*section, pendingAnchor);
      if (!page) page = resolveUnindexedAnchorPage(*section, pendingAnchor);
      if (page && static_cast<int>(*page) < static_cast<int>(section->pageCount)) {
        section->currentPage = *page;
        LOG_DBG("ERS", "Resolved anchor '%s' to page %d", pendingAnchor.c_str(), *page);
      } else if (page) {
        LOG_DBG("ERS", "Anchor '%s' resolved to unavailable page %d in section %d (pages=%u)", pendingAnchor.c_str(),
                *page, currentSpineIndex, section->pageCount);
      } else {
        LOG_DBG("ERS", "Anchor '%s' not found in section %d", pendingAnchor.c_str(), currentSpineIndex);
      }
      pendingAnchor.clear();
      pendingFootnotePreviewAnchor.clear();
    }

    if (pendingPercentJump && section->pageCount > 0) {
      // Apply the pending percent jump now that we know the new section's page count.
      int newPage = pendingResolvedReferencePage
                        ? static_cast<int>(*pendingResolvedReferencePage)
                        : static_cast<int>(pendingSpineProgress * static_cast<float>(section->pageCount));
      if (newPage >= section->pageCount) {
        newPage = section->pageCount - 1;
      }
      section->currentPage = newPage;
      if (!pendingSearchFolded.empty()) {
        section->currentPage = resolveSearchPage(*section, pendingSearchFolded, static_cast<uint16_t>(newPage));
        LOG_DBG("ERS", "Resolved search hit to page %d", section->currentPage);
        pendingSearchFolded.clear();
      }
      if (pendingClippingIndex != UINT16_MAX && pendingClippingIndex < CLIPPINGS.clippingCount()) {
        const Clipping* clipping = CLIPPINGS.clippingAt(pendingClippingIndex);
        const uint16_t fallbackPage = static_cast<uint16_t>(std::max(0, section->currentPage));
        std::string clippingText;
        clippingText.reserve(CLIPPING_TEXT_MAX);
        if (clipping) CLIPPINGS.readClippingText(*clipping, clippingText);
        section->currentPage =
            clipping ? resolveClippingJumpPage(*section, *clipping, clippingText, fallbackPage) : fallbackPage;
        LOG_DBG("ERS", "Resolved clipping %u to page %d", pendingClippingIndex, section->currentPage);
      } else if (pendingParagraphIndex != UINT16_MAX) {
        const uint16_t fallbackPage = static_cast<uint16_t>(std::max(0, section->currentPage));
        section->currentPage = resolveParagraphJumpPage(*section, pendingParagraphIndex, fallbackPage);
        LOG_DBG("ERS", "Resolved paragraph %u to page %d", pendingParagraphIndex, section->currentPage);
      }
      pendingClippingIndex = UINT16_MAX;
      pendingParagraphIndex = UINT16_MAX;
      pendingPercentJump = false;
      pendingReferenceUnitOffset.reset();
      pendingReferenceUnitCount = 0;
      pendingReferenceUnitsAreCharacters = false;
      pendingResolvedReferencePage.reset();
    }

    // Keep negative page numbers in bounds now. Upper-bound clamping waits until after
    // lazy build catch-up because pageCount may still be only a partial-build watermark.
    if (section->currentPage < 0) {
      section->currentPage = 0;
    }
  }

  // Extend the build to the requested page if needed. This covers a partial cache that is
  // already loaded but not actively building; pages already available do no work here.
  const int requestedPageBeforeCatchUp = section->currentPage;
  if (!activeFootnotePreview && partialRebuildAbortedForLowMemory && section->pageCount > 0 &&
      section->currentPage >= static_cast<int>(section->pageCount)) {
    const bool shouldSilentRestartForPartialLowMemory =
        !lowMemoryPartialRestartAttempted && section->lastBuildLayoutAbortedForLowMemory() &&
        section->currentPage == static_cast<int>(section->pageCount) &&
        section->pageCount < std::numeric_limits<uint16_t>::max() && currentSpineIndex >= 0 &&
        currentSpineIndex <= std::numeric_limits<uint16_t>::max();
    if (shouldSilentRestartForPartialLowMemory) {
      const uint16_t lastReadablePage = section->pageCount - 1;
      const uint16_t targetPage = section->pageCount;
      const int estimatedPages = section->estimatedTotalPages();
      if (restartForLowMemoryLayout(targetPage, lastReadablePage, estimatedPages, "partial EPUB layout")) {
        return;
      }
    }
    LOG_ERR("ERS", "Requested page %d exceeds low-memory partial watermark %u; showing last readable page",
            section->currentPage, section->pageCount);
    section->currentPage = section->pageCount - 1;
  }
  if (!activeFootnotePreview && section->isPartial() && section->currentPage >= static_cast<int>(section->pageCount)) {
    showIndexingPopup();
  }
  const bool needsBlockingCatchUp = section->currentPage >= static_cast<int>(section->pageCount) &&
                                    ((!activeFootnotePreview && section->isPartial()) || section->isBuilding());
  bool catchUpCancelled = false;
  bool catchUpFailed = false;
  const auto runBlockingCatchUp = [&]() {
    while (!activeFootnotePreview && section->isPartial() &&
           section->currentPage >= static_cast<int>(section->pageCount)) {
      if (!section->isBuilding()) {
        const int renderFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
        const SectionBuildProfile profile = buildProfileForRenderMode(normalizeRenderMode(SETTINGS.epubRenderMode));
        if (!section->startBuild(readerRenderSpecForProfile(renderFontId, viewportWidth, viewportHeight, profile))) {
          LOG_ERR("ERS", "Failed to start partial extension build");
          catchUpFailed = true;
          return;
        }
      }
      while (!section->isBuildComplete() && section->currentPage >= static_cast<int>(section->pageCount)) {
        if (cancelBuildForBack()) {
          catchUpCancelled = true;
          return;
        }
        idleReaderDisplayDuringBuild();
        if (!section->buildSomeMore(INTERACTIVE_BUILD_PAGES_PER_CHUNK)) {
          LOG_ERR("ERS", "Failed during incremental section build");
          catchUpFailed = true;
          return;
        }
      }
    }

    if (section->isBuilding()) {
      while (!section->isBuildComplete() && section->currentPage >= static_cast<int>(section->pageCount)) {
        if (cancelBuildForBack()) {
          catchUpCancelled = true;
          return;
        }
        idleReaderDisplayDuringBuild();
        if (!section->buildSomeMore(INTERACTIVE_BUILD_PAGES_PER_CHUNK)) {
          LOG_ERR("ERS", "Failed during incremental section build");
          catchUpFailed = true;
          return;
        }
      }
    }
  };

  if (needsBlockingCatchUp) {
    // The panel keeps its current image, and the page below is redrawn from
    // scratch. Let miniz use the framebuffer while this catch-up blocks.
    releaseGrayscaleStripScratch();
    GfxRenderer::FrameBufferLoan loan(renderer);
    runBlockingCatchUp();
  }
  if (catchUpCancelled) {
    return;
  }
  if (catchUpFailed) {
    if (section->lastBuildLayoutAbortedForLowMemory() && section->pageCount > 0) {
      partialRebuildAbortedForLowMemory = true;
      const int partialWatermark = static_cast<int>(section->pageCount);
      if (requestedPageBeforeCatchUp == partialWatermark &&
          restartForLowMemoryLayout(partialWatermark, partialWatermark - 1, section->estimatedTotalPages(),
                                    "partial EPUB catch-up")) {
        return;
      }
      section->currentPage = std::min(section->currentPage, static_cast<int>(section->pageCount) - 1);
      LOG_ERR("ERS", "Blocking build stopped for low heap; retaining %u readable partial pages", section->pageCount);
      queueLowMemoryLayoutAlert(false);
    } else {
      // The next try opens at the page left, not at one from an earlier failure.
      if (!activeFootnotePreview) nextPageNumber = std::max(0, requestedPageBeforeCatchUp - 1);
      section.reset();
      showBuildError();
      return;
    }
  }

  // The requested page is now as built as it will get. Clamp any past-the-end target
  // against the final count, including the UINT16_MAX "last page" sentinel.
  if (!section->isBuilding() && section->pageCount > 0 &&
      section->currentPage >= static_cast<int>(section->pageCount)) {
    section->currentPage = section->pageCount - 1;
  }

  applyDeferredReposition();

  if (!activeFootnotePreview) {
    refreshStableTextProgress();
    refreshBookPageEstimate();
    refreshChapterGroupEstimate(viewportWidth, viewportHeight);
  }

#if CROSSINK_TTS
  if (screenHidden()) {
    settleScreenOffPage(viewportWidth, viewportHeight);
    return;
  }
#endif

  if (onCoverPage && !activeFootnotePreview) {
    // Any navigation other than a page turn (TOC, percent, links, kept position) lands elsewhere: leave the cover.
    if (currentSpineIndex != coverReturnSpine || section->currentPage != coverReturnPage) {
      onCoverPage = false;
    } else if (renderVirtualCoverPage()) {
      return;
    } else {
      LOG_ERR("ERS", "Cover page could not be drawn; showing the first page");
      onCoverPage = false;
      coverPageAvailable = false;
    }
  }

  showOpeningFeedback();
  renderer.clearScreen(ReaderUtils::readerBackgroundColor());

  if (section->pageCount == 0) {
    LOG_DBG("ERS", "No pages to render");
    openingFeedback.finish();
    renderer.drawCenteredText(UI_12_FONT_ID, ReaderUtils::messageCenterY(renderer), tr(STR_EMPTY_CHAPTER),
                              ReaderUtils::readerForegroundBlack(), EpdFontFamily::BOLD);
    renderStatusBar();
    renderer.displayBuffer();
    pageBufferStale.store(false, std::memory_order_relaxed);
    automaticPageTurnActive = false;
    showPendingSyncSaveError();
    return;
  }

  if (section->currentPage < 0 || section->currentPage >= section->pageCount) {
    LOG_DBG("ERS", "Page out of bounds: %d (max %d)", section->currentPage, section->pageCount);
    openingFeedback.finish();
    renderer.drawCenteredText(UI_12_FONT_ID, ReaderUtils::messageCenterY(renderer), tr(STR_OUT_OF_BOUNDS),
                              ReaderUtils::readerForegroundBlack(), EpdFontFamily::BOLD);
    renderStatusBar();
    renderer.displayBuffer();
    pageBufferStale.store(false, std::memory_order_relaxed);
    automaticPageTurnActive = false;
    showPendingSyncSaveError();
    return;
  }

  {
    // Unified page read: the in-progress build's in-RAM table if it has reached the page,
    // otherwise the on-disk file (finalized section, or a partial from a previous session).
    auto p = section->loadPage(section->currentPage);
    if (!p) {
      pageLoadRetryCount++;
      if (pageLoadRetryCount <= MAX_PAGE_LOAD_RETRIES) {
        LOG_ERR("ERS", "Failed to load page from SD (retry %d) - clearing section cache", pageLoadRetryCount);
        section->abandonBuild();
        section->clearCache();
        section.reset();
        requestUpdate();
        automaticPageTurnActive = false;
        showPendingSyncSaveError();
        return;
      }

      LOG_ERR("ERS", "Failed to load page from SD after %d retries", pageLoadRetryCount);
      pageLoadRetryCount = 0;
      renderer.clearScreen(ReaderUtils::readerBackgroundColor());
      openingFeedback.finish();
      renderer.drawCenteredText(UI_12_FONT_ID, ReaderUtils::messageCenterY(renderer), tr(STR_PAGE_LOAD_ERROR),
                                ReaderUtils::readerForegroundBlack(), EpdFontFamily::BOLD);
      renderStatusBar();
      renderer.displayBuffer();
      pageBufferStale.store(false, std::memory_order_relaxed);
      automaticPageTurnActive = false;
      showPendingSyncSaveError();
      return;
    }
    pageLoadRetryCount = 0;
    if (showOpeningFeedback()) renderer.clearScreen(ReaderUtils::readerBackgroundColor());

    // Preview pages are transient note windows, not full chapter pages with reusable footnote metadata.
    if (activeFootnotePreview) {
      currentPageFootnotes.clear();
    } else {
      currentPageFootnotes = std::move(p->footnotes);
    }
    shownPageWords = statsTrackingActive && !activeFootnotePreview ? readingSpeedWords(*p) : 0;

    const int renderFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
    if (!renderContents(std::move(p), renderFontId, layout.marginTop, layout.marginRight, layout.marginBottom,
                        layout.marginLeft, /*updatePanel=*/true)) {
      currentPageFootnotes.clear();
#if CROSSINK_APP_CAP_TOUCH
      currentPageFootnoteTouchTargets.fill({});
#endif
      renderer.clearScreen(ReaderUtils::readerBackgroundColor());
      openingFeedback.finish();
      GUI.drawPopup(renderer, renderer.isSdCardFont(renderFontId) ? tr(STR_MEMORY_ERROR) : tr(STR_PAGE_LOAD_ERROR));
      pageBufferStale.store(false, std::memory_order_relaxed);
      automaticPageTurnActive = false;
      showPendingSyncSaveError();
      return;
    }
    pageBufferStale.store(false, std::memory_order_relaxed);
    lastRenderCompleteMs = millis();
#if CROSSINK_SCALABLE_FONTS
    idleTtfSection = section.get();
    idleTtfSpine = currentSpineIndex;
    idleTtfVisiblePage = section->currentPage;
    idleTtfFont = renderFontId;
    idleTtfOffset = 1;
    idleTtfReady.store(true, std::memory_order_relaxed);
#endif
    const uint8_t heapShapeRedrawStages = pendingHeapShapeReaderRedrawStages.exchange(0, std::memory_order_relaxed);
    if (heapShapeRedrawStages & HEAP_SHAPE_REDRAW_CLIP) {
      MemoryBudget::logHeapShape("clip.reader_redrawn");
    }
    if (heapShapeRedrawStages & HEAP_SHAPE_REDRAW_DICT) {
      MemoryBudget::logHeapShape("dict.reader_redrawn");
    }
    if (!activeFootnotePreview) pluginEvents.rendered(static_cast<int>(getCurrentBookProgressPercent() * 100));
    pageShownAtMs = activeFootnotePreview ? 0UL : millis();
    startDailyReadingInterval();
  }
  savePlaceAndPrepareNext(viewportWidth, viewportHeight);

  showPendingSyncSaveError();
  if (renderQuickActionsPopup()) return;

  if (pendingScreenshot) {
    pendingScreenshot = false;
    ScreenshotUtil::takeScreenshot(renderer);
  }
}

void EpubReaderActivity::silentIndexNextChapterIfNeeded(const uint16_t viewportWidth, const uint16_t viewportHeight) {
  if (SETTINGS.indexingMethod != CrossPointSettings::INDEXING_FULL_SECTION || activeFootnotePreview || !epub ||
      !section || section->isBuilding() || section->isPartial() || section->pageCount == 0) {
    return;
  }

  // Start on the penultimate page, including one-page chapters, and catch up
  // after a direct jump to the last page.
  const int triggerPage = section->pageCount > 1 ? section->pageCount - 2 : 0;
  if (section->currentPage < triggerPage) {
    return;
  }

  const int nextSpineIndex = currentSpineIndex + 1;
  if (nextSpineIndex < 0 || nextSpineIndex >= epub->getSpineItemsCount()) {
    return;
  }
  if (preparedNextSpineIndex == nextSpineIndex && preparedNextViewportWidth == viewportWidth &&
      preparedNextViewportHeight == viewportHeight) {
    return;
  }

  const int readerFontId = SETTINGS.getReaderFontId();
  const EpubRenderMode selectedRenderMode = normalizeRenderMode(SETTINGS.epubRenderMode);
  auto nextSection =
      makeUniqueNoThrow<Section>(epub, nextSpineIndex, renderer, sectionCacheSuffixForRenderMode(selectedRenderMode));
  if (!nextSection) {
    LOG_ERR("ERS", "Failed to allocate next-chapter cache reader for spine %d", nextSpineIndex);
    return;
  }

  if (nextSection->loadSectionFile(readerRenderSpecForProfile(readerFontId, viewportWidth, viewportHeight,
                                                              buildProfileForRenderMode(selectedRenderMode))) &&
      !nextSection->isPartial()) {
    preparedNextSpineIndex = nextSpineIndex;
    preparedNextViewportWidth = viewportWidth;
    preparedNextViewportHeight = viewportHeight;
    return;
  }
  // Close any loaded partial before rebuilding the same cache path. Real SdFat
  // hardware permits only one reader for a file path at a time.
  nextSection.reset();

  // X3/X4: a running Bluetooth radio holds the RAM this optional layout would
  // take, and a layout stops it; leave the next chapter for when it is opened.
  if (bt::holdsReaderHeap()) return;
  releaseGrayscaleStripScratch();
  const bool releasedSdFontCaches =
      releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "preparing silent next-chapter indexing");
  const uint32_t minFreeForPrefetch = releasedSdFontCaches
                                          ? MemoryBudget::OPTIONAL_EPUB_PREFETCH_AFTER_SD_FONT_RELEASE_MIN_FREE
                                          : MemoryBudget::OPTIONAL_EPUB_REBUILD_MIN_FREE;
  if (!MemoryBudget::hasHeapForOptionalEpubRebuild("ERS", "silent next-chapter indexing", nextSpineIndex,
                                                   minFreeForPrefetch,
                                                   MemoryBudget::OPTIONAL_EPUB_REBUILD_MIN_MAX_ALLOC)) {
    return;
  }

  LOG_DBG("ERS", "Silently indexing next chapter: %d (free=%u, maxAlloc=%u)", nextSpineIndex, ESP.getFreeHeap(),
          ESP.getMaxAllocHeap());
  silentPrefetchCancelRequested.store(false, std::memory_order_relaxed);
  silentPrefetchBuildActive.store(true, std::memory_order_release);
  struct ClearSilentPrefetchBuildActive {
    std::atomic<bool>& active;
    ~ClearSilentPrefetchBuildActive() { active.store(false, std::memory_order_release); }
  } clearSilentPrefetchBuildActive{silentPrefetchBuildActive};

  bool layoutAbortedForLowMemory = false;
  bool buildSucceeded = false;
  bool safeModeBuildSucceeded = false;
  bool prefetchCancelled = false;
  EpubRenderMode usedRenderMode = selectedRenderMode;

  const auto buildNextSection = [&](const SectionBuildProfile& profile) {
    auto attemptSection =
        makeUniqueNoThrow<Section>(epub, nextSpineIndex, renderer, sectionCacheSuffixForRenderMode(profile.renderMode));
    if (!attemptSection) {
      LOG_ERR("ERS", "Failed to allocate next-chapter section builder for spine %d", nextSpineIndex);
      layoutAbortedForLowMemory = true;
      return false;
    }

    bool attemptAbortedForLowMemory = false;
    bool attemptCancelled = false;
    SectionBuildOptions buildOptions;
    buildOptions.shouldCancel = [](void* context) {
      return static_cast<EpubReaderActivity*>(context)->silentPrefetchCancelRequested.load(std::memory_order_relaxed);
    };
    buildOptions.cancelContext = this;
    buildOptions.cancellationObserved = &attemptCancelled;
    // The page is already on the panel, so lend its framebuffer to miniz while
    // preparing the next chapter. Without this, a large EPUB entry makes the
    // inflater take its workspace from the same constrained heap as layout.
    GfxRenderer::FrameBufferLoan loan(renderer);
    const bool succeeded = attemptSection->createSectionFile(
        readerRenderSpecForProfile(readerFontId, viewportWidth, viewportHeight, profile), nullptr, nullptr,
        &attemptAbortedForLowMemory, buildOptions);
    if (attemptCancelled) {
      prefetchCancelled = true;
      LOG_DBG("ERS", "Silent next-chapter indexing cancelled: chapter=%d", nextSpineIndex);
      return false;
    }
    layoutAbortedForLowMemory = attemptAbortedForLowMemory;
    if (succeeded) {
      usedRenderMode = profile.renderMode;
      LOG_DBG("ERS", "Silent indexing complete: chapter=%d pages=%u mode=%u free=%u maxAlloc=%u", nextSpineIndex,
              attemptSection->pageCount, static_cast<unsigned>(usedRenderMode), ESP.getFreeHeap(),
              ESP.getMaxAllocHeap());
    }
    return succeeded;
  };

  auto buildWithFallback = [&](const SectionBuildProfile& profile) {
    layoutAbortedForLowMemory = false;
    const bool succeeded = buildNextSection(profile);
    return SectionBuildAttempt{succeeded, layoutAbortedForLowMemory};
  };
  auto beforeFallbackRetry = [&](const SectionBuildProfile& profile) {
    releaseReaderSdFontCachesForLowMemory(
        renderer, "ERS",
        profile.safeMode ? "silent next-chapter safe mode indexing" : "silent next-chapter fallback indexing");
  };
  SectionFallbackResult fallbackResult;
  const SectionBuildAttempt initialAttempt = buildWithFallback(buildProfileForRenderMode(selectedRenderMode));
  if (!prefetchCancelled) {
    fallbackResult = runSectionBuildFallbacks(selectedRenderMode, shouldAttemptSafeModeFallback(), buildWithFallback,
                                              beforeFallbackRetry, &initialAttempt);
    buildSucceeded = fallbackResult.succeeded;
    layoutAbortedForLowMemory = fallbackResult.lastAttemptLowMemory;
    safeModeBuildSucceeded = fallbackResult.usedSafeMode;
  }

  releaseReaderSdFontCachesForLowMemory(renderer, "ERS", "silent next-chapter indexing");
  // FrameBufferLoan restores the storage as a blank frame. Rebuild the visible
  // page in RAM without refreshing the panel; the panel still holds the page.
#if CROSSINK_TTS
  const bool pageOnPanel = !readAloudScreen.off();  // screen off: the lock screen, and nothing uses the buffer
#else
  constexpr bool pageOnPanel = true;
#endif
  if (pageOnPanel && !restoreCurrentPageBufferAfterSilentIndex()) {
    renderer.clearScreen(ReaderUtils::readerBackgroundColor());
    renderer.drawCenteredText(UI_12_FONT_ID, renderer.getScreenHeight() / 2, tr(STR_PAGE_LOAD_ERROR),
                              ReaderUtils::readerForegroundBlack(), EpdFontFamily::BOLD);
    renderer.displayBuffer();
  }

  if (prefetchCancelled) {
    return;
  }

  if (!buildSucceeded) {
    LOG_ERR("ERS", "Failed silent indexing for chapter: %d", nextSpineIndex);
    return;
  }

  // A grouped sibling just changed from missing/partial to exact. Re-scan on the
  // next reader render so the tilde can disappear without doing file I/O in the
  // status-bar drawing function itself.
  chapterGroupEstimate.valid = false;

  if (safeModeBuildSucceeded) {
    applySafeModeReaderSettings();
    initialBookReaderSettings.hasSafeModeOverride = true;
    bookHasRenderModeOverride = true;
    if (!saveSafeModeReaderSettingsForCache(epub->getCachePath())) {
      LOG_ERR("ERS", "Failed to save Safe Mode reader settings after silent indexing");
    }
    captureReaderSettings(initialBookReaderSettings.readerSettings);
  } else if (usedRenderMode != selectedRenderMode) {
    SETTINGS.epubRenderMode = static_cast<uint8_t>(usedRenderMode);
    bookHasRenderModeOverride = true;
    if (!saveBookRenderModeForCache(epub->getCachePath(), SETTINGS.epubRenderMode)) {
      LOG_ERR("ERS", "Failed to save render mode after silent indexing");
    }
  }
  preparedNextSpineIndex = nextSpineIndex;
  preparedNextViewportWidth = viewportWidth;
  preparedNextViewportHeight = viewportHeight;
}

void EpubReaderActivity::cancelSilentPrefetchForInput() {
  if (silentPrefetchBuildActive.load(std::memory_order_relaxed) &&
      !silentPrefetchCancelRequested.exchange(true, std::memory_order_relaxed)) {
    LOG_DBG("ERS", "Reader input requested while silent next-chapter indexing is busy; cancelling prefetch");
  }
}

bool EpubReaderActivity::restoreCurrentPageBufferAfterSilentIndex() {
  if (!section || section->pageCount == 0 || section->currentPage < 0 ||
      section->currentPage >= static_cast<int>(section->pageCount)) {
    LOG_ERR("ERS", "Cannot restore reader frame after silent indexing: invalid current page");
    return false;
  }

  auto page = section->loadPage(section->currentPage);
  if (!page) {
    LOG_ERR("ERS", "Failed to load current page for silent-index framebuffer restore");
    return false;
  }

  const ReaderViewportLayout layout = computeReaderViewportLayout(renderer, automaticPageTurnActive);
  renderer.clearScreen(ReaderUtils::readerBackgroundColor());
  const int renderFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
  return renderContents(std::move(page), renderFontId, layout.marginTop, layout.marginRight, layout.marginBottom,
                        layout.marginLeft, /*updatePanel=*/false);
}

// While the chapter is built, the image descriptions up to the pages laid out are known; one still missing leaves the
// offset too far, so it cannot resolve to a page too early.
uint32_t EpubReaderActivity::cachedOffsetInSection() const {
  return cachedOffsetCountsImageText ? section->visibleOffsetWithoutImageText(*cachedVisibleTextOffset)
                                     : *cachedVisibleTextOffset;
}

bool EpubReaderActivity::isRelayoutCatchUpComplete() const {
  if (!pendingRelayoutReposition || !section) {
    return !pendingRelayoutReposition;
  }

  bool positionResolved = static_cast<int>(section->pageCount) > cachedChapterPageNumber;
  if (cachedVisibleTextOffset) {
    positionResolved = section->getPageForVisibleTextOffset(cachedOffsetInSection()).has_value();
  } else if (cachedPageParagraphIndex != UINT16_MAX) {
    positionResolved = section->isBuilding() ? section->findParagraphDuringBuild(cachedPageParagraphIndex).has_value()
                                             : section->getPageForParagraphIndex(cachedPageParagraphIndex).has_value();
  }
  // A previous finalized cache may cover the entire chapter. Wait only until
  // the current reading position is available; incremental indexing then keeps
  // its usual small look-ahead window instead of rebuilding the old page count.
  return positionResolved;
}

bool EpubReaderActivity::applyDeferredReposition() {
  if ((!cachedVisibleTextOffset && cachedChapterTotalPageCount == 0) || !section) {
    return false;
  }

  if (section->isBuilding() && !isRelayoutCatchUpComplete()) {
    return false;
  }

  const bool completedRelayout = pendingRelayoutReposition;
  bool changed = false;
  if (currentSpineIndex == cachedSpineIndex) {
    bool restoredFromContent = false;
    if (cachedVisibleTextOffset) {
      if (const auto contentPage = section->getPageForVisibleTextOffset(cachedOffsetInSection(), true)) {
        section->currentPage = *contentPage;
        restoredFromContent = true;
        changed = true;
        LOG_DBG("ERS", "Resolved visible text offset %lu to page %d",
                static_cast<unsigned long>(*cachedVisibleTextOffset), section->currentPage);
      }
    }

    bool restoredFromParagraph = false;
    if (!restoredFromContent && cachedPageParagraphIndex != UINT16_MAX) {
      if (const auto paragraphPage = section->getPageForParagraphIndex(cachedPageParagraphIndex)) {
        uint16_t newStartPage = *paragraphPage;
        if (newStartPage >= section->pageCount) {
          newStartPage = section->pageCount > 0 ? section->pageCount - 1 : 0;
        }

        uint16_t newEndPage = newStartPage + 1;
        while (newEndPage < section->pageCount) {
          const auto pIdx = section->getParagraphIndexForPage(newEndPage);
          if (!pIdx || *pIdx != cachedPageParagraphIndex) {
            break;
          }
          newEndPage++;
        }

        const uint16_t newSpan = std::max<uint16_t>(1, newEndPage - newStartPage);
        const uint16_t oldSpan = std::max<uint16_t>(1, cachedPageParagraphSpan);
        const uint16_t oldOffset = std::min<uint16_t>(cachedPageParagraphOffset, oldSpan - 1);
        uint16_t newOffset = 0;
        if (oldSpan > 1 && newSpan > 1) {
          newOffset = static_cast<uint16_t>((static_cast<uint32_t>(oldOffset) * (newSpan - 1) + (oldSpan - 1) / 2) /
                                            (oldSpan - 1));
        }

        section->currentPage = newStartPage + newOffset;
        restoredFromParagraph = true;
        changed = true;
        LOG_DBG("ERS", "Resolved cached paragraph %u offset %u/%u to page %d (span %u)", cachedPageParagraphIndex,
                oldOffset, oldSpan, section->currentPage, newSpan);
      }
    }

    // A zero page count carries no ratio to scale, so proportional repositioning is
    // skipped rather than dividing by it.
    if (!restoredFromContent && !restoredFromParagraph && !section->isBuilding() && cachedChapterTotalPageCount > 0 &&
        section->pageCount != cachedChapterTotalPageCount) {
      const float progress =
          static_cast<float>(cachedChapterPageNumber) / static_cast<float>(cachedChapterTotalPageCount);
      int newPage = static_cast<int>(progress * static_cast<float>(section->pageCount));
      if (newPage < 0) newPage = 0;
      if (section->pageCount > 0 && newPage >= static_cast<int>(section->pageCount)) {
        newPage = section->pageCount - 1;
      }
      if (newPage != section->currentPage) {
        section->currentPage = newPage;
        changed = true;
      }
    }
  }

  if (completedRelayout && statusBarRelayoutOffset && currentSpineIndex == statusBarRelayoutSpine)
    statusBarRelayoutPage = section->currentPage;

  cachedTocIndex = -1;
  cachedChapterPageNumber = 0;
  cachedChapterTotalPageCount = 0;
  cachedVisibleTextOffset.reset();
  cachedOffsetCountsImageText = false;
  pendingRelayoutReposition = false;
  cachedPageParagraphIndex = UINT16_MAX;
  cachedPageParagraphOffset = 0;
  cachedPageParagraphSpan = 0;
  if (completedRelayout) {
    progressSaveRequiredAfterRelayout = true;
  }
  return changed;
}

bool EpubReaderActivity::saveProgress(int spineIndex, int currentPage, int pageCount,
                                      const bool allowDuringFootnotePreview) {
  if (activeFootnotePreview && !allowDuringFootnotePreview) {
    return true;
  }
  if (!epub) {
    return false;
  }
  const uint32_t positionKey = (static_cast<uint32_t>(spineIndex) << 16) | static_cast<uint16_t>(currentPage);
  // Neither the file, Home's percentage nor a sync gets a start page shown for want of the saved position.
  if (progressSaveDebouncer.preservesFallback(positionKey)) return true;
  std::optional<uint32_t> visibleTextOffset;
  // A preview section's page table describes the note, not the chapter being saved, so
  // its offsets must never be attached to the reading-origin save.
  if (!activeFootnotePreview && section && spineIndex == currentSpineIndex && currentPage >= 0 &&
      currentPage < section->pageCount) {
    visibleTextOffset = section->getVisibleTextOffsetForPage(static_cast<uint16_t>(currentPage));
  }
  if (section && section->isBuilding() && spineIndex == currentSpineIndex) {
    // Free lazy-build cache files before opening progress.bin; X4/SdFat can reject
    // another file open while a still-building EPUB section keeps files open.
    section->releaseBuildFile();
  }
  const bool saved = EpubReaderUtils::saveProgress(*epub, spineIndex, currentPage, pageCount, visibleTextOffset);
  if (saved) {
    lastSavedSpineIndex = spineIndex;
    lastSavedPageCount = pageCount;
    // Home reads this lightweight value instead of opening the EPUB, so keep it
    // in sync with the position file written above.
    RecentBookProgress::saveCachedEpubPercent(*epub, spineIndex, currentPage, pageCount);
    progressSaveDebouncer.markPersisted(positionKey, static_cast<uint32_t>(pageCount));
    // Not the page count: it is an estimate while the chapter is being laid out.
    if (spineIndex != openedSpine || currentPage != openedPage) {
      openedSpine = -1;
      positionMoved.store(true, std::memory_order_relaxed);
    }
    pendingSyncDue.store(true, std::memory_order_relaxed);
  }
  return saved;
}

bool EpubReaderActivity::saveReadingProgress() {
  const bool preview = activeFootnotePreview || !pendingFootnotePreviewAnchor.empty();
  const auto progress = EpubLinkReturnState::readingProgress(
      savedPositions, footnoteDepth, preview, progressSaveDebouncer, lastSavedSpineIndex, lastSavedPageCount);
  if (!progress) return true;
  return saveProgress(progress->spineIndex, progress->pageNumber, progress->pageCount,
                      /*allowDuringFootnotePreview=*/preview);
}

bool EpubReaderActivity::saveLinkStack() const {
  return EpubLinkReturnState::save(epub->getCachePath(), savedPositions, footnoteDepth,
                                   activeFootnotePreview || !pendingFootnotePreviewAnchor.empty());
}

void EpubReaderActivity::loadLinkStack() {
  int depth = 0;
  EpubLinkReturnState::load(epub->getCachePath(), savedPositions, depth, epub->getSpineItemsCount());
  footnoteDepth.store(depth, std::memory_order_relaxed);
}

bool EpubReaderActivity::queueProgressSave(const int spineIndex, const int currentPage, const int pageCount,
                                           const bool forceSave) {
  if (activeFootnotePreview) {
    return true;
  }
  const uint32_t positionKey = (static_cast<uint32_t>(spineIndex) << 16) | static_cast<uint16_t>(currentPage);
  if (!progressSaveDebouncer.observe(positionKey, static_cast<uint32_t>(pageCount)) && !forceSave) {
    return true;
  }
  return saveProgress(spineIndex, currentPage, pageCount);
}

bool EpubReaderActivity::ensureGrayscaleStripScratch() {
  if (!renderer.supportsStripGrayscale()) {
    return false;
  }

  const size_t requiredSize = static_cast<size_t>(renderer.getDisplayWidthBytes()) *
                              std::min<int>(renderer.getDisplayHeight(), EpubGrayscale::GRAYSCALE_STRIP_ROWS);
  if (grayscaleStripScratch && grayscaleStripScratchSize >= requiredSize) {
    return true;
  }

  releaseGrayscaleStripScratch(true);
  grayscaleStripScratch = EpubGrayscale::allocateScratch(renderer.getDisplayWidthBytes(), renderer.getDisplayHeight(),
                                                         grayscaleStripScratchSize, grayscaleStripScratchInPsram);
  if (!grayscaleStripScratch) return false;
  LOG_INF("EPS", "Grayscale strip scratch: bytes=%u pool=%s", static_cast<unsigned>(grayscaleStripScratchSize),
          grayscaleStripScratchInPsram ? "psram" : "default");
  return true;
}

void EpubReaderActivity::releaseGrayscaleStripScratch(const bool force) {
  // Indexing needs internal DRAM headroom. A PSRAM-backed strip does not consume
  // that pool, so retain it for the activity lifetime and avoid external churn.
  if (!force && grayscaleStripScratch && grayscaleStripScratchInPsram) return;
  grayscaleStripScratch.reset();
  grayscaleStripScratchSize = 0;
  grayscaleStripScratchInPsram = false;
}

void EpubReaderActivity::cacheCurrentSectionPosition() {
  if (activeFootnotePreview) {
    return;
  }
  cachedSpineIndex = currentSpineIndex;
  cachedChapterPageNumber = section->currentPage;
  cachedTocIndex = section->getTocIndexForPage(section->currentPage);
  cachedChapterTotalPageCount = section->estimatedTotalPages();
  cachedVisibleTextOffset.reset();
  cachedOffsetCountsImageText = false;
  pendingRelayoutReposition = true;
  cachedPageParagraphIndex = UINT16_MAX;
  cachedPageParagraphOffset = 0;
  cachedPageParagraphSpan = 0;
  nextPageNumber = section->currentPage;

  if (section->currentPage >= 0 && section->currentPage < section->pageCount) {
    const uint16_t currentPage = static_cast<uint16_t>(section->currentPage);
    cachedVisibleTextOffset = section->getVisibleTextOffsetForPage(currentPage);
    if (const auto position = section->getParagraphPositionForPage(currentPage)) {
      cachedPageParagraphIndex = position->index;
      cachedPageParagraphOffset = position->offset;
      cachedPageParagraphSpan = position->span;
    }
  }
}

void EpubReaderActivity::prepareCurrentSectionForRelayout(const bool preserveStatusBarAnchor) {
  hasStableTextPosition = false;
  pendingStableReadSeconds = 0;
  bookPageEstimate = {};
  if (!preserveStatusBarAnchor) statusBarRelayoutOffset.reset();
  if (!section) return;
  cacheCurrentSectionPosition();
  if (preserveStatusBarAnchor && statusBarRelayoutOffset) cachedVisibleTextOffset = statusBarRelayoutOffset;
}

bool EpubReaderActivity::renderContents(std::unique_ptr<Page> page, const int fontId, const int orientedMarginTop,
                                        const int orientedMarginRight, const int orientedMarginBottom,
                                        const int orientedMarginLeft, const bool updatePanel) {
  const GfxRenderer::TextDarknessScope darkness(renderer, SETTINGS.textDarkness);
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  // Log after presentation so serial output does not delay the first pixels.
  // The final stage includes AA rendering, upload, panel waits and history.
  struct RenderTiming {
    unsigned long started = millis();
    unsigned long previewDone = started;
    unsigned long fontsDone = started;
    unsigned long bwDone = started;
    bool composed = false;
    ~RenderTiming() {
      if (composed)
        LOG_DBG("ERS", "Page render ms: preview=%lu fonts=%lu draw=%lu display=%lu total=%lu", previewDone - started,
                fontsDone - previewDone, bwDone - fontsDone, millis() - bwDone, millis() - started);
    }
  } timing;
#endif
#if CROSSINK_APP_CAP_TOUCH
  if (mappedInput.hasTouchHardware()) {
    if (!touchReaderPreviewAllocationAttempted) {
      touchReaderPreviewAllocationAttempted = true;
      touchReaderPreviewModel = makeUniqueNoThrow<TouchReaderPreviewModel>();
      if (!touchReaderPreviewModel) {
        LOG_ERR("ERDM", "OOM allocating bounded touch reader preview; keeping the reader background unchanged");
      }
    }
    if (touchReaderPreviewModel &&
        !touchReaderPreviewModel->capture(*page, renderer, fontId, SETTINGS.lineHeightPercent, orientedMarginLeft,
                                          orientedMarginTop)) {
      LOG_DBG("ERDM", "Skipping touch reader preview outside the 8 KiB/256-run snapshot budget");
    }
  }
#endif
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  timing.previewDone = millis();
#endif
  // Font prewarm: scan pass accumulates text, then prewarm, then real render.
  // SD fonts depend on the prepared bitmap cache; drawing after a failed
  // prewarm would turn every unavailable glyph into a replacement symbol.
  std::optional<FontCacheManager::PrewarmScope> pageRenderScope;
  if (auto* fcm = renderer.getFontCacheManager()) {
    const auto prewarmVisibleText = [&]() {
      pageRenderScope.emplace(*fcm, FontCacheManager::PreparationPolicy::Normal);
      page->renderText(renderer, fontId, orientedMarginLeft, orientedMarginTop);  // scan pass
      // The status-bar title can route to the same SD fallback as the page. Scan
      // it into this batch before rendering so it does not evict page glyphs.
      renderStatusBar();
      if (!pageRenderScope->endScanAndPrewarm()) {
        pageRenderScope.reset();
        return false;
      }
      return true;
    };

    bool prewarmSucceeded = prewarmVisibleText();
    if (!prewarmSucceeded && renderer.isSdCardFont(fontId)) {
      LOG_ERR("ERS", "SD-font page prewarm failed (font=%d free=%u maxAlloc=%u); releasing caches and retrying", fontId,
              ESP.getFreeHeap(), ESP.getMaxAllocHeap());
      renderer.releaseSdCardFontForLowMemory(fontId, /*preserveAdvanceTable=*/true);
      prewarmSucceeded = prewarmVisibleText();
    }
    if (!prewarmSucceeded) {
      LOG_ERR("ERS", "Font page prewarm failed after retry (font=%d free=%u maxAlloc=%u)", fontId, ESP.getFreeHeap(),
              ESP.getMaxAllocHeap());
      return false;
    }
  }

#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  timing.fontsDone = millis();
#endif
#if CROSSINK_APP_CAP_TOUCH
  buildFootnoteTouchTargets(*page, fontId, orientedMarginTop, orientedMarginLeft);
#endif

  if (updatePanel) collectZoomTargets(*page, orientedMarginLeft, orientedMarginTop);

  const bool pageHasImages = page->hasImages();
  const auto refreshContent = pageHasImages ? GfxRenderer::RefreshContent::Image
                                            : ReaderUtils::ReaderRefreshScope::text(SETTINGS.twoToneTextAA);
  const ReaderUtils::ReaderRefreshScope readerRefresh(renderer, refreshContent, updatePanel);
  const bool foregroundBlack = ReaderUtils::readerForegroundBlack();
  bool needsImageGrayscale = !renderer.isDisplayInverted() && SETTINGS.imageGrayscale && pageHasImages;
  bool needsTextGrayscale = renderer.supportsTextGrayscale() && SETTINGS.textAntiAliasing && foregroundBlack &&
                            page->hasText() &&
                            !sdFontSystem.fontUsesMonochromeRaster(renderer, fontId, SETTINGS.sdFontFamilyName);
  const int contentBottom = renderer.getScreenHeight() - orientedMarginBottom;
#if CROSSINK_PAGE_AHEAD
  if (updatePanel) {
    shownPageLayout = {fontId, orientedMarginLeft, orientedMarginTop, needsTextGrayscale, currentSpineIndex,
                       section->currentPage};
  }
#endif

  // The pending count excludes the page currently being rendered. Decide
  // before checking image caches or materializing image data, so an
  // intermediate queued page can use placeholders instead of doing I/O that
  // the final page will immediately replace.
  bool deferQueuedTurnRendering = false;
  if (updatePanel) {
    const bool canDeferRendering = needsTextGrayscale || pageHasImages;
    if (canDeferRendering && pendingManualPageTurns.hasPending()) {
      queuedTurnRendering.beginDecision();
      deferQueuedTurnRendering = queuedTurnRendering.finishDecision(pendingManualPageTurns.hasPending());
    } else {
      queuedTurnRendering.clear();
    }
  }
  const bool deferImageLoading = deferQueuedTurnRendering && pageHasImages;
  if (deferQueuedTurnRendering) {
    needsTextGrayscale = false;
  }
  if (deferImageLoading) {
    needsImageGrayscale = false;
  }
  if (updatePanel) {
    // First-page glyph and image checks can be slower than opening the book.
    // Clear a newly drawn popup before composing the page; no second buffer is needed.
    if (showOpeningFeedback()) renderer.clearScreen(ReaderUtils::readerBackgroundColor());
    openingFeedback.finish();
  }

  // Dark Mode images keep their grays: from here to the end of the page the driver is out of Dark Mode and the
  // frame is inverted here. After the popup above, which the driver still inverts.
  GfxRenderer::DarkImageFrameScope darkImageFrame(renderer);
  const bool darkImageGrayscale =
      CROSSINK_DARK_IMAGE_GRAYSCALE && updatePanel && pageHasImages && !deferImageLoading && SETTINGS.imageGrayscale &&
      renderer.isDisplayInverted() && ReaderUtils::allocateDeferredGrayscalePlanes(renderer, deferredGrayscalePlanes) &&
      darkImageFrame.begin();
  if (darkImageGrayscale) {
    // The waveform hints depend on gray modes the driver did not report while inverted.
    renderer.setReaderRefresh(refreshContent);
    needsImageGrayscale = true;
    needsTextGrayscale = false;  // as on every other Dark Mode page of these panels
  }
  const bool pageHasImagesNeedingDecode =
      !deferImageLoading && pageHasImages && page->hasImagesNeedingDecode(needsImageGrayscale);

#if CROSSINK_TTS
  if (updatePanel) readAloudPageHasImages = pageHasImages;
#endif
  const auto finalizeBufferComposition = [&]() {
    drawClippingHighlights(*page, fontId, orientedMarginTop, orientedMarginLeft);
#if CROSSINK_TTS
    drawReadAloudHighlight(*page, fontId, orientedMarginTop, orientedMarginLeft);
#endif
    drawPublisherPageMarkers(renderer, *page, orientedMarginTop, contentBottom, foregroundBlack);
#if CROSSINK_APP_CAP_TOUCH
    if (activeFootnotePreview) {
      TouchHeaderBackButton::draw(renderer, TouchHeaderBackButton::headerRect(renderer, mappedInput), tr(STR_FOOTNOTES),
                                  /*readerContext=*/true);
    }
#else
    if (activeFootnotePreview && renderer.getRenderMode() == GfxRenderer::BW) {
      const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
      // Some themes draw empty button markers for empty strings. This action
      // needs only a single hint by the physical button assigned to Back.
      const auto visible = [](const char* label) { return label && *label ? label : nullptr; };
      GUI.drawButtonHints(renderer, visible(labels.btn1), visible(labels.btn2), visible(labels.btn3),
                          visible(labels.btn4), true);
    }
#endif
  };

  const ReaderRuling ruling{SETTINGS.ruledLines, orientedMarginLeft,
                            renderer.getScreenWidth() - orientedMarginLeft - orientedMarginRight, contentBottom,
                            SETTINGS.lineHeightPercent};
  const auto drawTextAndRules = [&]() {
    page->renderText(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack);
    ruling.drawPage(renderer, *page, fontId, orientedMarginTop);
  };
#if CROSSINK_PAGE_AHEAD
  const auto drawnAhead = [&](const bool gray) {
    return updatePanel && renderFollowsTurn && !pageHasImages && !activeFootnotePreview && !ruling.enabled(renderer) &&
           renderer.getBufferSize() == pageAhead.planeBytes() &&
           pageAhead.holds(pageAheadKey(section->currentPage), gray);
  };
#endif
  const auto drawPageText = [&]() {
#if CROSSINK_PAGE_AHEAD
    if (drawnAhead(false)) {
#if CROSSINK_PAGE_AHEAD_CHECK
      // Draw the page the old way too: every plane must be the same, byte for byte. The one drawn ahead is shown.
      ++PageAhead::turnsServed;
      drawTextAndRules();
      pageAhead.expectSame("bw", renderer.getFrameBuffer(), pageAhead.bw());
      const auto fresh = pageAhead.lsb() ? PageAhead::allocate(pageAhead.planeBytes()) : HeapByteBuffer{};
      if (pageAhead.lsb() && !fresh) LOG_ERR("AHEAD", "No room to check the gray planes");
      if (fresh) {
        for (const auto mode : {GfxRenderer::GRAYSCALE_LSB, GfxRenderer::GRAYSCALE_MSB}) {
          renderer.setRenderMode(mode);
          renderer.beginStripTarget(fresh.get(), 0, renderer.getDisplayHeight());
          renderer.clearScreen(0x00);
          page->renderText(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack);
          renderer.endStripTarget();
          pageAhead.expectSame("gray", fresh.get(),
                               mode == GfxRenderer::GRAYSCALE_LSB ? pageAhead.lsb() : pageAhead.msb());
        }
        renderer.setRenderMode(GfxRenderer::BW);
      }
      LOG_INF("AHEAD", "Turns served %u, planes same %u, different %u", PageAhead::turnsServed, PageAhead::samePlanes,
              PageAhead::differentPlanes);
#endif
      memcpy(renderer.getFrameBuffer(), pageAhead.bw(), pageAhead.planeBytes());
      return;
    }
#endif
    drawTextAndRules();
  };
  const auto composePageBuffer = [&]() {
    drawPageText();
    if (deferImageLoading) {
      page->renderImagesWithPlaceholders(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack,
                                         /*renderCachedImages=*/false, SETTINGS.imageGrayscale);
    } else {
      page->renderImages(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack,
                         SETTINGS.imageGrayscale);
    }
    finalizeBufferComposition();
  };

  bool imageReplayOk = true;
  const auto composeGrayscaleBuffer = [&]() {
    if (needsTextGrayscale) {
      page->renderText(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack);
    }
    if (needsImageGrayscale) {
      imageReplayOk = page->renderImages(renderer, fontId, orientedMarginLeft, orientedMarginTop) && imageReplayOk;
    }
    finalizeBufferComposition();
  };
  if (updatePanel && pageHasImagesNeedingDecode) {
    drawTextAndRules();
    page->renderImagesWithPlaceholders(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack,
                                       /*renderCachedImages=*/true, SETTINGS.imageGrayscale);
    finalizeBufferComposition();
    renderStatusBar();
    darkImageFrame.setPhysical(true);
    renderer.displayBuffer(HalDisplay::FAST_REFRESH);
    darkImageFrame.setPhysical(false);
    renderer.clearScreen(ReaderUtils::readerBackgroundColor());
  }
  if (pageHasImages && !deferImageLoading) {
    // Show the new page's placeholders before ZIP extraction or sidecar
    // materialization. The loan can overwrite the framebuffer, so rebuild
    // the complete page after returning it; the panel keeps the preview.
    GfxRenderer::FrameBufferLoan loan(renderer);
    page->prepareImageCaches(needsImageGrayscale);
    loan.end();
    renderer.clearScreen(ReaderUtils::readerBackgroundColor());
  }
  composePageBuffer();
  renderStatusBar();
#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
  timing.bwDone = millis();
  timing.composed = true;
#endif
  if (updatePanel && SdCardFont::takeCorruptGlyphNotice()) {
    pendingFontDamagedToast = true;
    renderModeToastShowTime = millis();
  }
  // Image blanking may recompose only part of the page. Defer this overlay
  // until that finishes, so its saved region contains only clean page pixels.
  const bool deferFontDamagedToast = updatePanel && pageHasImages && !deferImageLoading;
  const auto drawPageFeedback = [&](bool absolutePlane) {
    const auto drawModeFeedback = [&](const char* message) {
      if (absolutePlane)
        drawToastBuffer(renderer, message);
      else
        drawRenderModeToastBuffer(message);
    };
    if (pendingBookmarkFeedback) {
      const char* msg = tr(STR_BOOKMARK_ADDED);
      switch (bookmarkFeedbackType) {
        case BookmarkFeedbackType::Added:
          msg = tr(STR_BOOKMARK_ADDED);
          break;
        case BookmarkFeedbackType::Removed:
          msg = tr(STR_BOOKMARK_REMOVED);
          break;
        case BookmarkFeedbackType::LimitReached:
          msg = tr(STR_BOOKMARK_LIMIT_REACHED);
          break;
        case BookmarkFeedbackType::Unavailable:
          msg = tr(STR_UNAVAILABLE);
          break;
      }
      drawToastBuffer(renderer, msg);
    }
    if (pendingCompletedFeedback) {
      const char* msg = completedFeedbackIsFinished ? tr(STR_MARKED_FINISHED) : tr(STR_MARKED_UNFINISHED);
      drawToastBuffer(renderer, msg);
    }
    if (pendingTiltPageTurnFeedback) {
      const char* msg = homeButtonInReaderFeedback
                            ? (tiltPageTurnFeedbackEnabled ? tr(STR_HOME_BUTTON_ENABLED) : tr(STR_HOME_BUTTON_DISABLED))
                            : (tiltPageTurnFeedbackEnabled ? tr(STR_TILT_TO_TURN_ON) : tr(STR_TILT_TO_TURN_OFF));
      drawToastBuffer(renderer, msg);
    }
    if (pendingFontDamagedToast) {
      if (absolutePlane || !deferFontDamagedToast) drawModeFeedback(tr(STR_FONT_DAMAGED));
    } else if (pendingSafeModeToast) {
      drawModeFeedback(tr(STR_SAFE_MODE));
    } else if (pendingRenderModeToast) {
      drawModeFeedback(labelForRenderModeToast(normalizeRenderMode(renderModeToastMode)));
    }
  };
  drawPageFeedback(false);
  if (!updatePanel) {
    return true;
  }
  // xteink-pokemon (Metalio Plus): the page's first push comes in as a wipe after a turn (src/platform/PlusPageWipe).
  const plus_page_wipe::Scope pageWipe(renderer, renderPageWipeTurn);
  renderPageWipeTurn = 0;
  darkImagePagePresented = false;
  const auto displayMonochromePage = [&]() {
    darkImageFrame.end();
    renderer.setRenderMode(GfxRenderer::BW);
    // An optimizer Gray hit may never have extracted the original. Let ZIP
    // inflation borrow the framebuffer before drawing the monochrome fallback.
    if (pageHasImages) {
      GfxRenderer::FrameBufferLoan loan(renderer);
      page->prepareImageCaches(/*grayscale=*/false);
    }
    renderer.clearScreen(ReaderUtils::readerBackgroundColor());
    drawTextAndRules();
    page->renderImages(renderer, fontId, orientedMarginLeft, orientedMarginTop, foregroundBlack, false);
    finalizeBufferComposition();
    renderStatusBar();
    drawPageFeedback(false);
    renderer.cleanupGrayscaleWithFrameBuffer();
    renderer.displayBuffer(HalDisplay::HALF_REFRESH);
    pagesUntilFullRefresh = 1;
    return true;
  };
#ifndef SIMULATOR
  const bool absoluteImageGrayscale =
      needsImageGrayscale && !gpio.deviceIsX3() && renderer.supportsAbsoluteGrayscale() &&
      (darkImageGrayscale || BoardConfig::isPicco() ||
       BoardConfig::ACTIVE.displayController == BoardConfig::DisplayController::UC8279);
  // Dark Mode on a UC8179 takes the separate base and gray pass, whose image tones match light mode.
  const bool directImageAllowed =
      !darkImageGrayscale || BoardConfig::ACTIVE.displayController == BoardConfig::DisplayController::UC8279;
#else
  constexpr bool absoluteImageGrayscale = false;
  constexpr bool directImageAllowed = false;
#endif
  if (absoluteImageGrayscale && ReaderUtils::allocateDeferredGrayscalePlanes(renderer, deferredGrayscalePlanes)) {
    const auto baseMode = pagesUntilFullRefresh < 0 ? manualScreenRefreshMode()
                          : cleanImageBasePending   ? HalDisplay::HALF_REFRESH
                                                    : HalDisplay::FAST_REFRESH;
    if (pendingFontDamagedToast) drawRenderModeToastBuffer(tr(STR_FONT_DAMAGED));
    // Preserve manual/strong cleanup turns. On ordinary image turns the
    // controller may fold the base into its complete-plane waveform.
    const bool directImagePass =
        directImageAllowed && baseMode == HalDisplay::FAST_REFRESH && renderer.supportsDirectGrayscale();
    darkImageFrame.setPhysical(true);
    if ((directImagePass && renderer.displayDirectGrayscaleBase(baseMode)) ||
        renderer.displayAbsoluteGrayscaleBase(baseMode)) {
      auto renderImageOverlays = [&]() {
        darkImageFrame.drawOnPlane([&]() {
          finalizeBufferComposition();
          renderStatusBar();
          drawPageFeedback(true);
        });
      };
      if (EpubGrayscale::runAbsoluteImageGrayscalePass(
              renderer, *page, fontId, orientedMarginLeft, orientedMarginTop, deferredGrayscalePlanes.lsb.get(),
              deferredGrayscalePlanes.msb.get(), deferredGrayscalePlanes.bytes,
              [](void* context) { (*static_cast<const decltype(renderImageOverlays)*>(context))(); },
              &renderImageOverlays, needsTextGrayscale, !darkImageGrayscale && foregroundBlack)) {
        cleanImageBasePending = false;
        pagesUntilFullRefresh = 1;
        darkImagePagePresented = darkImageGrayscale;
        darkImageFrame.ditherGrays(deferredGrayscalePlanes.lsb.get(), deferredGrayscalePlanes.msb.get());
        return true;
      }
      return displayMonochromePage();
    }
    LOG_ERR("ERS", "Absolute image grayscale unavailable; using overlay");
  }
  if (darkImageGrayscale) return displayMonochromePage();
  const bool needsAnyGrayscale = needsTextGrayscale || needsImageGrayscale;
  if (needsAnyGrayscale && !pageHasImages &&
      ReaderUtils::displayDeferredGrayscale(renderer, pagesUntilFullRefresh, deferredGrayscalePlanes, [&]() {
#if CROSSINK_PAGE_AHEAD
        if (needsTextGrayscale && drawnAhead(true)) {
          memcpy(deferredGrayscalePlanes.lsb.get(), pageAhead.lsb(), pageAhead.planeBytes());
          memcpy(deferredGrayscalePlanes.msb.get(), pageAhead.msb(), pageAhead.planeBytes());
          finalizeBufferComposition();
          return true;
        }
#endif
        composeGrayscaleBuffer();
        return true;
      }, /*pairTextPlanes=*/!activeFootnotePreview))
    return true;
  const bool tiledGrayscale = needsAnyGrayscale && renderer.supportsStripGrayscale();
  const bool overlapRefresh =
      tiledGrayscale && !pageHasImages && pagesUntilFullRefresh > 1 && renderer.supportsAsyncGrayscaleBase();
  if (pageHasImages && !deferImageLoading) {
    // Keep the legacy blank/base sequence unless the controller can transition
    // directly to the complete image base.
    int16_t imgX, imgY, imgW, imgH;
    if (page->getImageBoundingBox(imgX, imgY, imgW, imgH)) {
      const bool directImageBase = renderer.shouldSkipImageBlanking();
      // UC8179's base waveform transitions directly from the displayed page.
      // Keep blanking for other controllers and for a pending strong cleanup.
      const bool blankImage = !directImageBase || cleanImageBasePending;
      if (blankImage) {
        renderer.fillRect(imgX + orientedMarginLeft, imgY + orientedMarginTop, imgW, imgH, false);
      }
      if (cleanImageBasePending) {
        renderer.displayBuffer(pagesUntilFullRefresh < 0 ? manualScreenRefreshMode() : HalDisplay::HALF_REFRESH);
        cleanImageBasePending = false;
      }
      if (!directImageBase) {
        renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      }
      if (blankImage) {
        // Restore the composed image after legacy blanking or strong cleanup.
        composePageBuffer();
      }
      if (pendingFontDamagedToast) drawRenderModeToastBuffer(tr(STR_FONT_DAMAGED));
      // The restored image frame becomes the base for the grayscale image
      // planes below. On X3, use the same grayscale-aware base waveform as
      // text-only grayscale turns; other panels keep the FAST fallback behavior.
      if (needsAnyGrayscale) {
        renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      } else {
        renderer.displayBuffer(HalDisplay::FAST_REFRESH);
      }
    } else {
      if (pendingFontDamagedToast) drawRenderModeToastBuffer(tr(STR_FONT_DAMAGED));
      renderer.displayBuffer(pagesUntilFullRefresh < 0 ? manualScreenRefreshMode() : HalDisplay::HALF_REFRESH);
    }
    // The image's own page is handled above and doesn't count toward the full
    // refresh cadence. A grayscale pass leaves gray charge that a fast diff on
    // the next page can't clear (#2190), so only grayscale pages force that
    // next ordinary page onto the HALF ghost-cleanup path.
    if (needsAnyGrayscale) {
      pagesUntilFullRefresh = 1;
    }
  } else if (needsAnyGrayscale) {
    if (renderer.combinesGrayscaleBase()) {
      // Begin the combined pass even on cleanup turns: the driver cleans first,
      // then stages the same text waveform as ordinary turns.
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, ReaderUtils::PageRefresh::GrayscaleBase);
    } else if (pagesUntilFullRefresh <= 1) {
      // Cleanup turns still need the stronger HALF pass, but X3 grayscale
      // overlays settle better if the OEM precondition step runs before the
      // gray planes are written.
      renderer.displayBuffer(pagesUntilFullRefresh < 0 ? manualScreenRefreshMode() : HalDisplay::HALF_REFRESH);
      renderer.preconditionGrayscale();
      pagesUntilFullRefresh = SETTINGS.getRefreshFrequency();
    } else if (overlapRefresh) {
      ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh, ReaderUtils::PageRefresh::Async);
    } else {
      // Use the grayscale-aware base waveform so the first visible pass is
      // closer to the final anti-aliased result instead of flashing darker
      // text first and softening after the grayscale overlay.
      renderer.displayGrayscaleBase(HalDisplay::FAST_REFRESH);
      pagesUntilFullRefresh--;
    }
  } else {
    ReaderUtils::displayWithRefreshCycle(renderer, pagesUntilFullRefresh);
  }
  if (needsAnyGrayscale) {
    ensureGrayscaleStripScratch();
  }
  bool imageReplayFailed = false;
  if (EpubGrayscale::runTiledGrayscalePass(renderer, *page, fontId, orientedMarginLeft, orientedMarginTop,
                                           foregroundBlack, needsTextGrayscale, needsImageGrayscale,
                                           grayscaleStripScratch.get(), grayscaleStripScratchSize, overlapRefresh,
                                           &imageReplayFailed)) {
    return true;
  }
  if (imageReplayFailed) return displayMonochromePage();

  // Save bw buffer to reset buffer state after grayscale data sync
  const bool storedBwBuffer = needsAnyGrayscale && renderer.storeBwBuffer();
  const bool canApplyGrayscale = needsAnyGrayscale && storedBwBuffer;
  if (needsAnyGrayscale && !storedBwBuffer) {
    LOG_ERR("ERS", "Skipping grayscale enhancement: failed to store BW backup");
    if (needsImageGrayscale) return displayMonochromePage();
    // A combined driver has not painted this page yet. Complete its B/W fallback
    // while the live framebuffer still contains the intact page.
    renderer.cleanupGrayscaleWithFrameBuffer();
  }

  // grayscale rendering
  if (canApplyGrayscale) {
    renderer.clearScreen(0x00);
    renderer.setRenderMode(GfxRenderer::GRAYSCALE_LSB);
    composeGrayscaleBuffer();
    if (!imageReplayOk) {
      renderer.setRenderMode(GfxRenderer::BW);
      renderer.restoreBwBuffer();
      return displayMonochromePage();
    }
    renderer.copyGrayscaleLsbBuffers();

    // Render and copy to MSB buffer
    renderer.clearScreen(0x00);
    renderer.setRenderMode(GfxRenderer::GRAYSCALE_MSB);
    composeGrayscaleBuffer();
    if (!imageReplayOk) {
      renderer.setRenderMode(GfxRenderer::BW);
      renderer.restoreBwBuffer();
      return displayMonochromePage();
    }
    renderer.copyGrayscaleMsbBuffers();

    // display grayscale part
    renderer.displayGrayBuffer();
    renderer.setRenderMode(GfxRenderer::BW);
    // restore the bw data
    renderer.restoreBwBuffer();
  } else {
    if (storedBwBuffer) {
      // Restore the BW data when we skipped grayscale entirely.
      renderer.restoreBwBuffer();
    }
  }
  return true;
}

#if CROSSINK_APP_CAP_TOUCH
void EpubReaderActivity::buildFootnoteTouchTargets(const Page& page, const int fontId, const int orientedMarginTop,
                                                   const int orientedMarginLeft) {
  currentPageFootnoteTouchTargets.fill({});
  if (activeFootnotePreview || currentPageFootnotes.empty()) return;
  currentPageFootnoteTouchTargets =
      buildFootnoteLinkTargets(page, currentPageFootnotes, renderer, fontId, orientedMarginTop, orientedMarginLeft);
}

bool EpubReaderActivity::handleTouchFootnoteLink(const int touchX, const int touchY) {
  if (!mappedInput.hasTouch() || RenderLock::peek() || activeFootnotePreview || currentPageFootnotes.empty()) {
    return false;
  }

  int bestIndex = -1;
  int64_t bestDistance = std::numeric_limits<int64_t>::max();
  const int screenWidth = renderer.getScreenWidth();
  const int screenHeight = renderer.getScreenHeight();
  for (size_t i = 0; i < currentPageFootnotes.size() && i < currentPageFootnoteTouchTargets.size(); ++i) {
    const auto& target = currentPageFootnoteTouchTargets[i];
    if (target.width <= 0 || target.height <= 0) continue;

    const int expandedWidth = std::max<int>(target.width, TOUCH_FOOTNOTE_TARGET_SIZE);
    const int expandedHeight = std::max<int>(target.height, TOUCH_FOOTNOTE_TARGET_SIZE);
    const int left = std::max(
        0, std::min(target.x - (expandedWidth - target.width) / 2, screenWidth - std::min(screenWidth, expandedWidth)));
    const int top = std::max(0, std::min(target.y - (expandedHeight - target.height) / 2,
                                         screenHeight - std::min(screenHeight, expandedHeight)));
    const int right = std::min(screenWidth, left + expandedWidth);
    const int bottom = std::min(screenHeight, top + expandedHeight);
    if (touchX < left || touchX >= right || touchY < top || touchY >= bottom) continue;

    const int centerX = target.x + target.width / 2;
    const int centerY = target.y + target.height / 2;
    const int64_t deltaX = static_cast<int64_t>(touchX) - centerX;
    const int64_t deltaY = static_cast<int64_t>(touchY) - centerY;
    const int64_t distance = deltaX * deltaX + deltaY * deltaY;
    if (distance < bestDistance) {
      bestDistance = distance;
      bestIndex = static_cast<int>(i);
    }
  }

  if (bestIndex < 0) return false;
  navigateToHref(currentPageFootnotes[bestIndex].href, true, /*preferFootnotePreview=*/true);
  return true;
}
#endif

void EpubReaderActivity::drawClippingHighlights(const Page& page, const int fontId, const int orientedMarginTop,
                                                const int orientedMarginLeft) const {
  if (!section || !CLIPPINGS.hasClippings() || renderer.getRenderMode() != GfxRenderer::BW) {
    return;
  }

  // Bounded to 256 bytes; keep rendering allocation-free.
  std::array<ClippingPageMatch, CLIPPING_MAX_PAGE_MATCHES> matches;
  uint16_t matchCount = 0;
  if (section->pageCount == 0 || section->currentPage < 0 || section->currentPage >= section->pageCount) {
    return;
  }
  const auto currentPage = static_cast<uint16_t>(section->currentPage);
  const uint16_t currentPageCount = section->pageCount;
  const uint32_t currentClippingLayoutSignature = clippingWordLayoutSignature(section->layoutSignature());
  settleClippingOffsets(*section, static_cast<uint16_t>(currentSpineIndex));
  const auto& clippings = CLIPPINGS.getClippings();
  for (size_t index = 0; index < clippings.size(); ++index) {
    const Clipping& clipping = clippings[index];
    if (clipping.spineIndex != static_cast<uint16_t>(currentSpineIndex)) continue;
    ClippingPageMatch match;
    bool found = false;
    if (ClippingOffsetUpgrade::hasPlaceIn(*section, clipping)) {
      found = findClippingSourceRangeOnPage(*section, page, clipping, match);
    } else if (clippingStoredRangeMatchesLayout(clipping, currentPageCount, currentClippingLayoutSignature)) {
      found = findClippingStoredRangeOnPage(page, clipping, currentPage, currentPageCount, match);
      if (found) {
        cacheClippingSourceRangeOnPage(page, index, clipping, currentPage, match);
        found = clippingHasSourceRange(clipping) ||
                clippingStoredRangeMatchesLayout(clipping, currentPageCount, currentClippingLayoutSignature);
      }
    }
    if (found) {
      matches[matchCount++] = match;
      if (matchCount >= matches.size()) break;
    }
  }
  if (matchCount == 0) {
    return;
  }

  // Add only the ink dots of the light-gray marker. Painting the spaces
  // between dots white would erase ruled lines and neighboring descenders.
  const auto drawMarker = [&](int x, int y, int width, int height) {
    const int right = std::min(x + width, renderer.getScreenWidth());
    const int bottom = std::min(y + height, renderer.getScreenHeight());
    const int left = (std::max(0, x) + 1) & ~1;
    const int top = (std::max(0, y) + 1) & ~1;
    for (int py = top; py < bottom; py += 2) {
      for (int px = left; px < right; px += 2) renderer.drawPixel(px, py);
    }
  };

  const auto isHighlightedWord = [&matches, matchCount](const uint16_t pageWordIndex, const PageTextLine& line,
                                                        const uint16_t blockWordIndex) {
    for (uint16_t matchIndex = 0; matchIndex < matchCount; ++matchIndex) {
      if (matches[matchIndex].sourceEnd != UINT32_MAX) {
        const auto source = line.block->wordSourceRange(blockWordIndex);
        if (source.valid() && source.start < matches[matchIndex].sourceEnd &&
            source.end > matches[matchIndex].sourceStart)
          return true;
        continue;
      }
      if (pageWordIndex >= matches[matchIndex].startWord && pageWordIndex <= matches[matchIndex].endWord &&
          ClippingHighlightGeometry::matchesTableSelection(matches[matchIndex].tableSelection, line.tableSelection)) {
        return true;
      }
    }
    return false;
  };

  ClippingHighlightGeometry::WordRect previousHighlight;
  const TextBlock* previousHighlightBlock = nullptr;
  bool hasPreviousHighlight = false;
  forEachVisiblePageWord(page, [&](const uint16_t pageWordIndex, const PageTextLine& line, const TextBlock& block,
                                   const size_t i) {
    if (!isHighlightedWord(pageWordIndex, line, i)) {
      hasPreviousHighlight = false;
      return true;
    }

    if (i >= block.wordCount()) {
      return true;
    }

    const auto wordIndex = static_cast<uint16_t>(i);
    const char* wordText = block.visibleWordText(wordIndex);
    const bool hasEmSpace = hasEmSpacePrefix(wordText);
    const int lineFontId = block.wordFontId(renderer, fontId, wordIndex);
    const auto textStyle = static_cast<EpdFontFamily::Style>(block.wordStyle(wordIndex) & ~EpdFontFamily::UNDERLINE);
    const int skipX = hasEmSpace ? renderer.getTextAdvanceX(lineFontId, "\xe2\x80\x83", textStyle) : 0;
    const PageWordGeometry geometry = pageWordGeometry(renderer, fontId, line, block, wordIndex);
    const int wordX = orientedMarginLeft + line.xPos + geometry.xOffset + skipX;
    const auto band = ClippingHighlightGeometry::lineBand(
        orientedMarginTop + line.yPos - block.getBlockStyle().ruledTextOffset,
        SETTINGS.ruledLines && line.lineHeight ? line.lineHeight : block.maxLineHeight(renderer, fontId),
        line.lineHeight, SETTINGS.lineHeightPercent);
    const int wordY = band.y;
    int wordW = geometry.width - skipX;
    const int wordH = band.height;
    if (wordIndex + 1 < block.wordCount()) {
      const uint16_t nextIndex = static_cast<uint16_t>(wordIndex + 1);
      const char* nextWordText = block.wordText(nextIndex);
      const bool nextHasEmSpace = hasEmSpacePrefix(nextWordText);
      const auto nextTextStyle =
          static_cast<EpdFontFamily::Style>(block.wordStyle(nextIndex) & ~EpdFontFamily::UNDERLINE);
      const int nextSkipX = nextHasEmSpace ? renderer.getTextAdvanceX(lineFontId, "\xe2\x80\x83", nextTextStyle) : 0;
      const PageWordGeometry nextGeometry = pageWordGeometry(renderer, fontId, line, block, nextIndex);
      const int nextWordX = orientedMarginLeft + line.xPos + nextGeometry.xOffset + nextSkipX;
      if (isHighlightedWord(pageWordIndex + 1, line, nextIndex) && nextWordX > wordX + wordW) {
        wordW = nextWordX - wordX;
      } else if (nextWordX > wordX && wordW > nextWordX - wordX) {
        wordW = nextWordX - wordX;
      }
    }
    if (wordW > 0) {
      const bool clipped = line.clipWidth > 0 && line.clipHeight > 0;
      if (clipped) {
        renderer.beginTextClip(orientedMarginLeft + line.clipX, orientedMarginTop + line.clipY, line.clipWidth,
                               line.clipHeight);
      }
      const ClippingHighlightGeometry::WordRect currentHighlight{pageWordIndex, wordX, wordY, wordW, wordH};
      ClippingHighlightGeometry::GapRect gap;
      // No-break spaces are stored as hidden layout words. Bridge to the next
      // visible word in the same line even when that hidden token interrupted
      // the immediate-word lookahead above.
      if (hasPreviousHighlight && previousHighlightBlock == &block &&
          ClippingHighlightGeometry::gapBetweenAdjacentWords(previousHighlight, currentHighlight, gap)) {
        drawMarker(gap.x, gap.y, gap.width, gap.height);
      }
      drawMarker(wordX, wordY, wordW, wordH);
      if (clipped) renderer.endTextClip();
      previousHighlight = currentHighlight;
      previousHighlightBlock = &block;
      hasPreviousHighlight = true;
    } else {
      hasPreviousHighlight = false;
    }
    return true;
  });
}

const ChapterMarks* EpubReaderActivity::bookChapterMarks() const {
  if (chapterMarks) return chapterMarks.get();
  chapterMarks = makeUniqueNoThrow<ChapterMarks>();
  if (!chapterMarks) return nullptr;
  const unsigned long started = millis();
  const bool complete = epub->visitChapterStarts(
      [](void* marks, const float start) { static_cast<ChapterMarks*>(marks)->add(start); }, chapterMarks.get());
  if (!complete) chapterMarks->count = 0;
  LOG_DBG("ERS", "Chapter marks: %u in %lu ms%s", static_cast<unsigned>(chapterMarks->count), millis() - started,
          complete ? "" : " (read failed)");
  return chapterMarks.get();
}

void EpubReaderActivity::renderStatusBar() const {
  if (!statusBarVisible) {
    return;
  }
  // Bold/Bolder widen the book's strokes only; the status bar keeps the plain shading.
  const GfxRenderer::TextDarknessScope statusDarkness(renderer, textDarkness::grayLevel(renderer.getTextDarkness()));

  const int estimatedPageCount = section->estimatedTotalPages();
  int currentPage = section->currentPage + 1;
  int pageCount = estimatedPageCount;
  const float bookProgress = activeFootnotePreview ? 0.0f : getCurrentBookProgressPercent();
  const float sectionProgress = (estimatedPageCount > 0)
                                    ? static_cast<float>(section->currentPage) / static_cast<float>(estimatedPageCount)
                                    : 0.0f;
  float chapterProgress = sectionProgress;
  bool pageCountEstimated = section->isBuilding() || section->isPartial();
  if (!activeFootnotePreview) {
    resolveChapterGroupPageProgress(currentPage, pageCount, chapterProgress, pageCountEstimated);
  }

  const auto topBar = SETTINGS.readerStatusBar(ReaderStatusBarPosition::Top);
  const auto bottomBar = SETTINGS.readerStatusBar(ReaderStatusBarPosition::Bottom);
  const auto uses = [&](const ReaderStatusBarItem item) { return topBar.contains(item) || bottomBar.contains(item); };

  uint32_t referencePage = 0;
  uint32_t referencePageCount = 0;
  if (activeFootnotePreview || !uses(ReaderStatusBarItem::StablePageNumber) ||
      !epub->resolveReferencePage(currentSpineIndex, sectionProgress, referencePage, referencePageCount)) {
    referencePage = 0;
    referencePageCount = 0;
  }

  std::string chapterTitle;
  char autoTurnLabel[96] = {};

  if (automaticPageTurnActive) {
    // Fixed-shape label on a per-page-render path: format on the stack instead of
    // allocating a std::to_string temporary and a concatenation result each time.
    // Sized for the translated label, separator, and interval digits so no locale
    // is cut short or sliced mid-codepoint.
    snprintf(autoTurnLabel, sizeof(autoTurnLabel), "%s: %lu", tr(STR_AUTO_TURN_INTERVAL_SECONDS),
             pageTurnDuration / 1000);
  }

#if CROSSINK_APP_CAP_TOUCH
  if (activeFootnotePreview) {
    // The touch header owns the preview title; keep the footer from repeating it.
  }
#else
  if (activeFootnotePreview && uses(ReaderStatusBarItem::TitleChapter)) {
    chapterTitle = tr(STR_FOOTNOTES);
  }
#endif
  else if (uses(ReaderStatusBarItem::TitleChapter)) {
    chapterTitle = tr(STR_UNNAMED);
    int titleSpineIndex = currentSpineIndex;
    int groupLastSpineIndex = currentSpineIndex;
    epub->resolveChapterGroupRange(currentSpineIndex, titleSpineIndex, groupLastSpineIndex);
    const int tocIndex = epub->getTocIndexForSpineIndex(titleSpineIndex);
    if (tocIndex != -1) {
      const auto tocItem = epub->getTocItem(tocIndex);
      chapterTitle = tocItem.title;
    }
  }

  const int bookmarkPageCount = estimatedPageCount > 0 ? estimatedPageCount : 1;
  const float rawProgress = (estimatedPageCount > 0)
                                ? (static_cast<float>(section->currentPage) / static_cast<float>(estimatedPageCount))
                                : 0.0f;
  const bool bookmarked =
      !activeFootnotePreview &&
      BOOKMARKS.hasBookmarkForPage(static_cast<uint16_t>(currentSpineIndex), rawProgress, bookmarkPageCount);
  char bookTime[24] = {};
  char chapterTime[24] = {};
  ReaderStatusBarContent content;
  if (uses(ReaderStatusBarItem::Battery)) content.batteryPercentage = powerManager.getBatteryPercentage();
  content.bookProgress = bookProgress;
  content.chapterProgress = chapterProgress * 100.0f;
  content.chapterPage = currentPage;
  content.chapterPageCount = pageCount;
  content.stablePage = static_cast<int>(referencePage);
  content.stablePageCount = static_cast<int>(referencePageCount);
  const char* bookTitle = uses(ReaderStatusBarItem::TitleBook) ? epub->getTitle().c_str() : nullptr;
  if (activeFootnotePreview) {
#if CROSSINK_APP_CAP_TOUCH
    bookTitle = nullptr;
#else
    bookTitle = tr(STR_FOOTNOTES);
#endif
  }
  content.bookTitle = bookTitle;
  content.chapterTitle = chapterTitle.c_str();
  content.timeLeftBook = !activeFootnotePreview && uses(ReaderStatusBarItem::TimeLeftBook) &&
                                 formatTimeLeftLabel(bookTime, sizeof(bookTime), true)
                             ? bookTime
                             : nullptr;
  content.timeLeftChapter = !activeFootnotePreview && uses(ReaderStatusBarItem::TimeLeftChapter) &&
                                    formatTimeLeftLabel(chapterTime, sizeof(chapterTime), false)
                                ? chapterTime
                                : nullptr;
  if (!activeFootnotePreview && statsTrackingActive) content.wordsPerMinute = sessionReadingSpeed.wordsPerMinute();
  content.bookmarked = bookmarked;
  content.showProgress = !activeFootnotePreview;
  const auto showsMarks = [](const ReaderStatusBarConfig& bar) {
    return bar.chapterMarks && !bar.hidden && bar.progressBar == CrossPointSettings::BOOK_PROGRESS;
  };
  if (content.showProgress && (showsMarks(topBar) || showsMarks(bottomBar))) content.chapterMarks = bookChapterMarks();
  content.pageCountEstimated = pageCountEstimated;
  content.darkMode = ReaderUtils::readerDarkModeEnabled();
#if !CROSSINK_APP_CAP_TOUCH
  Rect safe{};
  std::array<int, 4> buttonInsets{};
  if (activeFootnotePreview) {
    safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
    buttonInsets = footnoteButtonHintInsets(renderer, safe);
    if (buttonInsets[1] || buttonInsets[3]) content.horizontalBounds = &safe;
    content.edgePadding = buttonInsets[0];
  }
#endif
  GUI.drawReaderStatusBar(renderer, ReaderStatusBarPosition::Top, content);
  if (automaticPageTurnActive) {
    // Replace titles only after the configured top bar has been drawn.
    content.bookTitle = autoTurnLabel;
    content.chapterTitle = autoTurnLabel;
    content.autoTurnLabel = autoTurnLabel;
  }
#if !CROSSINK_APP_CAP_TOUCH
  content.edgePadding = buttonInsets[2];
#endif
  GUI.drawReaderStatusBar(renderer, ReaderStatusBarPosition::Bottom, content);
}

void EpubReaderActivity::refreshChapterGroupEstimate(const uint16_t viewportWidth, const uint16_t viewportHeight) {
  if (!epub || !section) {
    chapterGroupEstimate = {};
    return;
  }

  int firstSpineIndex = currentSpineIndex;
  int lastSpineIndex = currentSpineIndex;
  if (!epub->resolveChapterGroupRange(currentSpineIndex, firstSpineIndex, lastSpineIndex) ||
      firstSpineIndex == lastSpineIndex) {
    chapterGroupEstimate = {};
    return;
  }

  uint32_t signature = 2166136261U;
  const auto mix = [&signature](const uint32_t value) {
    signature ^= value;
    signature *= 16777619U;
  };
  mix(static_cast<uint32_t>(activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId()));
  mix(viewportWidth);
  mix(viewportHeight);
  mix(static_cast<uint32_t>(SETTINGS.getReaderLineCompression() * 1000.0f));
  mix(SETTINGS.extraParagraphSpacing);
  mix(SETTINGS.paragraphIndentation);
  mix(SETTINGS.paragraphAlignment);
  mix(SETTINGS.hyphenationEnabled);
  if (SETTINGS.hyphenationEnabled && SETTINGS.wholeHeadings) mix(5);
  mix(SETTINGS.hyphenationEnabled ? Hyphenator::patternIdentity(epub->getLanguage()) : 0u);
  mix(SETTINGS.embeddedStyle);
  mix(SETTINGS.publisherFonts);
  mix(SETTINGS.imageRendering);
  mix(SETTINGS.focusReadingEnabled);
  if (SETTINGS.ruledLines) mix(4);
  mix(SETTINGS.guideReadingEnabled);
  mix(SETTINGS.wordSpacing);
  mix(SETTINGS.characterSpacing);
  mix(SETTINGS.epubRenderMode);
  if (chapterGroupEstimate.valid && chapterGroupEstimate.currentSpineIndex == currentSpineIndex &&
      chapterGroupEstimate.settingsSignature == signature) {
    return;
  }

  ChapterGroupEstimateCache refreshed;
  refreshed.currentSpineIndex = currentSpineIndex;
  refreshed.firstSpineIndex = firstSpineIndex;
  refreshed.lastSpineIndex = lastSpineIndex;
  refreshed.settingsSignature = signature;
  const int readerFontId = activeSectionFontId != 0 ? activeSectionFontId : SETTINGS.getReaderFontId();
  const EpubRenderMode renderMode = normalizeRenderMode(SETTINGS.epubRenderMode);

  for (int spineIndex = firstSpineIndex; spineIndex <= lastSpineIndex; ++spineIndex) {
    if (spineIndex == currentSpineIndex) continue;
    const size_t previousCumulative = spineIndex > 0 ? epub->getCumulativeSpineItemSize(spineIndex - 1) : 0;
    const size_t cumulative = epub->getCumulativeSpineItemSize(spineIndex);
    const uint32_t spineBytes =
        cumulative > previousCumulative
            ? static_cast<uint32_t>(std::min<size_t>(cumulative - previousCumulative, UINT32_MAX))
            : 0;

    Section sibling(epub, spineIndex, renderer, sectionCacheSuffixForRenderMode(renderMode));
    const bool loaded = sibling.loadSectionFile(
        readerRenderSpecForProfile(readerFontId, viewportWidth, viewportHeight, buildProfileForRenderMode(renderMode)));
    const uint64_t siblingImageUnits = loaded ? sibling.estimatedProtectedImageUnits() : 0;
    const uint64_t siblingNonImageUnits = loaded ? sibling.estimatedNonImageProjectionUnits() : 0;
    if ((siblingImageUnits > 0 || siblingNonImageUnits > 0) && spineBytes > 0) {
      refreshed.knownSiblingImageUnits += siblingImageUnits;
      refreshed.knownSiblingNonImageUnits += siblingNonImageUnits;
      refreshed.knownSiblingBytes += spineBytes;
      refreshed.siblingEstimateUsed = refreshed.siblingEstimateUsed || sibling.isPartial() || sibling.isBuilding();
      if (spineIndex < currentSpineIndex) {
        refreshed.precedingKnownImageUnits += siblingImageUnits;
        refreshed.precedingKnownNonImageUnits += siblingNonImageUnits;
      }
    } else {
      refreshed.unknownSiblingBytes += spineBytes;
      refreshed.unknownSiblingCount++;
      if (spineIndex < currentSpineIndex) {
        refreshed.precedingUnknownBytes += spineBytes;
        refreshed.precedingUnknownCount++;
      }
    }
  }
  refreshed.valid = true;
  chapterGroupEstimate = refreshed;
  LOG_DBG(
      "ERS",
      "Chapter group estimate: spine=%d range=%d-%d known=%llu image/%llu text units/%lu bytes unknown=%u/%lu bytes",
      currentSpineIndex, firstSpineIndex, lastSpineIndex,
      static_cast<unsigned long long>(refreshed.knownSiblingImageUnits),
      static_cast<unsigned long long>(refreshed.knownSiblingNonImageUnits),
      static_cast<unsigned long>(refreshed.knownSiblingBytes), refreshed.unknownSiblingCount,
      static_cast<unsigned long>(refreshed.unknownSiblingBytes));
}

bool EpubReaderActivity::resolveChapterGroupPageProgress(int& currentPage, int& pageCount, float& chapterProgress,
                                                         bool& pageCountEstimated) const {
  if (!chapterGroupEstimate.valid || !section || chapterGroupEstimate.currentSpineIndex != currentSpineIndex) {
    return false;
  }
  const size_t previousCumulative = currentSpineIndex > 0 ? epub->getCumulativeSpineItemSize(currentSpineIndex - 1) : 0;
  const size_t cumulative = epub->getCumulativeSpineItemSize(currentSpineIndex);
  const uint32_t currentBytes =
      cumulative > previousCumulative
          ? static_cast<uint32_t>(std::min<size_t>(cumulative - previousCumulative, UINT32_MAX))
          : 0;
  const uint64_t currentImageUnits = section->estimatedProtectedImageUnits();
  const uint64_t currentNonImageUnits = section->estimatedNonImageProjectionUnits();
  const uint64_t knownImageUnits = chapterGroupEstimate.knownSiblingImageUnits + currentImageUnits;
  const uint64_t knownNonImageUnits = chapterGroupEstimate.knownSiblingNonImageUnits + currentNonImageUnits;
  const uint64_t knownBytes = static_cast<uint64_t>(chapterGroupEstimate.knownSiblingBytes) + currentBytes;
  if (knownImageUnits + knownNonImageUnits == 0 || knownBytes == 0) return false;

  const auto estimateUnknownUnits = [knownNonImageUnits, knownBytes](const uint32_t bytes, const uint16_t itemCount) {
    if (bytes == 0 || itemCount == 0) return uint64_t{0};
    const uint64_t projected = PageCountEstimator::projectNonImageUnits(knownNonImageUnits, bytes, knownBytes);
    const uint64_t minimum = static_cast<uint64_t>(itemCount) * PageCountEstimator::kUnitsPerPage;
    return std::max(minimum, projected);
  };
  const uint64_t unknownUnits =
      estimateUnknownUnits(chapterGroupEstimate.unknownSiblingBytes, chapterGroupEstimate.unknownSiblingCount);
  const uint64_t precedingUnknownUnits =
      estimateUnknownUnits(chapterGroupEstimate.precedingUnknownBytes, chapterGroupEstimate.precedingUnknownCount);
  const uint64_t groupedTotalUnits = knownImageUnits + knownNonImageUnits + unknownUnits;
  const uint64_t groupedCurrentUnits =
      chapterGroupEstimate.precedingKnownImageUnits + chapterGroupEstimate.precedingKnownNonImageUnits +
      precedingUnknownUnits + (static_cast<uint64_t>(section->currentPage) + 1U) * PageCountEstimator::kUnitsPerPage;
  const uint64_t groupedTotal = groupedTotalUnits / PageCountEstimator::kUnitsPerPage;
  const uint64_t groupedCurrent = groupedCurrentUnits / PageCountEstimator::kUnitsPerPage;
  pageCount = static_cast<int>(std::min<uint64_t>(PageCountEstimator::kMaxPages, std::max<uint64_t>(1, groupedTotal)));
  currentPage =
      static_cast<int>(std::min<uint64_t>(std::max<uint64_t>(1, groupedCurrent), static_cast<uint64_t>(pageCount)));
  chapterProgress = pageCount > 0 ? static_cast<float>(currentPage - 1) / static_cast<float>(pageCount) : 0.0f;
  pageCountEstimated = section->isBuilding() || section->isPartial() || chapterGroupEstimate.siblingEstimateUsed ||
                       chapterGroupEstimate.unknownSiblingCount > 0;
  return true;
}

bool EpubReaderActivity::isTocChapterDestination(const int targetSpineIndex, const std::string& anchor) const {
  if (!epub || targetSpineIndex < 0 || targetSpineIndex >= epub->getSpineItemsCount()) {
    return false;
  }

  const int firstTocIndex = epub->getTocIndexForSpineIndex(targetSpineIndex);
  if (firstTocIndex < 0) {
    return false;
  }

  // A file-level TOC target has no fragment. Otherwise require the matching
  // TOC anchor: a footnote may share a spine item with a chapter entry.
  if (anchor.empty()) {
    return true;
  }
  return LinkAnchor::find(anchor, [&](const std::string& id) {
    for (int tocIndex = firstTocIndex; tocIndex < epub->getTocItemsCount(); ++tocIndex) {
      const auto tocItem = epub->getTocItem(tocIndex);
      if (tocItem.spineIndex != targetSpineIndex) {
        break;
      }
      if (tocItem.anchor == id) {
        return true;
      }
    }
    return false;
  });
}

bool EpubReaderActivity::shouldUseFootnotePreview(const int targetSpineIndex, const std::string& anchor) const {
  if (!epub || anchor.empty() || targetSpineIndex < 0 || targetSpineIndex >= epub->getSpineItemsCount()) {
    return false;
  }
  return targetSpineIndex != currentSpineIndex && !isTocChapterDestination(targetSpineIndex, anchor);
}

std::string EpubReaderActivity::footnotePreviewCacheSuffix(const EpubRenderMode renderMode,
                                                           const std::string& anchor) const {
  const uint64_t anchorHash = hashFootnotePreviewAnchor(anchor);
  char previewSuffix[32];
  snprintf(previewSuffix, sizeof(previewSuffix), "_fn_%08lx%08lx", static_cast<unsigned long>(anchorHash >> 32),
           static_cast<unsigned long>(anchorHash & 0xffffffffULL));
  return std::string(sectionCacheSuffixForRenderMode(renderMode)) + previewSuffix;
}

void EpubReaderActivity::clearFootnotePreviewState() {
  pendingFootnotePreviewAnchor.clear();
  activeFootnotePreview = false;
}

void EpubReaderActivity::navigateToHref(const std::string& hrefStr, const bool savePosition,
                                        const bool preferFootnotePreview) {
  pageLoadRetryCount = 0;
  if (!epub) return;

  // Extract fragment anchor (e.g. "#note1" or "chapter2.xhtml#note1")
  std::string anchor;
  const auto hashPos = hrefStr.find('#');
  if (hashPos != std::string::npos && hashPos + 1 < hrefStr.size()) {
    anchor = hrefStr.substr(hashPos + 1);
  }

  // Check for same-file anchor reference (#anchor only)
  bool sameFile = !hrefStr.empty() && hrefStr[0] == '#';

  int targetSpineIndex;
  if (sameFile) {
    targetSpineIndex = currentSpineIndex;
  } else {
    targetSpineIndex = epub->resolveHrefToSpineIndex(hrefStr);
  }

  if (targetSpineIndex < 0) {
    LOG_DBG("ERS", "Could not resolve href: %s", hrefStr.c_str());
    return;
  }

  clearPendingManualPageTurns();

  // Internal links are collected with footnotes so their rendered words can
  // be tapped. A destination declared in the book TOC is a chapter jump,
  // though: it must replace the current chapter instead of opening a preview.
  const bool chapterDestination = isTocChapterDestination(targetSpineIndex, anchor);
  // A link clicked in a contents document is a chapter jump, not a footnote.
  // Serialize its source scan with rendering: real SD cards allow only one
  // reader, and ZIP inflation borrows the framebuffer's storage.
  bool sourceScanSucceeded = true;
  bool contentsNavigation = false;
  if (chapterDestination) {
    RenderLock lock(*this);
    GfxRenderer::FrameBufferLoan loan(renderer);
    contentsNavigation = epub->isNavigationDocumentSpine(currentSpineIndex, &sourceScanSucceeded);
  }
  if (!sourceScanSucceeded) {
    LOG_ERR("ERS", "Could not inspect contents source for link: %s", hrefStr.c_str());
  }
  // Keep the return stack for an endnote that happens to point at a TOC
  // chapter.
  const bool saveReturnPosition = savePosition && !contentsNavigation;
  // A footnote first shows as a sheet over this page; its full-page preview stays one tap away.
  if (saveReturnPosition && !chapterDestination && !anchor.empty() && !footnoteSheetBypass &&
      (preferFootnotePreview || shouldUseFootnotePreview(targetSpineIndex, anchor)) &&
      tryShowFootnoteSheet(hrefStr, targetSpineIndex, anchor)) {
    return;
  }
  {
    RenderLock lock(*this);
    if (saveReturnPosition) {
      int depth = footnoteDepth.load(std::memory_order_relaxed);
      EpubLinkReturnState::push(savedPositions, depth,
                                {currentSpineIndex, section ? section->currentPage : nextPageNumber});
      footnoteDepth.store(depth, std::memory_order_relaxed);
    }
    const bool useFootnotePreview = saveReturnPosition && !chapterDestination && !anchor.empty() &&
                                    (preferFootnotePreview || shouldUseFootnotePreview(targetSpineIndex, anchor));
    pendingAnchor = anchor;
    pendingFootnotePreviewAnchor = useFootnotePreview ? anchor : std::string{};
    activeFootnotePreview = false;
    currentSpineIndex = targetSpineIndex;
    nextPageNumber = 0;
    section.reset();
  }
  armReadingPaceWarmup(saveReturnPosition ? "href_navigation" : "chapter_link_navigation");
  requestUpdate();
}

namespace {
// Feeds a chapter's bytes to the footnote extractor; reports a short write once the note is complete so the
// ZIP reader stops inflating the rest of the chapter.
class FootnoteTextSink final : public Print {
 public:
  explicit FootnoteTextSink(booksearch::FootnoteTextExtractor& extractor) : extractor(extractor) {}
  size_t write(const uint8_t b) override { return extractor.feed(&b, 1) ? 1 : 0; }
  size_t write(const uint8_t* buffer, const size_t size) override {
    return extractor.feed(buffer, size) ? size : 0;
  }

 private:
  booksearch::FootnoteTextExtractor& extractor;
};
}  // namespace

bool EpubReaderActivity::tryShowFootnoteSheet(const std::string& hrefStr, const int targetSpineIndex,
                                              const std::string& anchor) {
  if (!epub || targetSpineIndex < 0 || targetSpineIndex >= epub->getSpineItemsCount()) return false;
  std::string text;
  {
    // ZIP inflation borrows the framebuffer's storage (as the section builder does): the page is drawn again below.
    RenderLock lock(*this);
    GfxRenderer::FrameBufferLoan loan(renderer);
    LinkAnchor::find(anchor, [&](const std::string& id) {
      booksearch::FootnoteTextExtractor extractor(id);
      FootnoteTextSink sink(extractor);
      epub->readItemContentsToStream(epub->getSpineItem(targetSpineIndex).href, sink, 1024, /*allowEarlyStop=*/true);
      text = extractor.text();
      return !text.empty();
    });
  }
  if (text.empty()) {
    LOG_DBG("ERS", "No text for footnote %s; using the full-page preview", hrefStr.c_str());
    return false;
  }

  std::string label;
  for (const auto& note : currentPageFootnotes) {
    if (hrefStr == note.href && note.number[0] != '\0') {
      label = note.number;
      break;
    }
  }
  label = label.empty() ? std::string(tr(STR_FOOTNOTE_NOTE)) : std::string(tr(STR_FOOTNOTE_NOTE)) + " " + label;

  auto sheet = makeUniqueNoThrow<FootnoteSheetActivity>(renderer, mappedInput, std::move(label), std::move(text),
                                                        hrefStr);
  if (!sheet) {
    requestUpdate();
    return false;
  }
  // The loan left a blank framebuffer: put the page back before the sheet draws over it.
  requestUpdateAndWait();
  pauseReadingPaceTimer("footnote_sheet");
  startActivityForResult(std::move(sheet), [this](const ActivityResult& result) {
    resumeReadingPaceTimer("footnote_sheet_return");
    const auto* full = result.isCancelled ? nullptr : std::get_if<FootnoteResult>(&result.data);
    if (!full) {
      requestUpdate();
      return;
    }
    footnoteSheetBypass = true;
    navigateToHref(full->href, true, /*preferFootnotePreview=*/true);
    footnoteSheetBypass = false;
  });
  return true;
}

bool EpubReaderActivity::restoreSavedPosition(const int deferredDepth) {
  {
    RenderLock lock(*this, deferredDepth > 0 ? RenderLock::Mode::Try : RenderLock::Mode::Blocking);
    if (!lock.ownsLock()) return false;
    const int depth = footnoteDepth.load(std::memory_order_relaxed);
    // The renderer can already have restored the origin on preview build failure.
    if (depth == 0 || (deferredDepth > 0 && depth != deferredDepth)) return true;
    pageLoadRetryCount = 0;
    clearPendingManualPageTurns();
    const auto& pos = savedPositions[depth - 1];
    footnoteDepth.store(depth - 1, std::memory_order_relaxed);
    clearFootnotePreviewState();
    pendingAnchor.clear();
    currentSpineIndex = pos.spineIndex;
    nextPageNumber = pos.pageNumber;
    section.reset();
  }
  armReadingPaceWarmup("saved_position_restore");
  requestUpdate();
  return true;
}
namespace {
// The settings, styles and fonts a book opens with, taken on for work on it while no reader is open. The reader's own
// settings come back, and the book's fonts go, when this ends: keep it longer than the book's sections and pages.
class StoredBookSettings {
 public:
  StoredBookSettings() = default;
  ~StoredBookSettings() {
#if CROSSINK_SCALABLE_FONTS
    bookFontSystem.close();
#endif
  }
  StoredBookSettings(const StoredBookSettings&) = delete;
  StoredBookSettings& operator=(const StoredBookSettings&) = delete;

  bool open(Epub& epub, GfxRenderer& renderer, const char* tag) {
    const auto readerSettings = EpubReaderActivity::readBookReaderSettings(epub);
    if (readerSettings.hasCustomReaderSettings) {
      applyReaderSettings(readerSettings.readerSettings);
    }
    if (readerSettings.hasSafeModeOverride) {
      applySafeModeReaderSettings();
    }
    SETTINGS.epubRenderMode = readerSettings.hasRenderModeOverride
                                  ? normalizeRenderModeRaw(readerSettings.renderMode)
                                  : static_cast<uint8_t>(EpubRenderMode::CrossInkDefault);

    // Load CSS when embeddedStyle is enabled, as createSectionFile may need it to rebuild the cache.
    {
      GfxRenderer::FrameBufferLoan loan(renderer);
      if (!epub.load(true, SETTINGS.embeddedStyle == 0, Epub::XLocationLoadMode::Skip)) {
        LOG_DBG(tag, "EPUB: failed to load %s", epub.getPath().c_str());
        return false;
      }
      epub.ensureOptimizerImageIndex();
    }
    ensureReaderSdFontLoaded(renderer, &epub);
#if CROSSINK_SCALABLE_FONTS
    bookFontSystem.ensure(
        epub, renderer,
        SETTINGS.readerRenderSpec(0, 0, normalizeRenderMode(SETTINGS.epubRenderMode)).publisherFonts !=
            PublisherFonts::Off);
#endif
    return true;
  }

 private:
  ScopedReaderSettingsRestore restoreReaderSettings;
};
}  // namespace

bool EpubReaderActivity::layOutBook(const std::string& filePath, GfxRenderer& renderer,
                                    const SectionBuildOptions& options, BookLayoutCount& count) {
  auto epub = makeUniqueNoThrow<Epub>(filePath, "/.crosspoint");
  if (!epub) {
    LOG_ERR("CHG", "No memory for the book");
    return false;
  }
  epub->setupCacheDir();
  // A missing font falls back to a built-in one and would save these settings, the book's, as the reader's.
  struct KeepSavedSettings {
    KeepSavedSettings() { sdFontSystem.setSettingsPersistenceCallback([](void*) {}, nullptr); }
    ~KeepSavedSettings() { sdFontSystem.setSettingsPersistenceCallback(nullptr, nullptr); }
  } keepSavedSettings;
  StoredBookSettings bookSettings;
  if (!bookSettings.open(*epub, renderer, "CHG")) return false;

  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);
  const ReaderViewportLayout layout = computeReaderViewportLayout(renderer, /*automaticPageTurnActive=*/false);
  const EpubRenderMode renderMode = normalizeRenderMode(SETTINGS.epubRenderMode);
  const ReaderRenderSpec spec =
      readerRenderSpecForProfile(SETTINGS.getReaderFontId(), layout.viewportWidth, layout.viewportHeight,
                                 buildProfileForRenderMode(renderMode));

  // From the chapter being read to the end, then the ones before it.
  const int chapters = epub->getSpineItemsCount();
  int first = 0;
  EpubReaderUtils::Progress progress;
  if (EpubReaderUtils::loadProgress(*epub, progress, "CHG") && progress.spineIndex > 0 &&
      progress.spineIndex < chapters) {
    first = progress.spineIndex;
  }
  for (int i = 0; i < chapters; ++i) {
    if (options.isCancellationRequested()) return true;
    const int spine = (first + i) % chapters;
    auto chapter = makeUniqueNoThrow<Section>(*epub, spine, renderer, sectionCacheSuffixForRenderMode(renderMode));
    if (!chapter) {
      LOG_ERR("CHG", "No memory for chapter %d", spine);
      return false;
    }
    if (chapter->loadSectionFile(spec) && !chapter->isPartial()) {
      ++count.ready;
      delay(1);
      continue;
    }
    if (!MemoryBudget::hasHeapForOptionalEpubRebuild("CHG", "chapter", spine)) return false;
    // The sleep screen is on the glass and nothing draws any more: the frame buffer serves as work space.
    GfxRenderer::FrameBufferLoan loan(renderer);
    bool ok = chapter->startBuild(spec, options);
    while (ok && !chapter->isBuildComplete()) {
      delay(1);  // the idle task's turn
      if (options.isCancellationRequested()) {
        chapter->suspendBuild();  // the reader goes on from the pages so far
        return true;
      }
      ok = chapter->buildSomeMore(1);
    }
    if (ok) {
      ++count.built;
      count.pages += chapter->pageCount;
    } else if (options.isCancellationRequested()) {
      return true;
    } else {
      // The reader has fallbacks for a chapter that cannot be laid out this way: left to it.
      LOG_ERR("CHG", "Chapter %d of %s not laid out", spine, filePath.c_str());
      if (++count.failed >= MAX_FAILED_CHAPTERS) return false;
    }
  }
  return true;
}

bool EpubReaderActivity::drawCurrentPageToBuffer(const std::string& filePath, GfxRenderer& renderer) {
  auto epub = makeUniqueNoThrow<Epub>(filePath, "/.crosspoint");
  if (!epub) {
    LOG_ERR("SLP", "EPUB: failed to allocate book for sleep-page rendering");
    return false;
  }
  epub->setupCacheDir();

  StoredBookSettings bookSettings;
  if (!bookSettings.open(*epub, renderer, "SLP")) return false;

  // Load saved spine index and page number
  int spineIndex = 0, pageNumber = 0;
  EpubReaderUtils::Progress progress;
  if (EpubReaderUtils::loadProgress(*epub, progress, "SLP")) {
    spineIndex = progress.spineIndex;
    pageNumber = progress.pageNumber;
  }
  if (spineIndex < 0 || spineIndex >= epub->getSpineItemsCount()) spineIndex = 0;

  // Apply the reader orientation so margins match what the reader would produce
  ReaderUtils::applyOrientation(renderer, SETTINGS.orientation);

  const ReaderViewportLayout layout = computeReaderViewportLayout(renderer, /*automaticPageTurnActive=*/false);
  const uint16_t viewportWidth = layout.viewportWidth;
  const uint16_t viewportHeight = layout.viewportHeight;

  // Load or rebuild the section cache. Rebuilding is needed when the cache is missing or stale
  // (e.g. after a firmware update). A no-op popup callback avoids any UI during sleep preparation.
  const int readerFontId = SETTINGS.getReaderFontId();
  int renderFontId = readerFontId;
  const EpubRenderMode selectedRenderMode = normalizeRenderMode(SETTINGS.epubRenderMode);
  auto section =
      makeUniqueNoThrow<Section>(*epub, spineIndex, renderer, sectionCacheSuffixForRenderMode(selectedRenderMode));
  bool loadedSection = false;
  if (section) {
    loadedSection = section->loadSectionFile(readerRenderSpecForProfile(readerFontId, viewportWidth, viewportHeight,
                                                                        buildProfileForRenderMode(selectedRenderMode)));
  } else {
    LOG_ERR("SLP", "EPUB: failed to allocate section for spine %d", spineIndex);
  }

  bool sectionRebuilt = false;
  bool safeModeBuildSucceeded = false;
  EpubRenderMode usedRenderMode = selectedRenderMode;
  const auto rebuildSectionWithFallback = [&]() {
    bool layoutAbortedForLowMemory = false;
    auto buildWithFallback = [&](const SectionBuildProfile& profile) {
      layoutAbortedForLowMemory = false;
      section =
          makeUniqueNoThrow<Section>(*epub, spineIndex, renderer, sectionCacheSuffixForRenderMode(profile.renderMode));
      if (!section) {
        LOG_ERR("SLP", "EPUB: failed to allocate section builder for spine %d", spineIndex);
        return SectionBuildAttempt{false, true};
      }
      const bool succeeded = section->createSectionFile(
          readerRenderSpecForProfile(readerFontId, viewportWidth, viewportHeight, profile), []() {}, nullptr,
          &layoutAbortedForLowMemory);
      if (succeeded) usedRenderMode = profile.renderMode;
      return SectionBuildAttempt{succeeded, layoutAbortedForLowMemory};
    };
    auto beforeFallbackRetry = [&](const SectionBuildProfile& profile) {
      if (profile.safeMode) {
        LOG_DBG("SLP", "EPUB: retrying sleep-page rebuild with Safe Mode for spine %d", spineIndex);
        releaseReaderSdFontCachesForLowMemory(renderer, "SLP", "sleep-page safe mode rebuild");
      } else {
        LOG_DBG("SLP", "EPUB: retrying sleep-page rebuild with mode %u for spine %d",
                static_cast<unsigned>(profile.renderMode), spineIndex);
        releaseReaderSdFontCachesForLowMemory(renderer, "SLP", "sleep-page fallback rebuild");
      }
    };
    const SectionFallbackResult result = runSectionBuildFallbacks(selectedRenderMode, shouldAttemptSafeModeFallback(),
                                                                  buildWithFallback, beforeFallbackRetry);
    safeModeBuildSucceeded = result.usedSafeMode;
    return result.succeeded;
  };

  if (!loadedSection) {
    if (!MemoryBudget::hasHeapForOptionalEpubRebuild("SLP", "EPUB sleep-page cache rebuild", spineIndex)) {
      return false;
    }

    LOG_DBG("SLP", "EPUB: section cache not found for spine %d, rebuilding (free=%u, maxAlloc=%u)", spineIndex,
            ESP.getFreeHeap(), ESP.getMaxAllocHeap());
    if (!rebuildSectionWithFallback()) {
      LOG_ERR("SLP", "EPUB: failed to rebuild section cache for spine %d", spineIndex);
      return false;
    }
    sectionRebuilt = true;
  }

  if (pageNumber >= section->pageCount && loadedSection && section->isPartial()) {
    if (!MemoryBudget::hasHeapForOptionalEpubRebuild("SLP", "EPUB sleep-page partial catch-up", spineIndex)) {
      return false;
    }
    bool catchUpSucceeded = section->startBuild(readerRenderSpecForProfile(
        readerFontId, viewportWidth, viewportHeight, buildProfileForRenderMode(selectedRenderMode)));
    while (catchUpSucceeded && !section->isBuildComplete() && pageNumber >= section->pageCount) {
      catchUpSucceeded = section->buildSomeMore(BUILD_PAGES_PER_CHUNK);
    }
    if (!catchUpSucceeded) {
      if (!section->lastBuildLayoutAbortedForLowMemory()) return false;
      LOG_DBG("SLP", "EPUB: partial catch-up hit low heap; rebuilding with fallback modes");
      releaseReaderSdFontCachesForLowMemory(renderer, "SLP", "sleep-page partial fallback rebuild");
      section.reset();
      if (!rebuildSectionWithFallback()) return false;
      sectionRebuilt = true;
    }
  }
  if (sectionRebuilt) {
    if (safeModeBuildSucceeded) {
      applySafeModeReaderSettings();
      if (!saveSafeModeReaderSettingsForCache(epub->getCachePath())) {
        LOG_ERR("SLP", "EPUB: failed to save Safe Mode reader settings");
      }
    } else if (usedRenderMode != selectedRenderMode) {
      SETTINGS.epubRenderMode = static_cast<uint8_t>(usedRenderMode);
      saveBookRenderModeForCache(epub->getCachePath(), SETTINGS.epubRenderMode);
    }
    releaseReaderSdFontCachesForLowMemory(renderer, "SLP", "sleep-page section cache rebuild");
    LOG_DBG("SLP", "EPUB: section cache rebuilt for spine %d (pages=%u, font=%d, mode=%u free=%u, maxAlloc=%u)",
            spineIndex, section->pageCount, renderFontId, static_cast<unsigned>(usedRenderMode), ESP.getFreeHeap(),
            ESP.getMaxAllocHeap());
  }
  if (pageNumber < 0 || pageNumber >= section->pageCount) return false;
  section->currentPage = pageNumber;

  auto page = section->loadPage(pageNumber);
  if (!page) {
    LOG_DBG("SLP", "EPUB: failed to load page %d", pageNumber);
    return false;
  }

  {
    GfxRenderer::FrameBufferLoan loan(renderer);
    ImageBlock::setExtractor(
        epub.get(),
        [](void* context, const char* source, const char* destination) {
          return static_cast<Epub*>(context)->extractItemToFile(source, destination, 256);
        },
        [](void* context, const char* source, int width, int height, const char* destination) {
          return static_cast<Epub*>(context)->seedOptimizerImageCache(source, width, height, destination);
        });
    page->prepareImageCaches(/*grayscale=*/false);
    ImageBlock::setExtractor(nullptr, nullptr, nullptr);
  }
  renderer.clearScreen(ReaderUtils::readerBackgroundColor());
  page->renderText(renderer, renderFontId, layout.marginLeft, layout.marginTop, ReaderUtils::readerForegroundBlack());
  ReaderRuling{SETTINGS.ruledLines, layout.marginLeft, layout.viewportWidth, layout.marginTop + layout.viewportHeight,
               SETTINGS.lineHeightPercent}
      .drawPage(renderer, *page, renderFontId, layout.marginTop);
  page->renderImages(renderer, renderFontId, layout.marginLeft, layout.marginTop, ReaderUtils::readerForegroundBlack(),
                     false);
  drawPublisherPageMarkers(renderer, *page, layout.marginTop, renderer.getScreenHeight() - layout.marginBottom,
                           ReaderUtils::readerForegroundBlack());
  // No displayBuffer call; caller (SleepActivity) handles that after compositing the overlay.
  return true;
}

ScreenshotInfo EpubReaderActivity::getScreenshotInfo() const {
  ScreenshotInfo info;
  info.readerType = ScreenshotInfo::ReaderType::Epub;
  if (epub) {
    snprintf(info.title, sizeof(info.title), "%s", epub->getTitle().c_str());
    info.spineIndex = currentSpineIndex;
  }
  if (section) {
    const int totalPages = section->estimatedTotalPages();
    info.currentPage = section->currentPage + 1;
    info.totalPages = totalPages;
    if (epub && epub->getBookSize() > 0 && totalPages > 0) {
      const float chapterProgress = static_cast<float>(section->currentPage) / static_cast<float>(totalPages);
      int pct = static_cast<int>(epub->calculateProgress(currentSpineIndex, chapterProgress) * 100.0f + 0.5f);
      if (pct < 0) pct = 0;
      if (pct > 100) pct = 100;
      info.progressPercent = pct;
    }
  }
  return info;
}

void EpubReaderActivity::startDailyReadingInterval() {
  // Shortcuts can reach this without a lock; rendering/page turns already hold it.
  std::optional<RenderLock> statsLock;
  if (!RenderLock::heldByCurrentTask()) statsLock.emplace(*this);
  ReadingStatsDateTime local;
  if (pageShownAtMs != 0) getCurrentLocalDailyReadingDateTime(local);
  // Capture the new page clock before storage, but drain with the old start
  // time before replacing it. Storage time is spent reading the visible page.
  flushDeferredReadingStats(false);
  dailyReadingSession.start(local, SETTINGS.clockUtcOffsetQ);
  readingSessionDates.start(local, SETTINGS.clockUtcOffsetQ);
  readingSessionJournal.start(local, SETTINGS.clockUtcOffsetQ);
}

bool EpubReaderActivity::checkpointReadingStatsBeforeRestart() {
  recordCurrentPageReadingTime("restart_checkpoint");
  bool saved = readingSessionJournal.checkpoint();
  if (epub && (statsTrackingActive || pendingStatsCommit) &&
      !saveReadingSessionCheckpoint(stats, globalStats, sessionReadingSeconds, &readingSessionDates,
                                    epub->getCachePath())) {
    saved = false;
  }
  if (!saved) LOG_ERR("READER", "Cannot save reading stats before restart; retaining the live session");
  return saved;
}

bool EpubReaderActivity::saveProgressBeforeRestart() {
  // Silent network-mode restarts skip onExit(); coordinate with the render task.
  RenderLock lock(*this);
  bool saved = checkpointReadingStatsBeforeRestart();
  if (!saveReadingProgress()) {
    LOG_ERR("READER", "Failed to save progress before restart");
    saved = false;
  }
  if (epub && !saveLinkStack()) {
    LOG_ERR("READER", "Failed to save link return stack before restart");
    saved = false;
  }
  // The restart skips loop() and onExit(), so queue the book for sync now.
  flushPendingSyncMark();
  return saved;
}

void EpubReaderActivity::openBookSearch(const bool returnToReaderMenu) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_SEARCH_IN_BOOK),
                                                           lastSearchQuery, 64, InputType::Text);
  if (!keyboard) {
    requestUpdate();
    return;
  }
  pauseReadingPaceTimer("book_search");
  startActivityForResult(std::move(keyboard), [this, returnToReaderMenu](const ActivityResult& result) {
    const auto* typed = result.isCancelled ? nullptr : std::get_if<KeyboardResult>(&result.data);
    if (!typed || typed->text.find_first_not_of(" \t\r\n") == std::string::npos) {
      resumeReadingPaceTimer("book_search_cancel");
      if (returnToReaderMenu)
        openReaderMenu();
      else
        requestUpdate();
      return;
    }
    lastSearchQuery = typed->text;
    startBookSearch(typed->text, returnToReaderMenu);
  });
}

void EpubReaderActivity::startBookSearch(const std::string& query, const bool returnToReaderMenu) {
  auto search = makeUniqueNoThrow<BookSearchActivity>(renderer, mappedInput, epub, query, currentSpineIndex);
  if (!search) {
    resumeReadingPaceTimer("book_search_oom");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(search), [this, query, returnToReaderMenu](const ActivityResult& result) {
    const auto* hit = result.isCancelled ? nullptr : std::get_if<BookmarkResult>(&result.data);
    if (!hit) {
      resumeReadingPaceTimer("book_search_cancel");
      if (returnToReaderMenu)
        openReaderMenu();
      else
        requestUpdate();
      return;
    }
    clearPendingManualPageTurns();
    RenderLock lock(*this);
    clearFootnotePreviewState();
    const std::string folded = booksearch::foldQuery(query);
    if (section && currentSpineIndex == hit->spineIndex && section->pageCount > 0) {
      const uint16_t center = pageFromStoredProgress(hit->progress, static_cast<uint16_t>(section->pageCount));
      section->currentPage = resolveSearchPage(*section, folded, center);
      nextPageNumber = section->currentPage;
      pendingPercentJump = false;
      pendingSearchFolded.clear();
    } else {
      currentSpineIndex = hit->spineIndex;
      pendingSpineProgress = hit->progress;
      pendingParagraphIndex = UINT16_MAX;
      pendingSearchFolded = folded;
      pendingPercentJump = true;
      section.reset();
    }
    armReadingPaceWarmup("book_search_jump");
    pauseReadingPaceTimer("book_search_jump");
    requestUpdate();
  });
}

#if CROSSINK_AI
std::string EpubReaderActivity::sectionPageText(const int pageIdx) {
  std::string text;
  if (!section || pageIdx < 0 || pageIdx >= section->pageCount) return text;
  auto page = section->loadPage(pageIdx);
  if (!page) return text;
  for (const auto& el : page->elements) {
    if (el->getTag() != TAG_PageLine) continue;
    const auto& line = static_cast<const PageLine&>(*el);
    if (!line.getBlock()) continue;
    const auto& block = *line.getBlock();
    for (uint16_t i = 0; i < block.wordCount(); ++i) {
      if (!text.empty()) text += ' ';
      text += block.wordText(i);
    }
  }
  return text;
}

// The chapter's pages up to `lastPage`, a line each; a long one keeps its end (the pages just read) in `maxBytes`.
#if CROSSINK_ASK_AI
std::string EpubReaderActivity::chapterTextUpTo(const int lastPage, const size_t maxBytes) {
  std::string text;
  for (int p = 0; p <= lastPage; ++p) {
    const std::string pageText = sectionPageText(p);
    if (pageText.empty()) continue;
    if (!text.empty()) text += "\n";
    text += pageText;
    if (text.size() > maxBytes) {
      size_t cut = text.size() - maxBytes;
      while (cut < text.size() && (static_cast<unsigned char>(text[cut]) & 0xC0) == 0x80) ++cut;
      text.erase(0, cut);
    }
  }
  return text;
}

// The book and where the reader is in it, for the questions that must stop at this point (no spoilers).
void EpubReaderActivity::fillAiPlace(AiReadingPlace* place) {
  if (!epub) return;
  place->title = epub->getTitle();
  place->author = epub->getAuthor();
  place->language = epub->getLanguage();
  const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
  if (tocIndex >= 0) place->chapter = epub->getTocItem(tocIndex).title;
  // The contents up to this chapter (AiCore keeps the last ones that fit).
  constexpr int kMaxTocTitles = 400;
  const int tocCount = epub->getTocItemsCount();
  for (int i = 0; i < tocCount && i < kMaxTocTitles; ++i) {
    if (tocIndex >= 0 && i > tocIndex) break;
    const auto item = epub->getTocItem(i);
    if (tocIndex < 0 && item.spineIndex > currentSpineIndex) break;
    place->contents.push_back(item.title);
  }
  if (section) {
    place->percent = static_cast<int>(getCurrentBookProgressPercent() + 0.5f);
    place->page = section->currentPage + 1;
    place->pages = section->pageCount;
  }
}

// Builds the question for `task` from the book (under the render lock: the section's pages and the EPUB) and opens
// the answer. `selection` and `pageIdx` (the page the selection starts on) for the passage tasks, `question` for
// "Ask about this page".
void EpubReaderActivity::askAi(const int task, const std::string& selection, const int pageIdx,
                               const std::string& question) {
  const AiTask aiTask = static_cast<AiTask>(task);
  std::string prompt;
  AiAnswerNote note;
  // What xiaozhi reads with its tools instead of the long question (PLAN 105).
  AiTaskContext context;
  context.task = task;
  context.selection = selection;
  context.question = question;
  bool noText = false;
  {
    RenderLock lock(*this);
    AiReadingPlace place;
    fillAiPlace(&place);
    const int current = section ? section->currentPage : -1;
    const int page = pageIdx >= 0 ? pageIdx : current;
    switch (aiTask) {
      case AiTask::kRecap: {
        // This chapter up to the end of this page, then the chapters before it (their ends) in the room left.
        const std::string chapter = chapterTextUpTo(current, kAiRecapChapterBytes);
        std::vector<std::string> earlier;
        size_t room = AiRecapEarlierRoom(chapter.size());
        constexpr int kMaxEarlierItems = 12;  // spine items read at most (covers, title pages and notes are short)
        for (int spine = currentSpineIndex - 1, n = 0; epub && spine >= 0 && room >= 200 && n < kMaxEarlierItems;
             --spine, ++n) {
          std::string text;
          if (!aibook::spineText(*epub, spine, &text)) continue;
          text = AiTail(text, room);
          if (text.size() < 40) continue;
          room -= std::min(room, text.size());
          earlier.push_back(std::move(text));
        }
        noText = chapter.empty() && earlier.empty();
        prompt = AiRecapPrompt(place, chapter, earlier);
        break;
      }
      case AiTask::kWhoWhat:
        prompt = AiWhoWhatPrompt(place, selection, sectionPageText(page));
        break;
      case AiTask::kMeaning: {
        const std::string pageText = sectionPageText(page);
        std::string sentence = AiSentenceAround(pageText, selection);
        if (sentence.empty()) sentence = AiHead(pageText, 1500);
        prompt = AiMeaningPrompt(place, selection, sentence);
        context.sentence = sentence;
        break;
      }
      case AiTask::kAskPage: {
        const std::string pageText = sectionPageText(current);
        noText = pageText.empty();
        prompt = AiAskPagePrompt(place, question, pageText, chapterTextUpTo(current - 1, 6000));
        break;
      }
      case AiTask::kVocabulary: {
        const std::string pageText = sectionPageText(current);
        noText = pageText.empty();
        prompt = AiVocabularyPrompt(place, pageText);
        break;
      }
      default: {
        // Explain / translate the selected passage, or translate this page (no selection).
        const std::string text = selection.empty() ? sectionPageText(current) : selection;
        noText = text.empty();
        prompt = AiTaskPrompt(aiTask, text, place.title);
        break;
      }
    }
    note.title = place.title;
    note.author = place.author;
    note.chapter = place.chapter;
    note.page = page + 1;
    context.title = place.title;
    context.chapter = place.chapter;
    context.page = page + 1;
    if (aiTask != AiTask::kRecap) context.pageText = sectionPageText(page);
    note.path = epub ? epub->getPath() : std::string();
    note.spine = currentSpineIndex;
    note.pageCount = section ? section->pageCount : 0;
    // The note's heading: what was asked ("Who or what is this?: the fox", "Ask about this page: why ...").
    note.heading = std::string(tr(STR_ASK_AI)) + " - " + AiTaskName(aiTask);
    if (aiTask == AiTask::kTranslate && selection.empty()) note.heading = tr(STR_AI_TRANSLATE_PAGE);
    if (!selection.empty()) note.heading += ": " + AiHead(selection, 300);
    if (!question.empty()) note.heading += ": " + question;
  }
  if (noText) {
    {
      RenderLock lock(*this);
      drawToast(renderer, tr(STR_AI_NO_TEXT));
    }
    delay(1000);
    requestUpdate();
    return;
  }
  pauseReadingPaceTimer("ask_ai");
  auto answer =
      makeUniqueNoThrow<AiAnswerActivity>(renderer, mappedInput, tr(STR_ASK_AI), std::move(prompt), std::move(note),
                                          std::move(context));
  if (!answer) {
    resumeReadingPaceTimer("ask_ai_alloc_failed");
    requestUpdate();
    return;
  }
  startActivityForResult(std::move(answer), [this](const ActivityResult&) {
    resumeReadingPaceTimer("ask_ai_return");
    requestUpdate();
  });
}

// "Ask about this page": the reader's question on the keyboard, then the answer; cancelled, the Ask AI list again.
void EpubReaderActivity::openAiQuestion(const bool returnToReaderMenu) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_AI_YOUR_QUESTION), "", 300,
                                                           InputType::Text);
  if (!keyboard) {
    requestUpdate();
    return;
  }
  pauseReadingPaceTimer("ai_question");
  startActivityForResult(std::move(keyboard), [this, returnToReaderMenu](const ActivityResult& result) {
    resumeReadingPaceTimer("ai_question_return");
    const auto* typed = result.isCancelled ? nullptr : std::get_if<KeyboardResult>(&result.data);
    if (!typed || typed->text.find_first_not_of(" \t\r\n") == std::string::npos) {
      openAskAiMenu(returnToReaderMenu);
      return;
    }
    askAi(static_cast<int>(AiTask::kAskPage), std::string(), -1, typed->text);
  });
}

#endif  // CROSSINK_ASK_AI

#if CROSSINK_AI_VOICE
// The voice assistant with this page for its device tools (get_current_page, add_note), and the selected passage
// (get_selection) when there is one.
void EpubReaderActivity::openAiAssistant(const std::string& selection) {
  AiBookContext context;
  {
    RenderLock lock(*this);
    if (epub) {
      context.title = epub->getTitle();
      context.author = epub->getAuthor();
      const int tocIndex = epub->getTocIndexForSpineIndex(currentSpineIndex);
      if (tocIndex >= 0) context.chapter = epub->getTocItem(tocIndex).title;
      context.path = epub->getPath();  // for add_note: the note joins this book's clippings
      context.spine = currentSpineIndex;
    }
    context.page = section ? section->currentPage + 1 : 0;
    context.pageText = sectionPageText(section ? section->currentPage : -1);
  }
  context.selection = selection;
  // get_current_page "next" reads on from the saved position: save this page first.
  if (epub) {
    saveProgress(currentSpineIndex, section ? section->currentPage : nextPageNumber,
                 section ? section->estimatedTotalPages() : cachedChapterTotalPageCount);
  }
  pauseReadingPaceTimer("ai_assistant");
  startActivityForResult(std::make_unique<AiAssistantActivity>(renderer, mappedInput, std::move(context)),
                         [this](const ActivityResult&) {
                           resumeReadingPaceTimer("ai_assistant_return");
                           requestUpdate();
                         });
}
#endif

#if CROSSINK_ASK_AI
// The selection toolbar's Ask AI: what to do with the selected passage, then who answers ("Change AI", the list comes
// back afterwards).
void EpubReaderActivity::openAiPassageMenu(std::string text, const int pageIdx) {
  static constexpr AiTask kTasks[] = {AiTask::kExplain, AiTask::kTranslate, AiTask::kWhoWhat, AiTask::kMeaning};
  std::vector<std::string> options;
  for (const AiTask task : kTasks) options.push_back(AiTaskName(task));
#if CROSSINK_AI_VOICE
  const size_t talkIndex = options.size();
  options.push_back(tr(STR_AI_TALK_ABOUT_PASSAGE));
#else
  const size_t talkIndex = SIZE_MAX;
#endif
  const size_t changeIndex = options.size();
  options.push_back(std::string(tr(STR_AI_CHANGE)) + ": " + aiPickSummary(false) + "  \xE2\x80\xBA");
  auto passage = std::make_shared<std::string>(std::move(text));
  pauseReadingPaceTimer("ai_passage_menu");
  startActivityForResult(
      std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AiPassage", StrId::STR_ASK_AI,
                                                std::move(options), 0xFF, true, true),
      [this, passage, pageIdx, talkIndex, changeIndex](const ActivityResult& result) {
        resumeReadingPaceTimer("ai_passage_menu_return");
        if (result.isCancelled) {
          requestUpdate();
          return;
        }
        const size_t index = std::get<OptionSelectionResult>(result.data).index;
        if (index == changeIndex) {
          startActivityForResult(
              std::make_unique<AiSettingsActivity>(renderer, mappedInput, AiSettingsActivity::Mode::PickText),
              [this, passage, pageIdx](const ActivityResult&) { openAiPassageMenu(*passage, pageIdx); });
          return;
        }
#if CROSSINK_AI_VOICE
        if (index == talkIndex) {
          openAiAssistant(*passage);
          return;
        }
#else
        (void)talkIndex;
#endif
        if (index < sizeof(kTasks) / sizeof(kTasks[0])) {
          askAi(static_cast<int>(kTasks[index]), *passage, pageIdx);
        } else {
          requestUpdate();
        }
      });
}

void EpubReaderActivity::openAskAiMenu(const bool returnToReaderMenu) {
  // The page first, then the passages (they start a selection). Index order = kItems below.
  enum class Item : uint8_t { Recap, AskPage, TranslatePage, Vocabulary, Explain, Translate, WhoWhat, Meaning, Talk };
  std::vector<Item> items = {Item::Recap,   Item::AskPage,   Item::TranslatePage, Item::Vocabulary,
                             Item::Explain, Item::Translate, Item::WhoWhat,       Item::Meaning};
#if CROSSINK_AI_VOICE
  items.push_back(Item::Talk);
#endif
  std::vector<std::string> options;
  for (const Item item : items) {
    switch (item) {
      case Item::Recap: options.push_back(tr(STR_AI_RECAP)); break;
      case Item::AskPage: options.push_back(tr(STR_AI_ASK_PAGE)); break;
      case Item::TranslatePage: options.push_back(tr(STR_AI_TRANSLATE_PAGE)); break;
      case Item::Vocabulary: options.push_back(tr(STR_AI_VOCABULARY)); break;
      case Item::Explain: options.push_back(tr(STR_AI_EXPLAIN_PASSAGE)); break;
      case Item::Translate: options.push_back(tr(STR_AI_TRANSLATE_PASSAGE)); break;
      case Item::WhoWhat: options.push_back(tr(STR_AI_WHO_WHAT)); break;
      case Item::Meaning: options.push_back(tr(STR_AI_MEANING)); break;
      case Item::Talk: options.push_back(tr(STR_AI_TALK_ABOUT_PAGE)); break;
    }
  }
  // Last: who answers, "Change AI: Gemini · ... ›"; the menu comes back after the choice.
  const size_t changeIndex = options.size();
  options.push_back(std::string(tr(STR_AI_CHANGE)) + ": " + aiPickSummary(false) + "  \xE2\x80\xBA");
  pauseReadingPaceTimer("ask_ai_menu");
  startActivityForResult(
      std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "AskAi", StrId::STR_ASK_AI, std::move(options),
                                                0xFF, true, true),  // a plain menu: nothing marked "Selected"
      [this, returnToReaderMenu, changeIndex, items](const ActivityResult& result) {
        resumeReadingPaceTimer("ask_ai_menu_return");
        if (result.isCancelled) {
          if (returnToReaderMenu)
            openReaderMenu();
          else
            requestUpdate();
          return;
        }
        const size_t index = std::get<OptionSelectionResult>(result.data).index;
        if (index == changeIndex) {
          startActivityForResult(
              std::make_unique<AiSettingsActivity>(renderer, mappedInput, AiSettingsActivity::Mode::PickText),
              [this, returnToReaderMenu](const ActivityResult&) { openAskAiMenu(returnToReaderMenu); });
          return;
        }
        if (index >= items.size()) {
          requestUpdate();
          return;
        }
        // A passage task: the clipping selection first, then the answer (see startClipSelection's result).
        auto selectThen = [this](const AiTask task) {
          pendingAiTask = static_cast<int8_t>(task);
          startClipSelection();
        };
        switch (items[index]) {
          case Item::Recap: askAi(static_cast<int>(AiTask::kRecap), std::string(), -1); break;
          case Item::AskPage: openAiQuestion(returnToReaderMenu); break;
          case Item::TranslatePage: askAi(static_cast<int>(AiTask::kTranslate), std::string(), -1); break;
          case Item::Vocabulary: askAi(static_cast<int>(AiTask::kVocabulary), std::string(), -1); break;
          case Item::Explain: selectThen(AiTask::kExplain); break;
          case Item::Translate: selectThen(AiTask::kTranslate); break;
          case Item::WhoWhat: selectThen(AiTask::kWhoWhat); break;
          case Item::Meaning: selectThen(AiTask::kMeaning); break;
          case Item::Talk:
#if CROSSINK_AI_VOICE
            openAiAssistant(std::string());
#endif
            break;
        }
      });
}
#endif  // CROSSINK_ASK_AI
#endif  // CROSSINK_AI

#if CROSSINK_TTS
// ---------------------------------------------------------------------------
// Read aloud (Metalio Plus). The session and sentence logic is in ReadAloudReader; this is the glue to the page.
// ---------------------------------------------------------------------------

namespace {
// With less speech ready than this, a highlight move waits: a repaint holds the voice up on the Plus's panel
// (EPDiy drives the frame on both cores for about half a second).
constexpr uint32_t READ_ALOUD_HIGHLIGHT_MIN_READY_MS = 1500;
}  // namespace

readaloud::ReadAloudReader::Context EpubReaderActivity::readAloudView(const bool covered) const {
  readaloud::ReadAloudReader::Context view;
  // A footnote preview is a window onto another file: not the chapter being read.
  const bool shown = section && !activeFootnotePreview && section->pageCount > 0 && section->currentPage >= 0 &&
                     section->currentPage < static_cast<int>(section->pageCount);
  view.section = shown ? section.get() : nullptr;
  view.spine = currentSpineIndex;
  view.page = shown ? section->currentPage : -1;
  view.covered = covered;
  return view;
}

void EpubReaderActivity::coveredLoop() {
  // A screen came over the lock screen (a reminder that is due): the mode ends. Not while the screens over the page
  // are closing because Power was pressed there (claimReadAloudPowerPress).
  if (readAloudScreen.off() && !activityManager.returningToBook()) {
    setReadAloudScreenOff(false);
    readAloudScreen.panelCovered();
    readAloudLitByAlert.begin(millis());
  }
  // Nobody answered it: off again, or the light would stay on while the voice speaks.
  if (mappedInput.hasPendingActivity()) readAloudLitByAlert.input(millis());
  if (readAloudLitByAlert.unanswered(millis())) {
    readAloudLitByAlert.end();
    if (readAloud.active() && READ_ALOUD.isActive() && !READ_ALOUD.isPaused() && activityManager.returnToBook(this)) {
      setReadAloudScreenOff(true);
    }
  }
  if (epub) readAloudTick(/*covered=*/true);
}

// One loop pass, also under another screen (`covered`): the restart a settings change asked for, then the reader's
// own tick. It never holds up a page turn: it takes the render lock only if it is free.
void EpubReaderActivity::readAloudTick(const bool covered) {
  if (readAloudRestartPending && !covered) {
    readAloudRestartPending = false;
    restartReadAloud();
    return;
  }
  if (!readAloud.active()) return;
  readAloudGap.note(millis(), READ_ALOUD.isSynthesizingOrPlaying());
  if (!covered) readAloudLitByAlert.end();
  RenderLock lock(*this, RenderLock::Mode::Try);
  if (!lock.ownsLock()) return;
  if (readAloudScreen.off() && !covered && (!readAloud.following() || activeFootnotePreview)) {
    // Nobody is looking at another page now, and the voice needs its own chapter loaded to go past its end.
    if (moveToReadingPosition()) requestUpdate();
  }
  auto view = readAloudView(covered);
  // A chapter without a page has nothing to say: the reader's feeder must see it to go on to the next one.
  if (!view.section && section && !activeFootnotePreview && section->pageCount == 0 && !section->isBuilding() &&
      !section->isPartial()) {
    view.section = section.get();
  }
  applyReadAloudAction(readAloud.tick(view), covered);
  if (!covered) askForReadAloudPage();
  if (readAloudHighlightDeferred && !covered && !READ_ALOUD.speechBufferBelow(READ_ALOUD_HIGHLIGHT_MIN_READY_MS)) {
    readAloudHighlightDeferred = false;
    if (section && !READ_ALOUD.isPaused()) readAloudHighlightPaint = true;
    requestUpdate();
  }
}

// The background build gave this chapter up, so no page comes by itself after the last one. Once every sentence is
// spoken the view turns to the page that is missing, as a reader would turn: render() lays it out. A page asked for
// before that still is not there cannot be laid out: the voice stops and says so. Caller holds the render lock.
void EpubReaderActivity::askForReadAloudPage() {
  if (!section || activeFootnotePreview || !readAloud.active() || !readAloud.following() || READ_ALOUD.isPaused() ||
      !READ_ALOUD.isActive() || READ_ALOUD.outstanding() > 0 || (!section->isBuilding() && !section->isPartial()) ||
      (backgroundBuildFailedSpine != currentSpineIndex && !partialRebuildAbortedForLowMemory &&
       !partialRebuildStartFailed)) {
    return;
  }
  const int missing = section->pageCount;
  // The page asked for last has come: it may be asked for again if the chapter is laid out anew with fewer pages.
  if (readAloudAskedSpine == currentSpineIndex && missing > readAloudAskedPage) readAloudAskedSpine = -1;
  if (section->currentPage >= missing || !readAloud.waitsForPage(currentSpineIndex, missing)) return;
  if (readAloudAskedSpine == currentSpineIndex && readAloudAskedPage == missing) {
    LOG_ERR("TTS", "Chapter %d page %d cannot be laid out: reading stops", currentSpineIndex, missing);
    readAloud.stop();
    readAloudHighlightDeferred = false;
    showReadAloudError(readaloud::Error::NotEnoughMemory);
    requestUpdate();
    return;
  }
  readAloudAskedSpine = currentSpineIndex;
  readAloudAskedPage = missing;
  recordCurrentPageReadingTime("read_aloud", /*deferStorage=*/true);
  section->currentPage = missing;
  readAloud.resumeFollowing(currentSpineIndex, missing);
  readAloudHighlightDeferred = false;
  requestUpdate();
}

// The next paint moves the sentence highlight. With too little speech ready it waits for readAloudTick(), or for
// any page paint before that. A picture on the page rules the fast paint out: the highlight stays put there until
// the next page paint.
void EpubReaderActivity::requestReadAloudHighlightPaint(const bool waitForSpeech) {
  if (readAloudScreen.off()) return;  // the page shows the sentence of that moment when the screen is on again
  if (waitForSpeech && readAloudPageHasImages) return;
  if (waitForSpeech && READ_ALOUD.speechBufferBelow(READ_ALOUD_HIGHLIGHT_MIN_READY_MS)) {
    readAloudHighlightDeferred = true;
    return;
  }
  readAloudHighlightDeferred = false;
  readAloudHighlightPaint = true;
  requestUpdate();
}

// Caller holds the render lock. Under another screen (`covered`) nothing is painted or shown: the reader paints the
// page when it is on top again.
void EpubReaderActivity::applyReadAloudAction(const readaloud::ReadAloudReader::Action& action, const bool covered) {
  using Show = readaloud::ReadAloudReader::Action::Show;
  if (action.stopped) {
    readAloudHighlightDeferred = false;
    if (action.error != readaloud::Error::None) showReadAloudError(action.error);
    if (!covered) requestUpdate();  // paints the page without the highlight
    return;
  }
  if (covered) return;
  if (action.show == Show::Page && section) {
    recordCurrentPageReadingTime("read_aloud", /*deferStorage=*/true);
    section->currentPage = action.page;
    readAloudHighlightDeferred = false;
    requestUpdate();
  } else if (action.show == Show::Spine) {
    recordCurrentPageReadingTime("read_aloud", /*deferStorage=*/true);
    clearFootnotePreviewState();
    currentSpineIndex = action.spine;
    nextPageNumber = action.page;
    section.reset();
    readAloudHighlightDeferred = false;
    requestUpdate();
  } else if (action.repaintHighlight &&
             SETTINGS.readAloudHighlight != static_cast<uint8_t>(readaloud::HighlightStyle::Off)) {
    requestReadAloudHighlightPaint(/*waitForSpeech=*/!action.jumped);
  }
}

void EpubReaderActivity::showReadAloudError(const readaloud::Error error) {
  const std::string text = readaloud::ReadAloudReader::errorText(error, readAloud.voice());
  snprintf(APP_STATE.pendingAlertTitle, sizeof(APP_STATE.pendingAlertTitle), "%s", tr(STR_TTS_READ_ALOUD));
  snprintf(APP_STATE.pendingAlertBody, sizeof(APP_STATE.pendingAlertBody), "%s", text.c_str());
  APP_STATE.pendingAlertGoHomeOnBack.store(false, std::memory_order_relaxed);
  APP_STATE.hasPendingAlert.store(true, std::memory_order_release);
}

// Opens a session at the displayed page.
void EpubReaderActivity::startReadAloud() {
  readaloud::Error error = readaloud::Error::None;
  {
    RenderLock lock(*this);
    const readaloud::ReadAloudReader::Context view = readAloudView(false);
    if (!epub || !view.section) return;
    readAloudAskedSpine = readAloudAskedPage = -1;
    std::vector<readaloud::Word> firstPage;
    if (const auto loaded = section->loadPage(view.page)) readaloud::collectPageWords(*loaded, firstPage);
    error = readAloud.prepare(*epub, firstPage);
    if (error == readaloud::Error::None) error = readAloud.start(epub, view, view.page);
    if (error == readaloud::Error::None) automaticPageTurnActive = false;  // the speech turns the pages
  }
  if (error != readaloud::Error::None) showReadAloudError(error);
  requestUpdate();
}

// The drawer's first read aloud row: start, pause or resume.
void EpubReaderActivity::toggleReadAloud() {
  if (!readAloud.active()) {
    startReadAloud();
  } else if (READ_ALOUD.isPaused()) {
    READ_ALOUD.resume();
  } else {
    READ_ALOUD.pause();
  }
  requestUpdate();
}

void EpubReaderActivity::stopReadAloud() {
  {
    RenderLock lock(*this);
    readAloud.stop();
    readAloudHighlightDeferred = false;
  }
  requestUpdate();  // paints the page without the highlight
}

// The settings changed the voice or the speed: begin again at the top of the page being read. A user who had browsed
// away keeps their page, and a paused session stays paused.
void EpubReaderActivity::restartReadAloud() {
  readaloud::Error error = readaloud::Error::None;
  {
    RenderLock lock(*this);
    if (!readAloud.active()) return;
    uint16_t spine = 0;
    int page = 0;
    const bool havePosition = readAloud.readingPosition(spine, page);
    const bool wasFollowing = readAloud.following();
    const bool wasPaused = READ_ALOUD.isPaused();
    readAloud.stop();
    const readaloud::ReadAloudReader::Context view = readAloudView(false);
    if (!epub || !view.section) return;
    readAloudAskedSpine = readAloudAskedPage = -1;
    const int from = havePosition && spine == view.spine && page < static_cast<int>(view.section->pageCount)
                         ? page
                         : view.page;
    std::vector<readaloud::Word> firstPage;
    if (const auto loaded = section->loadPage(from)) readaloud::collectPageWords(*loaded, firstPage);
    error = readAloud.prepare(*epub, firstPage);
    if (error == readaloud::Error::None) error = readAloud.start(epub, view, from);
    if (error == readaloud::Error::None) {
      if (!wasFollowing) readAloud.stopFollowing();
      if (wasPaused) READ_ALOUD.pause();
    }
  }
  if (error != readaloud::Error::None) showReadAloudError(error);
  requestUpdate();
}

// "Go to reading position": the view returns to the sentence being read and follows it again.
void EpubReaderActivity::goToReadingPosition() {
  {
    RenderLock lock(*this);
    if (!moveToReadingPosition()) return;
  }
  requestUpdate();
}

bool EpubReaderActivity::moveToReadingPosition() {
  uint16_t spine = 0;
  int page = 0;
  if (!readAloud.active() || !readAloud.readingPosition(spine, page)) return false;
  recordCurrentPageReadingTime("read_aloud", /*deferStorage=*/true);
  if (section && !activeFootnotePreview && spine == currentSpineIndex && page < static_cast<int>(section->pageCount)) {
    section->currentPage = page;
    readAloud.resumeFollowing(spine, page);
  } else {
    clearFootnotePreviewState();
    currentSpineIndex = spine;
    nextPageNumber = page;
    section.reset();
    readAloud.resumeFollowing(spine, -1);  // the page it lands on is learned in the next tick
  }
  return true;
}

// ---------------------------------------------------------------------------
// Read aloud with the screen off (ReadAloudPower.h, ReadAloudScreenOff.h)

namespace readaloud {

bool screenOff() {
  const auto* book = readAloudBook.load();
  return book && book->readAloudScreenOff();
}

bool keepsAwake() {
  const auto* book = readAloudBook.load();
  return book && book->readAloudKeepsAwake();
}

bool claimPowerPress(const CrossPointSettings::SHORT_PWRBTN action) {
  auto* book = readAloudBook.load();
  return book && book->claimReadAloudPowerPress(action);
}

void endScreenOffForDesk() {
  if (auto* book = readAloudBook.load()) book->endReadAloudScreenOffForDesk();
}

void endScreenOffForSleep(const bool pageStays) {
  if (auto* book = readAloudBook.load()) book->endReadAloudScreenOffForSleep(pageStays);
}

}  // namespace readaloud

bool EpubReaderActivity::readAloudKeepsAwake() const {
  return readAloudScreen.off() && readAloud.active() && READ_ALOUD.isActive() && !READ_ALOUD.isPaused() &&
         readAloudGap.speaking(millis());
}

bool EpubReaderActivity::claimReadAloudPowerPress(const CrossPointSettings::SHORT_PWRBTN action) {
  const bool onPage = activityManager.isCurrentActivity(this);
  readaloud::PowerPress press;
  press.screenOff = readAloudScreen.off();
  press.meansSleep = action == CrossPointSettings::SHORT_PWRBTN::SLEEP ||
                     action == CrossPointSettings::SHORT_PWRBTN::SLEEP_ONLY ||
                     (action == CrossPointSettings::SHORT_PWRBTN::IGNORE && onPage &&
                      !quickActionsPopup.isActive());  // in a menu it is Confirm
  press.sessionOpen = readAloud.active() && READ_ALOUD.isActive();
  press.paused = READ_ALOUD.isPaused();
  press.speaking = READ_ALOUD.isSynthesizingOrPlaying() || readAloudGap.speaking(millis());
  switch (readaloud::onPowerPress(press)) {
    case readaloud::PowerAction::Pass:
      return false;
    case readaloud::PowerAction::TurnOn:
      setReadAloudScreenOff(false);
      return true;
    case readaloud::PowerAction::TurnOff:
      break;
  }
  // Under a menu or the settings only the reader itself can load the next chapter: those screens close first, as the
  // Home/Reader shortcut closes them. A press while the screen is changing anyway does nothing.
  if (!onPage && !activityManager.returnToBook(this)) return true;
  setReadAloudScreenOff(true);
  return true;
}

void EpubReaderActivity::takeLightForScreenOff() {
  if (readAloudScreen.takeLight(Frontlight.present() && Frontlight.isOn())) Frontlight.setOn(false);
}

// Main loop. It does not wait for the render lock (a chapter may be building): the light follows at once (after the
// screens over the page have closed), the panel with the next render.
void EpubReaderActivity::setReadAloudScreenOff(const bool off) {
  if (off == readAloudScreen.off()) return;
  LOG_INF("TTS", "Screen %s", off ? "off, reading goes on" : "on");
  if (off) {
    readAloudScreen.turnOff();
    if (activityManager.isCurrentActivity(this)) takeLightForScreenOff();
    if (quickActionsPopup.isActive()) quickActionsPopup.dismiss(mappedInput, [] {});
    automaticPageTurnActive = false;
    clearPendingManualPageTurns(/*requestRecoveryRedraw=*/false);
    readAloudHighlightDeferred = false;
    readAloudHighlightPaint = false;
  } else {
    if (readAloudScreen.turnOn()) Frontlight.setOn(true);
    halTiltSensor.clearPendingEvents();
  }
  if (activityManager.isCurrentActivity(this)) requestUpdate();  // else the return to the page draws
}

// loop() with the screen off: what the voice and the saved state need, and no input (Power is main.cpp's). What would
// open a screen of its own (prompts, toasts) waits until the page shows again.
void EpubReaderActivity::screenOffLoop() {
  takeLightForScreenOff();
  if (!epub) return;
  halTiltSensor.clearPendingEvents();
  syncStatsTrackingState();
  if (pendingTtfRenderRelayout) {
    relayoutAfterTtfRenderChange();
    requestUpdate();
  }
  if (tickBackgroundBuild()) return;
  readAloudTick(/*covered=*/false);
  checkpointReadingStatsWhenIdle();
}

// The end of a render with the screen off, in place of drawing the page: its reading time and place count as if it
// showed. Caller holds RenderLock.
void EpubReaderActivity::settleScreenOffPage(const uint16_t viewportWidth, const uint16_t viewportHeight) {
  if (section->pageCount == 0 || section->currentPage < 0 || section->currentPage >= section->pageCount) return;
  lastRenderCompleteMs = millis();
  if (!activeFootnotePreview) {
    pluginEvents.rendered(static_cast<int>(getCurrentBookProgressPercent() * 100));
    // Zero after a move: the new page's time starts. Otherwise this is the same page again (a battery update).
    if (pageShownAtMs == 0UL) {
      pageShownAtMs = millis();
      startDailyReadingInterval();
    }
  }
  savePlaceAndPrepareNext(viewportWidth, viewportHeight);
}

// Caller holds RenderLock. Drawn once, with a clean refresh: nothing replaces it until the screen is on again.
void EpubReaderActivity::drawScreenOffLock() {
  if (!epub || !renderer.hasFrameBuffer()) return;
  const ink::Theme& t = inkTheme(renderer);
  renderer.setRenderMode(GfxRenderer::BW);
  renderer.clearScreen();
  renderModeToastRegionSaved = false;  // the page pixels it holds are not on the panel any more
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int mark = ink::mm(t, 9.0f);
  int y = renderer.getScreenHeight() / 6;
  ink::brandMark(renderer, renderer.getScreenWidth() / 2, y + mark / 2, mark);
  y += mark + 2 * t.gap;
  y = ink::overline(renderer, t, x, y, tr(STR_TTS_READ_ALOUD));
  y += t.gap / 2;
  for (const auto& line : renderer.wrappedText(t.title.id, epub->getTitle().c_str(), w, 3, t.title.style)) {
    ink::text(renderer, t.title, x, y, line.c_str());
    y += renderer.getLineHeight(t.title.id);
  }
  if (!epub->getAuthor().empty()) {
    ink::textFit(renderer, t.secondary, x, y, epub->getAuthor().c_str(), w);
    y += renderer.getLineHeight(t.secondary.id);
  }
  y += t.gap;
  const std::string chapter = currentChapterTitle();
  for (const auto& line : renderer.wrappedText(t.body.id, chapter.c_str(), w, 2)) {
    ink::text(renderer, t.body, x, y, line.c_str());
    y += renderer.getLineHeight(t.body.id);
  }
  y += 2 * t.gap;
  for (const auto& line : renderer.wrappedText(t.secondary.id, tr(STR_TTS_SCREEN_OFF_HINT), w, 3)) {
    ink::text(renderer, t.secondary, x, y, line.c_str());
    y += renderer.getLineHeight(t.secondary.id);
  }
  renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}

// The sleep screens may keep the reader's page (Quick Resume, Page Overlay): put it back into the frame buffer, which
// holds the lock screen or a chapter build's leftovers.
void EpubReaderActivity::endReadAloudScreenOffForSleep(const bool pageStays) {
  if (!readAloudScreen.off()) return;
  RenderLock lock(*this);
  (void)readAloudScreen.turnOn();  // the light stays out; the wake lights it by its setting, which never changed
  if (!restoreCurrentPageBufferAfterSilentIndex()) renderer.clearScreen(ReaderUtils::readerBackgroundColor());
  if (pageStays) renderer.displayBuffer(HalDisplay::HALF_REFRESH);
}

void EpubReaderActivity::openReadAloudSettings() {
  const uint8_t voice = SETTINGS.readAloudVoice;
  const uint8_t size = SETTINGS.readAloudVoiceSize;
  const uint8_t speed = SETTINGS.readAloudSpeed;
  // Reading goes on under the settings. A new voice or speed restarts it once the page shows again.
  startActivityForResult(std::make_unique<ReadAloudSettingsActivity>(renderer, mappedInput),
                         [this, voice, size, speed](const ActivityResult&) {
                           const bool changed = SETTINGS.readAloudVoice != voice ||
                                                SETTINGS.readAloudVoiceSize != size ||
                                                SETTINGS.readAloudSpeed != speed;
                           if (changed && readAloud.active()) readAloudRestartPending = true;
                           requestUpdate();
                         });
}

// Marks the words of the sentence being read: an underline under each line it covers, or a shade behind them.
// Drawn where the clipping highlights are, in the black and white pass.
void EpubReaderActivity::drawReadAloudHighlight(const Page& page, const int fontId, const int orientedMarginTop,
                                                const int orientedMarginLeft) const {
  const auto& mark = readAloud.highlight();
  const auto style = static_cast<readaloud::HighlightStyle>(SETTINGS.readAloudHighlight);
  if (!readAloud.active() || !mark.valid || style == readaloud::HighlightStyle::Off ||
      mark.spine != currentSpineIndex || activeFootnotePreview || renderer.getRenderMode() != GfxRenderer::BW) {
    return;
  }
  const auto marked = [&mark](const TextBlock& block, const size_t i) {
    const auto range = block.wordSourceRange(static_cast<uint16_t>(i));
    return range.valid() && range.start < mark.end && range.end > mark.start;
  };
  const auto paint = [&](const int x, const int y, const int width, const int height) {
    const int right = std::min(x + width, renderer.getScreenWidth());
    const int bottom = std::min(y + height, renderer.getScreenHeight());
    if (style == readaloud::HighlightStyle::Underline) {
      constexpr int UNDERLINE_HEIGHT = 2;
      renderer.fillRect(x, bottom - UNDERLINE_HEIGHT, right - x, UNDERLINE_HEIGHT, true);
      return;
    }
    // Ink dots only, as the clipping marker: painting the gaps white would erase the text around them.
    const bool dark = style == readaloud::HighlightStyle::ShadeDark;
    for (int py = std::max(0, y); py < bottom; ++py) {
      if (!dark && (py & 1)) continue;
      for (int px = std::max(0, x) + (dark ? (py & 1) : 0); px < right; px += 2) {
        if (dark || !(px & 1)) renderer.drawPixel(px, py);
      }
    }
  };

  forEachVisiblePageWord(page, [&](const uint16_t, const PageTextLine& line, const TextBlock& block, const size_t i) {
    if (i >= block.wordCount() || !marked(block, i)) return true;
    const auto wordIndex = static_cast<uint16_t>(i);
    const char* wordText = block.visibleWordText(wordIndex);
    const int lineFontId = block.wordFontId(renderer, fontId, wordIndex);
    const auto textStyle = static_cast<EpdFontFamily::Style>(block.wordStyle(wordIndex) & ~EpdFontFamily::UNDERLINE);
    const int skipX = hasEmSpacePrefix(wordText) ? renderer.getTextAdvanceX(lineFontId, "\xe2\x80\x83", textStyle) : 0;
    const PageWordGeometry geometry = pageWordGeometry(renderer, fontId, line, block, wordIndex);
    const int wordX = orientedMarginLeft + line.xPos + geometry.xOffset + skipX;
    const auto band = ClippingHighlightGeometry::lineBand(
        orientedMarginTop + line.yPos - block.getBlockStyle().ruledTextOffset,
        SETTINGS.ruledLines && line.lineHeight ? line.lineHeight : block.maxLineHeight(renderer, fontId),
        line.lineHeight, SETTINGS.lineHeightPercent);
    int wordW = geometry.width - skipX;
    // Across the space to the next marked word on the line, so the line reads as one mark.
    if (wordIndex + 1 < block.wordCount() && marked(block, wordIndex + 1u)) {
      const auto nextIndex = static_cast<uint16_t>(wordIndex + 1);
      const PageWordGeometry next = pageWordGeometry(renderer, fontId, line, block, nextIndex);
      const int nextX = orientedMarginLeft + line.xPos + next.xOffset;
      if (nextX > wordX + wordW) wordW = nextX - wordX;
    }
    if (wordW <= 0) return true;
    const bool clipped = line.clipWidth > 0 && line.clipHeight > 0;
    if (clipped) {
      renderer.beginTextClip(orientedMarginLeft + line.clipX, orientedMarginTop + line.clipY, line.clipWidth,
                             line.clipHeight);
    }
    paint(wordX, band.y, wordW, band.height);
    if (clipped) renderer.endTextClip();
    return true;
  });
}
#endif  // CROSSINK_TTS
