#pragma once

#include <cstdint>
#include <string>

// xteink-pokemon: CBZ comics converted on the reader into an XTCH book of screens (PLAN 147): each page decoded
// once, a double page turned to landscape, a page with panels one screen per panel, else the page fitted ("mix").
// The owner starts and stops a comic from the Library (hold the book); the work runs on its own task whenever the
// reader is left alone (no input for a few seconds, not in a comic), page by page, and gives way at once to any input.
// Progress survives sleep and restarts (the job files in the comic's cache). A finished book opens instead of the CBZ
// (Xtc::convertedPath). The swipe-down panel shows the progress with Pause and Stop.
namespace comic_convert {

#if defined(CROSSINK_COMIC)
constexpr bool AVAILABLE = true;
#else
constexpr bool AVAILABLE = false;
#endif

enum class BookState : uint8_t { None, Queued, Converting, Done };

// How a comic is converted, chosen when it is started. Layout as comic::convert::Layout: Mix turns a double page to
// landscape, Portrait keeps every screen upright (a double page in two halves), Landscape turns every screen.
enum class Layout : uint8_t { Mix = 0, Portrait = 1, Landscape = 2 };
struct Options {
  bool levels16 = false;    // 16 gray levels (a panel with them: the Metalio Plus), else 4
  bool rightToLeft = true;  // manga: panels and a double page's halves read right to left
  Layout layout = Layout::Mix;
};
// A panel that shows 16 levels (else the option is not offered).
bool levels16Available();
// The options to offer when a comic is started: its own if a conversion of it was begun (so a stopped one goes on
// rather than starting over), else the last ones chosen, else the defaults.
Options savedOptions(const std::string& path);

struct Status {
  bool active = false;   // a comic is queued
  bool paused = false;   // the owner paused the work
  bool working = false;  // a page is being converted now
  bool failed = false;   // the last comic stopped on an error (card full, unreadable)
  std::string path;      // the comic being converted
  std::string title;
  uint32_t pagesDone = 0;
  uint32_t pageCount = 0;
  uint32_t screens = 0;
  uint8_t queued = 0;  // comics waiting after this one
};

// Reads the saved queue (boot, after the card and settings).
void begin();
// Adds a comic to the queue with its options (true if queued or already there; false if it cannot be).
bool start(const std::string& path, const Options& options);
// Takes a comic off the queue; what it converted so far stays, a later start goes on from there.
void stop(const std::string& path);
// Removes a finished conversion (the comic opens as the CBZ again).
bool removeConverted(const std::string& path);
void setPaused(bool paused);
BookState stateOf(const std::string& path);
Status status();

// From the main loop, every pass. The work goes on at once, input or not (the owner asked for it to start when
// they start it, 2026-12-12); `blocked` (USB Drive owns the card) stops the page in progress and holds the work.
void tick(bool userInput, bool blocked);
// A comic reader is open (its own page decodes need the memory): no conversion meanwhile.
void setComicReaderOpen(bool open);
// True while a page is being converted (the CPU stays at full speed: clock changes mid-decode crashed the Plus).
bool working();
// True while a conversion is queued and not paused: the CPU clock must not change then. On the Plus a clock
// change switches the MSPI (PSRAM) speed under the conversion task on the other core, which corrupted memory and
// crashed the unit (2026-12-12, an I2C handle overwritten mid-conversion).
bool holdsFullClock();

// On a charger with a comic queued (not paused), the reader stays awake until the queue is done.
bool keepsAwake(bool usbConnected);
// Before deep sleep: stop the page in progress and wait (a little) for the task to let go of the card.
void suspendForSleep();

}  // namespace comic_convert
