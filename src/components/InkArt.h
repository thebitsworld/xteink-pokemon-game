#pragma once

class GfxRenderer;

// Pixel art (the Pokémon sprites) cropped to its inked area and scaled up by a whole factor, centred in the box. The
// renderer only scales bitmaps down. Returns false when the file is missing or unreadable.
bool inkDrawPixelArt(const GfxRenderer& renderer, const char* path, int x, int y, int w, int h);

// A whole picture (a Pokédex card) fitted into the box, scaled up or down with its aspect kept, centred.
bool inkDrawBitmapFit(const GfxRenderer& renderer, const char* path, int x, int y, int w, int h);
