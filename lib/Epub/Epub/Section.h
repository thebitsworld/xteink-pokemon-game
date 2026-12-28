#pragma once
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "Epub.h"
#include "EpubRenderMode.h"
#include "ImageTextSpans.h"
#include "ReaderRenderSpec.h"
#include "SectionPageIndex.h"
#include "StagedChapterSupport.h"
#include "parsers/AnchorTextPosition.h"

class Page;
class GfxRenderer;
class ChapterHtmlSlimParser;
class CssParser;
struct StagedChapter;

struct SectionBuildOptions {
  const char* previewAnchor = nullptr;
  uint16_t previewMaxPages = 0;
  // Full-section callers can stop between parser chunks without creating a
  // readable partial cache. The callback must remain valid for the build.
  // startBuild() asks it only while it unpacks the chapter.
  bool (*shouldCancel)(void* context) = nullptr;
  void* cancelContext = nullptr;
  bool* cancellationObserved = nullptr;
  // Leave the whole-section font advance prewarm out of the first chunk so the first
  // page lays out sooner; the caller then runs it with prewarmSomeMore().
  bool deferAdvancePrewarm = false;
  // Unpack a long chapter in parts as the layout reads it (StagedChapter.h; readers with PSRAM). For a build whose
  // first pages are what the reader waits for.
  bool stageChapter = false;
  // Stable-page coordinates stay in the manifest's word/character units until
  // the parser knows the spine's source-text length. This avoids treating page
  // density as uniform when selecting the rendered screen.
  uint32_t referenceUnitOffset = 0;
  uint32_t referenceUnitCount = 0;
  bool referenceUnitsAreCharacters = false;
  uint16_t* resolvedReferencePage = nullptr;

  // Full builds call this between parser steps with no storage lock held.
  // Callers retain responsibility for any render/display lock.
  void (*onBuildCheckpoint)() = nullptr;

  bool isPreview() const { return previewAnchor && previewAnchor[0] != '\0' && previewMaxPages > 0; }
  bool isCancellationRequested() const { return shouldCancel && shouldCancel(cancelContext); }
};

// Told when a chapter layout starts and ends, so the app can free RAM for it
// (the X3's Bluetooth radio stops for it). Both may be null.
struct SectionLayoutHooks {
  static void (*onStart)();
  static void (*onEnd)();
};

class Section {
  std::shared_ptr<Epub> epubOwner;
  Epub* epub;
  const int spineIndex;
  GfxRenderer& renderer;
  std::string filePath;
  HalFile file;

  struct BuildContext {
    BuildContext();
    ~BuildContext();

#if CROSSINK_STAGED_CHAPTERS
    std::unique_ptr<StagedChapter> stagedChapter;  // outlives the parser, which reads through it
#endif
    std::unique_ptr<ChapterHtmlSlimParser> parser;
    SectionPageIndex pageIndex;
    std::string parsePath;
    std::string contentBase;
    std::string imageBasePath;
    std::string htmlPath;
    std::string tmpHtmlPath;
    std::string tmpSectionPath;
    bool reusedHtml = false;
    bool pageCompletionFailed = false;
    CssParser* cssParser = nullptr;
    // HTML byte progress, for estimating the section's total page count while it's still building.
    uint32_t bytesConsumed = 0;
    uint32_t totalBytes = 0;
    // Exponentially-smoothed page-count estimate (0 = not yet seeded) and the bytesConsumed at its
    // last update. The raw byte-ratio estimate jitters as the build crosses dense/sparse regions;
    // the EMA is stepped once per build advance (not per redraw) to damp that wobble.
    float smoothedEstimate = 0;
    uint32_t smoothedAtConsumed = 0;
    // Staging buffer for page serialization (see onPageComplete()).
    std::unique_ptr<uint8_t[]> pageWriteBuffer;
  };
  std::unique_ptr<BuildContext> build_;
  // createSectionFile()'s staging buffer while that full build runs; it owns the
  // allocation. Incremental builds use BuildContext::pageWriteBuffer instead.
  uint8_t* fullBuildPageWriteBuffer_ = nullptr;
  bool buildComplete_ = false;
  bool lastImagesWereSuppressed_ = false;
  bool lastLayoutAbortedForLowMemory_ = false;
  uint16_t imageEstimateViewportHeight_ = 0;
  uint16_t imageEstimateViewportWidth_ = 0;
  uint32_t protectedImageUnits_ = 0;
  // Pages laid out by the active build. Distinct from pageCount, which is the pages
  // available to read and may include a loaded partial file's pages.
  uint16_t builtPageCount_ = 0;
  bool partial_ = false;
  // The next page, read ahead while the reader idles (keepPrefetchedPage); -1 when none.
  std::unique_ptr<Page> prefetchedPage_;
  int prefetchedPageIndex_ = -1;
  uint16_t partialPageCount_ = 0;
  uint32_t partialProtectedImageUnits_ = 0;
  uint32_t partialBytesConsumed_ = 0;
  uint32_t partialTotalBytes_ = 0;
  // Of the file at filePath; an active build keeps its own in the parser.
  ImageTextSpans imageTextSpans_;
  std::string activeBuildTmpSectionPath_;

