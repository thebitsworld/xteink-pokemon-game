#pragma once

#include <ImageToneProfile.h>

#include <string>

class GfxRenderer;
struct Rect;
class Txt;
class Xtc;

namespace SleepCoverAssets {

bool prepareXtc(const Xtc& xtc);
bool prepareTxt(const Txt& txt);
bool prepareFullCoverForPath(const std::string& bookPath, bool cropped, const GfxRenderer* renderer = nullptr,
                             ImageToneProfile toneProfile = ImageToneProfile::Legacy);
// The book card sleep screen (cover, title, progress, stats): where its cover goes and its thumbnail at that size.
Rect bookCardCoverRect(const GfxRenderer& renderer);
bool prepareBookCardCoverForPath(const std::string& bookPath, const GfxRenderer& renderer);

std::string reusableCoverPathFor(const std::string& bookPath);
std::string cachedCoverPathFor(const std::string& bookPath, bool cropped,
                               ImageToneProfile toneProfile = ImageToneProfile::Legacy, bool* sourceBitmap = nullptr);
std::string cachedBookCardCoverPathFor(const std::string& bookPath, const GfxRenderer& renderer);

}  // namespace SleepCoverAssets
