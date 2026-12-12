#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

// xteink-pokemon: CBZ comics (PLAN 119). Plain C++ (host-tested): which ZIP entries are pages and in what order,
// ComicInfo.xml, and the page geometry (fit, 2x2 zoom tiles, double pages). The reader does the I/O.
namespace comic {

// Whether a ZIP entry is a page the firmware can draw: .jpg / .jpeg / .png / .gif (case-insensitive), not a
// folder, not under __MACOSX/, not a hidden file (a name starting with '.').
bool isPageName(std::string_view entryName);

// Natural order, case-insensitive: digit runs compare as numbers ("p2" < "p10"); equal numbers with more leading
// zeros first ("01" < "1"); names equal but for case fall back to a case-sensitive compare, so the order is total.
bool naturalLess(std::string_view a, std::string_view b);

// The pages of a comic in reading order. The names live in one buffer: a comic of 2,000 pages with 100-byte names
// kept as separate strings took ~240 KB of the reader's internal RAM (small blocks never go to PSRAM).
class PageList {
 public:
  // Offer every ZIP entry name; pages are kept.
  void offer(std::string_view entryName);
  // Sorts the pages (call once, after the last offer).
  void finish();
  size_t size() const { return order_.size(); }
  // The entry name of a page (null-terminated: at(i).data() is a C string).
  std::string_view at(size_t index) const;
  bool empty() const { return order_.empty(); }
  // ComicInfo.xml's entry name if offered (the one at the top level wins).
  const std::string& infoEntry() const { return infoEntry_; }
  // Entries that look like pages the firmware cannot draw (.webp, .bmp, .avif...): for the "no pages" message.
  size_t unsupportedImages() const { return unsupported_; }

 private:
  std::string names_;             // every page name, each followed by '\0'
  std::vector<uint32_t> order_;   // start of each page's name in names_, in reading order after finish()
  std::string infoEntry_;
  size_t unsupported_ = 0;
};

struct Info {
  std::string series;
  std::string title;
  std::string number;
  std::string writer;
  bool manga = false;  // <Manga>YesAndRightToLeft</Manga>: read right to left

  // "Series #Number" / "Title", whichever the file gives; empty if none.
  std::string displayTitle() const;
};

// ComicInfo.xml (the ComicRack schema). Unknown or missing tags are left empty.
Info parseComicInfo(std::string_view xml);

struct Rect {
  int x = 0;
  int y = 0;
  int width = 0;
  int height = 0;
  bool operator==(const Rect& o) const { return x == o.x && y == o.y && width == o.width && height == o.height; }
};

// The image scaled to fit the area, keeping its aspect ratio, centred. Never upscaled past `maxScale` times.
Rect fitRect(int imageWidth, int imageHeight, int areaWidth, int areaHeight, float maxScale = 4.0f);

// A page wider than tall: a double page, shown on a landscape screen.
inline bool isDoublePage(int imageWidth, int imageHeight) { return imageWidth > imageHeight; }

constexpr int ZOOM_TILES = 4;
constexpr int ZOOM_OVERLAP_PERCENT = 10;

// Zoom tile `index` (0-3) of an image, in reading order: top left, top right, bottom left, bottom right; right to
// left (manga): top right, top left, bottom right, bottom left. Each tile is a little over half of the image each
// way, so neighbours overlap by ZOOM_OVERLAP_PERCENT of the image.
Rect zoomTile(int imageWidth, int imageHeight, int index, bool rightToLeft);

// Panels of a page (PLAN 145), found the way most comic converters do (an X-Y cut): the page splits along white
// gutters - rows, then columns, again inside each part - and every part that splits no further is a panel, trimmed
// to its ink and padded a little. `values` is the page as drawn, one byte a pixel, 0 = black ... 3 = white (any
// value under 3 is ink). Panels come in reading order: top to bottom, and in a row left to right (right to left for
// manga). Specks (page numbers) are dropped. An empty list means "no panels worth stepping through": the page has
// one panel, too many (over MAX_PANELS), or no white gutters.
constexpr int MAX_PANELS = 16;
std::vector<Rect> findPanels(const uint8_t* values, int width, int height, bool rightToLeft);

// How a panel is shown: the scale (times the page's own drawn size) that fits it on the screen, at most maxZoom.
float panelScale(const Rect& panel, int screenWidth, int screenHeight, float maxZoom);

}  // namespace comic
