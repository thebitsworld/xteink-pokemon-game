#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

// xteink-pokemon (PLAN 183): the quotes under Today's Carousel covers. The set in use is the first that has a quote:
// /quotes.txt at the card's root (the reader's own, one "quote — author" a line), the set downloaded over Wi-Fi for
// the reader's language (/.crosspoint/quotes/quotes-<lang>.txt), then about 30 built in. Today never turns Wi-Fi on.
namespace quotes {

inline constexpr const char* CARD_FILE = "/quotes.txt";
inline constexpr const char* DOWNLOAD_DIR = "/.crosspoint/quotes";

enum class Source : uint8_t { CardFile, Downloaded, BuiltIn };

struct SetInfo {
  Source source = Source::BuiltIn;
  uint16_t count = 0;    // good quotes in the set in use
  uint16_t skipped = 0;  // its lines skipped as too long or badly formed
};

// The set in use, read once and kept; refresh reads the card again (after a download, or on the settings page).
const SetInfo& info(bool refresh = false);

// The downloaded set's file and its address, for the reader's language (English for a language without a set).
std::string downloadedPath();
std::string downloadUrl();

// Visits up to `limit` quotes of the set in use from the `start`-th (wrapping); stops when visit returns true.
void forEach(uint32_t start, uint32_t limit, const std::function<bool(std::string_view text, std::string_view author)>& visit);

// The quote to show today. "Every day" picks a new one when the day changes (not while the clock is unknown); "Never"
// keeps it. Saves the reader's state when it changes.
uint32_t currentIndex();
// Settings' "another quote now": a different quote, kept for the rest of the day.
void nextQuote();

}  // namespace quotes
