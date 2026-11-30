#pragma once

#include <InkUi.h>

class GfxRenderer;

// Font ids for the Lexend sizes only the Metalio Plus registers (the X3/X4 builds keep 10-16 pt).
#define INK_LEXEND_18_FONT_ID (0x494E4B12)
#define INK_LEXEND_22_FONT_ID (0x494E4B16)

// The new UI's theme for the device this firmware runs on (millimetre sizes picked by panel and touch).
const ink::Theme& inkTheme(const GfxRenderer& renderer);
// The theme once inkTheme() has built it (the first new-UI render), else nullptr.
const ink::Theme* inkThemeIfBuilt();

// Status line of every new-UI screen: RTC time (and date once synced) left, battery right.
void drawInkStatusBar(const GfxRenderer& renderer);

// Tab bar/strip index the new Home opens once it is entered (set by screens that host the tab bar).
void setInkPendingTab(int tab);
int takeInkPendingTab();
