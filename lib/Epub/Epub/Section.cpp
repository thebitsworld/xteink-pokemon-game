#include "Section.h"

#include <Arduino.h>
#include <BufferedFile.h>
#include <FontCacheManager.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <InflateStream.h>
#include <LanguageFontFormat.h>
#include <Logging.h>
#include <Memory.h>
#include <MemoryBudget.h>
#include <PrintSerialization.h>
#include <Serialization.h>

#include "Epub/ReferencePageNavigation.h"
#include "Epub/css/CssParser.h"
#include "Page.h"
#include "SectionPageIndexSerialization.h"
#include "StagedChapter.h"
#include "hyphenation/Hyphenator.h"
#include "parsers/ChapterHtmlSlimParser.h"

void (*SectionLayoutHooks::onStart)() = nullptr;
void (*SectionLayoutHooks::onEnd)() = nullptr;

namespace {

// Brackets one layout call with SectionLayoutHooks.
struct LayoutHookScope {
  LayoutHookScope() {
    if (SectionLayoutHooks::onStart) SectionLayoutHooks::onStart();
  }
  ~LayoutHookScope() {
    if (SectionLayoutHooks::onEnd) SectionLayoutHooks::onEnd();
  }
  LayoutHookScope(const LayoutHookScope&) = delete;
  LayoutHookScope& operator=(const LayoutHookScope&) = delete;
};

// A chapter being unpacked for startBuild() stops at the next block once the build is cancelled.
class CancellablePrint final : public Print {
 public:
  CancellablePrint(Print& target, const SectionBuildOptions& options) : target_(target), options_(options) {}
  size_t write(const uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t* buffer, const size_t size) override {
    return options_.isCancellationRequested() ? 0 : target_.write(buffer, size);
  }

 private:
  Print& target_;
  const SectionBuildOptions& options_;
};

constexpr uint32_t SECTION_CACHE_MAGIC = 0x535843FF;  // bytes: 0xFF, "CXS"
// v62: Text blocks persist source whitespace semantics for font-preview reflow.
// This changes their serialized payload, so full and suspended section caches
// must rebuild together.
// v63: Paragraph base direction excludes direction changes from inline elements.
// v66: Internal EPUB links preserve CSS superscript/subscript positioning.
// v75: HTML hidden attributes suppress content in all reading modes.
// v76: Paragraphs without source CSS indentation no longer receive a synthetic indent.
// v77: Ordered lists, marker suppression, and list-container insets affect page layout.
// v78: Inline CSS padding affects dialogue and other styled text positions.
// v79: Hangul word boundaries and line-end splits change cached page positions.
// v80: Small EPUB images can share text lines, changing cached page positions.
// v81: HTML and body text indents now inherit into descendant blocks.
// v82: Scalable headings and blocks serialize point size and line height.
// v83: Nested blocks inherit bold and italic styles, changing glyphs and wrapping.
// v84 (2.0.0 RC): normalize development revisions 84-103 into one release bump.
// Publisher decorations/fonts, spacing, hyphenation identity, GIFs, and reference
// text offsets change both the payload and generated layout.
// Keep the post-RC development revisions so cached layouts rebuild on upgrade.
// v104: Spend chapter-wrapper closing spacing before the following paragraph.
// v105: Keep CSS active below 48 KiB free heap; rebuild previously unstyled pages.
// v106: Persist per-word source ranges for stable clipping anchors.
// v107: Lay out chapter heading groups with their publisher spacing and alignment.
// v108: Runtime outline advances defer rounding until pixel placement.
// v109: Recognize oversized opening spans as drop caps, including nested styles.
// v110: Image-backed thematic breaks retain a visible fallback rule.
// v111: Smaller body declarations retain the reader-selected font size.
// v112: Reserve clearance below descenders on ruled pages.
// v113: Ruled text shares a font baseline across ordinary prose rows.
// v114: Lower ruled text by a pixel while preserving descender clearance.
// v115: Center the main letter body between rules independently of descenders.
// v118: Block spans affect pagination and word sizes carry inline paint flags.
// This fork: 160 / 0xA1, values no CrossInk build has written (its full versions reached 125 and its
// partial ones run 0xC1-0xFE), so upstream caches and this fork's earlier 85 / 0xC6 both rebuild.
// The payload is upstream's v118.
// 161 / 0xA2: a hanging indent stays inside the block's inset (143), so cached chapters lay out again.
// 163 / 0xB3: positive kerning within words of SD-card fonts counts in the layout (207), and drawn image
// descriptions no longer count in the text positions but are listed at the end of the file (208). Both
// numbers share one byte, so neither may be a number the other one had: 161 was the partial 0xA1 before, and 162 the
// partial 0xA2. Go on in step and they stay apart.
// 164 / 0xB4: anchors name the page their own text is on, also inside long paragraphs (231).
// 165 / 0xB5: notes are listed on the page of their number (246), no blank line begins a page (247), and the names of
// <a name> are link targets.
// 166 / 0xB6: hyphenated paragraphs choose their line breaks together (264).
constexpr uint8_t SECTION_FILE_VERSION = 166;
// Suspended incremental build: valid pages plus LUTs and a parse-watermark trailer.
// Change this with layout or payload changes so stale partial pages cannot resume
// under a different layout contract.
constexpr uint8_t SECTION_FILE_PARTIAL_VERSION = 0xB6;
constexpr uint32_t HEADER_SIZE =
    sizeof(bool) + 4 * sizeof(uint32_t) + sizeof(PublisherFonts) + sizeof(SECTION_CACHE_MAGIC) + sizeof(uint8_t) +
    sizeof(int) + sizeof(float) + sizeof(bool) + sizeof(bool) + sizeof(uint8_t) + sizeof(uint16_t) + sizeof(uint16_t) +
    sizeof(bool) + sizeof(uint32_t) + sizeof(bool) + sizeof(uint8_t) + sizeof(bool) + sizeof(bool) + sizeof(uint8_t) +
    sizeof(int8_t) + sizeof(uint8_t) + sizeof(uint16_t) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
    sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t);
constexpr size_t SECTION_HTML_STREAM_CHUNK_SIZE = 8192;
// One staging buffer per build (not per page) turns a page's hundreds of 1-4
// byte field writes into a handful of SD writes. Larger fields (a long line's
// text arena) bypass it; a failed allocation falls back to direct writes.
constexpr size_t PAGE_WRITE_BUFFER_SIZE = 1024;
constexpr size_t LOW_MEMORY_SECTION_HTML_STREAM_CHUNK_SIZE = 1024;

uint32_t wordLayoutIdentity(const ReaderRenderSpec& spec, const std::string& language) {
  uint32_t identity = spec.hyphenationEnabled ? Hyphenator::patternIdentity(language) : 0u;
  // Headings without hyphenation (171): only books laid out that way rebuild, so the file version stays.
  if (spec.hyphenationEnabled && spec.wholeHeadings) identity ^= 0x4EAD1171u;
  // Auto-fit line spacing (242): the cache holds the moved lines, so only books read that way rebuild.
  if (spec.autoFitLineSpacing) identity ^= 0x41554C33u;
#if CROSSINK_SCALABLE_FONTS
  // Cached drop caps store their source font size and the width reserved for wrapping.
  if (spec.embeddedStyle && spec.renderMode != EpubRenderMode::Light) identity ^= 0xD40C4401u;
#else
  // Bitmap enlargement changes word wrapping and ruled-row heights.
  if (spec.renderMode != EpubRenderMode::Light) identity ^= 0x21A7D4B3u;
#endif
  // A language pack's script font fills letters the built-in faces lack (PLAN 200): other glyph widths.
  identity ^= language_font::activeIdentity();
#if CROSSINK_INK_LARGE_FONTS
  // The Plus reads with its 1-bit UI faces since PLAN 185 (other widths than the 2-bit Noto Sans): rebuild once.
  identity ^= 0x0B1E7185u;
#endif
  return identity;
}

void prepareSectionZipInflate(GfxRenderer& renderer, const int fontId) {
  if (ESP.getMaxAllocHeap() < InflateStream::requiredInternalStorageSize(true) && renderer.isSdCardFont(fontId)) {
    renderer.releaseSdCardFontForLowMemory(fontId);
  }
}

size_t sectionHtmlStreamChunkSize(const bool preview) {
  if (preview) {
    return LOW_MEMORY_SECTION_HTML_STREAM_CHUNK_SIZE;
  }

  const uint32_t maxAlloc = ESP.getMaxAllocHeap();
  const size_t largeStreamBudget =
      InflateStream::requiredInternalStorageSize(true) + (2U * SECTION_HTML_STREAM_CHUNK_SIZE);
  if (maxAlloc < largeStreamBudget) {
    LOG_DBG("SCT", "Using low-memory HTML stream chunk (maxAlloc=%u)", maxAlloc);
    return LOW_MEMORY_SECTION_HTML_STREAM_CHUNK_SIZE;
  }
  return SECTION_HTML_STREAM_CHUNK_SIZE;
}

// Each FAT directory holds at most 32 chapter numbers (plus their layout variants).
std::string chapterDirectory(const Epub& epub, const char* root, int spine) {
  return epub.getCachePath() + root + "/" + std::to_string(spine / 32);
}

std::string sectionBackupPath(const std::string& filePath) { return filePath + ".bak"; }

void recoverSectionCacheBackup(const std::string& filePath) {
  const std::string backupPath = sectionBackupPath(filePath);
  if (!Storage.exists(backupPath.c_str())) return;

  if (Storage.exists(filePath.c_str())) {
    Storage.remove(backupPath.c_str());
    return;
  }

  if (Storage.rename(backupPath.c_str(), filePath.c_str())) {
    LOG_INF("SCT", "Recovered section cache backup: %s", filePath.c_str());
  } else {
    LOG_ERR("SCT", "Failed to recover section cache backup: %s", filePath.c_str());
  }
}

bool promoteSectionCache(const std::string& tmpPath, const std::string& filePath) {
  recoverSectionCacheBackup(filePath);
  if (!Storage.exists(filePath.c_str())) {
    return Storage.rename(tmpPath.c_str(), filePath.c_str());
  }

  const std::string backupPath = sectionBackupPath(filePath);
  if (!Storage.rename(filePath.c_str(), backupPath.c_str())) {
    LOG_ERR("SCT", "Failed to preserve old section cache before replacement");
    return false;
  }
  if (Storage.rename(tmpPath.c_str(), filePath.c_str())) {
    Storage.remove(backupPath.c_str());
    return true;
  }

  LOG_ERR("SCT", "Failed to promote section cache; restoring previous cache");
  if (!Storage.rename(backupPath.c_str(), filePath.c_str())) {
    LOG_ERR("SCT", "Failed to restore section cache backup");
  }
  return false;
}
}  // namespace

Section::Section(const std::shared_ptr<Epub>& epub, const int spineIndex, GfxRenderer& renderer,
                 const char* cacheSuffix)
    : Section(*epub, spineIndex, renderer, cacheSuffix) {
  epubOwner = epub;
}

Section::Section(Epub& epub, const int spineIndex, GfxRenderer& renderer, const char* cacheSuffix)
    : epub(&epub),
      spineIndex(spineIndex),
      renderer(renderer),
      filePath(chapterDirectory(epub, "/layout", spineIndex) + "/" + std::to_string(spineIndex) +
               (cacheSuffix ? cacheSuffix : "") + ".bin") {
  recoverSectionCacheBackup(filePath);
}

Section::BuildContext::BuildContext() = default;
Section::BuildContext::~BuildContext() = default;

// Suspend any in-progress build so every section.reset() / navigation / sleep path
// persists the pages already laid out as a partial .bin instead of discarding them
// (no-op once a build has completed or never started).
Section::~Section() { suspendBuild(); }

uint32_t Section::onPageComplete(std::unique_ptr<Page> page) {
  if (publisherFontsEnabled_) {
    publisherFontFaces_ = renderer.bookFontUsage();
    publisherLoadedFaces_ = renderer.bookFontLoaded();
    publisherFaceSignature_ = renderer.bookFontSignature(publisherFontFaces_);
  }
  if (!ensureBuildFileOpen()) {
    LOG_ERR("SCT", "File not open for writing page %d", builtPageCount_);
    return 0;
  }
  if (!page) {
    LOG_ERR("SCT", "Cannot write null page %d", pageCount);
    return 0;
  }

  const uint32_t position = file.position();
  // Scan the page before serializing it so image-only and mixed pages can be
  // protected from the later XHTML byte-density projection without changing
  // the serialized page payload.
  const uint16_t imageUnits = page->imageEstimateUnits(imageEstimateViewportWidth_, imageEstimateViewportHeight_);
  // Stage the page's many small field writes in RAM and hand SD a few large
  // writes instead; the bytes written to the file are unchanged.
  uint8_t* const stage = build_ ? build_->pageWriteBuffer.get() : fullBuildPageWriteBuffer_;
  serialization::BufferedFilePrint out(file, stage, PAGE_WRITE_BUFFER_SIZE);
  if (!page->serialize(out) || !out.commit()) {
    LOG_ERR("SCT", "Failed to serialize page %d", builtPageCount_);
    return 0;
  }

  protectedImageUnits_ += imageUnits;
  builtPageCount_++;
  // pageCount is the pages available to read: a rebuild over a partial only raises it
  // once it has laid out more pages than the partial already covers.
  if (builtPageCount_ > pageCount) {
    pageCount = builtPageCount_;
  }
  return position;
}

