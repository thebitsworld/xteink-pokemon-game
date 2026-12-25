#pragma once

#include <Epub/parsers/AnchorTextPosition.h>

#include <algorithm>
#include <cstdint>
#include <optional>

// Finds a chapter's page from a position in its source text. Templates over the section and its word visitor:
// eachWord(page, visit) calls visit(range, text) for every drawn word until visit returns false.
namespace SourcePageSearch {

template <typename Page, typename EachWord>
bool pageHolds(const Page& page, const uint32_t start, const uint32_t end, EachWord&& eachWord) {
  bool found = false;
  eachWord(page, [&](const auto& source, const char*) {
    found = source.valid() && source.start < end && source.end > start;
    return !found;
  });
  return found;
}

// The page nearest to `center` with a word in [start, end), the earlier one first.
template <typename Section, typename EachWord>
std::optional<uint16_t> pageNear(Section& section, const uint32_t start, const uint32_t end, const uint16_t center,
                                 EachWord&& eachWord) {
  for (int distance = 0; distance <= 8; ++distance) {
    for (const int direction : {-1, 1}) {
      if (distance == 0 && direction == 1) continue;
      const int candidate = static_cast<int>(center) + direction * distance;
      if (candidate < 0 || candidate >= static_cast<int>(section.pageCount)) continue;
      const auto page = section.loadPage(candidate);
      if (page && pageHolds(*page, start, end, eachWord)) return static_cast<uint16_t>(candidate);
    }
  }
  return std::nullopt;
}

// The page with the word at `offset`, from an estimate at most 8 pages off. Pages follow the source text, so the search
// goes one way only and ends where the offset lies between two words.
template <typename Section, typename EachWord>
std::optional<uint16_t> pageAt(Section& section, const uint32_t offset, const uint16_t estimate, EachWord&& eachWord) {
  int direction = 0;
  for (int number = estimate, steps = 0; steps <= 8 && number >= 0 && number < static_cast<int>(section.pageCount);
       ++steps) {
    const auto page = section.loadPage(number);
    if (!page) return std::nullopt;
    if (pageHolds(*page, offset, offset + 1, eachWord)) return static_cast<uint16_t>(number);
    uint32_t start = UINT32_MAX, end = 0;
    eachWord(*page, [&](const auto& source, const char*) {
      if (source.valid()) {
        start = std::min<uint32_t>(start, source.start);
        end = std::max<uint32_t>(end, source.end);
      }
      return true;
    });
    int next = direction ? direction : 1;  // past a page without text
    if (start < end) next = offset < start ? -1 : offset >= end ? 1 : 0;
    if (next == 0 || next == -direction) return std::nullopt;
    direction = next;
    number += direction;
  }
  return std::nullopt;
}

// The page LUT gives the page, and the words' own source positions correct it when hidden text moved the estimate.
template <typename Section, typename EachWord>
std::optional<uint16_t> anchorPage(Section& section, const AnchorTextPosition& at, EachWord&& eachWord) {
  const auto estimate = section.getPageForVisibleTextOffset(at.visibleOffset);
  if (!estimate) return std::nullopt;
  const auto page = pageNear(section, at.sourceOffset, at.sourceOffset + 1, *estimate, eachWord);
  return page ? page : estimate;
}

}  // namespace SourcePageSearch