  uint32_t baseLayoutSignature_ = 0;
  bool publisherFontsEnabled_ = false;
  uint32_t publisherFontFaces_ = 0;
  uint32_t publisherFaceSignature_ = 0;
  uint32_t publisherLoadedFaces_ = 0;
  bool writePublisherFontState();
  bool writeSectionFileHeader(const ReaderRenderSpec& spec);
  bool writeImageTextSpans(const ImageTextSpans& spans);
  bool readImageTextSpans(uint16_t pages, bool filePartial);
  const ImageTextSpans& imageTextSpans() const;
  uint32_t onPageComplete(std::unique_ptr<Page> page);
  bool ensureBuildFileOpen();
  bool finalizeBuild();
#if CROSSINK_STAGED_CHAPTERS
  void keepStagedHtml();
#endif
  // Write the LUTs/anchor map (and, for a partial, the watermark trailer), patch the
  // header, stamp the version byte, and swap the tmp .bin over filePath.
  bool commitBuildFile(uint8_t version, uint32_t bytesConsumed, uint32_t totalBytes);
  // Builds write here and are swapped over filePath only on commit, so a prior
  // partial/finalized file stays readable while a rebuild is in progress.
  std::string binTmpPath() const { return filePath + ".part"; }
  std::string htmlCachePath() const;
  std::unique_ptr<Page> loadPageAt(int page) const;
  std::optional<uint32_t> getTextOffsetForPage(uint16_t page, bool reference, uint32_t* textLength) const;
  // Read a page already laid out by the in-progress build (page < build LUT size), from
  // the partially-written tmp .bin without disturbing the build's write cursor.
  std::unique_ptr<Page> loadPageDuringBuild(int page);

 public:
  uint32_t layoutSignature() const {
    return publisherFontFaces_ ? (baseLayoutSignature_ ^ publisherFaceSignature_) * 16777619U : baseLayoutSignature_;
  }
  uint16_t pageCount = 0;
  int currentPage = 0;

  explicit Section(const std::shared_ptr<Epub>& epub, int spineIndex, GfxRenderer& renderer,
                   const char* cacheSuffix = "");
  explicit Section(Epub& epub, int spineIndex, GfxRenderer& renderer, const char* cacheSuffix = "");
  ~Section();
  bool loadSectionFile(const ReaderRenderSpec& spec);
  bool clearCache() const;
  bool createSectionFile(const ReaderRenderSpec& spec, const std::function<void()>& popupFn = nullptr,
                         bool* imagesWereSuppressed = nullptr, bool* layoutAbortedForLowMemory = nullptr,
                         SectionBuildOptions buildOptions = {});

  bool startBuild(const ReaderRenderSpec& spec, SectionBuildOptions buildOptions = {},
                  const std::function<void()>& popupFn = nullptr);
  bool buildSomeMore(int maxPages);
  // Whether startBuild() can honour stageChapter for a chapter of `bytes` here.
  static bool canStageChapter(size_t bytes);
  // One slice of the work a build put off for its first pages: the rest of a staged chapter, then the deferred font
  // advance prewarm. False when none is left.
  bool prewarmSomeMore();
  // A staged chapter's rest is still to be unpacked by prewarmSomeMore(). Until then leaving keeps no pages.
  bool stagedRestPending() const;
  void releaseBuildFile();
#if CROSSINK_SCALABLE_FONTS
  uint32_t publisherBodyFontFamily();
#endif
  bool lastBuildImagesWereSuppressed() const { return lastImagesWereSuppressed_; }
  bool lastBuildLayoutAbortedForLowMemory() const { return lastLayoutAbortedForLowMemory_; }
  bool isBuilding() const { return static_cast<bool>(build_); }
  bool isBuildComplete() const { return buildComplete_; }
  bool activeBuildHasCaughtReadablePages() const { return !build_ || builtPageCount_ >= pageCount; }
  // Best-known total page count: the exact pageCount once finalized, or a smoothed byte-based
  // estimate (pages so far scaled by totalBytes/bytesConsumed, damped by an EMA) while a giant spine
  // is still building, so "page X of Y" / progress don't read off the small build watermark.
  uint16_t estimatedTotalPages() const;
  void abandonBuild();
  // Persist an in-progress build as a partial section file (version sentinel + LUTs +
  // watermark trailer) instead of discarding it, so the next open of this spine can show
  // its pages instantly and only rebuild in the background. Called by the destructor, so
  // any teardown path (exit, sleep, navigation) keeps the work already done. Keeps a
  // pre-existing partial when it covers more pages than this build reached.
  void suspendBuild();
  // True when a partial file was loaded: pageCount is a watermark, not the chapter total.
  bool isPartial() const { return partial_; }

