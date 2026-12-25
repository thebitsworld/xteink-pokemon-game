#pragma once

#include <ClippingStore.h>
#include <Memory.h>
#include <Utf8.h>

#include <algorithm>
#include <cstring>
#include <iterator>
#include <optional>
#include <string_view>

#include "SourcePageSearch.h"

// Clippings saved while drawn image descriptions counted as text (ImageTextSpans.h) lie too far into a chapter that
// has any. Templates like SourcePageSearch, for tests without a reader.
namespace ClippingOffsetUpgrade {

struct Range {
  uint32_t start = UINT32_MAX;
  uint32_t end = UINT32_MAX;
  bool operator==(const Range&) const = default;
};

template <typename Section>
Range withoutImageText(const Section& section, const Clipping& clipping) {
  return {section.sourceOffsetWithoutImageText(clipping.sourceStart),
          section.sourceOffsetWithoutImageText(clipping.sourceEnd)};
}

// Where the clipping is shown in this layout. An unsettled range is read as firmware up to v2.19.x read it here, with
// the descriptions this layout draws. Also serves a chapter that is still being built.
template <typename Section>
Range rangeIn(const Section& section, const Clipping& clipping) {
  if (clippingHasSourceRange(clipping) && clipping.offsetKind != ClippingOffsetKind::Text)
    return withoutImageText(section, clipping);
  return {clipping.sourceStart, clipping.sourceEnd};
}

// A clipping of a description alone has no place in the text: the reader finds it as one saved without a range.
template <typename Section>
bool hasPlaceIn(const Section& section, const Clipping& clipping) {
  if (!clippingHasSourceRange(clipping)) return false;
  const Range range = rangeIn(section, clipping);
  return range.start < range.end;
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

// Compares drawn words with a saved text. Spaces, line breaks and soft hyphens count on neither side: the page breaks
// lines elsewhere than the text did.
class TextMatch {
 public:
  // A text cut at the store's limit ends anywhere, in a word too.
  explicit TextMatch(const std::string_view text) : rest_(text), cut_(text.size() > CLIPPING_TEXT_MAX - 4) {
    skipIgnored(rest_);
  }
  bool take(std::string_view word) {
    auto rest = rest_;
    for (skipIgnored(word); !word.empty(); skipIgnored(word)) {
      if (rest.empty() && cut_) break;
      if (rest.empty() || rest.front() != word.front()) return false;
      rest.remove_prefix(1);
      word.remove_prefix(1);
      skipIgnored(rest);
    }
    rest_ = rest;
    return true;
  }
  bool finished() const { return rest_.empty(); }
  bool cutShort() const { return cut_ && finished(); }

 private:
  static void skipIgnored(std::string_view& text) {
    // NBSP, soft hyphen, em space, narrow NBSP.
    constexpr std::string_view IGNORED[] = {" ",        "\n",       "\r",           "\t",
                                            "\xc2\xa0", "\xc2\xad", "\xe2\x80\x83", "\xe2\x80\xaf"};
    for (bool again = true; again;) {
      again = false;
      for (const auto ignored : IGNORED) {
        if (!text.starts_with(ignored)) continue;
        text.remove_prefix(ignored.size());
        again = true;
      }
    }
  }
  std::string_view rest_;
  bool cut_;
};

// Whether the words at `range` are the saved text, all of it.
template <typename Section, typename EachWord>
bool holdsText(Section& section, const std::string_view text, const Range range, EachWord&& eachWord) {
  if (range.start >= range.end) return false;
  const auto estimate = section.getPageForVisibleTextOffset(range.start);
  if (!estimate) return false;
  const auto found = SourcePageSearch::pageNear(section, range.start, range.start + 1, *estimate, eachWord);
  if (!found) return false;
  TextMatch match(text);
  if (match.finished()) return false;
  bool matches = true, started = false, ended = false;
  for (uint32_t number = *found; matches && !ended && number < section.pageCount; ++number) {
    const auto page = section.loadPage(static_cast<int>(number));
    if (!page) return false;
    eachWord(*page, [&](const auto& source, const char* word) {
      if (!source.valid()) {  // Drawn but no text of the book: the saved text may have it.
        if (started) match.take(word);
        return true;
      }
      if (source.end <= range.start) return true;
      if (source.start >= range.end) {
        ended = true;
        return false;
      }
      started = true;
      matches = match.take(coveredText(word, source.start, source.end, range.start, range.end));
      ended = source.end >= range.end || match.cutShort();
      return matches && !ended;
    });
  }
  return matches && started && match.finished();
}

// Rewrites the offsets of the chapter's clippings once it is laid out whole, where the saved text proves the place.
// Which descriptions were counted is not known: it depended on the Images setting and on free memory at that time, the
// sync server does not say, and a downgrade marks new ranges as old. So each way of counting is tried. A range whose
// text is at none of them, or at two, stays as it is on the card and is shown by rangeIn().
template <typename Section, typename Store, typename EachWord>
void settle(Section& section, Store& store, const uint16_t spineIndex, EachWord&& eachWord) {
  if (!section.hasImageText()) return;  // Every way of counting is the same.
  store.beginOffsetChecks((section.imageTextSignature() ^ spineIndex) * 16777619U);
  int textChecks = 2;  // Each may read some pages from the card; the rest follow at the next page.
  for (size_t i = 0; i < store.clippingCount(); ++i) {
    const Clipping& clipping = *store.clippingAt(i);
    if (clipping.spineIndex != spineIndex || !clippingHasSourceRange(clipping) || clipping.offsetsChecked ||
        clipping.offsetKind == ClippingOffsetKind::Text)
      continue;
    const Range saved{clipping.sourceStart, clipping.sourceEnd};
    const Range ranges[] = {withoutImageText(section, clipping),
                            saved,
                            {section.sourceOffsetWithoutAnyImageText(saved.start),
                             section.sourceOffsetWithoutAnyImageText(saved.end)}};
    if (ranges[0] == saved && ranges[2] == saved) {
      store.setOffsetsChecked(i);
      continue;
    }
    if (textChecks-- == 0) return;
    const auto text = makeUniqueNoThrow<char[]>(clipping.textLength);
    if (!text) return;  // Later, with more memory.
    std::optional<Range> place;
    bool several = false;
    if (store.copyClippingText(clipping, text.get())) {
      for (size_t n = 0; n < std::size(ranges) && !several; ++n) {
        if (std::find(ranges, ranges + n, ranges[n]) != ranges + n) continue;
        if (!holdsText(section, {text.get(), clipping.textLength}, ranges[n], eachWord)) continue;
        several = place.has_value();
        place = ranges[n];
      }
    }
    if (place && !several) {
      store.settleSourceRange(i, place->start, place->end);
    } else {
      store.setOffsetsChecked(i);
    }
  }
}

}  // namespace ClippingOffsetUpgrade
