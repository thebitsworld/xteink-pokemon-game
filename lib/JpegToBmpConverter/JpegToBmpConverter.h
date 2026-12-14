#pragma once

#include <HalStorage.h>

#include "../GfxRenderer/ImageToneProfile.h"

class Print;
struct JpegThumbnailTarget {
  Print& output;
  int width;
  int height;
};

class JpegToBmpConverter {
 public:
  // Optional abort hook, polled between MCU rows of every decode until cleared: a screen making covers in the
  // foreground returns true when the user touches or presses a key, and the decode stops early (it then fails and
  // wasCancelled() reports why). Pass nullptr to clear.
  static void setCancelCheck(bool (*check)(void* context), void* context);
  static bool wasCancelled();
  // xteink-pokemon: decode a picture that sits inside a larger file (a cover stored uncompressed in an EPUB's ZIP)
  // without copying it out: positions and the size count from `base`, for `length` bytes. (0, 0) = the whole file.
  // Set it right before a decode and clear it after.
  static void setInputWindow(uint32_t base, uint32_t length);

 private:
  static bool jpegFileToBmpStreamInternal(FsFile& jpegFile, Print& bmpOut, int targetWidth, int targetHeight,
                                          bool oneBit, bool crop = true, bool adaptiveContain = false,
                                          ImageToneProfile toneProfile = ImageToneProfile::Legacy,
                                          const JpegThumbnailTarget* second = nullptr);

 public:
  static bool jpegFileToThumbnailPair(FsFile& jpegFile, const JpegThumbnailTarget& first,
                                      const JpegThumbnailTarget& second);
  static bool jpegFileToBmpStream(FsFile& jpegFile, Print& bmpOut, bool crop = true,
                                  ImageToneProfile toneProfile = ImageToneProfile::Legacy);
  // Convert with custom target size (for thumbnails)
  // Convert to 1-bit BMP (black and white only, no grays) for fast home screen rendering
  static bool jpegFileTo1BitBmpStreamWithSize(FsFile& jpegFile, Print& bmpOut, int targetMaxWidth, int targetMaxHeight,
                                              bool adaptiveContain = false);
};
