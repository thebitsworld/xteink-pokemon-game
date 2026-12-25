#pragma once

#include <Epub/parsers/AnchorTextPosition.h>

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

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

// A laid-out word may carry more than the anchor's text (punctuation outside the span) or, hyphenated, less of it.
inline bool wordMatches(std::string_view word, const std::string_view target) {
  if (word.find(target) != std::string_view::npos) return true;
  if (word.size() > 1 && word.back() == '-') word.remove_suffix(1);
  return !word.empty() && target.substr(0, word.size()) == word;
}

// The page LUT gives the page, and the words' own source positions correct it when hidden text moved the estimate.
template <typename Section, typename EachWord>
std::optional<uint16_t> anchorPage(Section& section, const AnchorTextPosition& at, EachWord&& eachWord) {
  const auto estimate = section.getPageForVisibleTextOffset(at.visibleOffset);
  if (!estimate) return std::nullopt;
  const uint16_t first =
      pageNear(section, at.sourceOffset, at.sourceOffset + 1, *estimate, eachWord).value_or(*estimate);
  if (at.imageText == 0 || at.word.empty()) return first;

  // Image descriptions drawn before the anchor moved it on by up to imageText characters: look for its word there.
  constexpr int MAX_PAGES = 32;
  const int last = std::min<int>(section.getPageForVisibleTextOffset(at.visibleOffset + at.imageText).value_or(first),
                                 first + MAX_PAGES);
  for (int candidate = first; candidate <= last && candidate < static_cast<int>(section.pageCount); ++candidate) {
    const auto page = section.loadPage(candidate);
    if (!page) break;
    bool found = false;
    eachWord(*page, [&](const auto& source, const char* word) {
      found = source.valid() && source.end > at.sourceOffset && source.start <= at.sourceOffset + at.imageText &&
              wordMatches(word, at.word);
      return !found;
    });
    if (found) return static_cast<uint16_t>(candidate);
  }
  return first;
}

}  // namespace SourcePageSearch