bool Section::ensureBuildFileOpen() {
  if (file) {
    return true;
  }
  const std::string& tmpSectionPath =
      build_ && !build_->tmpSectionPath.empty() ? build_->tmpSectionPath : activeBuildTmpSectionPath_;
  if (tmpSectionPath.empty()) {
    return false;
  }
  file = Storage.open(tmpSectionPath.c_str(), O_RDWR);
  if (!file) {
    LOG_ERR("SCT", "Failed to reopen section temp file");
    return false;
  }
  if (!file.seek(file.size())) {
    LOG_ERR("SCT", "Failed to seek section temp file");
    file.close();
    return false;
  }
  return true;
}

void Section::releaseBuildFile() {
  if (!build_) {
    return;
  }
  if (file) {
    file.flush();
    if (!file.sync()) {
      LOG_ERR("SCT", "Failed to sync incremental section temp file before release");
    }
    if (!file.close()) {
      LOG_ERR("SCT", "Failed to close incremental section temp file before progress save");
    }
  }
  if (build_->parser) {
    build_->parser->releaseInputFile();
  }
  if (build_->cssParser) build_->cssParser->releaseCacheFile();
}

#if CROSSINK_SCALABLE_FONTS
uint32_t Section::publisherBodyFontFamily() {
  // The incremental parser may own this HTML reader. Release it before probing;
  // it resumes from its saved offset on the next build step.
  releaseBuildFile();
  auto* css = epub->getCssParser();
  if (!css) return 0;
  const bool ownsCss = !build_ || !build_->cssParser;
  if (ownsCss && !css->loadFromCache()) {
    LOG_ERR("SCT", "Cannot load CSS for publisher body font");
    css->clear();
    return 0;
  }
#if CROSSINK_STAGED_CHAPTERS
  // The probe reads the chapter's first part, as it would the whole file.
  if (auto* chapter = build_ ? build_->stagedChapter.get() : nullptr) {
    chapter->extend(std::min(chapter->total(), ChapterHtmlSlimParser::BODY_FONT_PROBE_BYTES));
  }
#endif
  const std::string path = build_ ? build_->parsePath : htmlCachePath();
  const auto family = ChapterHtmlSlimParser::publisherBodyFontFamily(path, *css);
  css->releaseCacheFile();
  if (ownsCss) css->clear();
  return family;
}
#endif

bool Section::writePublisherFontState() {
  return file.seek(HEADER_SIZE - sizeof(uint32_t) * 9 - sizeof(pageCount)) &&
         serialization::tryWritePod(file, publisherFontFaces_) &&
         serialization::tryWritePod(file, publisherFaceSignature_) &&
         serialization::tryWritePod(file, publisherLoadedFaces_);
}

bool Section::writeSectionFileHeader(const ReaderRenderSpec& spec) {
  baseLayoutSignature_ = readerRenderSpecSignature(spec);
  publisherFontsEnabled_ = spec.publisherFonts != PublisherFonts::Off;
  publisherFontFaces_ = publisherFaceSignature_ = publisherLoadedFaces_ = 0;
  if (!file) {
    LOG_DBG("SCT", "File not open for writing header");
    return false;
  }
  static_assert(
      HEADER_SIZE == sizeof(spec.ruled) + 4 * sizeof(uint32_t) + sizeof(PublisherFonts) + sizeof(SECTION_CACHE_MAGIC) +
                         sizeof(SECTION_FILE_VERSION) + sizeof(spec.fontId) + sizeof(spec.lineCompression) +
                         sizeof(spec.extraParagraphSpacing) + sizeof(spec.paragraphIndentation) +
                         sizeof(spec.paragraphAlignment) + sizeof(spec.viewportWidth) + sizeof(spec.viewportHeight) +
                         sizeof(spec.hyphenationEnabled) + sizeof(uint32_t) + sizeof(spec.embeddedStyle) +
                         sizeof(spec.imageRendering) + sizeof(spec.focusReadingEnabled) +
                         sizeof(spec.guideReadingEnabled) + sizeof(spec.wordSpacing) + sizeof(spec.characterSpacing) +
                         sizeof(uint8_t) + sizeof(pageCount) + sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t) +
                         sizeof(uint32_t) + sizeof(uint32_t) + sizeof(uint32_t),
      "Header size mismatch");
  return serialization::tryWritePod(file, SECTION_CACHE_MAGIC) &&
         serialization::tryWritePod(file, SECTION_FILE_VERSION) && serialization::tryWritePod(file, spec.fontId) &&
         serialization::tryWritePod(file, spec.lineCompression) &&
         serialization::tryWritePod(file, spec.extraParagraphSpacing) &&
         serialization::tryWritePod(file, spec.paragraphIndentation) &&
         serialization::tryWritePod(file, spec.paragraphAlignment) &&
         serialization::tryWritePod(file, spec.viewportWidth) &&
         serialization::tryWritePod(file, spec.viewportHeight) &&
         serialization::tryWritePod(file, spec.hyphenationEnabled) &&
         serialization::tryWritePod(file, wordLayoutIdentity(spec, epub->getLanguage())) &&
         serialization::tryWritePod(file, spec.embeddedStyle) &&
         serialization::tryWritePod(file, spec.imageRendering) &&
         serialization::tryWritePod(file, spec.focusReadingEnabled) &&
         serialization::tryWritePod(file, spec.guideReadingEnabled) && serialization::tryWritePod(file, spec.ruled) &&
         serialization::tryWritePod(file, spec.wordSpacing) &&
         serialization::tryWritePod(file, spec.characterSpacing) &&
         serialization::tryWritePod(file, static_cast<uint8_t>(spec.renderMode)) &&
         serialization::tryWritePod(file, spec.publisherFonts) &&
         serialization::tryWritePod(file, spec.publisherFontSignature) &&
         serialization::tryWritePod(file, publisherFontFaces_) &&
         serialization::tryWritePod(file, publisherFaceSignature_) &&
         serialization::tryWritePod(file, publisherLoadedFaces_) &&
         serialization::tryWritePod(file,
                                    pageCount) &&  // Placeholder for page count (will be initially 0, patched later)
         serialization::tryWritePod(file, static_cast<uint32_t>(0)) &&  // Protected image units (patched later)
         serialization::tryWritePod(file, static_cast<uint32_t>(0)) &&  // Placeholder for LUT offset (patched later)
         serialization::tryWritePod(file,
                                    static_cast<uint32_t>(0)) &&  // Placeholder for anchor map offset (patched later)
         serialization::tryWritePod(
             file,
             static_cast<uint32_t>(0)) &&  // Placeholder for paragraph LUT offset (patched later)
         serialization::tryWritePod(file, static_cast<uint32_t>(0)) &&  // li LUT offset
         serialization::tryWritePod(file, static_cast<uint32_t>(0));    // visible text LUT offset
}

// At the very end of the file: count, then the fields of each span.
bool Section::writeImageTextSpans(const ImageTextSpans& spans) {
  if (!serialization::tryWritePod(file, static_cast<uint16_t>(spans.size()))) return false;
  for (size_t i = 0; i < spans.size(); ++i) {
    if (!serialization::tryWritePod(file, spans[i].visibleOffset) ||
        !serialization::tryWritePod(file, spans[i].sourceOffset) ||
        !serialization::tryWritePod(file, spans[i].visibleLength) ||
        !serialization::tryWritePod(file, spans[i].sourceLength) ||
        !serialization::tryWritePod(file, static_cast<uint8_t>(spans[i].drawn))) {
      return false;
    }
  }
  return true;
}

bool Section::readImageTextSpans(const uint16_t pages, const bool filePartial) {
  imageTextSpans_.clear();
  uint32_t lutOffset = 0;
  if (!file.seek(HEADER_SIZE - sizeof(uint32_t)) || !serialization::tryReadPod(file, lutOffset) ||
      lutOffset < HEADER_SIZE) {
    return false;
  }
  // Past the two page tables, the reference text length and a partial's watermark.
  const uint32_t values = 2U * static_cast<uint32_t>(pages) + (filePartial ? 3U : 1U);
  const uint64_t position = static_cast<uint64_t>(lutOffset) + values * sizeof(uint32_t);
  uint16_t count = 0;
  if (position + sizeof(count) > file.size() || !file.seek(position) || !serialization::tryReadPod(file, count) ||
      count > ImageTextSpans::MAX_SPANS) {
    return false;
  }
  for (uint16_t i = 0; i < count; ++i) {
    ImageTextSpan span;
    uint8_t drawn = 0;
    if (!serialization::tryReadPod(file, span.visibleOffset) || !serialization::tryReadPod(file, span.sourceOffset) ||
        !serialization::tryReadPod(file, span.visibleLength) || !serialization::tryReadPod(file, span.sourceLength) ||
        !serialization::tryReadPod(file, drawn)) {
      imageTextSpans_.clear();
      return false;
    }
    span.drawn = drawn != 0;
    imageTextSpans_.add(span);
  }
  return true;
}

const ImageTextSpans& Section::imageTextSpans() const {
  // While a build catches up with a partial file, the one that got further knows more.
  if (build_ && build_->parser && build_->parser->getImageTextSpans().size() >= imageTextSpans_.size()) {
    return build_->parser->getImageTextSpans();
  }
  return imageTextSpans_;
}

