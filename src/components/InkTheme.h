#pragma once

#include <InkUi.h>

#include <cstddef>

class GfxRenderer;
class MappedInputManager;

// The Metalio Plus's UI fonts: Noto Sans in 1-bit (CROSSINK_INK_LARGE_FONTS). The reading fonts are 2-bit with
// darkened edges for grey text; drawn in black and white every non-white edge pixel turns black and letters run
// together, so the UI has its own crisp set. The X3/X4 builds keep the 10-16 pt reading set.
// 10 serves Lua apps (they lay out in X3/X4 pixels, LuaRunner's resolveFont) and the Small UI text size.
// No 8 or 22 pt (PLAN 185): Lua's small font takes 10, screen titles 18 pt bold.
#define INK_UI_10_FONT_ID (0x494E4B0A)
#define INK_UI_12_FONT_ID (0x494E4B0C)
#define INK_UI_14_FONT_ID (0x494E4B0E)
#define INK_UI_16_FONT_ID (0x494E4B10)
#define INK_UI_18_FONT_ID (0x494E4B12)

// The new UI's theme for the device this firmware runs on (millimetre sizes picked by panel and touch).
const ink::Theme& inkTheme(const GfxRenderer& renderer);
// The theme for code without a renderer at hand. setupDisplayAndFonts() builds it before any screen draws (until
// then it holds ink::Theme's X4 defaults).
const ink::Theme& inkUiTheme();

// Boot and sleep screens: the Inkdex mark and name, with a status line near the bottom. Drawn on white; the caller
// inverts the screen for a dark sleep screen.
void drawInkBrandScreen(const GfxRenderer& renderer, const char* status);

// Status line of every new-UI screen: RTC time (and date once synced) left, battery right.
void drawInkStatusBar(const GfxRenderer& renderer);
// The status line's two texts, for screens that draw it somewhere else (headers drawn through the theme layer).
void formatInkStatus(char* left, size_t leftSize, char* right, size_t rightSize);

// The tabs of the bar / strip (PLAN 182). Their values are the ids TouchRegistry::Tab carries and Home's pending tab.
enum class InkTab : uint8_t { Today, Library, Pokemon, VanQuyen, Photo, Apps, Settings };
constexpr int INK_TAB_KINDS = 7;
// The tabs shown now, in order: a game or the slideshow switched off (features::) drops out. Returns how many.
int inkTabs(InkTab out[ink::MAX_TABS]);
// The neighbour `step` tabs away along the bar, wrapping; the slideshow is skipped (it is not a page).
InkTab inkTabNeighbour(InkTab current, int step);
// Badges on the game icons: the number of things waiting in each game; 0 for none.
// Today sets them when it loads.
void setInkTabBadge(InkTab tab, int badge);
// Settings may leave the tab bar (Display > Tab bar): the pull-down panel opens it on this reader.
bool settingsTabOptional();
// Draws the tab bar (touch: along the bottom, each cell a TouchRegistry::Tab whose id is its InkTab) or the strip
// (buttons: above the key hints, which the screen draws). Returns the y the screen's content must stay above.
int drawInkTabs(const GfxRenderer& renderer, InkTab selected);
// Where a tab screen's content goes: below the status line, and above the tab bar (touch) or the strip and key hints
// (buttons, both at the bottom since PLAN 182). drawInkTabs() returns the same bottom.
int inkContentTop(const GfxRenderer& renderer);
int inkContentBottom(const GfxRenderer& renderer);
// Tab Home opens once it is entered (set by screens that host the tab bar); -1 for none.
void setInkPendingTab(InkTab tab);
// Opens a tab straight from any new-UI screen (no stop on Today on the way). A game switched off opens Today.
void openInkTab(InkTab tab);
int takeInkPendingTab();
// True while Left or Right is down. A tab screen calls it on entry and treats such a key as already handled: the
// hold that opened it must not carry on and switch the tab again (one hold used to race through every tab).
bool inkTabKeyStillHeld(const MappedInputManager& input);
// Clears that mark once Left and Right are both up and neither is being released this frame: a release that came
// while the screens were switching never reaches the new screen, and the mark would then swallow the next hold.
void inkForgetTabHoldWhenUp(const MappedInputManager& input, bool& handled);
// Button readers: a released Left/Right changes tab. Returns -1 or +1 for the neighbour to open, INK_TAB_SWALLOWED for
// the release of a key still down from the previous screen (`held`, set from inkTabKeyStillHeld() on entry), 0 when
// neither key was released.
constexpr int INK_TAB_SWALLOWED = 2;
int inkTabStep(const MappedInputManager& input, bool& held);
// Button readers, lists of several pages: a held Up/Down (the side keys) turns a page, at once after
// INK_PAGE_HOLD_MS and again every INK_PAGE_REPEAT_MS while held; the release that ends such a hold is swallowed
// (INK_TAB_SWALLOWED), so it does not also move the focus. Returns -1 or +1 for a page back or on, 0 otherwise: the
// caller then handles Up/Down as usual (a short press moves one item).
struct InkSidePager {
  bool fired = false;
  unsigned long firedAtHeldMs = 0;
};
constexpr unsigned long INK_PAGE_HOLD_MS = 600;
constexpr unsigned long INK_PAGE_REPEAT_MS = 800;
int inkSidePageStep(const MappedInputManager& input, InkSidePager& pager);

// The keys of a tab screen (Today, Library, Pokemon, Apps, Settings' groups), read once per loop.
// Readers without touch (deviceUsesHorizontalSideButtonsForMenus, owner 2026-12-14): the front pair moves one item
// (`move`) and turns a page while held (`page`, INK_PAGE_HOLD_MS then every INK_PAGE_REPEAT_MS); a side key pressed
// gives `side` (the screen pages a list or steps like `move`) and held changes tab (`tab`), one more tab every
// INK_PAGE_REPEAT_MS while it stays down - that hold is remembered across the screens it opens.
// Touch readers keep the earlier keys: Left/Right change tab (`tab`, through inkTabStep and `tabHeld`), Up/Down move
// (`move`) and page while held (`page`). `swallowed`: the release that ended a hold, nothing to do.
struct InkKeys {
  int tab = 0;
  int move = 0;
  int page = 0;
  int side = 0;
  bool swallowed = false;
  bool any() const { return tab || move || page || side || swallowed; }
};
InkKeys inkKeys(const MappedInputManager& input, bool& tabHeld, InkSidePager& pager);
// The two key hints of the front pair: "<"/">" on touch readers (tabs), "^"/"v" (move) otherwise.
const char* inkFrontHintPrev();
const char* inkFrontHintNext();

// The game tabs' pages (Pokémon, Vạn Quyển): the black pill that opens the game ("Play Pokémon ›"), its height, and a
// "• text" line of what waits (body face, cut to the width).
int inkGameButtonHeight(const GfxRenderer& renderer);
void drawInkGameButton(const GfxRenderer& renderer, int x, int y, int w, const char* label, bool focused);
void drawInkBulletLine(const GfxRenderer& renderer, int x, int y, int w, const char* text);
