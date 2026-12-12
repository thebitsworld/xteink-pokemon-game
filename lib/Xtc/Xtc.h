/**
 * Xtc.h
 *
 * Main XTC ebook class for CrossPoint Reader
 * Provides EPUB-like interface for XTC file handling
 */

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "Xtc/XtcParser.h"
#include "Xtc/XtcTypes.h"

// xteink-pokemon: a CBZ comic opened through this class (CROSSINK_COMIC, PLAN 119): its pages are the ZIP's images,
// drawn by the reader (XtcReaderActivity's comic branch), not XTC bitmaps. Defined in Xtc.cpp.
struct XtcComic;
struct XtcComicDeleter {
  void operator()(XtcComic* comic) const;
};

/**
 * XTC Ebook Handler
 *
 * Handles XTC file loading, page access, and cover image generation.
 * Interface is designed to be similar to Epub class for easy integration.
 */
class Xtc {
  std::string filepath;
  std::string cachePath;
  std::unique_ptr<xtc::XtcParser> parser;
  std::unique_ptr<XtcComic, XtcComicDeleter> comic;
  bool loaded;
  // xteink-pokemon: a CBZ opened through the XTCH book it was converted into (PLAN 147), and the first screen of
  // each of its pages (panels.map), read when first needed.
  bool convertedComic = false;
  bool comicSourceOnly = false;
  mutable std::vector<uint32_t> convertedMap;
  bool loadConvertedMap() const;

  // CBZ helpers (CROSSINK_COMIC only).
  bool loadComic();
  bool comicCoverSource(std::string& path) const;
  bool comicImageToBmp(const std::string& bmpPath, int width, int height) const;

 public:
  explicit Xtc(std::string filepath, const std::string& cacheDir) : filepath(std::move(filepath)), loaded(false) {
    // Create cache key based on filepath (same as Epub)
    cachePath = cacheDir + "/xtc_" + std::to_string(std::hash<std::string>{}(this->filepath));
  }
  ~Xtc() = default;

  /**
   * Load XTC file
   * @return true on success
   */
  bool load();

  /**
   * Clear cached data
   * @return true on success
   */
  bool clearCache() const;

  /**
   * Setup cache directory
   */
  void setupCacheDir() const;

  // Path accessors
  const std::string& getCachePath() const { return cachePath; }
  const std::string& getPath() const { return filepath; }

  // Metadata
  std::string getTitle() const;
  std::string getAuthor() const;
  bool hasChapters() const;
  size_t getChapterCount() const;
  size_t getChapters(size_t firstIndex, xtc::ChapterInfo* chapters, size_t capacity) const;
  bool getChapter(size_t index, xtc::ChapterInfo& chapter) const;
  bool getChapterForPage(uint32_t page, xtc::ChapterInfo& chapter, size_t* chapterIndex = nullptr) const;

  // Cover image support (for sleep screen)
  std::string getCoverBmpPath() const;
  bool generateCoverBmp() const;
  // Thumbnail support (for Continue Reading card)
  /** Returns the default thumbnail cache path template with a height placeholder. */
  std::string getThumbBmpPath() const;
  /**
   * Returns a thumbnail cache path for a height-keyed thumbnail.
   * @param height Target thumbnail height in pixels; width uses the shared 2:3 home-cover cache-key ratio as
   * generateThumbBmp(height).
   * @return The generated width-height cache path, or an existing legacy height-only path.
   * @note Prefer getThumbBmpPath(width, height) when the caller needs exact cache-key control.
   */
  std::string getThumbBmpPath(uint16_t height) const;
  /**
   * Returns a thumbnail cache path for a requested bounding box in pixels.
   * @param width Target bounding width in pixels.
   * @param height Target bounding height in pixels.
   * @note Preferred overload for exact cache-key control. Existing files are reused.
   */
  std::string getThumbBmpPath(uint16_t width, uint16_t height) const;
  /**
   * Generates the default thumbnail in cache.
   * @return true when the cached thumbnail exists or was written successfully; false on load/write/decode failure.
   */
  bool generateThumbBmp() const;
  /**
   * Generates a thumbnail in cache, preserving the original page aspect ratio.
   * @param height Target thumbnail height in pixels.
   * @return true when the cached thumbnail exists or was written successfully; false on load/write/decode failure.
   * @note Prefer generateThumbBmp(width, height) when the caller needs exact cache-key control.
   */
  bool generateThumbBmp(uint16_t height) const;
  /**
   * Generates a thumbnail in cache that fills the requested cover slot, cropping from center when aspect ratios differ.
   * @param width Target output width in pixels.
   * @param height Target output height in pixels.
   * @return true when the cached thumbnail exists or was written successfully; false on load/write/decode failure.
   * @note Preferred overload for exact cache-key control. Existing files are reused when dimensions match.
   */
  bool generateThumbBmp(uint16_t width, uint16_t height) const;