bool Section::loadSectionFile(const ReaderRenderSpec& spec) {
  dropPrefetchedPage();
  if (!Storage.openFileForRead("SCT", filePath, file)) {
    return false;
  }

  // Match parameters
  bool filePartial = false;
  {
    uint32_t magic;
    if (!serialization::tryReadPod(file, magic)) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: could not read cache magic");
      clearCache();
      return false;
    }
    if (magic != SECTION_CACHE_MAGIC) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: cache magic mismatch");
      clearCache();
      return false;
    }

    uint8_t version;
    if (!serialization::tryReadPod(file, version)) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: could not read version");
      clearCache();
      return false;
    }
    if (version != SECTION_FILE_VERSION && version != SECTION_FILE_PARTIAL_VERSION) {
      // Explicit close() required: member variable persists beyond function scope
      file.close();
      LOG_ERR("SCT", "Deserialization failed: Unknown version %u", version);
      clearCache();
      return false;
    }
    filePartial = (version == SECTION_FILE_PARTIAL_VERSION);

    int fileFontId;
    uint16_t fileViewportWidth, fileViewportHeight;
    float fileLineCompression;
    bool fileExtraParagraphSpacing;
    uint8_t fileParagraphIndentation;
    uint8_t fileParagraphAlignment;
    bool fileHyphenationEnabled;
    uint32_t fileWordLayoutIdentity;
    bool fileEmbeddedStyle;
    uint8_t fileImageRendering;
    bool fileFocusReadingEnabled;
    bool fileGuideReadingEnabled;
    bool fileRuled;
    uint8_t fileWordSpacing;
    int8_t fileCharacterSpacing;
    uint8_t fileRenderMode;
    PublisherFonts filePublisherFonts;
    uint32_t filePublisherFontSignature;
    if (!serialization::tryReadPod(file, fileFontId) || !serialization::tryReadPod(file, fileLineCompression) ||
        !serialization::tryReadPod(file, fileExtraParagraphSpacing) ||
        !serialization::tryReadPod(file, fileParagraphIndentation) ||
        !serialization::tryReadPod(file, fileParagraphAlignment) ||
        !serialization::tryReadPod(file, fileViewportWidth) || !serialization::tryReadPod(file, fileViewportHeight) ||
        !serialization::tryReadPod(file, fileHyphenationEnabled) ||
        !serialization::tryReadPod(file, fileWordLayoutIdentity) ||
        !serialization::tryReadPod(file, fileEmbeddedStyle) || !serialization::tryReadPod(file, fileImageRendering) ||
        !serialization::tryReadPod(file, fileFocusReadingEnabled) ||
        !serialization::tryReadPod(file, fileGuideReadingEnabled) || !serialization::tryReadPod(file, fileRuled) ||
        !serialization::tryReadPod(file, fileWordSpacing) || !serialization::tryReadPod(file, fileCharacterSpacing) ||
        !serialization::tryReadPod(file, fileRenderMode) || !serialization::tryReadPod(file, filePublisherFonts) ||
        !serialization::tryReadPod(file, filePublisherFontSignature)) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: truncated section header");
      clearCache();
      return false;
    }

    if (spec.fontId != fileFontId || spec.lineCompression != fileLineCompression ||
        spec.extraParagraphSpacing != fileExtraParagraphSpacing ||
        spec.paragraphIndentation != fileParagraphIndentation || spec.paragraphAlignment != fileParagraphAlignment ||
        spec.viewportWidth != fileViewportWidth || spec.viewportHeight != fileViewportHeight ||
        spec.hyphenationEnabled != fileHyphenationEnabled ||
        fileWordLayoutIdentity != wordLayoutIdentity(spec, epub->getLanguage()) ||
        spec.embeddedStyle != fileEmbeddedStyle || spec.imageRendering != fileImageRendering ||
        spec.focusReadingEnabled != fileFocusReadingEnabled || spec.guideReadingEnabled != fileGuideReadingEnabled ||
        spec.ruled != fileRuled || spec.wordSpacing != fileWordSpacing ||
        spec.characterSpacing != fileCharacterSpacing || static_cast<uint8_t>(spec.renderMode) != fileRenderMode ||
        spec.publisherFonts != filePublisherFonts || spec.publisherFontSignature != filePublisherFontSignature) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: Parameters do not match");
      clearCache();
      return false;
    }
  }

  uint32_t requiredFaces = 0, faceSignature = 0, loadedFaces = 0;
  if (!serialization::tryReadPod(file, requiredFaces) || !serialization::tryReadPod(file, faceSignature) ||
      !serialization::tryReadPod(file, loadedFaces) ||
      !renderer.restoreBookFonts(requiredFaces, loadedFaces, faceSignature)) {
    file.close();
    LOG_ERR("SCT", "Publisher font availability changed");
    clearCache();
    return false;
  }

  baseLayoutSignature_ = readerRenderSpecSignature(spec);
  publisherFontFaces_ = requiredFaces;
  publisherFaceSignature_ = faceSignature;
  publisherLoadedFaces_ = loadedFaces;

  if (!serialization::tryReadPod(file, pageCount)) {
    file.close();
    LOG_ERR("SCT", "Deserialization failed: missing page count");
    clearCache();
    return false;
  }
  if (!serialization::tryReadPod(file, partialProtectedImageUnits_)) {
    file.close();
    LOG_ERR("SCT", "Deserialization failed: missing protected image units");
    clearCache();
    pageCount = 0;
    return false;
  }

  if (filePartial) {
    // A partial's pageCount is the watermark of a suspended build. Read the watermark
    // trailer (appended after the page-start visible-text LUT) so estimatedTotalPages can extrapolate.
    uint32_t visibleTextLutOffset = 0;
    if (!file.seek(HEADER_SIZE - sizeof(uint32_t)) || !serialization::tryReadPod(file, visibleTextLutOffset)) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: missing partial trailer offset");
      clearCache();
      pageCount = 0;
      return false;
    }
    const uint64_t trailerOffset =
        static_cast<uint64_t>(visibleTextLutOffset) + (2U * static_cast<uint32_t>(pageCount) + 1U) * sizeof(uint32_t);
    const bool trailerValid =
        pageCount > 0 && visibleTextLutOffset >= HEADER_SIZE && trailerOffset + 2 * sizeof(uint32_t) <= file.size();
    if (!trailerValid) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: malformed partial section");
      clearCache();
      pageCount = 0;
      return false;
    }
    if (!file.seek(trailerOffset) || !serialization::tryReadPod(file, partialBytesConsumed_) ||
        !serialization::tryReadPod(file, partialTotalBytes_)) {
      file.close();
      LOG_ERR("SCT", "Deserialization failed: truncated partial trailer");
      clearCache();
      pageCount = 0;
      return false;
    }
    partial_ = true;
    partialPageCount_ = pageCount;
  } else {
    partial_ = false;
    partialPageCount_ = 0;
    protectedImageUnits_ = partialProtectedImageUnits_;
    partialProtectedImageUnits_ = 0;
    partialBytesConsumed_ = 0;
    partialTotalBytes_ = 0;
  }
  if (!readImageTextSpans(pageCount, filePartial)) {
    file.close();
    LOG_ERR("SCT", "Deserialization failed: malformed image text table");
    clearCache();
    partial_ = false;
    partialPageCount_ = 0;
    pageCount = 0;
    return false;
  }

  // Explicit close() required: member variable persists beyond function scope
  file.close();
  return true;
}

// Your updated class method (assuming you are using the 'SD' object, which is a wrapper for a specific filesystem)
bool Section::clearCache() const {
  const std::string tmpBin = binTmpPath();
  if (Storage.exists(tmpBin.c_str())) {
    Storage.remove(tmpBin.c_str());
  }
  const std::string backupPath = sectionBackupPath(filePath);
  if (Storage.exists(backupPath.c_str())) {
    Storage.remove(backupPath.c_str());
  }
  if (!Storage.exists(filePath.c_str())) {
    return true;
  }

  if (!Storage.remove(filePath.c_str())) {
    LOG_ERR("SCT", "Failed to clear cache");
    return false;
  }

  return true;
}

