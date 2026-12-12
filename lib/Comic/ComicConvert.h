#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

#include "Comic.h"

// xteink-pokemon: a CBZ comic converted on the reader into an XTCH book of screens (PLAN 147). Plain C++
// (host-tested): what screens a page makes ("mix": a double page turned to landscape, a page with panels one screen
// per panel, else the page), drawing a screen from the page's gray, the XTH page bits and the XTCH header, page table
// and chapter rows. The firmware does the decoding and the file I/O (ComicConverter).
namespace comic::convert {

// One screen of the converted book: the part of the source page it shows, and whether it is drawn turned a quarter
// (a double page on a portrait screen; read with the reader turned clockwise, as the CBZ reader draws it).
struct Screen {
  Rect source;
  bool turned = false;
};

// Called once per row (or block of rows) by every long loop here: the firmware lets other tasks run from it (the
// conversion task otherwise held its core past the task watchdog). Null on the host.
using YieldHook = void (*)();
void setYieldHook(YieldHook hook);

// How far past the image's own pixels a panel is enlarged (softer past that; also bounds the work per screen).
constexpr float MAX_UPSCALE = 2.0f;

// How pages are laid on the (portrait) screen. Mix: a double page turned to landscape, the rest upright. Portrait:
// nothing turned, a double page cut in its two halves (in reading order). Landscape: every screen turned.
enum class Layout : uint8_t { Mix = 0, Portrait = 1, Landscape = 2 };

// The screens of a page of sourceWidth x sourceHeight (panels in source pixels, in reading order).
std::vector<Screen> planPage(int sourceWidth, int sourceHeight, const std::vector<Rect>& panels,
                             Layout layout = Layout::Mix, bool rightToLeft = false);

// The page's gray (0 = black ... 255 = white), scaled to fit width x height (aspect kept, the size given is the
// fitted one), as the four values comic::findPanels reads (0 black ... 3 white; thresholds 64 / 128 / 200).
void panelValues(const uint8_t* gray, int sourceWidth, int sourceHeight, int width, int height, uint8_t* values);

// Draws a screen: the source part scaled to fit screenWidth x screenHeight (at most MAX_UPSCALE times its pixels),
// centred on white; a turned screen fits the part on the landscape screen and turns it into the portrait buffer.
// `out` is screenWidth x screenHeight grays.
void drawScreen(const uint8_t* gray, int sourceWidth, int sourceHeight, const Screen& screen, int screenWidth,
                int screenHeight, uint8_t* out);

// XTH page bits for grays (width x height): Bayer-dithered to four levels, two planes, column-major right to left,
// 8 rows a byte, MSB first. 0 = white, 1 = dark gray, 2 = light gray, 3 = black. `planes` is xthBytes(width, height).
size_t xthBytes(int width, int height);
void packXth(const uint8_t* gray, int width, int height, uint8_t* planes);

// 16 levels (Metalio Plus): after a page's XTH bits, its levels, row-major, two pixels a byte (the even x in the
// high nibble), 0 black ... 15 white, ordered-dithered as GfxRenderer::gray16Level. The XTH bits are then the
// levels' own four tones (levelCode), so the reader can tell from a level the tone the glass shows under it.
size_t levelBytes(int width, int height);
uint8_t grayLevel16(uint8_t gray, int x, int y);
// The 2-bit tone of a level: 0 black, 1 dark gray, 2 light gray, 3 white (GfxRenderer's bitmap value).
inline uint8_t levelCode(const uint8_t level) { return static_cast<uint8_t>((level * 3 + 7) / 15); }
void packLevels(const uint8_t* gray, int width, int height, uint8_t* planes, uint8_t* levels);

// Byte layouts of the XTCH file: [header 56][title 128][author 64][pages: 22-byte XTH header + bits]...
// [chapter rows 96 each + an empty row][page table 16 each]. Little-endian.
constexpr size_t HEADER_BYTES = 56;
constexpr size_t TITLE_BYTES = 128;
constexpr size_t AUTHOR_BYTES = 64;
constexpr size_t FIRST_PAGE_OFFSET = HEADER_BYTES + TITLE_BYTES + AUTHOR_BYTES;
constexpr size_t PAGE_HEADER_BYTES = 22;
constexpr size_t TABLE_ENTRY_BYTES = 16;
constexpr size_t CHAPTER_ROW_BYTES = 96;
constexpr uint32_t MAX_SCREENS = 65535;  // the header's page count is 16 bits

// The 56-byte header; chapterOffset 0 when there are no chapters.
void header(uint8_t* out, uint32_t pageCount, bool rightToLeft, uint64_t pageTableOffset, uint64_t chapterOffset);
// The title + author block (FIRST_PAGE_OFFSET - HEADER_BYTES bytes), each cut to fit with a terminating zero.
void metadata(uint8_t* out, std::string_view title, std::string_view author);
// A page's 22-byte XTH header.
void pageHeader(uint8_t* out, int width, int height);
// A page table entry.
void tableEntry(uint8_t* out, uint64_t offset, uint32_t size, int width, int height);
// A chapter row: name (cut to 79 bytes on a UTF-8 boundary), first and last screen (0-based; stored 1-based).
void chapterRow(uint8_t* out, std::string_view name, uint32_t firstScreen, uint32_t lastScreen);

}  // namespace comic::convert
