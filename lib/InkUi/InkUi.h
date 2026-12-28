#pragma once

#include <EpdFontFamily.h>

#include <cstdint>

class GfxRenderer;

// The new UI's building blocks (design approved 2026-11-30: white paper, black 2 px borders, Noto Sans, corners
// rounded 1 mm, list rows square). Sizes are fixed per device class in millimetres, so a row or a label has the same
// physical size on the X4 (219 PPI), X3 (~250) and Metalio Plus (297). Nothing here keeps state or reads settings:
// screens pass what to draw.
namespace ink {

struct Font {
  int id = 0;
  EpdFontFamily::Style style = EpdFontFamily::REGULAR;
};

// Registered font ids the theme picks from (0 = not registered on this device).
struct FontIds {
  int size10 = 0;
  int size12 = 0;
  int size14 = 0;
  int size16 = 0;
  int size18 = 0;  // Plus only
  int size22 = 0;  // Plus only (bold face only)
  // Every text slot this many sizes up (+) or down (-) the sizes above, kept within them (a UI text size choice).
  int step = 0;
};

enum class Device : uint8_t { X4, X3, Plus };

struct Theme {
  bool touch = false;
  int ppi = 219;
  int margin = 22;   // screen side margin, 2.6 mm
  int radius = 8;    // cards, buttons, chips, focus ring: 1 mm
  int border = 2;    // ink line
  int hairline = 1;  // row dividers
  int focus = 3;     // focus ring stroke
  int focusGap = 3;  // space between a card and its focus ring
  int gap = 14;      // space between blocks
  int pad = 12;      // padding inside cards
  int statusH = 32;
  int statusTop = 0;  // air above the status line's text (part of statusH): the bezel hides the panel's very edge
  int tabStripH = 44;  // buttons: top tab strip
  int tabBarH = 0;     // touch: bottom tab bar
  int hintBarH = 48;   // buttons: bottom key hints
  int rowH = 60;
  int bigRowH = 84;  // two-line rows (settings categories)
  int controlH = 40;  // toggle/segment/stepper height
  Font caption;       // status bar, overlines, key hints, tab labels
  Font secondary;     // values, second lines
  Font body;          // row labels
  Font cardTitle;
  Font title;
};

Theme themeFor(Device device, bool touch, const FontIds& fonts);

int mm(const Theme& t, float millimetres);

// --- Text helpers ---------------------------------------------------------
int textWidth(const GfxRenderer& r, Font f, const char* text);
// Top y for drawText() so the text's capitals are centred on centreY.
int textTopForCentre(const GfxRenderer& r, Font f, int centreY);
void text(const GfxRenderer& r, Font f, int x, int y, const char* s, bool black = true);
// Truncates with an ellipsis to maxWidth; returns the drawn width.
int textFit(const GfxRenderer& r, Font f, int x, int y, const char* s, int maxWidth, bool black = true);
void textCentred(const GfxRenderer& r, Font f, int x, int w, int centreY, const char* s, bool black = true);

// --- Icons (drawn with lines, any size) ------------------------------------
enum class Icon : uint8_t {
  Today, Library, Pokemon, Apps, Settings, Book, Display, Gesture, Wifi, Device, Chevron, Back, Search, Folder, List,
  VanQuyen,  // an open scroll with a stroke of qi (PLAN 182)
  Photo,     // a picture frame: mountains and a sun
};
void icon(const GfxRenderer& r, Icon which, int cx, int cy, int size, int stroke, bool black = true);
void triangle(const GfxRenderer& r, int cx, int cy, int size, bool pointRight, bool black = true);
// The firmware's mark (boot and sleep screens): an open book with a ball rising from it, in a rounded frame.
// `size` is the frame's side; `black` the ink colour (false draws white on a dark screen).
void brandMark(const GfxRenderer& r, int cx, int cy, int size, bool black = true);

// --- Blocks -----------------------------------------------------------------
void statusBar(const GfxRenderer& r, const Theme& t, const char* left, const char* right);
// The largest face a title fits `room` in: the title size, the card-title size, then the row size in bold.
Font titleFont(const GfxRenderer& r, const Theme& t, const char* title, int room);
// Screen title under the status bar; returns the y below it.
int screenTitle(const GfxRenderer& r, const Theme& t, int y, const char* title);
// Title with a "‹ back" button (touch) or just the title (buttons); returns the y below it.
int subScreenTitle(const GfxRenderer& r, const Theme& t, int y, const char* back, const char* title);

// The tab bar (PLAN 182): up to MAX_TABS icons; the selected one is a black pill with its icon and name, the others
// share the rest of the width. A badge (any value but 0) is a dot on an icon's corner.
static constexpr int MAX_TABS = 7;
static constexpr int BADGE_NEWS = -1;
struct TabItem {
  Icon icon = Icon::Today;
  const char* label = "";
  int badge = 0;
};
struct TabSet {
  TabItem items[MAX_TABS];
  int count = 0;
  int selected = -1;  // -1: none (a screen opened from a tab that is not a page)
};
// Buttons: the strip with its top at y (above the key hints, at the bottom of the screen); returns its bottom.
int tabStrip(const GfxRenderer& r, const Theme& t, int y, const TabSet& tabs);
// Buttons: where the strip goes: its top, just above the key hints.
int tabStripTop(const GfxRenderer& r, const Theme& t);
// Touch: bar along the bottom; returns its top.
int tabBar(const GfxRenderer& r, const Theme& t, const TabSet& tabs);
// Touch target of one tab bar cell (what tabBar() draws).
void tabBarCell(const GfxRenderer& r, const Theme& t, const TabSet& tabs, int index, int& x, int& y, int& w, int& h);
// Buttons: what the 4 front keys do, a light line along the bottom (no frame); returns its top. nullptr leaves a key
// blank; "<" and ">" draw triangles. boldIndex marks the main action.
int keyHints(const GfxRenderer& r, const Theme& t, const char* const labels[4], int boldIndex = 1);

// Frame of a card; focused (buttons) adds the outer ring.
void card(const GfxRenderer& r, const Theme& t, int x, int y, int w, int h, bool focused = false);
void progressBar(const GfxRenderer& r, const Theme& t, int x, int y, int w, int h, int permille);
// Small spaced capitals above a block ("CONTINUE READING"); returns the y below it.
int overline(const GfxRenderer& r, const Theme& t, int x, int y, const char* label);
// Filter chip; returns its width. width > 0 draws it that wide (a compact chip on a narrow row).
int chip(const GfxRenderer& r, const Theme& t, int x, int y, const char* label, bool selected, int width = 0);
int chipHeight(const Theme& t);
int chipWidth(const GfxRenderer& r, const Theme& t, const char* label);

// List row: label left, value right (with a chevron when it opens a page). Selected rows (button focus) are inverted.
struct RowStyle {
  bool selected = false;
  bool chevron = false;
  bool divider = true;
  int reserve = 0;  // px kept free on the right for a control drawn over the row
};
void row(const GfxRenderer& r, const Theme& t, int x, int y, int w, const char* label, const char* value,
         RowStyle style = {});
// Two-line category row with an icon; height = bigRowH.
void categoryRow(const GfxRenderer& r, const Theme& t, int x, int y, int w, Icon ic, const char* label,
                 const char* summary, bool selected);

// Value controls, right-aligned at xRight and centred on cy. inverted = drawn on a selected (black) row.
void toggle(const GfxRenderer& r, const Theme& t, int xRight, int cy, bool on, bool inverted = false);
void segmented(const GfxRenderer& r, const Theme& t, int xRight, int cy, const char* const* labels, int count,
               int selected, bool inverted = false);
// Choice mark at the end of an option row: a ring, filled when chosen.
void radio(const GfxRenderer& r, const Theme& t, int cx, int cy, bool on, bool inverted = false);
// Touch: [−] value [+]. Buttons: ◀ value ▶ (arrows only while selected).
void stepper(const GfxRenderer& r, const Theme& t, int xRight, int cy, const char* value, bool inverted = false);

// --- Unified controls (owner's design, 2026-12-18): one kind of control per kind of option, on every reader ---

struct Box {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;
  bool contains(int px, int py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};

// Width a segmented control needs for these labels (each label plus padding).
int segmentedWidth(const GfxRenderer& r, const Theme& t, const char* const* labels, int count);
// Segmented control with equal cells across [x, x + w), centred on cy. Returns false (drawing nothing) when a label
// does not fit its cell.
bool segmentedFill(const GfxRenderer& r, const Theme& t, int x, int cy, int w, const char* const* labels, int count,
                   int selected, bool inverted = false);
// Which cell of a segmentedFill control at x..x+w a tap at px falls in.
int segmentedCellAt(int x, int w, int count, int px);

// The − / + buttons beside a bar: a bordered square with a bold sign, filled while a button reader edits the value.
int stepButtonSize(const Theme& t);
void stepButton(const GfxRenderer& r, const Theme& t, int x, int y, int size, bool plus, bool solid = false);
// The bar of the pull-down panel: a thick outlined pill, the chosen part filled.
void barTrack(const GfxRenderer& r, const Theme& t, int x, int y, int w, int h, int permille);
// The stepped bar: `count` cells, the first `filled` filled.
void barCells(const GfxRenderer& r, const Theme& t, int x, int y, int w, int h, int count, int filled);
// Up to this many steps a bar is drawn as cells; more steps make a continuous bar.
constexpr int BAR_MAX_CELLS = 12;

// A bar row: the label and the value (bold) on the first line, [−] bar [+] under them. `steps` is the number of
// positions (>= 2), `index` the current one. focused = a button reader's selection (outline), editing = its value is
// being changed (thicker outline, filled buttons). The touch areas come back in `minus`, `plus` and `bar` (the
// buttons' areas reach the row's edges and half the gap to the bar). choices = the steps are options of a list
// (one cell per option, the chosen one and those before it filled); otherwise the lowest step is an empty bar.
struct BarHits {
  Box minus;
  Box plus;
  Box bar;
};
int barRowHeight(const GfxRenderer& r, const Theme& t);
BarHits barRow(const GfxRenderer& r, const Theme& t, int x, int y, int w, const char* label, const char* value,
               int steps, int index, bool focused = false, bool editing = false, bool divider = true,
               bool choices = false);
// The bar position (0..steps-1) a tap at px chooses on a bar from barRow (same `choices` as there).
int barIndexAt(const Box& bar, int steps, int px, bool choices = false);

// A row with the label above a full-width control (a two- or three-way switch whose labels do not fit beside it).
// A setting that cannot be changed now: its label and value greyed (every other pixel cleared), a note line with
// the reason under them; `focused` draws the button cursor's outline.
int disabledRowHeight(const GfxRenderer& r, const Theme& t);
void disabledRow(const GfxRenderer& r, const Theme& t, int x, int y, int w, const char* label, const char* value,
                 const char* reason, bool focused, bool divider = true);
// Greys whatever is drawn in the rectangle (clears every other pixel in a checker).
void dim(const GfxRenderer& r, int x, int y, int w, int h);
int stackedRowHeight(const GfxRenderer& r, const Theme& t);
// Draws the label (and the focus outline / divider); returns the centre line of the control under it.
int stackedRow(const GfxRenderer& r, const Theme& t, int x, int y, int w, const char* label, bool focused,
               bool divider = true);

}  // namespace ink
