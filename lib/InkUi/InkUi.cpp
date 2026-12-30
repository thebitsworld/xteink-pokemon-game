#include "InkUi.h"

#include <GfxRenderer.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <string>

namespace ink {

namespace {

Font regular(int id) { return {id, EpdFontFamily::REGULAR}; }
Font bold(int id) { return {id, EpdFontFamily::BOLD}; }

int firstOf(int a, int b) { return a ? a : b; }

void circle(const GfxRenderer& r, int cx, int cy, int radius, int stroke, bool black) {
  r.drawArc(radius, cx, cy, -1, -1, stroke, black);
  r.drawArc(radius, cx, cy, 1, -1, stroke, black);
  r.drawArc(radius, cx, cy, -1, 1, stroke, black);
  r.drawArc(radius, cx, cy, 1, 1, stroke, black);
}

void disc(const GfxRenderer& r, int cx, int cy, int radius, bool black) { circle(r, cx, cy, radius, radius, black); }

void line(const GfxRenderer& r, int x1, int y1, int x2, int y2, int stroke, bool black) {
  r.drawLine(x1, y1, x2, y2, stroke, black);
}

void rect(const GfxRenderer& r, int x, int y, int w, int h, int stroke, bool black) {
  r.drawRect(x, y, w, h, stroke, black);
}

// Rounded frame drawn as fill + inner fill, so the stroke is even all round.
void roundFrame(const GfxRenderer& r, int x, int y, int w, int h, int radius, int stroke, bool black) {
  r.drawRoundedRect(x, y, w, h, stroke, radius, black);
}

void roundFill(const GfxRenderer& r, int x, int y, int w, int h, int radius, bool black) {
  r.fillRoundedRect(x, y, w, h, radius, black ? Color::Black : Color::White);
}

}  // namespace

int mm(const Theme& t, float millimetres) { return static_cast<int>(std::lround(millimetres * t.ppi / 25.4f)); }

Theme themeFor(Device device, bool touch, const FontIds& f) {
  Theme t;
  t.touch = touch;
  switch (device) {
    case Device::X4:
      t.ppi = 219;
      break;
    case Device::X3:
      t.ppi = 250;
      break;
    case Device::Plus:
      t.ppi = 297;
      break;
  }
  t.margin = mm(t, 2.6f);
  t.radius = std::max(8, mm(t, 1.0f));
  t.border = t.ppi >= 280 ? 3 : 2;
  t.hairline = 1;
  t.focus = t.ppi >= 280 ? 4 : 3;
  t.focusGap = t.focus;
  t.gap = mm(t, 1.6f);
  t.pad = mm(t, 1.4f);
  // The status line sits a little below the edge, level with the Desk pages' (text at y 14 on the X4).
  t.statusTop = mm(t, 1.2f);
  t.statusH = t.statusTop + mm(t, 3.6f);
  t.tabStripH = mm(t, 5.2f);
  t.tabBarH = touch ? mm(t, 9.6f) : 0;
  t.hintBarH = touch ? 0 : mm(t, 4.0f);  // a light line of key names (PLAN 182; was a 5.4 mm framed bar)
  t.rowH = mm(t, touch ? 8.0f : 7.0f);
  t.bigRowH = mm(t, touch ? 10.4f : 9.4f);
  t.controlH = mm(t, touch ? 5.4f : 4.6f);

  if (device == Device::Plus) {
    // 297 PPI: 12/14/16 pt land at the same millimetre size as 10/12/14 pt on the X4, one step bigger for reading
    // comfort on a 7.8" screen held further away.
    t.caption = regular(f.size12);
    t.secondary = regular(f.size14);
    t.body = regular(f.size16);
    t.cardTitle = bold(firstOf(f.size18, f.size16));
    t.title = bold(firstOf(f.size22, firstOf(f.size18, f.size16)));
  } else {
    t.caption = regular(f.size10);
    t.secondary = regular(f.size10);
    t.body = regular(f.size12);
    t.cardTitle = bold(f.size14);
    t.title = bold(f.size16);
  }
  if (f.step != 0) {
    // The sizes there are, smallest first; a regular face never takes 22 pt (bold only).
    const int ladder[6] = {f.size10, f.size12, f.size14, f.size16, f.size18, f.size22};
    const auto shift = [&](Font& font) {
      int at = -1;
      for (int i = 0; i < 6; ++i) {
        if (ladder[i] == font.id) at = i;
      }
      if (at < 0) return;
      const int top = font.style == EpdFontFamily::BOLD ? 5 : 4;
      int moved = 0;
      int i = at;
      while (moved != f.step) {
        const int dir = f.step > 0 ? 1 : -1;
        int next = i + dir;
        while (next >= 0 && next <= top && ladder[next] == 0) next += dir;
        if (next < 0 || next > top) break;
        i = next;
        moved += dir;
      }
      font.id = ladder[i];
    };
    shift(t.caption);
    shift(t.secondary);
    shift(t.body);
    shift(t.cardTitle);
    shift(t.title);
  }
  return t;
}

// --- Text -------------------------------------------------------------------

int textWidth(const GfxRenderer& r, Font f, const char* s) { return r.getTextWidth(f.id, s, f.style); }

int textTopForCentre(const GfxRenderer& r, Font f, int centreY) {
  // Centre on the capitals and x-height ("Hx"), so accented capitals and descenders do not pull the text off.
  const auto b = r.getTextVerticalBounds(f.id, "Hx");
  return centreY - (b.top + b.bottom) / 2;
}

void text(const GfxRenderer& r, Font f, int x, int y, const char* s, bool black) {
  r.drawText(f.id, x, y, s, black, f.style);
}

int textFit(const GfxRenderer& r, Font f, int x, int y, const char* s, int maxWidth, bool black) {
  if (maxWidth <= 0) return 0;
  if (textWidth(r, f, s) <= maxWidth) {
    text(r, f, x, y, s, black);
    return textWidth(r, f, s);
  }
  const std::string cut = r.truncatedText(f.id, s, maxWidth, f.style);
  text(r, f, x, y, cut.c_str(), black);
  return textWidth(r, f, cut.c_str());
}

void textCentred(const GfxRenderer& r, Font f, int x, int w, int centreY, const char* s, bool black) {
  const int tw = std::min(textWidth(r, f, s), w);
  textFit(r, f, x + (w - tw) / 2, textTopForCentre(r, f, centreY), s, w, black);
}

// --- Icons --------------------------------------------------------------------

void triangle(const GfxRenderer& r, int cx, int cy, int size, bool pointRight, bool black) {
  const int h = size / 2;
  const int w = std::max(2, size * 7 / 10);
  int xs[3], ys[3];
  if (pointRight) {
    xs[0] = cx - w / 2, ys[0] = cy - h;
    xs[1] = cx + w / 2, ys[1] = cy;
    xs[2] = cx - w / 2, ys[2] = cy + h;
  } else {
    xs[0] = cx + w / 2, ys[0] = cy - h;
    xs[1] = cx - w / 2, ys[1] = cy;
    xs[2] = cx + w / 2, ys[2] = cy + h;
  }
  r.fillPolygon(xs, ys, 3, black);
}

void icon(const GfxRenderer& r, Icon which, int cx, int cy, int size, int stroke, bool black) {
  const int s = size;
  const int h = s / 2;
  const int u = std::max(1, s / 12);  // one unit of a 24-unit grid is 2 units here
  auto X = [&](int gx) { return cx - h + gx * s / 24; };
  auto Y = [&](int gy) { return cy - h + gy * s / 24; };
  switch (which) {
    case Icon::Today:  // clock
      circle(r, cx, cy, s * 9 / 24, stroke, black);
      line(r, cx, Y(7), cx, cy, stroke, black);
      line(r, cx, cy, X(15), Y(15), stroke, black);
      break;
    case Icon::Library:  // three spines, the last leaning
      rect(r, X(4), Y(4), s * 5 / 24, s * 16 / 24, stroke, black);
      rect(r, X(10), Y(4), s * 5 / 24, s * 16 / 24, stroke, black);
      line(r, X(16), Y(5), X(20), Y(6), stroke, black);
      line(r, X(20), Y(6), X(17), Y(20), stroke, black);
      line(r, X(17), Y(20), X(13), Y(19), stroke, black);
      break;
    case Icon::Pokemon: {  // ball
      const int rad = s * 9 / 24;
      circle(r, cx, cy, rad, stroke, black);
      r.fillRect(cx - rad, cy - stroke / 2, 2 * rad, std::max(stroke, 1), black);
      disc(r, cx, cy, s * 3 / 24 + stroke, black);
      disc(r, cx, cy, s * 3 / 24, !black);
      circle(r, cx, cy, s * 3 / 24 + stroke, stroke, black);
      break;
    }
    case Icon::Apps:  // 2x2 tiles
      for (int gy : {4, 13})
        for (int gx : {4, 13}) r.drawRoundedRect(X(gx), Y(gy), s * 7 / 24, s * 7 / 24, stroke, u + 1, black);
      break;
    case Icon::Settings:  // sun-like gear
    case Icon::Display: {
      const int inner = which == Icon::Settings ? s * 3 / 24 : s * 4 / 24;
      circle(r, cx, cy, inner + stroke / 2, stroke, black);
      const int a = s * 7 / 24, b = s * 10 / 24;
      const int da = a * 7 / 10, db = b * 7 / 10;
      line(r, cx, cy - b, cx, cy - a, stroke, black);
      line(r, cx, cy + a, cx, cy + b, stroke, black);
      line(r, cx - b, cy, cx - a, cy, stroke, black);
      line(r, cx + a, cy, cx + b, cy, stroke, black);
      line(r, cx - db, cy - db, cx - da, cy - da, stroke, black);
      line(r, cx + da, cy + da, cx + db, cy + db, stroke, black);
      line(r, cx - db, cy + db, cx - da, cy + da, stroke, black);
      line(r, cx + da, cy - da, cx + db, cy - db, stroke, black);
      break;
    }
    case Icon::Book:  // open book
      line(r, X(3), Y(5), X(10), Y(5), stroke, black);
      line(r, X(3), Y(5), X(3), Y(18), stroke, black);
      line(r, X(3), Y(18), X(11), Y(18), stroke, black);
      line(r, X(10), Y(5), cx, Y(8), stroke, black);
      line(r, X(21), Y(5), X(14), Y(5), stroke, black);
      line(r, X(21), Y(5), X(21), Y(18), stroke, black);
      line(r, X(21), Y(18), X(13), Y(18), stroke, black);
      line(r, X(14), Y(5), cx, Y(8), stroke, black);
      line(r, cx, Y(8), cx, Y(20), stroke, black);
      break;
    case Icon::Gesture:  // pointing finger, simplified: finger + palm
      r.drawRoundedRect(X(9), Y(3), s * 4 / 24, s * 11 / 24, stroke, s * 2 / 24, black);
      r.drawRoundedRect(X(6), Y(11), s * 13 / 24, s * 10 / 24, stroke, s * 4 / 24, black);
      break;
    case Icon::Wifi:
      r.drawArc(s * 10 / 24, cx, Y(19), -1, -1, stroke, black);
      r.drawArc(s * 10 / 24, cx, Y(19), 1, -1, stroke, black);
      r.drawArc(s * 6 / 24, cx, Y(19), -1, -1, stroke, black);
      r.drawArc(s * 6 / 24, cx, Y(19), 1, -1, stroke, black);
      disc(r, cx, Y(19), std::max(2, s * 2 / 24), black);
      break;
    case Icon::Device:
      r.drawRoundedRect(X(5), Y(2), s * 14 / 24, s * 20 / 24, stroke, s * 2 / 24, black);
      line(r, X(10), Y(18), X(14), Y(18), stroke, black);
      break;
    case Icon::Chevron:
      line(r, X(9), Y(5), X(16), cy, stroke, black);
      line(r, X(16), cy, X(9), Y(19), stroke, black);
      break;
    case Icon::Search:
      circle(r, X(10), Y(10), s * 6 / 24, stroke, black);
      line(r, X(15), Y(15), X(20), Y(20), stroke + 1, black);
      break;
    case Icon::Folder:
      line(r, X(3), Y(6), X(9), Y(6), stroke, black);
      line(r, X(9), Y(6), X(11), Y(8), stroke, black);
      r.drawRoundedRect(X(3), Y(8), s * 18 / 24, s * 11 / 24, stroke, u + 1, black);
      line(r, X(3), Y(6), X(3), Y(9), stroke, black);
      break;
    case Icon::List:  // three lines with bullets
      for (int gy : {6, 12, 18}) {
        disc(r, X(5), Y(gy), std::max(1, s / 16), black);
        line(r, X(9), Y(gy), X(20), Y(gy), stroke, black);
      }
      break;
    case Icon::Back:
      line(r, X(15), Y(5), X(8), cy, stroke, black);
      line(r, X(8), cy, X(15), Y(19), stroke, black);
      break;
    case Icon::VanQuyen:  // an open scroll: the sheet, a rod across each end, a stroke of qi down the middle
      rect(r, X(6), Y(4), s * 12 / 24, s * 16 / 24, stroke, black);
      line(r, X(3), Y(4), X(21), Y(4), stroke, black);
      line(r, X(3), Y(20), X(21), Y(20), stroke, black);
      line(r, X(12), Y(7), X(10), Y(10), stroke, black);
      line(r, X(10), Y(10), X(14), Y(12), stroke, black);
      line(r, X(14), Y(12), X(11), Y(15), stroke, black);
      line(r, X(11), Y(15), X(12), Y(17), stroke, black);
      break;
    case Icon::Photo:  // a frame with mountains and a sun
      rect(r, X(3), Y(5), s * 18 / 24, s * 14 / 24, stroke, black);
      line(r, X(3), Y(16), X(8), Y(11), stroke, black);
      line(r, X(8), Y(11), X(12), Y(15), stroke, black);
      line(r, X(12), Y(15), X(15), Y(12), stroke, black);
      line(r, X(15), Y(12), X(21), Y(18), stroke, black);
      circle(r, X(16), Y(9), std::max(2, s * 2 / 24), stroke, black);
      break;
  }
}

void brandMark(const GfxRenderer& r, int cx, int cy, int size, bool black) {
  const int s = size;
  const int stroke = std::max(3, s / 22);
  const int x = cx - s / 2, y = cy - s / 2;
  r.drawRoundedRect(x, y, s, s, stroke, s * 22 / 100, black);

  // Open book on the lower half: two pages meeting at the spine, their top edges curving down to the outer corners.
  const int spineTop = y + s * 56 / 100, spineBottom = y + s * 80 / 100;
  const int halfW = s * 32 / 100;
  const int pageDrop = s * 7 / 100;   // how far the top edge sags towards the outer corner
  const int pageDepth = s * 21 / 100;  // page height at the outer edge
  constexpr int SEG = 8;
  for (int side = -1; side <= 1; side += 2) {
    int px = cx, py = spineTop;
    for (int i = 1; i <= SEG; ++i) {
      // Top edge: a gentle arc (quadratic) from the spine out to the corner.
      const int dx = halfW * i / SEG;
      const int qy = spineTop + pageDrop * i * i / (SEG * SEG) - (s * 3 / 100) * i * (SEG - i) / (SEG * SEG / 4);
      const int nx = cx + side * dx;
      line(r, px, py, nx, qy, stroke, black);
      px = nx, py = qy;
    }
    const int cornerX = px, cornerY = py;
    line(r, cornerX, cornerY, cornerX, cornerY + pageDepth, stroke, black);  // outer edge
    // Bottom edge back to the spine's foot.
    px = cornerX, py = cornerY + pageDepth;
    for (int i = 1; i <= SEG; ++i) {
      const int dx = halfW * (SEG - i) / SEG;
      const int ny = cornerY + pageDepth + (spineBottom - (cornerY + pageDepth)) * i / SEG -
                     (s * 2 / 100) * i * (SEG - i) / (SEG * SEG / 4);
      const int nx = cx + side * dx;
      line(r, px, py, nx, ny, stroke, black);
      px = nx, py = ny;
    }
    // Two lines of text on each page.
    for (int k = 1; k <= 2; ++k) {
      const int ly = spineTop + pageDepth * k / 3 + pageDrop / 2;
      line(r, cx + side * s * 7 / 100, ly, cx + side * (halfW - s * 6 / 100), ly + pageDrop / 2, std::max(2, stroke / 2),
           black);
    }
  }
  line(r, cx, spineTop, cx, spineBottom, stroke, black);  // spine

  // The ball rising from the pages.
  const int ballR = s * 17 / 100;
  const int ballCy = y + s * 36 / 100;
  circle(r, cx, ballCy, ballR, stroke, black);
  r.fillRect(cx - ballR, ballCy - stroke / 2, 2 * ballR, stroke, black);
  disc(r, cx, ballCy, ballR * 2 / 5, black);
  disc(r, cx, ballCy, ballR * 2 / 5 - stroke, !black);
}

// --- Blocks ---------------------------------------------------------------------

void statusBar(const GfxRenderer& r, const Theme& t, const char* left, const char* right) {
  const int cy = t.statusTop + (t.statusH - t.statusTop) / 2;
  const int y = textTopForCentre(r, t.caption, cy);
  if (left) text(r, t.caption, t.margin, y, left);
  if (right) text(r, t.caption, r.getScreenWidth() - t.margin - textWidth(r, t.caption, right), y, right);
}

Font titleFont(const GfxRenderer& r, const Theme& t, const char* title, const int room) {
  if (textWidth(r, t.title, title) <= room) return t.title;
  if (textWidth(r, t.cardTitle, title) <= room) return t.cardTitle;
  return Font{t.body.id, t.title.style};
}

// A title wider than its room steps down (titleFont), then is cut with an ellipsis (never past the edge).
static void fittedTitle(const GfxRenderer& r, const Theme& t, int x, int cy, const char* title, int room) {
  const Font f = titleFont(r, t, title, room);
  textFit(r, f, x, textTopForCentre(r, f, cy), title, room, true);
}

int screenTitle(const GfxRenderer& r, const Theme& t, int y, const char* title) {
  const int h = r.getLineHeight(t.title.id) + t.gap / 2;
  const int room = r.getScreenWidth() - 2 * t.margin;
  if (textWidth(r, t.title, title) <= room) {
    text(r, t.title, t.margin, y + t.gap / 4, title);
  } else {
    fittedTitle(r, t, t.margin, y + t.gap / 4 + r.getLineHeight(t.title.id) / 2, title, room);
  }
  return y + h;
}

int subScreenTitle(const GfxRenderer& r, const Theme& t, int y, const char* back, const char* title) {
  if (!t.touch) return screenTitle(r, t, y, title);
  const int h = t.controlH + mm(t, 1.0f);
  const int cy = y + h / 2;
  const int bw = textWidth(r, t.secondary, back) + t.controlH * 3 / 4 + t.pad;
  roundFrame(r, t.margin, cy - t.controlH / 2, bw, t.controlH, t.radius, t.border, true);
  icon(r, Icon::Back, t.margin + t.controlH * 3 / 8 + t.pad / 4, cy, t.controlH / 2, t.border, true);
  text(r, t.secondary, t.margin + t.controlH * 3 / 4, textTopForCentre(r, t.secondary, cy), back);
  const int tx = t.margin + bw + t.gap;
  fittedTitle(r, t, tx, cy, title, r.getScreenWidth() - t.margin - tx);
  return y + h + t.gap / 2;
}

namespace {
// Where each tab sits along a row of width w from x0: the selected tab takes its icon and name, the others share the
// rest. With no tab selected all share equally.
struct TabLayout {
  int x[MAX_TABS];
  int w[MAX_TABS];
};
TabLayout layoutTabs(const GfxRenderer& r, const TabSet& tabs, const int x0, const int w, const int iconSize,
                     const Font label, const int pad) {
  TabLayout l{};
  const int n = std::clamp(tabs.count, 1, MAX_TABS);
  const bool hasSel = tabs.selected >= 0 && tabs.selected < n;
  int selW = 0;
  if (hasSel) {
    selW = iconSize + pad / 2 + textWidth(r, label, tabs.items[tabs.selected].label) + 2 * pad;
    // Every other icon keeps at least its own width and a little air; the name is cut short before that.
    const int minOther = iconSize + pad;
    selW = std::max(std::min(selW, w - (n - 1) * minOther), w / n);
  }
  const int others = hasSel ? n - 1 : n;
  const int otherW = others > 0 ? (w - selW) / others : 0;
  int x = x0;
  for (int i = 0; i < n; ++i) {
    l.x[i] = x;
    l.w[i] = hasSel && i == tabs.selected ? selW : otherW;
    x += l.w[i];
  }
  l.w[n - 1] += x0 + w - x;  // rounding: the last tab takes what is left
  return l;
}

// A tab's badge (owner, 2026-12-17: a dot, no number): a black dot on the icon's corner (cx, cy) with a white ring that
// keeps it apart from the icon's strokes; on the selected (black) tab a white dot.
void tabBadge(const GfxRenderer& r, const Theme& t, const int cx, const int cy, const int value, const bool onBlack) {
  if (value == 0) return;
  const int d = std::max(6, mm(t, 1.3f));
  const int x = cx - d / 2 - 1, y = cy - d / 2 + 1;  // a little in from the corner, over the icon's edge
  if (onBlack) {
    r.fillRoundedRect(x, y, d, d, d / 2, Color::White);
  } else {
    r.fillRoundedRect(x - 2, y - 2, d + 4, d + 4, d / 2 + 2, Color::White);
    r.fillRoundedRect(x, y, d, d, d / 2, Color::Black);
  }
}

// One row of tabs (bar or strip) inside the box (x0, y0, w, h).
void drawTabRow(const GfxRenderer& r, const Theme& t, const TabSet& tabs, const int x0, const int y0, const int w,
                const int h, const int iconSize, const Font label, const int pad, const int stroke) {
  const TabLayout l = layoutTabs(r, tabs, x0, w, iconSize, label, pad);
  const int n = std::clamp(tabs.count, 1, MAX_TABS);
  const int cy = y0 + h / 2;
  for (int i = 0; i < n && i < tabs.count; ++i) {
    const TabItem& item = tabs.items[i];
    const bool sel = i == tabs.selected;
    int iconCx = l.x[i] + l.w[i] / 2;
    if (sel) {
      r.fillRoundedRect(l.x[i] + 1, y0, l.w[i] - 2, h, h / 2, Color::Black);
      const int room = l.w[i] - 2 * pad - iconSize - pad / 2;
      const int lw = std::min(textWidth(r, label, item.label), std::max(0, room));
      const int contentW = iconSize + pad / 2 + lw;
      const int startX = l.x[i] + (l.w[i] - contentW) / 2;
      iconCx = startX + iconSize / 2;
      icon(r, item.icon, iconCx, cy, iconSize, stroke, false);
      if (room > 0) textFit(r, label, startX + iconSize + pad / 2, textTopForCentre(r, label, cy), item.label, room, false);
    } else {
      icon(r, item.icon, iconCx, cy, iconSize, stroke, true);
    }
    tabBadge(r, t, iconCx + iconSize / 2, cy - iconSize / 2, item.badge, sel);
  }
}
}  // namespace

int tabStripTop(const GfxRenderer& r, const Theme& t) {
  return r.getScreenHeight() - t.hintBarH - t.tabStripH - mm(t, 0.4f);
}

int tabStrip(const GfxRenderer& r, const Theme& t, int y, const TabSet& tabs) {
  const int x = t.margin;
  const int w = r.getScreenWidth() - 2 * t.margin;
  const int h = t.tabStripH;
  roundFrame(r, x, y, w, h, t.radius, t.border, true);
  const int inset = t.border + 2;
  drawTabRow(r, t, tabs, x + inset, y + inset, w - 2 * inset, h - 2 * inset, h * 11 / 20,
             Font{t.caption.id, EpdFontFamily::BOLD}, t.pad, t.border);
  return y + h;
}

int tabBar(const GfxRenderer& r, const Theme& t, const TabSet& tabs) {
  const int sw = r.getScreenWidth();
  const int top = r.getScreenHeight() - t.tabBarH;
  r.fillRect(0, top, sw, t.border, true);
  const int inset = mm(t, 1.0f);
  const int pillH = std::min(t.tabBarH - t.border - 2 * inset, mm(t, 7.0f));
  const int py = top + t.border + (t.tabBarH - t.border - pillH) / 2;
  drawTabRow(r, t, tabs, inset, py, sw - 2 * inset, pillH, mm(t, 4.2f), Font{t.secondary.id, EpdFontFamily::BOLD},
             t.pad, t.border);
  return top;
}

void tabBarCell(const GfxRenderer& r, const Theme& t, const TabSet& tabs, int index, int& x, int& y, int& w, int& h) {
  const int inset = mm(t, 1.0f);
  const TabLayout l = layoutTabs(r, tabs, inset, r.getScreenWidth() - 2 * inset, mm(t, 4.2f),
                                 Font{t.secondary.id, EpdFontFamily::BOLD}, t.pad);
  const int i = std::clamp(index, 0, MAX_TABS - 1);
  x = l.x[i];
  y = r.getScreenHeight() - t.tabBarH;
  w = l.w[i];
  h = t.tabBarH;
}

int keyHints(const GfxRenderer& r, const Theme& t, const char* const labels[4], int boldIndex) {
  const int sw = r.getScreenWidth();
  // xteink-pokemon (PLAN 182): a light line as CrossInk had - no frame, no cells - over the four front keys.
  const int top = r.getScreenHeight() - t.hintBarH;
  const int cellW = sw / 4;
  const int cy = top + t.hintBarH / 2;
  for (int i = 0; i < 4; ++i) {
    const int x = i * cellW;
    const char* label = labels[i];
    if (!label) continue;
    const Font f{t.caption.id, i == boldIndex ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
    // "^" or "v" alone: a filled triangle pointing up or down.
    if ((label[0] == '^' || label[0] == 'v') && label[1] == '\0') {
      const int tri = r.getTextVerticalBounds(f.id, "H").bottom - r.getTextVerticalBounds(f.id, "H").top;
      const int cx = x + cellW / 2, hw = std::max(2, tri * 6 / 10), hh = std::max(2, tri * 4 / 10);
      const bool up = label[0] == '^';
      int xs[3] = {cx - hw, cx + hw, cx};
      int ys[3] = {up ? cy + hh : cy - hh, up ? cy + hh : cy - hh, up ? cy - hh : cy + hh};
      r.fillPolygon(xs, ys, 3, true);
      continue;
    }
    // "<" or ">" at either end of a label become filled triangles.
    std::string s(label);
    bool leftTri = !s.empty() && s[0] == '<';
    bool rightTri = !s.empty() && s.back() == '>';
    if (leftTri) s.erase(0, 1);
    if (rightTri) s.pop_back();
    while (!s.empty() && s[0] == ' ') s.erase(0, 1);
    while (!s.empty() && s.back() == ' ') s.pop_back();
    const int tri = r.getTextVerticalBounds(f.id, "H").bottom - r.getTextVerticalBounds(f.id, "H").top;
    const int triGap = s.empty() ? 0 : t.pad / 2;
    const int tw = (s.empty() ? 0 : textWidth(r, f, s.c_str())) + (leftTri ? tri + triGap : 0) + (rightTri ? tri + triGap : 0);
    int px = x + (cellW - tw) / 2;
    if (leftTri) {
      triangle(r, px + tri / 2, cy, tri, false);
      px += tri + triGap;
    }
    if (!s.empty()) {
      text(r, f, px, textTopForCentre(r, f, cy), s.c_str());
      px += textWidth(r, f, s.c_str()) + triGap;
    }
    if (rightTri) triangle(r, px + tri / 2, cy, tri, true);
  }
  return top;
}

void card(const GfxRenderer& r, const Theme& t, int x, int y, int w, int h, bool focused) {
  roundFrame(r, x, y, w, h, t.radius, t.border, true);
  if (focused) {
    const int o = t.focusGap + t.focus;
    roundFrame(r, x - o, y - o, w + 2 * o, h + 2 * o, t.radius + o, t.focus, true);
  }
}

void progressBar(const GfxRenderer& r, const Theme& t, int x, int y, int w, int h, int permille) {
  rect(r, x, y, w, h, t.border, true);
  const int inner = w - 2 * t.border;
  const int fill = inner * std::clamp(permille, 0, 1000) / 1000;
  if (fill > 0) r.fillRect(x + t.border, y + t.border, fill, h - 2 * t.border, true);
}

int overline(const GfxRenderer& r, const Theme& t, int x, int y, const char* label) {
  r.drawText(t.caption.id, x, y, label, true, EpdFontFamily::REGULAR, BidiUtils::BidiBaseDir::AUTO, 1);
  return y + r.getLineHeight(t.caption.id);
}

int chipHeight(const Theme& t) { return t.controlH; }

int chipWidth(const GfxRenderer& r, const Theme& t, const char* label) {
  return textWidth(r, t.secondary, label) + t.pad * 3 / 2;
}

int chip(const GfxRenderer& r, const Theme& t, int x, int y, const char* label, bool selected, const int width) {
  const int w = width > 0 ? width : chipWidth(r, t, label);
  const int h = chipHeight(t);
  if (selected) roundFill(r, x, y, w, h, t.radius, true);
  roundFrame(r, x, y, w, h, t.radius, t.border, true);
  textCentred(r, t.secondary, x, w, y + h / 2, label, !selected);
  return w;
}

void row(const GfxRenderer& r, const Theme& t, int x, int y, int w, const char* label, const char* value,
         RowStyle style) {
  const int h = t.rowH;
  const int cy = y + h / 2;
  const bool ink = !style.selected;
  int inner = 0;
  if (style.selected) {
    r.fillRect(x - t.pad, y, w + 2 * t.pad, h, true);
    inner = 0;
  }
  int right = x + w - inner - (style.reserve > 0 ? style.reserve + t.gap : 0);
  if (style.chevron) {
    const int cs = r.getLineHeight(t.secondary.id) * 7 / 10;
    icon(r, Icon::Chevron, right - cs / 2, cy, cs, t.border, ink);
    right -= cs + t.pad / 2;
  }
  const Font f{t.body.id, style.selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
  int valueW = 0;
  if (value && *value) {
    valueW = textWidth(r, t.secondary, value);
    // Half the row, or what a short label leaves.
    if (valueW > w / 2) {
      const int labelNeeds = label ? textWidth(r, f, label) : 0;
      valueW = std::min(valueW, std::max(w / 2, right - x - inner - t.gap - labelNeeds));
    }
    textFit(r, t.secondary, right - valueW, textTopForCentre(r, t.secondary, cy), value, valueW, ink);
  }
  const int labelW = right - valueW - t.gap - x - inner;
  bool drawn = false;
  if (label && labelW > 0 && textWidth(r, f, label) > labelW) {
    // Too long for one line: two lines in the row's height (the smaller font when the body's two lines do not
    // fit), the second one ellipsised if it still overflows.
    // Two body lines only with some air above and below; else the secondary font.
    Font lf = f;
    int lh = r.getLineHeight(lf.id);
    if (2 * lh + t.pad > h) {
      lf = Font{t.secondary.id, f.style};
      lh = r.getLineHeight(lf.id);
    }
    if (2 * lh <= h) {
      const auto lines = r.wrappedText(lf.id, label, labelW, 2, lf.style);
      if (lines.size() == 1) {  // the smaller font holds it on one line
        text(r, lf, x + inner, textTopForCentre(r, lf, cy), lines[0].c_str(), ink);
        drawn = true;
      } else if (lines.size() == 2) {
        int ty = cy - lh;
        for (const auto& line : lines) {
          text(r, lf, x + inner, ty, line.c_str(), ink);
          ty += lh;
        }
        drawn = true;
      }
    }
  }
  if (!drawn) textFit(r, f, x + inner, textTopForCentre(r, f, cy), label, labelW, ink);
  if (style.divider && !style.selected) r.fillRect(x, y + h - t.hairline, w, t.hairline, true);
}

void categoryRow(const GfxRenderer& r, const Theme& t, int x, int y, int w, Icon ic, const char* label,
                 const char* summary, bool selected) {
  const int h = t.bigRowH;
  const bool ink = !selected;
  if (selected) r.fillRect(x - t.pad, y, w + 2 * t.pad, h, true);
  const int iconSize = mm(t, 4.0f);
  icon(r, ic, x + iconSize / 2, y + h / 2, iconSize, t.border, ink);
  const int tx = x + iconSize + t.gap;
  const int cs = r.getLineHeight(t.secondary.id) * 7 / 10;
  const int tw = x + w - tx - cs - t.gap;
  const int lh1 = r.getLineHeight(t.body.id);
  const int lh2 = r.getLineHeight(t.secondary.id);
  const int top = y + (h - lh1 - lh2) / 2;
  textFit(r, Font{t.body.id, EpdFontFamily::BOLD}, tx, top, label, tw, ink);
  textFit(r, t.secondary, tx, top + lh1, summary, tw, ink);
  icon(r, Icon::Chevron, x + w - cs / 2, y + h / 2, cs, t.border, ink);
  if (!selected) r.fillRect(x, y + h - t.hairline, w, t.hairline, true);
}

void toggle(const GfxRenderer& r, const Theme& t, int xRight, int cy, bool on, bool inverted) {
  const int h = t.controlH * 4 / 5;
  const int w = h * 9 / 5;
  const int x = xRight - w;
  const int y = cy - h / 2;
  const bool ink = !inverted;
  const int knob = h - 2 * t.border - 4;
  if (on) {
    roundFill(r, x, y, w, h, h / 2, ink);
    disc(r, x + w - t.border - 2 - knob / 2, cy, knob / 2, !ink);
  } else {
    roundFill(r, x, y, w, h, h / 2, !ink);
    roundFrame(r, x, y, w, h, h / 2, t.border, ink);
    circle(r, x + t.border + 2 + knob / 2, cy, knob / 2, t.border, ink);
  }
}

void segmented(const GfxRenderer& r, const Theme& t, int xRight, int cy, const char* const* labels, int count,
               int selected, bool inverted) {
  const int h = t.controlH;
  int widths[8];
  int total = 0;
  count = std::min(count, 8);
  for (int i = 0; i < count; ++i) {
    widths[i] = textWidth(r, t.secondary, labels[i]) + 2 * t.pad;
    total += widths[i];
  }
  const bool ink = !inverted;
  int x = xRight - total;
  const int y = cy - h / 2;
  roundFill(r, x, y, total, h, t.radius, !ink);
  for (int i = 0; i < count; ++i) {
    const bool sel = i == selected;
    if (sel) {
      r.fillRoundedRect(x, y, widths[i], h, t.radius, i == 0, i == count - 1, i == 0, i == count - 1,
                        ink ? Color::Black : Color::White);
    } else if (i > 0 && i - 1 != selected) {
      r.fillRect(x, y, t.border, h, ink);
    }
    textCentred(r, t.secondary, x, widths[i], cy, labels[i], sel ? !ink : ink);
    x += widths[i];
  }
  roundFrame(r, xRight - total, y, total, h, t.radius, t.border, ink);
}

void radio(const GfxRenderer& r, const Theme& t, int cx, int cy, bool on, bool inverted) {
  const int radius = t.controlH * 2 / 5;
  const bool ink = !inverted;
  circle(r, cx, cy, radius, t.border, ink);
  if (on) disc(r, cx, cy, radius - t.border - std::max(2, radius / 4), ink);
}

void stepper(const GfxRenderer& r, const Theme& t, int xRight, int cy, const char* value, bool inverted) {
  const bool ink = !inverted;
  const Font vf{t.secondary.id, EpdFontFamily::BOLD};
  const int vw = std::max(textWidth(r, vf, value), textWidth(r, vf, "00"));
  if (t.touch) {
    const int b = t.controlH;
    const int x2 = xRight - b;
    const int x1 = x2 - t.pad - vw - t.pad - b;
    for (int bx : {x1, x2}) {
      roundFill(r, bx, cy - b / 2, b, b, t.radius, !ink);
      roundFrame(r, bx, cy - b / 2, b, b, t.radius, t.border, ink);
      r.fillRect(bx + b / 4, cy - t.border / 2, b / 2, t.border, ink);  // minus
    }
    r.fillRect(x2 + b / 2 - t.border / 2, cy - b / 4, t.border, b / 2, ink);  // plus's upright
    textCentred(r, vf, x1 + b + t.pad, vw, cy, value, ink);
    return;
  }
  // Buttons: ◀ value ▶ while selected, the value alone otherwise.
  const int tri = r.getTextVerticalBounds(vf.id, "H").bottom - r.getTextVerticalBounds(vf.id, "H").top;
  if (inverted) {
    triangle(r, xRight - tri / 2, cy, tri, true, ink);
    textCentred(r, vf, xRight - tri - t.pad - vw, vw, cy, value, ink);
    triangle(r, xRight - tri - t.pad - vw - t.pad - tri / 2, cy, tri, false, ink);
  } else {
    textCentred(r, t.secondary, xRight - vw, vw, cy, value, ink);
  }
}

// --- Unified controls ---

int segmentedWidth(const GfxRenderer& r, const Theme& t, const char* const* labels, const int count) {
  int total = 0;
  for (int i = 0; i < count; ++i) total += textWidth(r, t.secondary, labels[i]) + 2 * t.pad;
  return total;
}

bool segmentedFill(const GfxRenderer& r, const Theme& t, const int x, const int cy, const int w,
                   const char* const* labels, int count, const int selected, const bool inverted) {
  count = std::clamp(count, 1, 8);
  const int cell = w / count;
  for (int i = 0; i < count; ++i) {
    if (textWidth(r, t.secondary, labels[i]) + t.pad > cell) return false;
  }
  const int h = t.controlH;
  const int y = cy - h / 2;
  const bool ink = !inverted;
  roundFill(r, x, y, w, h, t.radius, !ink);
  for (int i = 0; i < count; ++i) {
    const int cx = x + i * cell;
    const int cw = i == count - 1 ? w - i * cell : cell;
    const bool sel = i == selected;
    if (sel) {
      r.fillRoundedRect(cx, y, cw, h, t.radius, i == 0, i == count - 1, i == 0, i == count - 1,
                        ink ? Color::Black : Color::White);
    } else if (i > 0 && i - 1 != selected) {
      r.fillRect(cx, y, t.border, h, ink);
    }
    textCentred(r, t.secondary, cx, cw, cy, labels[i], sel ? !ink : ink);
  }
  roundFrame(r, x, y, w, h, t.radius, t.border, ink);
  return true;
}

int segmentedCellAt(const int x, const int w, const int count, const int px) {
  if (count <= 0 || w <= 0) return 0;
  return std::clamp((px - x) * count / w, 0, count - 1);
}

int stepButtonSize(const Theme& t) {
  // Touch: a 7 mm button (its touch area reaches further, see barRow). Buttons: only a sign of the keys.
  return t.touch ? mm(t, 7.0f) : t.controlH;
}

void stepButton(const GfxRenderer& r, const Theme& t, const int x, const int y, const int size, const bool plus,
                const bool solid) {
  const int stroke = std::max(t.border + 1, size / 12);
  roundFill(r, x, y, size, size, t.radius, solid);
  roundFrame(r, x, y, size, size, t.radius, t.border, true);
  const int arm = size * 3 / 10;
  const int cx = x + size / 2;
  const int cy = y + size / 2;
  r.fillRect(cx - arm, cy - stroke / 2, 2 * arm, stroke, !solid);
  if (plus) r.fillRect(cx - stroke / 2, cy - arm, stroke, 2 * arm, !solid);
}

void barTrack(const GfxRenderer& r, const Theme& t, const int x, const int y, const int w, const int h,
              const int permille) {
  const int radius = h / 2;
  roundFill(r, x, y, w, h, radius, false);
  const int fill = w * std::clamp(permille, 0, 1000) / 1000;
  if (fill > 0) {
    // The filled part keeps the pill's round left end; its right end is square (a rounded clip of a black bar).
    r.fillRoundedRect(x, y, std::max(fill, std::min(w, 2 * radius)), h, radius, true, fill >= w, true, fill >= w,
                      Color::Black);
  }
  roundFrame(r, x, y, w, h, radius, t.border, true);
}

void barCells(const GfxRenderer& r, const Theme& t, const int x, const int y, const int w, const int h,
              int count, const int filled) {
  count = std::max(1, count);
  const int gap = std::max(2, t.border * 2);
  const int cell = (w - (count - 1) * gap) / count;
  const int radius = std::max(2, t.radius / 2);
  for (int i = 0; i < count; ++i) {
    const int cx = x + i * (cell + gap);
    const int cw = i == count - 1 ? x + w - cx : cell;
    if (i < filled) {
      roundFill(r, cx, y, cw, h, radius, true);
    } else {
      roundFill(r, cx, y, cw, h, radius, false);
      roundFrame(r, cx, y, cw, h, radius, t.border, true);
    }
  }
}

int barRowHeight(const GfxRenderer& r, const Theme& t) {
  return t.pad / 2 + r.getLineHeight(t.body.id) + t.pad / 2 + stepButtonSize(t) + t.pad;
}

BarHits barRow(const GfxRenderer& r, const Theme& t, const int x, const int y, const int w, const char* label,
               const char* value, int steps, int index, const bool focused, const bool editing, const bool divider,
               const bool choices) {
  steps = std::max(2, steps);
  index = std::clamp(index, 0, steps - 1);
  const int h = barRowHeight(r, t);
  if (focused) {
    const int stroke = editing ? t.focus : t.border;
    roundFrame(r, x - t.pad / 2, y + t.hairline, w + t.pad, h - 2 * t.hairline, t.radius, stroke, true);
  }
  const int lh = r.getLineHeight(t.body.id);
  const int ty = y + t.pad / 2;
  const Font vf{t.body.id, EpdFontFamily::BOLD};
  const int vw = value && *value ? std::min(textWidth(r, vf, value), w / 2) : 0;
  if (vw > 0) textFit(r, vf, x + w - vw, ty, value, vw);
  const Font lf{t.body.id, focused ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
  textFit(r, lf, x, ty, label, w - vw - t.gap);

  const int b = stepButtonSize(t);
  const int by = ty + lh + t.pad / 2;
  const int gap = t.gap;
  stepButton(r, t, x, by, b, false, editing);
  stepButton(r, t, x + w - b, by, b, true, editing);
  const int barX = x + b + gap;
  const int barW = std::max(1, w - 2 * (b + gap));
  const int steps1 = steps - 1;
  if (choices && steps <= BAR_MAX_CELLS) {
    // One cell per option, the chosen one and those before it filled.
    const int barH = std::max(t.controlH / 2, b * 3 / 5);
    barCells(r, t, barX, by + (b - barH) / 2, barW, barH, steps, index + 1);
  } else if (!choices && steps <= BAR_MAX_CELLS + 1) {
    // Cells: one per step above the lowest (the lowest = none filled).
    const int barH = std::max(t.controlH / 2, b * 3 / 5);
    barCells(r, t, barX, by + (b - barH) / 2, barW, barH, steps1, index);
  } else {
    const int barH = std::max(t.controlH / 2, b * 3 / 5);
    barTrack(r, t, barX, by + (b - barH) / 2, barW, barH, index * 1000 / steps1);
  }
  if (divider && !focused) r.fillRect(x, y + h - t.hairline, w, t.hairline, true);

  BarHits hits;
  // The controls' strip only (from half a gap above the buttons to the row's end): a tap on the label line changes
  // nothing.
  const int hy = by - t.pad / 2;
  const int hh = y + h - hy;
  hits.minus = Box{x - t.pad, hy, b + t.pad + gap / 2, hh};
  hits.plus = Box{x + w - b - gap / 2, hy, b + gap / 2 + t.pad, hh};
  hits.bar = Box{barX, hy, barW, hh};
  return hits;
}

int barIndexAt(const Box& bar, int steps, const int px, const bool choices) {
  steps = std::max(2, steps);
  if (bar.w <= 0) return 0;
  const int steps1 = steps - 1;
  if (choices && steps <= BAR_MAX_CELLS) return std::clamp((px - bar.x) * steps / bar.w, 0, steps1);
  if (!choices && steps <= BAR_MAX_CELLS + 1) {
    // A tap on cell i fills it (index i + 1); a tap left of the first cell's middle empties the bar.
    const int cell = std::clamp((px - bar.x) * steps1 / bar.w, 0, steps1 - 1);
    const int cellW = bar.w / steps1;
    if (cell == 0 && px - bar.x < cellW / 3) return 0;
    return cell + 1;
  }
  return std::clamp(((px - bar.x) * steps1 + bar.w / 2) / bar.w, 0, steps1);
}

int stackedRowHeight(const GfxRenderer& r, const Theme& t) {
  return t.pad / 2 + r.getLineHeight(t.body.id) + t.pad / 2 + t.controlH + t.pad;
}

int stackedRow(const GfxRenderer& r, const Theme& t, const int x, const int y, const int w, const char* label,
               const bool focused, const bool divider) {
  const int h = stackedRowHeight(r, t);
  if (focused) roundFrame(r, x - t.pad / 2, y + t.hairline, w + t.pad, h - 2 * t.hairline, t.radius, t.border, true);
  const Font lf{t.body.id, focused ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
  const int ty = y + t.pad / 2;
  textFit(r, lf, x, ty, label, w);
  if (divider && !focused) r.fillRect(x, y + h - t.hairline, w, t.hairline, true);
  return ty + r.getLineHeight(t.body.id) + t.pad / 2 + t.controlH / 2;
}

void dim(const GfxRenderer& r, const int x, const int y, const int w, const int h) {
  for (int py = y; py < y + h; ++py) {
    for (int px = x + ((x + py) & 1); px < x + w; px += 2) r.drawPixel(px, py, false);
  }
}

int disabledRowHeight(const GfxRenderer& r, const Theme& t) {
  return std::max(t.rowH, t.pad / 2 + r.getLineHeight(t.body.id) + t.pad / 4 + r.getLineHeight(t.secondary.id) + t.pad / 2);
}

void disabledRow(const GfxRenderer& r, const Theme& t, const int x, const int y, const int w, const char* label,
                 const char* value, const char* reason, const bool focused, const bool divider) {
  const int h = disabledRowHeight(r, t);
  const int bodyH = r.getLineHeight(t.body.id);
  const int smallH = r.getLineHeight(t.secondary.id);
  const int top = y + (h - bodyH - t.pad / 4 - smallH) / 2;
  int valueW = 0;
  if (value && *value) {
    valueW = std::min(textWidth(r, t.secondary, value), w / 2);
    textFit(r, t.secondary, x + w - valueW, top + (bodyH - smallH) / 2, value, valueW);
  }
  textFit(r, t.body, x, top, label, std::max(0, w - valueW - t.gap));
  if (reason && *reason) textFit(r, t.secondary, x, top + bodyH + t.pad / 4, reason, w);
  dim(r, x, y + t.hairline, w, h - 2 * t.hairline);
  if (focused) roundFrame(r, x - t.pad / 2, y + t.hairline, w + t.pad, h - 2 * t.hairline, t.radius, t.border, true);
  if (divider && !focused) r.fillRect(x, y + h - t.hairline, w, t.hairline, true);
}

}  // namespace ink
