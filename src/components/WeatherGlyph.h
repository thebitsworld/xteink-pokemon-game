#pragma once

#if CROSSINK_DESK

#include <DeskWeather.h>

class GfxRenderer;

// The weather's sky as Desk draws it (also on the Today tab): a black glyph in an s x s box at (x, y), and its name
// in the UI language.
void drawWeatherSkyIcon(const GfxRenderer& renderer, int x, int y, int s, desk::Sky sky, bool day);
const char* weatherSkyText(desk::Sky sky);

#endif
