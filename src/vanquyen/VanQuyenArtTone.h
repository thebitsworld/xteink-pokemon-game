#pragma once

#include <GfxRenderer.h>
#include <ImageToneProfile.h>

namespace vanquyen {

// The tone profile for the Vạn Quyển art. The Metalio Plus gets 4-bit art (16 even grays, from inkdex's
// Metalio art) and shows four even grays, but has no absolute grayscale mode: the default (Legacy) profile,
// made for the X4's darker grays, would turn everything lighter than mid-gray white and wash the art out.
inline ImageToneProfile artToneProfile(const GfxRenderer& renderer) {
#if (defined(FREEINK_DEVICE_METALIO_PLUS) && FREEINK_DEVICE_METALIO_PLUS) || defined(SIMULATOR_DEVICE_METALIO_PLUS)
  (void)renderer;
  return ImageToneProfile::Even;
#else
  return imageToneProfile(renderer.supportsAbsoluteGrayscale());
#endif
}

}  // namespace vanquyen