bool Section::createSectionFile(const ReaderRenderSpec& spec, const std::function<void()>& popupFn,
                                bool* imagesWereSuppressed, bool* layoutAbortedForLowMemory,
                                const SectionBuildOptions buildOptions) {
  dropPrefetchedPage();
  const LayoutHookScope layoutHook;
  const int fontId = spec.fontId;
  const float lineCompression = spec.lineCompression;
  const bool extraParagraphSpacing = spec.extraParagraphSpacing;
  const uint8_t paragraphIndentation = spec.paragraphIndentation;
  const uint8_t paragraphAlignment = spec.paragraphAlignment;
  const uint16_t viewportWidth = spec.viewportWidth;
  const uint16_t viewportHeight = spec.viewportHeight;
  const bool hyphenationEnabled = spec.hyphenationEnabled;
  const bool embeddedStyle = spec.embeddedStyle;
  const uint8_t imageRendering = spec.imageRendering;
  const bool focusReadingEnabled = spec.focusReadingEnabled;
  const bool guideReadingEnabled = spec.guideReadingEnabled;
  const uint8_t wordSpacing = spec.wordSpacing;
  const EpubRenderMode renderMode = spec.renderMode;
  const auto localPath = epub->getSpineItem(spineIndex).href;
  const auto htmlDir = chapterDirectory(*epub, "/content", spineIndex);
  const auto htmlPath = htmlDir + "/" + std::to_string(spineIndex) + ".html";
  const auto tmpHtmlPath = htmlDir + "/.tmp_" + std::to_string(spineIndex) + ".html";
  const auto tmpSectionPath = filePath + ".tmp";
  activeBuildTmpSectionPath_ = tmpSectionPath;
  struct ClearActiveBuildTmpPath {
    std::string& path;
    ~ClearActiveBuildTmpPath() { path.clear(); }
  } clearActiveBuildTmpPath{activeBuildTmpSectionPath_};
  pageCount = 0;
  builtPageCount_ = 0;
  imageEstimateViewportHeight_ = viewportHeight;
  imageEstimateViewportWidth_ = viewportWidth;
  protectedImageUnits_ = 0;
  if (layoutAbortedForLowMemory) *layoutAbortedForLowMemory = false;
  if (buildOptions.cancellationObserved) *buildOptions.cancellationObserved = false;
  const auto cancelBuild = [&buildOptions]() {
    if (!buildOptions.isCancellationRequested()) {
      return false;
    }
    if (buildOptions.cancellationObserved) {
      *buildOptions.cancellationObserved = true;
    }
    return true;
  };
  const bool effectiveFocusReadingEnabled = focusReadingEnabled;
  const bool effectiveGuideReadingEnabled = guideReadingEnabled;
  LOG_DBG("SCT",
          "Create section start: spine=%d mode=%u preview=%u viewport=%ux%u image=%u focus=%u guide=%u free=%u "
          "maxAlloc=%u",
          spineIndex, static_cast<unsigned>(renderMode), buildOptions.isPreview() ? 1U : 0U, viewportWidth,
          viewportHeight, imageRendering, effectiveFocusReadingEnabled, effectiveGuideReadingEnabled, ESP.getFreeHeap(),
          ESP.getMaxAllocHeap());
  MemoryBudget::logEpubHeapPools("section build start");

  // Create cache directory if it doesn't exist
  {
    const auto sectionsDir = chapterDirectory(*epub, "/layout", spineIndex);
    Storage.mkdir(sectionsDir.c_str());
  }

  // Reuse the previously unzipped HTML if we already have it. The unzipped HTML is keyed only on the
  // book (it lives in the per-book cache dir), not on render settings, so it survives the invalidation
  // that wipes the layout (.bin) caches when font/margin/orientation change -- rebuilds then skip zip
  // inflation entirely. It's promoted by an atomic rename as soon as the inflate succeeds (below), so
  // even a window-only giant spine -- whose .bin never finalizes -- still caches its HTML, letting a
  // reopen skip the multi-second inflate. If htmlPath exists it is known-complete.
  const bool reusedHtml = Storage.exists(htmlPath.c_str());
  bool htmlCached = reusedHtml;
  const auto cleanupTempHtml = [&]() {
    if (!htmlCached && Storage.exists(tmpHtmlPath.c_str())) {
      Storage.remove(tmpHtmlPath.c_str());
    }
  };
  if (cancelBuild()) {
    LOG_DBG("SCT", "Section build cancelled before HTML inflate: spine=%d", spineIndex);
    return false;
  }
  if (!reusedHtml) {
    Storage.mkdir(htmlDir.c_str());

    // Retry logic for SD card timing issues
    bool streamed = false;
    uint32_t fileSize = 0;
    for (int attempt = 0; attempt < 3 && !streamed; attempt++) {
      if (attempt > 0) {
        LOG_DBG("SCT", "Retrying stream (attempt %d)...", attempt + 1);
        delay(50);  // Brief delay before retry
      }

      // Remove any incomplete file from previous attempt before retrying
      if (Storage.exists(tmpHtmlPath.c_str())) {
        Storage.remove(tmpHtmlPath.c_str());
      }

      HalFile tmpHtml;
      if (!Storage.openFileForWrite("SCT", tmpHtmlPath, tmpHtml)) {
        continue;
      }
      const size_t htmlStreamChunkSize = sectionHtmlStreamChunkSize(buildOptions.isPreview());
      prepareSectionZipInflate(renderer, fontId);
      streamed = epub->readItemContentsToStream(localPath, tmpHtml, htmlStreamChunkSize);
      fileSize = tmpHtml.size();
      // Explicitly close() file before calling Storage.remove()
      tmpHtml.close();

      // If streaming failed, remove the incomplete file immediately
      if (!streamed && Storage.exists(tmpHtmlPath.c_str())) {
        Storage.remove(tmpHtmlPath.c_str());
        LOG_DBG("SCT", "Removed incomplete temp file after failed attempt");
      }
    }

    if (!streamed) {
      LOG_ERR("SCT", "Failed to stream item contents to temp file after retries");
      return false;
    }

    // Promote to the persistent HTML cache immediately -- the inflate is complete and the bytes are
    // valid regardless of whether the layout build finishes, so reopening (even a window-only spine
    // that never finalizes its .bin) skips re-inflation. If the rename fails we just parse the temp.
    if (Storage.rename(tmpHtmlPath.c_str(), htmlPath.c_str())) {
      htmlCached = true;
    } else {
      LOG_DBG("SCT", "Failed to promote HTML cache; parsing from temp");
    }
  }
  const std::string& parsePath = htmlCached ? htmlPath : tmpHtmlPath;

  if (cancelBuild()) {
    LOG_DBG("SCT", "Section build cancelled after HTML inflate: spine=%d", spineIndex);
    cleanupTempHtml();
    return false;
  }

  if (Storage.exists(tmpSectionPath.c_str())) {
    Storage.remove(tmpSectionPath.c_str());
  }

  if (!Storage.openFileForWrite("SCT", tmpSectionPath, file)) {
    cleanupTempHtml();
    return false;
  }
  ReaderRenderSpec effectiveSpec = spec;
  effectiveSpec.focusReadingEnabled = effectiveFocusReadingEnabled;
  effectiveSpec.guideReadingEnabled = effectiveGuideReadingEnabled;
  if (!writeSectionFileHeader(effectiveSpec)) {
    LOG_ERR("SCT", "Failed to write section header");
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    cleanupTempHtml();
    return false;
  }
  SectionPageIndex pageIndex;
  bool pageCompletionFailed = false;

  // Derive the content base directory and image cache path prefix for the parser
  size_t lastSlash = localPath.find_last_of('/');
  std::string contentBase = (lastSlash != std::string::npos) ? localPath.substr(0, lastSlash + 1) : "";
  std::string imageBasePath = epub->getCachePath() + "/img_" + std::to_string(spineIndex) + "_";

  CssParser* cssParser = nullptr;
  if (embeddedStyle) {
    cssParser = epub->getCssParser();
    if (cssParser) {
      const auto cssHeapBefore = MemoryBudget::snapshot();
      const bool cssLoaded = cssParser->loadFromCache();
      const auto cssHeapAfter = MemoryBudget::snapshot();
      LOG_DBG("SCT", "CSS cache load: ok=%u partial=%u rules=%u free=%u->%u delta=%d maxAlloc=%u->%u delta=%d",
              cssLoaded ? 1U : 0U, cssParser->isCachePartial() ? 1U : 0U, static_cast<unsigned>(cssParser->ruleCount()),
              cssHeapBefore.freeHeap, cssHeapAfter.freeHeap,
              static_cast<int32_t>(cssHeapAfter.freeHeap) - static_cast<int32_t>(cssHeapBefore.freeHeap),
              cssHeapBefore.maxAllocHeap, cssHeapAfter.maxAllocHeap,
              static_cast<int32_t>(cssHeapAfter.maxAllocHeap) - static_cast<int32_t>(cssHeapBefore.maxAllocHeap));
      if (!cssLoaded) {
        LOG_ERR("SCT", "Failed to load CSS from cache");
      }
    }
  }

  // Collect TOC anchors for this spine so the parser can insert page breaks at chapter boundaries
  std::vector<std::string> tocAnchors;
  const int startTocIndex = buildOptions.isPreview() ? -1 : epub->getTocIndexForSpineIndex(spineIndex);
  if (startTocIndex >= 0) {
    for (int i = startTocIndex; i < epub->getTocItemsCount(); i++) {
      auto entry = epub->getTocItem(i);
      if (entry.spineIndex != spineIndex) break;
      if (!entry.anchor.empty()) {
        tocAnchors.push_back(std::move(entry.anchor));
      }
    }
  }

  auto pageWriteBuffer = makeUniqueNoThrow<uint8_t[]>(PAGE_WRITE_BUFFER_SIZE);
  if (!pageWriteBuffer) LOG_ERR("SCT", "Page write buffer alloc failed; writing pages unstaged");
  fullBuildPageWriteBuffer_ = pageWriteBuffer.get();
  // Clear the borrowed pointer on every return path, before the buffer is freed.
  struct ClearPageWriteBuffer {
    uint8_t*& buffer;
    ~ClearPageWriteBuffer() { buffer = nullptr; }
  } clearPageWriteBuffer{fullBuildPageWriteBuffer_};

  auto* layoutFontCache = renderer.getFontCacheManager();
  if (layoutFontCache) layoutFontCache->beginSdLayoutKerning(fontId);
  const ScopedCleanup releaseLayoutKerning{[layoutFontCache] {
    if (layoutFontCache) layoutFontCache->releaseSdLayoutKerning();
  }};
  ChapterHtmlSlimParser visitor(
      *epub, parsePath, renderer, fontId, lineCompression, extraParagraphSpacing, paragraphIndentation,
      paragraphAlignment, viewportWidth, viewportHeight, hyphenationEnabled, effectiveFocusReadingEnabled,
      effectiveGuideReadingEnabled, wordSpacing,
      [this, &pageIndex, &pageCompletionFailed, layoutAbortedForLowMemory, buildOptions](
          std::unique_ptr<Page> page, const uint16_t paragraphIndex, const uint16_t listItemIndex,
          const uint32_t visibleTextOffset, const uint32_t referenceTextOffset) {
        if (pageCompletionFailed) {
          return;
        }
        const auto prepareResult = pageIndex.prepareAppend();
        if (prepareResult == SectionPageIndex::PrepareResult::EntryLimit) {
          LOG_ERR("SCT", "Section page count exceeded cache format limit");
          pageCompletionFailed = true;
          return;
        }
        if (prepareResult == SectionPageIndex::PrepareResult::AllocationFailure) {
          LOG_ERR("SCT", "Failed to allocate section page index storage at %u entries",
                  static_cast<unsigned>(pageIndex.size()));
          if (layoutAbortedForLowMemory) *layoutAbortedForLowMemory = true;
          pageCompletionFailed = true;
          return;
        }
        if (buildOptions.referenceUnitsAreCharacters && buildOptions.resolvedReferencePage &&
            referenceTextOffset <= buildOptions.referenceUnitOffset) {
          *buildOptions.resolvedReferencePage = static_cast<uint16_t>(pageIndex.size());
        }
        const uint32_t fileOffset = this->onPageComplete(std::move(page));
        if (fileOffset == 0) {
          pageCompletionFailed = true;
          return;
        }
        pageIndex.appendPrepared({fileOffset, paragraphIndex, listItemIndex, visibleTextOffset, referenceTextOffset});
      },
      embeddedStyle, contentBase, imageBasePath, imageRendering, std::move(tocAnchors), popupFn, cssParser, renderMode,
      buildOptions.isPreview() ? std::string(buildOptions.previewAnchor) : std::string{}, buildOptions.previewMaxPages,
      true, spec.characterSpacing);
  Hyphenator::setPreferredLanguage(epub->getLanguage());
  bool cancelled = false;
  bool success = false;
  if (cancelBuild()) {
    cancelled = true;
  } else {
    visitor.setRuled(spec.ruled);
    visitor.setAutoFitLineSpacing(spec.autoFitLineSpacing);
    visitor.setWholeHeadings(spec.wholeHeadings);
    visitor.setPublisherFonts(spec.publisherFonts);
    success = visitor.beginParse();
  }
  while (success && !cancelled) {
    if (cancelBuild()) {
      visitor.abortParse();
      cancelled = true;
      break;
    }
    if (buildOptions.onBuildCheckpoint) buildOptions.onBuildCheckpoint();
    const auto status = visitor.parseStep();
    if (status == ChapterHtmlSlimParser::ParseStatus::Error) {
      visitor.abortParse();
      success = false;
      break;
    }
    if (status == ChapterHtmlSlimParser::ParseStatus::Done) {
      if (cancelBuild()) {
        visitor.abortParse();
        cancelled = true;
      } else {
        success = visitor.finishParse();
      }
      break;
    }
  }
  LOG_DBG("SCT", "Parser done: spine=%d success=%u pages=%u free=%u maxAlloc=%u", spineIndex, success, pageCount,
          ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  if (cssParser) cssParser->releaseCacheFile();

  if (imagesWereSuppressed) *imagesWereSuppressed = visitor.wasLowMemoryFallbackTriggered();
  if (layoutAbortedForLowMemory) {
    *layoutAbortedForLowMemory = *layoutAbortedForLowMemory || visitor.wasLowMemoryAbortTriggered();
  }

  if (!htmlCached) {
    if (success || pageCompletionFailed) {
      // Promote the freshly unzipped HTML to the persistent cache so future rebuilds (e.g. after a
      // settings change invalidates the layout caches) can skip zip inflation. If promotion fails,
      // drop the temp file; the section build can still continue from the already-open source.
      if (!Storage.rename(tmpHtmlPath.c_str(), htmlPath.c_str())) {
        LOG_DBG("SCT", "Failed to promote HTML cache, removing temp");
        Storage.remove(tmpHtmlPath.c_str());
      }
    } else {
      // Parse failed on a freshly unzipped file -- discard it rather than caching a bad source.
      Storage.remove(tmpHtmlPath.c_str());
    }
  }

  if (!success || pageCompletionFailed || cancelled) {
    if (cancelled) {
      LOG_DBG("SCT", "Section build cancelled during parse: spine=%d", spineIndex);
    } else {
      LOG_ERR("SCT", "Failed to parse XML and build pages");
    }
    // Explicitly close() file before calling Storage.remove()
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    if (cssParser) {
      cssParser->clear();
    }
    return false;
  }

  if (buildOptions.resolvedReferencePage && buildOptions.referenceUnitCount > 0 &&
      !buildOptions.referenceUnitsAreCharacters) {
    *buildOptions.resolvedReferencePage = EpubNavigation::resolveReferenceTargetToRenderedPage(
        buildOptions.referenceUnitOffset, buildOptions.referenceUnitCount, visitor.getVisibleTextLength(), pageIndex);
  }

  const auto& anchors = visitor.getAnchors();
  SectionPageIndexOffsets pageIndexOffsets;
  const bool wrotePageIndex = writeSectionPageIndex(
      file, pageIndex,
      [&anchors](FsFile& output) {
        if (!serialization::tryWritePod(output, static_cast<uint16_t>(anchors.size()))) return false;
        for (const auto& [anchor, page] : anchors) {
          if (!serialization::tryWriteString(output, anchor) || !serialization::tryWritePod(output, page)) return false;
        }
        return true;
      },
      pageIndexOffsets);
  if (!wrotePageIndex || !serialization::tryWritePod(file, visitor.getReferenceTextLength()) ||
      !writeImageTextSpans(visitor.getImageTextSpans())) {
    LOG_ERR("SCT", "Failed to write section page index");
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    return false;
  }

  // Patch header with final pageCount and all cache lookup-table offsets.
  if (!writePublisherFontState() || !serialization::tryWritePod(file, pageCount) ||
      !serialization::tryWritePod(file, protectedImageUnits_) ||
      !serialization::tryWritePod(file, pageIndexOffsets.page) ||
      !serialization::tryWritePod(file, pageIndexOffsets.anchorMap) ||
      !serialization::tryWritePod(file, pageIndexOffsets.paragraph) ||
      !serialization::tryWritePod(file, pageIndexOffsets.listItem) ||
      !serialization::tryWritePod(file, pageIndexOffsets.visibleText) || !file.sync()) {
    LOG_ERR("SCT", "Failed to finalize section cache");
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    if (cssParser) {
      cssParser->clear();
    }
    return false;
  }
  // Explicit close() required: member variable persists beyond function scope
  file.close();
  if (!promoteSectionCache(tmpSectionPath, filePath)) {
    LOG_ERR("SCT", "Failed to promote temp section cache into place");
    Storage.remove(tmpSectionPath.c_str());
    if (cssParser) {
      cssParser->clear();
    }
    return false;
  }
  if (cssParser) {
    cssParser->clear();
  }
  imageTextSpans_ = visitor.getImageTextSpans();
  partial_ = false;
  partialPageCount_ = 0;
  partialProtectedImageUnits_ = 0;
  return true;
}

bool Section::startBuild(const ReaderRenderSpec& spec, const SectionBuildOptions buildOptions,
                         const std::function<void()>& popupFn) {
  dropPrefetchedPage();
  const LayoutHookScope layoutHook;
  const int fontId = spec.fontId;
  const float lineCompression = spec.lineCompression;
  const bool extraParagraphSpacing = spec.extraParagraphSpacing;
  const uint8_t paragraphIndentation = spec.paragraphIndentation;
  const uint8_t paragraphAlignment = spec.paragraphAlignment;
  const uint16_t viewportWidth = spec.viewportWidth;
  const uint16_t viewportHeight = spec.viewportHeight;
  const bool hyphenationEnabled = spec.hyphenationEnabled;
  const bool embeddedStyle = spec.embeddedStyle;
  const uint8_t imageRendering = spec.imageRendering;
  const bool focusReadingEnabled = spec.focusReadingEnabled;
  const bool guideReadingEnabled = spec.guideReadingEnabled;
  const uint8_t wordSpacing = spec.wordSpacing;
  const EpubRenderMode renderMode = spec.renderMode;
  if (build_) {
    LOG_ERR("SCT", "startBuild called while a build is already active");
    return false;
  }

  // Reclaim rebuildable font data before CSS and layout allocate their
  // working buffers. Font objects remain registered and reload on demand.
  if (auto* fontCache = renderer.getFontCacheManager()) {
    fontCache->releaseSdFontCaches();
  }

  const auto localPath = epub->getSpineItem(spineIndex).href;
  const auto htmlDir = chapterDirectory(*epub, "/content", spineIndex);
  const auto htmlPath = htmlDir + "/" + std::to_string(spineIndex) + ".html";
  const auto tmpHtmlPath = htmlDir + "/.tmp_" + std::to_string(spineIndex) + ".html";
  const auto tmpSectionPath = binTmpPath();
  builtPageCount_ = 0;
  imageEstimateViewportHeight_ = viewportHeight;
  imageEstimateViewportWidth_ = viewportWidth;
  protectedImageUnits_ = 0;
  pageCount = partial_ ? partialPageCount_ : 0;
  buildComplete_ = false;
  lastImagesWereSuppressed_ = false;
  lastLayoutAbortedForLowMemory_ = false;

  if (Storage.exists(tmpSectionPath.c_str())) {
    Storage.remove(tmpSectionPath.c_str());
  }

  LOG_DBG("SCT",
          "Start incremental section build: spine=%d mode=%u preview=%u viewport=%ux%u image=%u focus=%u guide=%u "
          "free=%u maxAlloc=%u",
          spineIndex, static_cast<unsigned>(renderMode), buildOptions.isPreview() ? 1U : 0U, viewportWidth,
          viewportHeight, imageRendering, focusReadingEnabled, guideReadingEnabled, ESP.getFreeHeap(),
          ESP.getMaxAllocHeap());

  {
    const auto sectionsDir = chapterDirectory(*epub, "/layout", spineIndex);
    Storage.mkdir(sectionsDir.c_str());
  }

  const bool reusedHtml = Storage.exists(htmlPath.c_str());
  bool htmlCached = reusedHtml;
  const auto cleanupTempHtml = [&]() {
    if (!htmlCached && Storage.exists(tmpHtmlPath.c_str())) {
      Storage.remove(tmpHtmlPath.c_str());
    }
  };
#if CROSSINK_STAGED_CHAPTERS
  std::unique_ptr<StagedChapter> staged;
  if (buildOptions.stageChapter && !reusedHtml && !partial_ && !buildOptions.isPreview()) {
    Storage.mkdir(htmlDir.c_str());
    if (Storage.exists(tmpHtmlPath.c_str())) Storage.remove(tmpHtmlPath.c_str());
    staged = makeUniqueNoThrow<StagedChapter>(tmpHtmlPath);
    if (staged && (!epub->beginStagedChapter(localPath, staged->zip) || !staged->start())) {
      staged.reset();
      cleanupTempHtml();
    }
  }
  if (!reusedHtml && !staged) {
#else
  if (!reusedHtml) {
#endif
    Storage.mkdir(htmlDir.c_str());

    bool streamed = false;
    uint32_t fileSize = 0;
    for (int attempt = 0; attempt < 3 && !streamed; attempt++) {
      if (attempt > 0) {
        LOG_DBG("SCT", "Retrying stream (attempt %d)...", attempt + 1);
        delay(50);
      }
      if (Storage.exists(tmpHtmlPath.c_str())) {
        Storage.remove(tmpHtmlPath.c_str());
      }

      HalFile tmpHtml;
      if (!Storage.openFileForWrite("SCT", tmpHtmlPath, tmpHtml)) {
        continue;
      }
      const size_t htmlStreamChunkSize = sectionHtmlStreamChunkSize(buildOptions.isPreview());
      prepareSectionZipInflate(renderer, fontId);
      if (buildOptions.shouldCancel) {
        CancellablePrint cancellable(tmpHtml, buildOptions);
        streamed = epub->readItemContentsToStream(localPath, cancellable, htmlStreamChunkSize);
      } else {
        streamed = epub->readItemContentsToStream(localPath, tmpHtml, htmlStreamChunkSize);
      }
      fileSize = tmpHtml.size();
      tmpHtml.close();
      if (buildOptions.isCancellationRequested()) {
        if (buildOptions.cancellationObserved) *buildOptions.cancellationObserved = true;
        cleanupTempHtml();
        return false;
      }
      if (!streamed && Storage.exists(tmpHtmlPath.c_str())) {
        Storage.remove(tmpHtmlPath.c_str());
      }
    }

    if (!streamed) {
      LOG_ERR("SCT", "Failed to stream item contents to temp file after retries");
      return false;
    }
    if (Storage.rename(tmpHtmlPath.c_str(), htmlPath.c_str())) {
      htmlCached = true;
    } else {
      LOG_DBG("SCT", "Failed to promote HTML cache; parsing from temp");
    }
  }

  if (!Storage.openFileForWrite("SCT", tmpSectionPath, file)) {
    cleanupTempHtml();
    return false;
  }
  if (!writeSectionFileHeader(spec)) {
    LOG_ERR("SCT", "Failed to write section header");
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    cleanupTempHtml();
    return false;
  }

  auto ctx = makeUniqueNoThrow<BuildContext>();
  if (!ctx) {
    LOG_ERR("SCT", "Failed to allocate section build context");
    lastLayoutAbortedForLowMemory_ = true;
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    cleanupTempHtml();
    return false;
  }
  ctx->pageWriteBuffer = makeUniqueNoThrow<uint8_t[]>(PAGE_WRITE_BUFFER_SIZE);
  if (!ctx->pageWriteBuffer) LOG_ERR("SCT", "Page write buffer alloc failed; writing pages unstaged");
  ctx->reusedHtml = htmlCached;
  ctx->htmlPath = htmlPath;
  ctx->tmpHtmlPath = tmpHtmlPath;
  ctx->tmpSectionPath = tmpSectionPath;
  ctx->parsePath = htmlCached ? htmlPath : tmpHtmlPath;
#if CROSSINK_STAGED_CHAPTERS
  ctx->stagedChapter = std::move(staged);
#endif

  const size_t lastSlash = localPath.find_last_of('/');
  ctx->contentBase = (lastSlash != std::string::npos) ? localPath.substr(0, lastSlash + 1) : "";
  ctx->imageBasePath = epub->getCachePath() + "/img_" + std::to_string(spineIndex) + "_";

  if (embeddedStyle) {
    ctx->cssParser = epub->getCssParser();
    if (ctx->cssParser) {
      const auto cssHeapBefore = MemoryBudget::snapshot();
      // An SD font needs the heap for its glyphs and widths. Without one, rules in RAM lay the chapter out faster.
      const bool cssLoaded = ctx->cssParser->loadFromCache(renderer.isSdCardFont(fontId)
                                                               ? CssParser::CacheLoadMode::PrioritizeLayoutHeap
                                                               : CssParser::CacheLoadMode::Automatic);
      const auto cssHeapAfter = MemoryBudget::snapshot();
      LOG_DBG("SCT", "CSS cache load: ok=%u partial=%u rules=%u free=%u->%u delta=%d maxAlloc=%u->%u delta=%d",
              cssLoaded ? 1U : 0U, ctx->cssParser->isCachePartial() ? 1U : 0U,
              static_cast<unsigned>(ctx->cssParser->ruleCount()), cssHeapBefore.freeHeap, cssHeapAfter.freeHeap,
              static_cast<int32_t>(cssHeapAfter.freeHeap) - static_cast<int32_t>(cssHeapBefore.freeHeap),
              cssHeapBefore.maxAllocHeap, cssHeapAfter.maxAllocHeap,
              static_cast<int32_t>(cssHeapAfter.maxAllocHeap) - static_cast<int32_t>(cssHeapBefore.maxAllocHeap));
      if (!cssLoaded) {
        LOG_ERR("SCT", "Failed to load CSS from cache");
      }
    }
  }
  // The body font probe of beginParse() looks rules up; the next build step may be a while away.
  const ScopedCleanup closeCss{[css = ctx->cssParser] {
    if (css) css->releaseCacheFile();
  }};

  std::vector<std::string> tocAnchors;
  const int startTocIndex = buildOptions.isPreview() ? -1 : epub->getTocIndexForSpineIndex(spineIndex);
  if (startTocIndex >= 0) {
    for (int i = startTocIndex; i < epub->getTocItemsCount(); i++) {
      auto entry = epub->getTocItem(i);
      if (entry.spineIndex != spineIndex) break;
      if (!entry.anchor.empty()) {
        tocAnchors.push_back(std::move(entry.anchor));
      }
    }
  }

  BuildContext* ctxPtr = ctx.get();
  ctx->parser = makeUniqueNoThrow<ChapterHtmlSlimParser>(
      *epub, ctxPtr->parsePath, renderer, fontId, lineCompression, extraParagraphSpacing, paragraphIndentation,
      paragraphAlignment, viewportWidth, viewportHeight, hyphenationEnabled, focusReadingEnabled, guideReadingEnabled,
      wordSpacing,
      [this, ctxPtr](std::unique_ptr<Page> page, const uint16_t paragraphIndex, const uint16_t listItemIndex,
                     const uint32_t visibleTextOffset, const uint32_t referenceTextOffset) {
        if (ctxPtr->pageCompletionFailed) {
          return;
        }
        const auto prepareResult = ctxPtr->pageIndex.prepareAppend();
        if (prepareResult == SectionPageIndex::PrepareResult::EntryLimit) {
          LOG_ERR("SCT", "Incremental section page count exceeded cache format limit");
          ctxPtr->pageCompletionFailed = true;
          return;
        }
        if (prepareResult == SectionPageIndex::PrepareResult::AllocationFailure) {
          LOG_ERR("SCT", "Failed to allocate incremental page index storage at %u entries",
                  static_cast<unsigned>(ctxPtr->pageIndex.size()));
          ctxPtr->pageCompletionFailed = true;
          lastLayoutAbortedForLowMemory_ = true;
          return;
        }
        const uint32_t fileOffset = this->onPageComplete(std::move(page));
        if (fileOffset == 0) {
          ctxPtr->pageCompletionFailed = true;
          return;
        }
        ctxPtr->pageIndex.appendPrepared(
            {fileOffset, paragraphIndex, listItemIndex, visibleTextOffset, referenceTextOffset});
      },
      embeddedStyle, ctxPtr->contentBase, ctxPtr->imageBasePath, imageRendering, std::move(tocAnchors), popupFn,
      ctxPtr->cssParser, renderMode, buildOptions.isPreview() ? std::string(buildOptions.previewAnchor) : std::string{},
      buildOptions.previewMaxPages, true, spec.characterSpacing);
  if (!ctx->parser) {
    LOG_ERR("SCT", "Failed to allocate section parser");
    lastLayoutAbortedForLowMemory_ = true;
    if (ctx->cssParser) ctx->cssParser->clear();
    file.close();
    Storage.remove(tmpSectionPath.c_str());
    cleanupTempHtml();
    return false;
  }

  Hyphenator::setPreferredLanguage(epub->getLanguage());
  build_ = std::move(ctx);
  if (auto* cache = renderer.getFontCacheManager()) cache->beginSdLayoutKerning(fontId);
  build_->parser->setRuled(spec.ruled);
  build_->parser->setAutoFitLineSpacing(spec.autoFitLineSpacing);
  build_->parser->setWholeHeadings(spec.wholeHeadings);
  build_->parser->setPublisherFonts(spec.publisherFonts);
  build_->parser->setDeferAdvancePrewarm(buildOptions.deferAdvancePrewarm);
#if CROSSINK_STAGED_CHAPTERS
  if (auto* chapter = build_->stagedChapter.get()) {
    build_->parser->setStagedInput(
        chapter->total(),
        [](void* context, const size_t wanted) { return static_cast<StagedChapter*>(context)->extend(wanted); },
        chapter);
    build_->parser->setDeferAdvancePrewarm(true);  // it reads the whole chapter: after the first page too
  }
#endif
  if (!build_->parser->beginParse()) {
    LOG_ERR("SCT", "Failed to begin incremental section parse");
    lastLayoutAbortedForLowMemory_ = build_->parser->wasLowMemoryAbortTriggered();
    if (lastLayoutAbortedForLowMemory_ && partial_) {
      suspendBuild();
    } else {
      abandonBuild();
    }
    return false;
  }
  build_->totalBytes = build_->parser->parseTotalBytes();
  return true;
}

bool Section::canStageChapter(const size_t bytes) {
#if !CROSSINK_STAGED_CHAPTERS
  (void)bytes;
  return false;
#elif defined(SIMULATOR)
  return bytes >= StagedChapter::MIN_CHAPTER_SIZE;
#else
  return bytes >= StagedChapter::MIN_CHAPTER_SIZE && psramHeapAvailable();
#endif
}

bool Section::stagedRestPending() const {
#if CROSSINK_STAGED_CHAPTERS
  const auto* chapter = build_ ? build_->stagedChapter.get() : nullptr;
  return chapter && !chapter->complete() && !chapter->failed();
#else
  return false;
#endif
}

bool Section::prewarmSomeMore() {
  if (!build_ || !build_->parser) return false;
#if CROSSINK_STAGED_CHAPTERS
  // The rest of the chapter comes first: until it is here nothing can be kept, and the prewarm reads all of it.
  if (auto* chapter = build_->stagedChapter.get(); chapter && !chapter->complete()) {
    build_->parser->releaseInputFile();
    return chapter->advance();  // a failure ends the build at the next layout step
  }
#endif
  return build_->parser->prewarmSectionAdvanceStep();
}

bool Section::buildSomeMore(const int maxPages) {
  const LayoutHookScope layoutHook;
  if (!build_ || !build_->parser) {
    LOG_ERR("SCT", "buildSomeMore called with no active build");
    return false;
  }
  // The Epub owns the CSS parser, so it outlives a build that ends in this call.
  const ScopedCleanup closeCss{[css = build_->cssParser] {
    if (css) css->releaseCacheFile();
  }};
  // Pace on pages laid out by THIS build, not pageCount: during a rebuild over a partial,
  // pageCount stays pinned at the partial's watermark until the build passes it, which
  // would otherwise turn one "small" chunk into a blocking rebuild of the whole watermark.
  const int startCount = builtPageCount_;
  for (;;) {
    const auto status = build_->parser->parseStep();
    lastImagesWereSuppressed_ = lastImagesWereSuppressed_ || build_->parser->wasLowMemoryFallbackTriggered();
    lastLayoutAbortedForLowMemory_ = lastLayoutAbortedForLowMemory_ || build_->parser->wasLowMemoryAbortTriggered();
    if (build_->pageCompletionFailed || status == ChapterHtmlSlimParser::ParseStatus::Error) {
      LOG_ERR("SCT", "Failed during incremental section build");
      // A low-memory replay over an existing partial may fail before rebuilding page 0.
      // Suspend in that case too so suspendBuild() keeps the older readable partial.
      if (lastLayoutAbortedForLowMemory_ && (builtPageCount_ > 0 || partial_)) {
        suspendBuild();
      } else {
        abandonBuild();
      }
      return false;
    }
    if (status == ChapterHtmlSlimParser::ParseStatus::Done) {
      return finalizeBuild();
    }
    // ParseStatus::More: yield once we've laid out the requested number of pages.
    if (maxPages > 0 && (builtPageCount_ - startCount) >= maxPages) {
      build_->bytesConsumed = build_->parser->parseBytesConsumed();
      return true;
    }
  }
}

std::string Section::htmlCachePath() const {
  return chapterDirectory(*epub, "/content", spineIndex) + "/" + std::to_string(spineIndex) + ".html";
}

bool Section::hasHtmlCache() const { return Storage.exists(htmlCachePath().c_str()); }

std::optional<AnchorTextPosition> Section::findUnindexedAnchor(const std::string& anchor) const {
  return findAnchorTextPosition(htmlCachePath(), anchor);
}

std::optional<uint16_t> Section::findAnchorDuringBuild(const std::string& anchor) const {
  if (!build_ || !build_->parser) return std::nullopt;
  for (const auto& [key, page] : build_->parser->getAnchors()) {
    // Not before its page is written: until then the page is unknown (UINT16_MAX) or may still end the chapter.
    if (key == anchor && page < builtPageCount_) return page;
  }
  return std::nullopt;
}

std::optional<uint16_t> Section::findAnchor(const std::string& anchor) const {
  if (const auto page = findAnchorDuringBuild(anchor)) {
    return page;
  }
  // Fall back to the on-disk anchor map: a finalized section, or a partial whose map
  // covers everything up to its watermark (nullopt past it -- build further and retry).
  return getPageForAnchor(anchor);
}

int Section::getTocIndexForPage(const int page) const {
  int selected = epub->getTocIndexForSpineIndex(spineIndex);
  int latestPage = -1;
  struct TocAnchor {
    size_t hash;
    int index;
  };
  // Bound scratch space to 512 bytes on C3; anchor text stays in the existing caches.
  constexpr size_t BATCH_SIZE = 64;
  auto targets = makeUniqueNoThrow<TocAnchor[]>(BATCH_SIZE);
  if (!targets) {
    LOG_ERR("SCT", "OOM: TOC anchor lookup");
    return selected;
  }
  FsFile anchorFile;
  const ScopedCleanup closeAnchors{[&anchorFile] { anchorFile.close(); }};
  uint16_t anchorCount = 0;
  std::optional<serialization::BufferedFileReader> anchorReader;
  uint32_t anchorStart = 0;
  if (openAnchorMap(anchorFile, anchorCount)) {
    anchorStart = anchorFile.position();
    // Reuse one 1 KB buffer across batches and interleaved TOC metadata reads.
    anchorReader.emplace(anchorFile, 1024);
  }
  std::string cachedAnchor;
  size_t count = 0;
  const auto considerAnchor = [&](const std::string& anchor, const uint16_t anchorPage, const bool fromDisk) {
    const size_t hash = std::hash<std::string>{}(anchor);
    for (size_t i = 0; i < count; ++i) {
      if (targets[i].hash != hash || epub->getTocItem(targets[i].index).anchor != anchor) continue;
      const int resolvedPage = fromDisk ? findAnchorDuringBuild(anchor).value_or(anchorPage) : anchorPage;
      if (resolvedPage <= page &&
          (resolvedPage > latestPage || (resolvedPage == latestPage && targets[i].index > selected))) {
        selected = targets[i].index;
        latestPage = resolvedPage;
      }
    }
  };
  const auto resolveBatch = [&]() {
    if (build_ && build_->parser) {
      for (const auto& [anchor, anchorPage] : build_->parser->getAnchors()) {
        considerAnchor(anchor, anchorPage, false);
      }
    }
    if (anchorReader && anchorReader->seek(anchorStart)) {
      for (uint16_t i = 0; i < anchorCount; ++i) {
        uint16_t anchorPage;
        uint32_t length = 0;
        if (anchorReader->read(&length, sizeof(length)) != sizeof(length) ||
            anchorReader->position() > anchorFile.size() || length > anchorFile.size() - anchorReader->position() ||
            length > 4096) {
          LOG_ERR("SCT", "Invalid TOC anchor record");
          break;
        }
        cachedAnchor.resize(length);
        if (anchorReader->read(cachedAnchor.data(), length) != length ||
            anchorReader->read(&anchorPage, sizeof(anchorPage)) != sizeof(anchorPage)) {
          LOG_ERR("SCT", "Truncated TOC anchor record");
          break;
        }
        considerAnchor(cachedAnchor, anchorPage, true);
      }
    }
    count = 0;
  };
  const int first = std::max(0, selected);
  for (int i = first; i < epub->getTocItemsCount(); ++i) {
    const auto item = epub->getTocItem(i);
    if (item.spineIndex != spineIndex) continue;
    if (item.anchor.empty()) {
      if (page >= 0 && latestPage <= 0) {
        selected = i;
        latestPage = 0;
      }
    } else {
      targets[count++] = {std::hash<std::string>{}(item.anchor), i};
      if (count == BATCH_SIZE) resolveBatch();
    }
  }
  if (count > 0) resolveBatch();
  return selected;
}

uint16_t Section::estimatedTotalPages() const {
  // Extrapolation from a suspended session's watermark trailer. A static snapshot, so no EMA
  // damping is needed. Also the best guess while a rebuild is running but hasn't laid out
  // enough pages yet to extrapolate from its own progress.
  const auto partialEstimate = [this]() -> uint16_t {
    if (!partial_ || partialBytesConsumed_ == 0 || partialTotalBytes_ <= partialBytesConsumed_) {
      return pageCount;
    }
    const uint32_t est = PageCountEstimator::estimate(partialPageCount_, partialProtectedImageUnits_,
                                                      partialTotalBytes_, partialBytesConsumed_);
    if (est <= pageCount) return pageCount;
    return static_cast<uint16_t>(est);
  };

  if (!build_) {
    return partial_ ? partialEstimate() : pageCount;  // partial -> extrapolate, finalized -> exact
  }
  const uint32_t consumed = build_->bytesConsumed;
  const uint32_t total = build_->totalBytes;
  if (builtPageCount_ == 0 || consumed == 0 || total <= consumed) return partialEstimate();

  // Raw extrapolation protects image units and scales only the non-image portion
  // by the fraction of XHTML still unparsed. This keeps image-heavy prefixes
  // from being multiplied by their byte size.
  const uint32_t raw = PageCountEstimator::estimate(builtPageCount_, protectedImageUnits_, total, consumed);

  // Damp that jitter with an exponential moving average. Step it once per build advance (keyed on
  // bytesConsumed) rather than per status-bar redraw, so the smoothing rate doesn't depend on how
  // often we repaint. As the build nears the end, consumed -> total and raw -> the built count, so
  // the average settles onto the true count (and finalizeBuild then returns the exact pageCount).
  constexpr float ALPHA = 0.25f;  // weight of each new sample; lower = steadier but slower to settle
  if (build_->smoothedEstimate <= 0) {
    build_->smoothedEstimate = static_cast<float>(raw);  // seed on the first estimate
  } else if (consumed != build_->smoothedAtConsumed) {
    build_->smoothedEstimate += ALPHA * (static_cast<float>(raw) - build_->smoothedEstimate);
  }
  build_->smoothedAtConsumed = consumed;

  const uint64_t est = static_cast<uint64_t>(build_->smoothedEstimate + 0.5f);
  if (est <= pageCount) return pageCount;  // never fewer than the pages already available
  return est > PageCountEstimator::kMaxPages ? PageCountEstimator::kMaxPages : static_cast<uint16_t>(est);
}

uint64_t Section::estimatedProtectedImageUnits() const {
  if (build_ && builtPageCount_ > 0) return protectedImageUnits_;
  if (partial_) return partialProtectedImageUnits_;
  return protectedImageUnits_;
}

uint64_t Section::estimatedNonImageProjectionUnits() const {
  const uint32_t physicalPages =
      build_ && builtPageCount_ > 0 ? builtPageCount_ : (partial_ ? partialPageCount_ : pageCount);
  const uint64_t imageUnits = estimatedProtectedImageUnits();
  const uint64_t knownNonImageUnits = PageCountEstimator::nonImageUnits(physicalPages, imageUnits);
  if (build_ && builtPageCount_ > 0) {
    return PageCountEstimator::projectNonImageUnits(knownNonImageUnits, build_->totalBytes, build_->bytesConsumed);
  }
  if (partial_) {
    return PageCountEstimator::projectNonImageUnits(knownNonImageUnits, partialTotalBytes_, partialBytesConsumed_);
  }
  return knownNonImageUnits;
}

// Write the LUTs and anchor map into the open tmp .bin, patch the header with the built
// page count and table offsets, stamp `version` as the commit point, then swap the tmp
// file over filePath. For SECTION_FILE_PARTIAL_VERSION a watermark trailer
// (bytesConsumed, totalBytes) is appended after the visible-text LUT so a later open can estimate
// the total page count. The parser must still be alive (anchors are read from it).
// On failure the tmp is removed and any pre-existing file at filePath is left intact.
bool Section::commitBuildFile(const uint8_t version, const uint32_t bytesConsumed, const uint32_t totalBytes) {
  const bool asPartial = (version == SECTION_FILE_PARTIAL_VERSION);

  const auto failCommit = [this]() {
    // Explicit close() required before remove (member variable, O_RDWR handle).
    file.close();
    if (build_ && !build_->tmpSectionPath.empty()) {
      Storage.remove(build_->tmpSectionPath.c_str());
    }
    return false;
  };

  if (!ensureBuildFileOpen()) {
    return failCommit();
  }

  const auto& anchors = build_->parser->getAnchors();
  SectionPageIndexOffsets pageIndexOffsets;
  const bool wrotePageIndex = writeSectionPageIndex(
      file, build_->pageIndex,
      [this, asPartial, &anchors](FsFile& output) {
        uint16_t anchorCount = 0;
        for (const auto& [anchor, page] : anchors) {
          if (!asPartial || page < builtPageCount_) anchorCount++;
        }
        if (!serialization::tryWritePod(output, anchorCount)) return false;
        for (const auto& [anchor, page] : anchors) {
          if (asPartial && page >= builtPageCount_) continue;
          if (!serialization::tryWriteString(output, anchor) || !serialization::tryWritePod(output, page)) return false;
        }
        return true;
      },
      pageIndexOffsets);
  if (!wrotePageIndex ||
      !serialization::tryWritePod(file, asPartial ? uint32_t{0} : build_->parser->getReferenceTextLength())) {
    LOG_ERR("SCT", "Failed to write section page index");
    return failCommit();
  }

  if (asPartial) {
    // Watermark trailer follows the page-start visible-text LUT.
    if (!serialization::tryWritePod(file, bytesConsumed) || !serialization::tryWritePod(file, totalBytes)) {
      return failCommit();
    }
  }
  if (!writeImageTextSpans(build_->parser->getImageTextSpans())) return failCommit();

  // Patch header with the built page count and section offsets...
  if (!writePublisherFontState() || !serialization::tryWritePod(file, builtPageCount_) ||
      !serialization::tryWritePod(file, protectedImageUnits_) ||
      !serialization::tryWritePod(file, pageIndexOffsets.page) ||
      !serialization::tryWritePod(file, pageIndexOffsets.anchorMap) ||
      !serialization::tryWritePod(file, pageIndexOffsets.paragraph) ||
      !serialization::tryWritePod(file, pageIndexOffsets.listItem) ||
      !serialization::tryWritePod(file, pageIndexOffsets.visibleText) || !file.seek(sizeof(SECTION_CACHE_MAGIC)) ||
      !serialization::tryWritePod(file, version) || !file.sync()) {
    LOG_ERR("SCT", "Failed to commit section cache");
    return failCommit();
  }
  // Explicit close() required: member variable persists beyond function scope
  file.close();

  // Keep the readable cache as a backup until the completed replacement is in
  // place. A reboot after the backup rename recovers it in the constructor.
  if (!promoteSectionCache(build_->tmpSectionPath, filePath)) {
    LOG_ERR("SCT", "Failed to move built section into place");
    Storage.remove(build_->tmpSectionPath.c_str());
    return false;
  }
  imageTextSpans_ = build_->parser->getImageTextSpans();
  return true;
}

bool Section::finalizeBuild() {
  if (!build_ || !build_->parser) {
    return false;
  }

  const bool success = build_->parser->finishParse();
  lastImagesWereSuppressed_ = lastImagesWereSuppressed_ || build_->parser->wasLowMemoryFallbackTriggered();
  lastLayoutAbortedForLowMemory_ = lastLayoutAbortedForLowMemory_ || build_->parser->wasLowMemoryAbortTriggered();
  if (!success || build_->pageCompletionFailed) {
    LOG_ERR("SCT", "Failed to finalize parser output");
    abandonBuild();
    return false;
  }
#if CROSSINK_STAGED_CHAPTERS
  // The layout may end before the file does (data after </html>): the kept copy must be the whole chapter.
  if (auto* chapter = build_->stagedChapter.get()) {
    if (!chapter->extend(chapter->total())) {
      abandonBuild();
      return false;
    }
    keepStagedHtml();
  }
#endif

  const bool committed = commitBuildFile(SECTION_FILE_VERSION, 0, 0);
  if (auto* cache = renderer.getFontCacheManager()) cache->releaseSdLayoutKerning();
  if (build_->cssParser) build_->cssParser->clear();
  if (!build_->reusedHtml && Storage.exists(build_->tmpHtmlPath.c_str())) {
    Storage.remove(build_->tmpHtmlPath.c_str());
  }
  build_.reset();
  if (!committed) {
    // The previous cache was retained/restored by promoteSectionCache(). Keep
    // its in-memory watermark too so this Section remains readable.
    pageCount = partial_ ? partialPageCount_ : 0;
    builtPageCount_ = 0;
    return false;
  }
  buildComplete_ = true;
  partial_ = false;
  partialPageCount_ = 0;
  partialProtectedImageUnits_ = 0;
  pageCount = builtPageCount_;
  return true;
}

#if CROSSINK_STAGED_CHAPTERS
void Section::keepStagedHtml() {
  if (Storage.rename(build_->tmpHtmlPath.c_str(), build_->htmlPath.c_str())) {
    build_->reusedHtml = true;
  } else {
    LOG_DBG("SCT", "Failed to promote staged HTML cache");
  }
}
#endif

void Section::suspendBuild() {
  if (!build_) return;
  if (auto* cache = renderer.getFontCacheManager()) cache->releaseSdLayoutKerning();

  // Only worth persisting if this build produced pages a pre-existing partial doesn't
  // already cover; otherwise keep the older (bigger) partial and just drop the tmp.
  bool worthKeeping = builtPageCount_ > 0 && (!partial_ || builtPageCount_ > partialPageCount_);
#if CROSSINK_STAGED_CHAPTERS
  // Pages of a chapter not unpacked to its end are not kept: its rest may turn out broken. The reader unpacks it
  // right after the first pages; only a layout stopped for low memory, whose pages stay on screen, waits for it here.
  if (auto* chapter = build_->stagedChapter.get()) {
    build_->parser->releaseInputFile();
    if (worthKeeping && lastLayoutAbortedForLowMemory_) chapter->extend(chapter->total());
    worthKeeping = worthKeeping && chapter->complete();
    if (chapter->complete()) keepStagedHtml();
  }
#endif

  bool committed = false;
  if (worthKeeping) {
    // Capture the parse watermark and commit before tearing the parser down (the anchor
    // map is read from it). The incomplete trailing page is intentionally not flushed:
    // only fully laid-out pages are persisted, and the rebuild re-derives the rest.
    const uint32_t consumed = static_cast<uint32_t>(build_->parser->parseBytesConsumed());
    committed = commitBuildFile(SECTION_FILE_PARTIAL_VERSION, consumed, build_->totalBytes);
    if (committed) {
      partial_ = true;
      partialPageCount_ = builtPageCount_;
      partialProtectedImageUnits_ = protectedImageUnits_;
      partialBytesConsumed_ = consumed;
      partialTotalBytes_ = build_->totalBytes;
      LOG_INF("SCT", "Suspended build: %u pages persisted", builtPageCount_);
    }
  }

  if (build_->parser) build_->parser->abortParse();
  if (build_->cssParser) build_->cssParser->clear();
  if (!committed && file) {
    // Explicit close() required before remove (member variable, O_RDWR handle).
    file.close();
  }
  if (!committed && Storage.exists(binTmpPath().c_str())) {
    Storage.remove(binTmpPath().c_str());
  }
  if (!build_->reusedHtml && Storage.exists(build_->tmpHtmlPath.c_str())) {
    Storage.remove(build_->tmpHtmlPath.c_str());
  }
  build_.reset();
  buildComplete_ = false;
  pageCount = partial_ ? partialPageCount_ : 0;
  builtPageCount_ = 0;
}

void Section::abandonBuild() {
  dropPrefetchedPage();
  if (!build_) return;
  if (auto* cache = renderer.getFontCacheManager()) cache->releaseSdLayoutKerning();
  if (build_->parser) {
    build_->parser->abortParse();
  }
  // The next try reads the whole chapter first, so a broken one ends in the error page, not in its first page again.
#if CROSSINK_STAGED_CHAPTERS
  if (build_->stagedChapter) epub->refuseStagedChapters();
#endif
  if (build_->cssParser) {
    build_->cssParser->clear();
  }
  if (file) {
    file.close();
  }
  if (!build_->tmpSectionPath.empty() && Storage.exists(build_->tmpSectionPath.c_str())) {
    Storage.remove(build_->tmpSectionPath.c_str());
  }
  // A parse error would recur against the same HTML, so drop any partial too -- resuming
  // from it would just re-enter the failing build every open.
  if (Storage.exists(filePath.c_str())) {
    Storage.remove(filePath.c_str());
  }
  if (!build_->reusedHtml && Storage.exists(build_->tmpHtmlPath.c_str())) {
    Storage.remove(build_->tmpHtmlPath.c_str());
  }
  build_.reset();
  buildComplete_ = false;
  partial_ = false;
  partialPageCount_ = 0;
  partialProtectedImageUnits_ = 0;
  protectedImageUnits_ = 0;
  imageTextSpans_.clear();
  pageCount = 0;
  builtPageCount_ = 0;
}

std::unique_ptr<Page> Section::loadPageDuringBuild(const int page) {
  if (!build_ || page < 0 || static_cast<size_t>(page) >= build_->pageIndex.size()) {
    return nullptr;
  }
  const uint32_t pos = build_->pageIndex[static_cast<size_t>(page)].fileOffset;
  if (pos == 0) {
    return nullptr;
  }

  if (!file) {
    HalFile tmp;
    if (!Storage.openFileForRead("SCT", build_->tmpSectionPath, tmp) || !tmp.seek(pos)) {
      return nullptr;
    }
    return Page::deserialize(tmp);
  }

  const uint32_t writePos = file.position();
  if (!file.seek(pos)) {
    return nullptr;
  }
  auto pageData = Page::deserialize(file);
  file.seek(writePos);
  return pageData;
}

// Read a page from the committed file at filePath (finalized section or partial from a
// previous session). Uses a local handle so it is safe while a build holds the member
// `file` open on the tmp .bin.
std::unique_ptr<Page> Section::loadPageAt(const int page) const {
  HalFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return nullptr;
  }

  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 5)) {
    return nullptr;
  }
  uint32_t lutOffset;
  if (!serialization::tryReadPod(f, lutOffset) || !f.seek(lutOffset + sizeof(uint32_t) * page)) {
    return nullptr;
  }
  uint32_t pagePos;
  if (!serialization::tryReadPod(f, pagePos) || !f.seek(pagePos)) {
    return nullptr;
  }

  return Page::deserialize(f);
  // No f.close() needed -- DESTRUCTOR_CLOSES_FILE=1 handles it at scope exit
}

