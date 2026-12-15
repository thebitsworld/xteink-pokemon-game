#pragma once

#include <cstdint>
#include <string>

class Epub;
class GfxRenderer;

// Book covers for the Library, Today and the Carousel: one thumbnail per book, kept on the card in the book's cache
// folder at a single size (the Carousel's middle cover, the largest any of them draws) and scaled down when drawn
// smaller, so each cover is decoded once. Decoding needs a large free block; the card copy is read row by row.
//
// Every decode, and the free RAM on the screens that decode, is written to /.crosspoint/cover-ram-log.txt (CSV,
// kept under ~32 KB with one older copy), so the room a reader really has can be read off its card.
namespace cover_cache {

constexpr uint32_t MIN_BLOCK_FOR_DECODE = 64 * 1024;
constexpr unsigned long BOOT_SETTLE_MS = 10000;

struct Size {
  int w = 0;
  int h = 0;
};

// The one stored size: from the screen's short side, so turning the reader keeps it.
Size storedSize(const GfxRenderer& renderer);

// The card path of a book's stored cover, from its thumbnail template (RecentBook::coverBmpPath); empty if none.
std::string storedPath(const std::string& coverTemplate, const GfxRenderer& renderer);

// Largest block one decode can use (PSRAM counted on readers that send big allocations there).
uint32_t largestBlock();
bool roomForDecode();

// Later: not now (the first seconds after boot, or the X3 / X4 Library scan running): try again on a later pass.
enum class Result { Made, AlreadyThere, NoRoom, Failed, Cancelled, Later };

// True when two tries failed with room to spare (the first leaves "<stored>.failed1"): the book's cover cannot be
// decoded, so no screen tries again. The markers live in the book's cache folder, so deleting the cache retries it.
bool knownWithoutCover(const std::string& storedCoverPath);

// Makes the stored cover if it is missing. `place` names the screen in the log. `loaded` is an EPUB already loaded
// by the caller (the reader), which saves parsing its package again. Failed at once for a book knownWithoutCover.
// Screens other than the reader ("reader") get Later during the first BOOT_SETTLE_MS and while the C3's background
// Library scan runs: the first carousel cover after a boot failed there with 114 KB free (the scan took the RAM).
// `cancel` (with its context): a background task's own stop test (cover_worker), used instead of the screen's;
// such a make leaves the renderer's font caches alone. One make runs at a time: a second caller waits.
Result make(const std::string& bookPath, const std::string& coverTemplate, GfxRenderer& renderer, const char* place,
            const Epub* loaded = nullptr, bool (*cancel)(void* context) = nullptr, void* cancelContext = nullptr);

// The screen's "a key or touch is waiting" test. make() polls it while it reads the package and decodes (JPEG and
// PNG) and returns Cancelled when it says yes, so a screen making covers answers keys at once instead of after a
// decode of up to 17 s (a 2048x3072 PNG on the X3). Not used for the reader. nullptr clears.
void setCancelCheck(bool (*check)(void* context), void* context);

// Draws the stored cover fitted and centred in the box, framed; else a cover made earlier at exactly this size (older
// firmware). False when the card has neither: the caller draws its placeholder.
bool draw(const GfxRenderer& renderer, const std::string& coverTemplate, int x, int y, int w, int h);

// The stored cover turned away from the viewer (the Carousel's side books): squeezed into w columns whose height runs
// from hL at the left edge to hR at the right, each column centred on the taller edge (the box is w x max(hL, hR) at
// x, y), outlined. Only black is drawn: clear the box first. False when the card has no stored cover.
bool drawTilted(const GfxRenderer& renderer, const std::string& coverTemplate, int x, int y, int w, int hL, int hR);

// The outline drawTilted gives a cover, for a placeholder of the same shape.
void drawTiltedOutline(const GfxRenderer& renderer, int x, int y, int w, int hL, int hR);

// One log line: the free heap and largest blocks now, with an event name and a detail.
void logRam(const char* place, const char* event, const char* detail = "", long durationMs = -1);

}  // namespace cover_cache
