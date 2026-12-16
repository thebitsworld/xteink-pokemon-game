#pragma once
#include <ScalableFontConfig.h>
#if CROSSINK_SCALABLE_BUILTINS
class GfxRenderer;
void ensureScalableBuiltinFamily(GfxRenderer& renderer, unsigned family);
int scalableBuiltinFontId(int legacyId);
int scalableBuiltinReaderFontId(unsigned family, unsigned points);
#endif