std::unique_ptr<Page> Section::loadPage(const int page) {
  if (page < 0) {
    return nullptr;
  }
  if (hasPrefetchedPage(page) && !build_ && !partial_) {
    prefetchedPageIndex_ = -1;
    return std::move(prefetchedPage_);
  }
  if (build_ && static_cast<size_t>(page) < build_->pageIndex.size()) {
    return loadPageDuringBuild(page);
  }
  // Not (yet) in the active build: serve from the file on disk -- a finalized section,
  // or a partial from a previous session whose pages the rebuild hasn't reached again.
  const int onDisk = partial_ ? partialPageCount_ : (build_ ? 0 : pageCount);
  if (page >= onDisk) {
    return nullptr;
  }
  return loadPageAt(page);
}

std::unique_ptr<Page> Section::loadPageFromSectionFile() { return loadPage(currentPage); }

void Section::dropPrefetchedPage() {
  prefetchedPage_.reset();
  prefetchedPageIndex_ = -1;
}

void Section::keepPrefetchedPage(const int page, std::unique_ptr<Page> loaded) {
  if (!loaded || build_ || partial_ || page < 0 || page >= pageCount) {
    dropPrefetchedPage();
    return;
  }
  prefetchedPage_ = std::move(loaded);
  prefetchedPageIndex_ = page;
}