  // Unified page read: from the active build if it has reached the page, otherwise from
  // the on-disk file (finalized section, or a partial the rebuild hasn't caught up to).
  std::unique_ptr<Page> loadPage(int page);

  std::unique_ptr<Page> loadPageFromSectionFile();

  // A page read ahead from a finished section while the reader idles after a page turn: the next
  // loadPage() of that page takes it instead of reading and decoding it from the SD card again.
  // Ignored while a build runs or for a partial file; any build or reload drops it.
  void keepPrefetchedPage(int page, std::unique_ptr<Page> loaded);
  bool hasPrefetchedPage(int page) const { return prefetchedPage_ && prefetchedPageIndex_ == page; }
  void dropPrefetchedPage();

  // Resolve an anchor from the in-progress build first, then the on-disk anchor map
  // (covers finalized sections and partials from a previous session).
  std::optional<uint16_t> findAnchor(const std::string& anchor) const;
  // Find the text of an anchor the map does not hold (a <span id>, an id past the cap, a coalesced <a id>) by
  // reading the cached HTML once. Costs no memory per id, so only links to such ids pay for them.
  std::optional<AnchorTextPosition> findUnindexedAnchor(const std::string& anchor) const;
  int getTocIndexForPage(int page) const;

  // True if this spine's unzipped HTML is already cached, so a build won't pay the (multi-second on a
  // giant spine) zip inflation. Lets the reader skip the indexing popup on a fast reopen/rebuild.
  bool hasHtmlCache() const;

  // Look up the page number for an anchor id from the section cache file.
  bool openAnchorMap(FsFile& f, uint16_t& count) const;
  std::optional<uint16_t> getPageForAnchor(const std::string& anchor) const;

  // Look up an anchor among the pages built so far by the in-progress build, so an anchor jump
  // (TOC / chapter select, usually the chapter top = page 0) can resolve without laying out the
  // whole chapter. Returns nullopt if the anchor hasn't been reached yet (build more) or no build.
  std::optional<uint16_t> findAnchorDuringBuild(const std::string& anchor) const;

  // Get the page count from the section cache file without fully loading it.
  std::optional<uint16_t> getCachedPageCount() const;

  // Image units already protected by laid-out pages, and the non-image units
  // projected through the section's XHTML byte density. Both accessors are
  // allocation-free and are used by grouped-chapter progress estimates.
  uint64_t estimatedProtectedImageUnits() const;
  uint64_t estimatedNonImageProjectionUnits() const;

  // Look up the page number for a synthetic paragraph index from XPath p[N].
  // Checks the active incremental build before falling back to the committed cache.
  std::optional<uint16_t> getPageForParagraphIndex(uint16_t pIndex) const;

  // Look up a synthetic paragraph among pages produced by the active build only.
  std::optional<uint16_t> findParagraphDuringBuild(uint16_t pIndex) const;

  // Look up the page number for a running list-item index from the li LUT.
  std::optional<uint16_t> getPageForListItemIndex(uint16_t liIndex) const;

  // Look up the synthetic paragraph index for the given rendered page.
  std::optional<uint16_t> getParagraphIndexForPage(uint16_t page) const;
  struct ParagraphPosition {
    uint16_t index;
    uint16_t offset;
    uint16_t span;
  };
  // Capture the contiguous paragraph run using one cache-file session.
  std::optional<ParagraphPosition> getParagraphPositionForPage(uint16_t page) const;

  // Look up the running list-item index for the given rendered page.
  std::optional<uint16_t> getListItemIndexForPage(uint16_t page) const;

  // Content coordinate recorded at the start of each rendered page. Available
  // for finalized sections and the readable prefix of incremental sections.
  std::optional<uint32_t> getVisibleTextOffsetForPage(uint16_t page) const;
  std::optional<uint32_t> getReferenceTextOffsetForPage(uint16_t page, uint32_t& textLength) const;
  std::optional<uint16_t> getPageForVisibleTextOffset(uint32_t offset, bool preferFirstAtOffset = false) const;

  // Positions saved while drawn image descriptions counted as text (firmware up to v2.19.x), taken to the count in
  // use now. Exact for the part of the chapter laid out so far, with the Images setting they were saved with.
  bool hasImageText() const { return !imageTextSpans().empty(); }
  uint32_t visibleOffsetWithoutImageText(uint32_t offset) const { return imageTextSpans().visibleWithout(offset); }
  uint32_t sourceOffsetWithoutImageText(uint32_t offset) const { return imageTextSpans().sourceWithout(offset); }
  uint32_t sourceOffsetWithoutAnyImageText(uint32_t offset) const { return imageTextSpans().sourceWithoutAll(offset); }
  uint32_t imageTextSignature() const { return imageTextSpans().signature(); }
};
