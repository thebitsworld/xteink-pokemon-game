#pragma once

#include <ClippingStore.h>
#include <Utf8.h>

#include <cstring>
#include <optional>
#include <string_view>

#include "SourcePageSearch.h"

// Clippings saved while drawn image descriptions counted as text (ImageTextSpans.h) lie too far into a chapter that
// has any. Templates like SourcePageSearch, for tests without a reader.
namespace ClippingOffsetUpgrade {

struct Range {
  uint32_t start = UINT32_MAX;
  uint32_t end = UINT32_MAX;
};

template <typename Section>
Range withoutImageText(const Section& section, const Clipping& clipping) {
  return {section.sourceOffsetWithoutImageText(clipping.sourceStart),
          section.sourceOffsetWithoutImageText(clipping.sourceEnd)};
}

// Where the clipping lies in this layout. Exact for the pages laid out so far, so it also serves a chapter that is
// still being built.
template <typename Section>
Range rangeIn(const Section& section, const Clipping& clipping) {
  if (clippingHasSourceRange(clipping) && clipping.offsetKind == ClippingOffsetKind::CountsImageText)
    return withoutImageText(section, clipping);
  return {clipping.sourceStart, clipping.sourceEnd};
}

// The characters of a drawn word that [start, end) covers. The word may carry an indent before its text and an
// inserted hyphen after it, which its source range leaves out.
inline std::string_view coveredText(const char* text, const uint32_t wordStart, const uint32_t wordEnd,
                                    const uint32_t start, const uint32_t end) {
  constexpr char EM_SPACE[] = "\xe2\x80\x83";
  if (strncmp(text, EM_SPACE, 3) == 0) text += 3;
  const auto* cursor = reinterpret_cast<const unsigned char*>(text);
  uint32_t at = wordStart;
  for (; at < start && *cursor; ++at) utf8NextCodepoint(&cursor);
  const auto* const first = cursor;
  for (; at < end && at < wordEnd && *cursor; ++at) utf8NextCodepoint(&cursor);
  return {reinterpret_cast<const char*>(first), static_cast<size_t>(cursor - first)};
}

// Whether the text at `range` starts and ends like the clipping's saved text, as far as its first page shows.
template <typename Section, typename Store, typename EachWord>
bool holdsText(Section& section, const Store& store, const Clipping& clipping, const Range range,
               EachWord&& eachWord) {
  if (range.start >= range.end) return false;
  const auto estimate = section.getPageForVisibleTextOffset(range.start);
  if (!estimate) return false;
  const auto found = SourcePageSearch::pageNear(section, range.start, range.start + 1, *estimate, eachWord);
  if (!found) return false;
  const auto page = section.loadPage(*found);
  if (!page) return false;
  std::string_view first, last;
  eachWord(*page, [&](const auto& source, const char* text) {
    if (!source.valid()) return true;
    if (range.start >= source.start && range.start < source.end)
      first = coveredText(text, source.start, source.end, range.start, range.end);
    if (range.end > source.start && range.end <= source.end)
      last = coveredText(text, source.start, source.end, range.start, range.end);
    return true;
  });
  bool matches = false;
  return !first.empty() && store.clippingTextMatchesEdges(clipping, first, last, matches) && matches;
}

// Rewrites the offsets of the chapter's clippings once it is laid out whole. The sync server does not say how the
// offsets it sends were counted: there the saved text tells, tried as sent first.
template <typename Section, typename Store, typename EachWord>
void settle(Section& section, Store& store, const uint16_t spineIndex, EachWord&& eachWord) {
  int textChecks = 4;  // Each may read some pages from the card; the rest follow at the next page.
  for (size_t i = 0; i < store.clippingCount(); ++i) {
    const Clipping& clipping = *store.clippingAt(i);
    if (clipping.spineIndex != spineIndex || !clippingHasSourceRange(clipping) ||
        clipping.offsetKind == ClippingOffsetKind::Text)
      continue;
    Range range{clipping.sourceStart, clipping.sourceEnd};
    if (section.hasImageText()) {
      const Range converted = withoutImageText(section, clipping);
      if (clipping.offsetKind == ClippingOffsetKind::CountsImageText) {
        range = converted;
      } else if (converted.start != range.start || converted.end != range.end) {
        if (textChecks-- == 0) return;
        if (!holdsText(section, store, clipping, range, eachWord) &&
            holdsText(section, store, clipping, converted, eachWord))
          range = converted;
      }
    }
    store.settleSourceRange(i, range.start, range.end);
  }
}

}  // namespace ClippingOffsetUpgrade