std::optional<uint16_t> Section::getCachedPageCount() const {
  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return std::nullopt;
  }

  const uint32_t fileSize = f.size();
  if (fileSize < HEADER_SIZE) {
    return std::nullopt;
  }

  // Only a finalized section's count is the chapter total; a partial's count is just the
  // suspended build's watermark, which would skew progress mapping. Callers fall back to
  // their own estimates.
  uint32_t magic;
  if (!serialization::tryReadPod(f, magic) || magic != SECTION_CACHE_MAGIC) {
    return std::nullopt;
  }
  uint8_t version;
  if (!serialization::tryReadPod(f, version)) {
    return std::nullopt;
  }
  if (version != SECTION_FILE_VERSION) {
    return std::nullopt;
  }

  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 6 - sizeof(uint16_t))) {
    return std::nullopt;
  }
  uint16_t count;
  if (!serialization::tryReadPod(f, count)) {
    return std::nullopt;
  }
  return count;
}

bool Section::openAnchorMap(FsFile& f, uint16_t& count) const {
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return false;
  }

  const uint32_t fileSize = f.size();
  uint32_t magic = 0;
  uint8_t version = 0;
  if (!serialization::tryReadPod(f, magic) || magic != SECTION_CACHE_MAGIC || !serialization::tryReadPod(f, version) ||
      (version != SECTION_FILE_VERSION && version != SECTION_FILE_PARTIAL_VERSION))
    return false;
  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 4)) {
    return false;
  }
  uint32_t anchorMapOffset;
  if (!serialization::tryReadPod(f, anchorMapOffset)) {
    return false;
  }
  if (anchorMapOffset == 0 || anchorMapOffset >= fileSize) {
    return false;
  }

  if (!f.seek(anchorMapOffset)) {
    return false;
  }
  if (!serialization::tryReadPod(f, count)) {
    return false;
  }
  return true;
}

