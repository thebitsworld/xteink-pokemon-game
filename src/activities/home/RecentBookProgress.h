#pragma once

#include <string>

#include "util/BookListFacts.h"

class Epub;
struct RecentBook;

// Helpers for loading and displaying recent-book reading progress.
// Progress values are percentages in the 0-100 range; negative means unknown.
//
// Example:
//   const float progress = RecentBookProgress::loadPercent(book);
//   const std::string label = RecentBookProgress::formatPercent(progress);
namespace RecentBookProgress {
// Loads the saved reading percentage for a recent EPUB, XTC, TXT, or Markdown book.
// Returns -1.0f when progress is unavailable or the cache cannot be read.
float loadPercent(const RecentBook& book);
// Loads the cached EPUB reading percentage without opening the EPUB.
// Returns -1.0f when progress is unavailable or the cache cannot be read.
float loadCachedEpubPercent(const RecentBook& book);
// What Today and the Library show, for every format: the EPUB's cached percentage or loadPercent(), kept in RAM per
// book until that book changes.
float loadPercentForList(const RecentBook& book);
// The book's cache folder worked out from its path alone, without touching the card; empty for other files. It names
// the book in tab_screens::bookFacts().
std::string cachePathFor(const std::string& bookPath);
tab_screens::Revisions listRevisions();
// Where the book's cover thumbnail is kept (with [WIDTH]x[HEIGHT] to fill in); empty for formats without covers.
std::string coverSourceForList(const std::string& bookPath);
// Saves a cached EPUB reading percentage for fast Home screen rendering.
void saveCachedEpubPercent(const std::string& cachePath, float progress);
// Calculates and saves cached EPUB progress from a reader position.
void saveCachedEpubPercent(const Epub& epub, int spineIndex, int currentPage, int pageCount);
// Returns true when progress contains a known 0-100 percentage.
bool hasPercent(float progress);
// Formats progress as a rounded percentage string such as "42%".
// Returns an empty string when progress is unknown.
std::string formatPercent(float progress);
}  // namespace RecentBookProgress
