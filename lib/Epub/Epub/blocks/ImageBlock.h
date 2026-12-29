#pragma once
#include <HalStorage.h>
#include <Memory.h>

#include <memory>
#include <string>
#include <vector>

#include "Block.h"

class ImageBlock final : public Block {
 public:
  ImageBlock(std::string imagePath, std::string sourcePath, int16_t width, int16_t height);
  ~ImageBlock() override = default;

  const std::string& getImagePath() const { return imagePath; }
  const std::string& getSourcePath() const { return sourcePath; }
  int16_t getWidth() const { return width; }
  int16_t getHeight() const { return height; }

  void prepareCache(bool grayscale) const;
  bool hasValidCache(bool grayscale) const;
  bool needsDecode(bool grayscale) const;
  void renderPlaceholder(GfxRenderer& renderer, int x, int y, bool foregroundBlack) const;
  static void clearSessionRenderFailures();
  static void releaseSessionPixelCache();
  // xteink-pokemon: grey image caches keep each pixel's 16-level value too (the Metalio Plus's 16-level images);
  // they get their own file name, so the 2-bit caches stay as they are.
  static void setLevelCache(bool on);
  static bool levelCache();
  // xteink-pokemon: a tone curve (256 entries) for the images decoded from now on (CBZ contrast), or nullptr. The
  // caller keys its image paths by it: caches made with another curve are not told apart.
  static void setToneCurve(const uint8_t* curve);
  // xteink-pokemon: polled by decodeToCache's decode (RenderConfig::shouldStop), or nullptr. A stopped decode fails
  // without being remembered as a broken image.
  static void setStopCheck(bool (*check)());

  // The section builder only reads image headers. The reader supplies this
  // allocation-free callback pair to seed a bundled pixel cache or extract the
  // original image on its first render.
  using ExtractFn = bool (*)(void* context, const char* sourcePath, const char* destinationPath);
  using SeedCacheFn = bool (*)(void* context, const char* sourcePath, int width, int height,
                               const char* destinationPath);
  using LoadFn = HeapByteBuffer (*)(void*, const char*, size_t&);
  static void setExtractor(void* context, ExtractFn extract, SeedCacheFn seedCache, LoadFn load = nullptr);

  BlockType getType() override { return IMAGE_BLOCK; }
  bool isEmpty() override { return false; }

  bool render(GfxRenderer& renderer, const int x, const int y, const bool foregroundBlack, bool imageGrayscale = true);
  // xteink-pokemon: decodes the image into its pixel cache without drawing (the whole image, even when it is larger
  // than the screen), so render() can draw it, or any part of it, from the cache. JPEG and PNG only. True when the
  // cache is there afterwards. With `grayMap` (width x height bytes) the image is decoded even when its cache is
  // valid, and the map gets each pixel's gray before dithering (CBZ panels, PLAN 145).
  bool decodeToCache(GfxRenderer& renderer, bool imageGrayscale = true, uint8_t* grayMap = nullptr);
  // xteink-pokemon: decodeToCache decodes the image at fullWidth x fullHeight but keeps only the getWidth() x
  // getHeight() piece at (x, y) of it (a CBZ panel zoomed to the screen). render() then draws that piece.
  void setCrop(int fullWidth, int fullHeight, int x, int y) {
    cropFullWidth = fullWidth;
    cropFullHeight = fullHeight;
    cropX = x;
    cropY = y;
  }
  // xteink-pokemon: names the pixel cache after this path (its extension is replaced) instead of the image's own, for
  // a second copy of the image at another size (the picture zoom).
  void setCacheName(std::string path) { cacheName = std::move(path); }
  void removeCache() const;
  // xteink-pokemon: paints an area white the way a cached image's white pixels are drawn, in whichever pass the
  // renderer is in (CBZ panel view hides the panels around the one shown).
  static void paintWhite(GfxRenderer& renderer, int x, int y, int width, int height, bool imageGrayscale = true);
  bool serialize(Print& file);
  static std::unique_ptr<ImageBlock> deserialize(FsFile& file);

 private:
  std::string imagePath;
  std::string sourcePath;
  std::string cacheName;
  int16_t width;
  int16_t height;
  int cropFullWidth = 0;
  int cropFullHeight = 0;
  int cropX = 0;
  int cropY = 0;

  const std::string& cacheKey() const { return cacheName.empty() ? imagePath : cacheName; }
  // A failed copy at one size says nothing about the others, nor about another image's copy of the same name.
  std::string failureKey() const { return imagePath + cacheName; }

  static void* extractContext;
  static ExtractFn extractFn;
  static SeedCacheFn seedCacheFn;
  static LoadFn loadFn;
};
