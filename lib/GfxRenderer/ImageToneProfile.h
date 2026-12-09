#pragma once

#include <cstdint>

enum class ImageToneProfile : uint8_t { Legacy, Even, PiccoCover };

// The Legacy tones are tuned to the X4's glass, whose two mid grays show much darker than their 2-bit values. The
// Metalio Plus's driver lays them at about a third and two thirds of ink (EpdiyLcd: kLightGray, kDarkGray), so the
// Legacy tones would turn everything lighter than mid-gray white there: on it Legacy maps evenly too, and its
// converted images are cached under their own names (IMAGE_TONE_CACHE_TAG), so older pale caches are made again.
#if (defined(FREEINK_DEVICE_METALIO_PLUS) && FREEINK_DEVICE_METALIO_PLUS) || defined(SIMULATOR_DEVICE_METALIO_PLUS)
#define IMAGE_TONES_EVEN 1
#define IMAGE_TONE_CACHE_TAG "_e"
#else
#define IMAGE_TONES_EVEN 0
#define IMAGE_TONE_CACHE_TAG ""
#endif

constexpr ImageToneProfile imageToneProfile(bool evenLevels) {
  return evenLevels ? ImageToneProfile::Even : ImageToneProfile::Legacy;
}

constexpr const char* coverToneSuffix(ImageToneProfile profile) {
  switch (profile) {
    case ImageToneProfile::Legacy:
      return IMAGE_TONE_CACHE_TAG;
    case ImageToneProfile::Even:
      return "_absolute";
    case ImageToneProfile::PiccoCover:
      return "_picco_image";
  }
  return "";
}