  // Page access
  uint32_t getPageCount() const;
  uint16_t getPageWidth() const;
  uint16_t getPageHeight() const;
  uint8_t getBitDepth() const;  // 1 = XTC (1-bit), 2 = XTCH (2-bit)

  /**
   * Load page bitmap data
   * @param pageIndex Page index (0-based)
   * @param buffer Output buffer
   * @param bufferSize Buffer size
   * @return Number of bytes read
   */
  size_t loadPage(uint32_t pageIndex, uint8_t* buffer, size_t bufferSize) const;

  /**
   * Load page with streaming callback
   * @param pageIndex Page index
   * @param callback Callback for each chunk
   * @param chunkSize Chunk size
   * @return Error code
   */
  xtc::XtcError loadPageStreaming(uint32_t pageIndex,
                                  std::function<void(const uint8_t* data, size_t size, size_t offset)> callback,
                                  size_t chunkSize = 1024) const;
  // xteink-pokemon: a converted comic's 16 gray levels past the page's bits (XtcParser::loadPageLevelsStreaming).
  bool loadPageLevelsStreaming(uint32_t pageIndex,
                               std::function<void(const uint8_t* data, size_t size, size_t offset)> callback,
                               size_t chunkSize = 1024) const;

  // Progress calculation
  uint8_t calculateProgress(uint32_t currentPage) const;

  // Check if file is loaded
  bool isLoaded() const { return loaded; }

  // Error information
  xtc::XtcError getLastError() const;

  // xteink-pokemon: CBZ comics (CROSSINK_COMIC; false / nothing in other builds).
  bool isComic() const;
  // The ZIP entry of a page, or nullptr.
  const char* comicPageEntry(uint32_t pageIndex) const;
  // A page's size in pixels, read from its image header (kept for the session).
  bool comicPageSize(uint32_t pageIndex, uint16_t& width, uint16_t& height) const;
  // A page's compressed image (malloc'd: release with free()), or nullptr.
  uint8_t* readComicPage(uint32_t pageIndex, size_t* size) const;
  // Writes a page's image to a file (the decoders' file path).
  bool extractComicPage(uint32_t pageIndex, const std::string& destination) const;
  // Read right to left (manga): ComicInfo.xml's word unless the reader set it.
  bool comicRightToLeft() const;
  void setComicRightToLeft(bool rightToLeft);

  // xteink-pokemon: CBZ converted into an XTCH book of screens (PLAN 147), kept in the comic's cache. A CBZ whose
  // conversion is finished opens as that book (an XTC book from then on: isComic() false), unless told to read the
  // CBZ itself (the converter does, before load()).
  static constexpr const char* CONVERTED_NAME = "panels.xtch";
  static constexpr const char* CONVERTED_MAP_NAME = "panels.map";
  std::string convertedPath() const { return cachePath + "/" + CONVERTED_NAME; }
  void setComicSourceOnly(bool sourceOnly) { comicSourceOnly = sourceOnly; }
  bool isConvertedComic() const { return convertedComic; }
  // The XTC header's reading direction (0 left to right, 1 right to left, 2 top to bottom); 0 for a CBZ.
  uint8_t getReadDirection() const;
  // The screen a CBZ page starts on, and the CBZ page a screen belongs to (identity when not converted).
  uint32_t convertedScreenForComicPage(uint32_t page) const;
  uint32_t comicPageForConvertedScreen(uint32_t screen) const;
  // Where the reading position is kept: progress.bin (CBZ page or XTC page), progress_panels.bin for a converted
  // comic's screen.
  std::string progressPath() const { return cachePath + (convertedComic ? "/progress_panels.bin" : "/progress.bin"); }
};