std::optional<uint16_t> Section::getPageForAnchor(const std::string& anchor) const {
  FsFile f;
  const ScopedCleanup closeFile{[&f] { f.close(); }};
  uint16_t count = 0;
  if (!openAnchorMap(f, count)) return std::nullopt;
  for (uint16_t i = 0; i < count; i++) {
    std::string key;
    uint16_t page;
    if (!serialization::tryReadString(f, key) || !serialization::tryReadPod(f, page)) {
      return std::nullopt;
    }
    if (key == anchor) {
      return page;
    }
  }

  return std::nullopt;
}

std::optional<uint16_t> Section::getPageForParagraphIndex(const uint16_t pIndex) const {
  if (const auto page = findParagraphDuringBuild(pIndex)) {
    return page;
  }

  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return std::nullopt;
  }

  const uint32_t fileSize = f.size();
  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 3)) {
    return std::nullopt;
  }
  uint32_t paragraphLutOffset;
  if (!serialization::tryReadPod(f, paragraphLutOffset)) {
    return std::nullopt;
  }
  if (paragraphLutOffset == 0 || paragraphLutOffset >= fileSize) {
    return std::nullopt;
  }

  if (!f.seek(paragraphLutOffset)) {
    return std::nullopt;
  }
  uint16_t count;
  if (!serialization::tryReadPod(f, count)) {
    return std::nullopt;
  }
  if (count == 0) {
    return std::nullopt;
  }

  const uint32_t lutEnd = paragraphLutOffset + sizeof(uint16_t) + count * sizeof(uint16_t);
  if (lutEnd > fileSize) {
    return std::nullopt;
  }

  uint16_t resultPage = count - 1;
  for (uint16_t i = 0; i < count; i++) {
    uint16_t pagePIdx;
    if (!serialization::tryReadPod(f, pagePIdx)) {
      return std::nullopt;
    }
    if (pagePIdx >= pIndex) {
      resultPage = i;
      break;
    }
  }

  return resultPage;
}

std::optional<uint16_t> Section::findParagraphDuringBuild(const uint16_t pIndex) const {
  if (build_) {
    for (size_t i = 0; i < build_->pageIndex.size(); i++) {
      if (build_->pageIndex[i].paragraphIndex >= pIndex) {
        return static_cast<uint16_t>(i);
      }
    }
  }
  return std::nullopt;
}

