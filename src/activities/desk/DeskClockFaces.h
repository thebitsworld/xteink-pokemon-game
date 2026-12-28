#pragma once

#if CROSSINK_DESK

class GfxRenderer;

// The drawn clocks of Desk's faces (lib/Desk/ClockFaces.h): shapes and the Desk digit fonts, no pictures.
namespace desk_faces {

// A round dial with an hour and a minute hand.
void drawDial(const GfxRenderer& renderer, int cx, int cy, int radius, int hour, int minute);
// Two black cards, hours and minutes, across w; the digits are DESK_CLOCK_FONT_ID's.
void drawCards(const GfxRenderer& renderer, int x, int y, int w, int h, int hour, int minute);
// HH:MM in seven-segment digits across w.
void drawSegments(const GfxRenderer& renderer, int x, int y, int w, int h, int hour, int minute);

}  // namespace desk_faces

#endif  // CROSSINK_DESK