std::optional<Section::ParagraphPosition> Section::getParagraphPositionForPage(const uint16_t page) const {
  if (page >= pageCount) return std::nullopt;
  FsFile f;
  bool attemptedOpen = false;
  bool readable = false;
  uint32_t lutOffset = 0;
  uint16_t count = 0;
  constexpr uint16_t CHUNK_ENTRIES = 64;
  uint16_t chunk[CHUNK_ENTRIES];  // 128 bytes; bounded independently of chapter length.
  uint16_t chunkStart = 0;
  uint16_t chunkCount = 0;
  const auto readParagraph = [&](const uint16_t at) -> std::optional<uint16_t> {
    // Partial extension builds may only have rebuilt part of the readable cache.
    // Preserve the existing per-page preference for the active build's index.
    if (build_ && at < build_->pageIndex.size()) return build_->pageIndex[at].paragraphIndex;
    if (!attemptedOpen) {
      attemptedOpen = true;
      if (Storage.openFileForRead("SCT", filePath, f)) {
        const uint32_t size = f.size();
        readable = f.seek(HEADER_SIZE - sizeof(uint32_t) * 3) && serialization::tryReadPod(f, lutOffset) &&
                   lutOffset > 0 && lutOffset < size && f.seek(lutOffset) && serialization::tryReadPod(f, count) &&
                   sizeof(count) + static_cast<uint32_t>(count) * sizeof(uint16_t) <= size - lutOffset;
        lutOffset += sizeof(count);
        if (!readable) LOG_ERR("SCT", "Invalid paragraph lookup table");
      }
    }
    if (!readable || at >= count) return std::nullopt;
    if (at < chunkStart || at >= static_cast<uint32_t>(chunkStart) + chunkCount) {
      chunkStart = (at / CHUNK_ENTRIES) * CHUNK_ENTRIES;
      chunkCount = std::min<uint16_t>(CHUNK_ENTRIES, count - chunkStart);
      const size_t bytes = chunkCount * sizeof(uint16_t);
      if (!f.seek(lutOffset + static_cast<uint32_t>(chunkStart) * sizeof(uint16_t)) ||
          f.read(chunk, bytes) != static_cast<int>(bytes)) {
        LOG_ERR("SCT", "Failed to read paragraph lookup chunk");
        readable = false;
        return std::nullopt;
      }
    }
    return chunk[at - chunkStart];
  };
  const auto index = readParagraph(page);
  if (!index) {
    if (f) f.close();
    return std::nullopt;
  }
  uint16_t start = page;
  while (start > 0) {
    const auto previous = readParagraph(start - 1);
    if (!previous || *previous != *index) break;
    --start;
  }
  uint16_t end = page + 1;
  while (end < pageCount) {
    const auto next = readParagraph(end);
    if (!next || *next != *index) break;
    ++end;
  }
  if (f) f.close();
  return ParagraphPosition{*index, static_cast<uint16_t>(page - start), static_cast<uint16_t>(end - start)};
}

std::optional<uint16_t> Section::getParagraphIndexForPage(const uint16_t page) const {
  if (build_ && page < build_->pageIndex.size()) {
    return build_->pageIndex[page].paragraphIndex;
  }

  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return std::nullopt;
  }

  const uint32_t fileSize = f.size();
  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 3)) {
    return std::nullopt;
  }
  uint32_t paragraphLutOffset;
  if (!serialization::tryReadPod(f, paragraphLutOffset)) {
    return std::nullopt;
  }
  if (paragraphLutOffset == 0 || paragraphLutOffset >= fileSize) {
    return std::nullopt;
  }

  if (!f.seek(paragraphLutOffset)) {
    return std::nullopt;
  }
  uint16_t count;
  if (!serialization::tryReadPod(f, count)) {
    return std::nullopt;
  }
  if (count == 0 || page >= count) {
    return std::nullopt;
  }

  const uint32_t entryEnd = paragraphLutOffset + sizeof(uint16_t) + (page + 1) * sizeof(uint16_t);
  if (entryEnd > fileSize) {
    return std::nullopt;
  }

  if (!f.seek(paragraphLutOffset + sizeof(uint16_t) + page * sizeof(uint16_t))) {
    return std::nullopt;
  }
  uint16_t pIdx;
  if (!serialization::tryReadPod(f, pIdx)) {
    return std::nullopt;
  }
  return pIdx;
}

std::optional<uint16_t> Section::getListItemIndexForPage(const uint16_t page) const {
  if (build_ && page < build_->pageIndex.size()) {
    return build_->pageIndex[page].listItemIndex;
  }

  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return std::nullopt;
  }

  const uint32_t fileSize = f.size();
  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 2)) {
    return std::nullopt;
  }
  uint32_t liLutOffset;
  if (!serialization::tryReadPod(f, liLutOffset)) {
    return std::nullopt;
  }
  if (liLutOffset == 0 || liLutOffset >= fileSize) {
    return std::nullopt;
  }

  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 3)) {
    return std::nullopt;
  }
  uint32_t paragraphLutOffset;
  if (!serialization::tryReadPod(f, paragraphLutOffset)) {
    return std::nullopt;
  }
  if (paragraphLutOffset == 0 || paragraphLutOffset >= fileSize) {
    return std::nullopt;
  }

  if (!f.seek(paragraphLutOffset)) {
    return std::nullopt;
  }
  uint16_t count;
  if (!serialization::tryReadPod(f, count)) {
    return std::nullopt;
  }
  if (count == 0 || page >= count) {
    return std::nullopt;
  }

  const uint32_t entryEnd = liLutOffset + (page + 1) * sizeof(uint16_t);
  if (entryEnd > fileSize) {
    return std::nullopt;
  }

  if (!f.seek(liLutOffset + page * sizeof(uint16_t))) {
    return std::nullopt;
  }
  uint16_t liIdx;
  if (!serialization::tryReadPod(f, liIdx)) {
    return std::nullopt;
  }
  return liIdx;
}

std::optional<uint16_t> Section::getPageForListItemIndex(const uint16_t liIndex) const {
  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) {
    return std::nullopt;
  }

  const uint32_t fileSize = f.size();
  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 2)) {
    return std::nullopt;
  }
  uint32_t liLutOffset;
  if (!serialization::tryReadPod(f, liLutOffset)) {
    return std::nullopt;
  }
  if (liLutOffset == 0 || liLutOffset >= fileSize) {
    return std::nullopt;
  }

  // The li LUT shares count with the paragraph LUT; read count from paragraphLutOffset
  if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 3)) {
    return std::nullopt;
  }
  uint32_t paragraphLutOffset;
  if (!serialization::tryReadPod(f, paragraphLutOffset)) {
    return std::nullopt;
  }
  if (paragraphLutOffset == 0 || paragraphLutOffset >= fileSize) {
    return std::nullopt;
  }

  if (!f.seek(paragraphLutOffset)) {
    return std::nullopt;
  }
  uint16_t count;
  if (!serialization::tryReadPod(f, count)) {
    return std::nullopt;
  }
  if (count == 0) {
    return std::nullopt;
  }

  const uint32_t lutEnd = liLutOffset + count * sizeof(uint16_t);
  if (lutEnd > fileSize) {
    return std::nullopt;
  }

  if (!f.seek(liLutOffset)) {
    return std::nullopt;
  }
  uint16_t resultPage = count - 1;
  for (uint16_t i = 0; i < count; i++) {
    uint16_t pageLiIdx;
    if (!serialization::tryReadPod(f, pageLiIdx)) {
      return std::nullopt;
    }
    if (pageLiIdx >= liIndex) {
      resultPage = i;
      break;
    }
  }

  return resultPage;
}

std::optional<uint32_t> Section::getVisibleTextOffsetForPage(const uint16_t page) const {
  return getTextOffsetForPage(page, false, nullptr);
}

std::optional<uint32_t> Section::getReferenceTextOffsetForPage(const uint16_t page, uint32_t& textLength) const {
  textLength = 0;
  return getTextOffsetForPage(page, true, &textLength);
}

std::optional<uint32_t> Section::getTextOffsetForPage(const uint16_t page, const bool reference,
                                                      uint32_t* textLength) const {
  if (build_ && page < build_->pageIndex.size()) {
    return reference ? build_->pageIndex[page].referenceTextOffset : build_->pageIndex[page].visibleTextOffset;
  }
  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) return std::nullopt;
  const auto read = [&]() -> std::optional<uint32_t> {
    const uint32_t fileSize = f.size();
    if (!f.seek(HEADER_SIZE - sizeof(uint32_t) * 6 - sizeof(uint16_t))) return std::nullopt;
    uint16_t count = 0;
    if (!serialization::tryReadPod(f, count) || page >= count) return std::nullopt;
    if (!f.seek(HEADER_SIZE - sizeof(uint32_t))) return std::nullopt;
    uint32_t lutOffset = 0;
    if (!serialization::tryReadPod(f, lutOffset) || lutOffset < HEADER_SIZE) return std::nullopt;
    const uint64_t start = static_cast<uint64_t>(lutOffset) + (reference ? count * sizeof(uint32_t) : 0U);
    const uint64_t position = start + static_cast<uint32_t>(page) * sizeof(uint32_t);
    if (position + sizeof(uint32_t) > fileSize || !f.seek(position)) return std::nullopt;
    uint32_t offset = 0;
    if (!serialization::tryReadPod(f, offset)) return std::nullopt;
    if (reference && textLength && !partial_) {
      const uint64_t end = start + count * sizeof(uint32_t);
      if (end + sizeof(uint32_t) > fileSize || !f.seek(end) || !serialization::tryReadPod(f, *textLength))
        return std::nullopt;
    }
    return offset;
  };
  const auto result = read();
  f.close();
  return result;
}

std::optional<uint16_t> Section::getPageForVisibleTextOffset(const uint32_t offset,
                                                             const bool preferFirstAtOffset) const {
  if (build_ && !build_->pageIndex.empty()) {
    uint16_t result = 0;
    for (size_t i = 0; i < build_->pageIndex.size(); i++) {
      const uint32_t start = build_->pageIndex[i].visibleTextOffset;
      if (start > offset) break;
      result = static_cast<uint16_t>(i);
      if (preferFirstAtOffset && start == offset) break;
    }
    const uint32_t last = build_->pageIndex[build_->pageIndex.size() - 1].visibleTextOffset;
    if (offset <= last) return result;
    // An extension build starts from page zero while its previously committed
    // partial remains readable.  Its shorter live prefix must not hide a page
    // that the committed cache already knows how to resolve.
  }

  // A from-scratch build (no partial ever committed for this cache key) has nothing on
  // disk yet: an offset beyond the live prefix above just hasn't been laid out, and
  // openFileForRead() would fail every call until the build catches up or finishes.
  if (build_ && !partial_) {
    return std::nullopt;
  }

  FsFile f;
  if (!Storage.openFileForRead("SCT", filePath, f)) return std::nullopt;
  const uint32_t fileSize = f.size();
  uint32_t magic = 0;
  uint8_t version = 0;
  if (!serialization::tryReadPod(f, magic) || magic != SECTION_CACHE_MAGIC || !serialization::tryReadPod(f, version) ||
      (version != SECTION_FILE_VERSION && version != SECTION_FILE_PARTIAL_VERSION) ||
      !f.seek(HEADER_SIZE - sizeof(uint32_t) * 6 - sizeof(uint16_t))) {
    return std::nullopt;
  }
  uint16_t count = 0;
  if (!serialization::tryReadPod(f, count) || count == 0 || !f.seek(HEADER_SIZE - sizeof(uint32_t))) {
    return std::nullopt;
  }
  uint32_t lutOffset = 0;
  if (!serialization::tryReadPod(f, lutOffset) || lutOffset < HEADER_SIZE ||
      lutOffset + static_cast<uint32_t>(count) * sizeof(uint32_t) > fileSize) {
    return std::nullopt;
  }
  if (!f.seek(lutOffset)) return std::nullopt;
  uint16_t result = 0;
  uint32_t last = 0;
  // Read a bounded batch instead of seeking and reading four bytes per page.
  // Keep the original first-match order, including repeated offsets on image/table pages.
  uint32_t starts[32];  // 128 bytes; no heap allocation on the restore/reflow path.
  for (uint32_t base = 0; base < count; base += 32) {
    const uint32_t batch = std::min<uint32_t>(32, count - base);
    const size_t bytes = batch * sizeof(uint32_t);
    if (f.read(starts, bytes) != static_cast<int>(bytes)) {
      f.close();
      return std::nullopt;
    }
    for (uint32_t i = 0; i < batch; ++i) {
      last = starts[i];
      if (last > offset) {
        f.close();
        return result;
      }
      result = static_cast<uint16_t>(base + i);
      if (preferFirstAtOffset && last == offset) {
        f.close();
        return result;
      }
    }
  }
  f.close();
  if (version == SECTION_FILE_PARTIAL_VERSION && offset > last) return std::nullopt;
  return result;
}
