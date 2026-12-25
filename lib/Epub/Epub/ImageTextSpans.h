#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <vector>

// Descriptions (alt) of a chapter's images, drawn in their place or not. They are not text of the book, so the
// chapter's text positions pass over them. Up to section cache 161 / 0xA2 the drawn ones were counted: a position
// saved then lies that much too far. Which ones were drawn depended on the Images setting and on free memory.
struct ImageTextSpan {
  uint32_t visibleOffset = 0;  // where it stands, in reading progress positions (page table)
  uint32_t sourceOffset = 0;   // and in the words' source positions (clippings)
  uint16_t visibleLength = 0;  // characters the old count added to the first in this layout
  uint16_t sourceLength = 0;   // and to the second, when drawn
  bool drawn = true;           // in this layout
};

class ImageTextSpans {
 public:
  // About 4 KB for a chapter full of images; positions past the last kept one stay a little too far. Drawn ones go
  // first: reading positions are converted by them alone.
  static constexpr size_t MAX_SPANS = 256;

  void add(const ImageTextSpan& span) {
    if (!span.visibleLength && !span.sourceLength) return;
    if (full()) {
      if (!span.drawn) return;
      const auto last = std::find_if(spans_.rbegin(), spans_.rend(), [](const auto& kept) { return !kept.drawn; });
      if (last == spans_.rend()) return;
      spans_.erase(std::next(last).base());
    }
    spans_.push_back(span);
  }
  void clear() { std::vector<ImageTextSpan>().swap(spans_); }
  void truncate(const size_t size) {
    if (size < spans_.size()) spans_.resize(size);
  }
  bool empty() const { return spans_.empty(); }
  bool full() const { return spans_.size() >= MAX_SPANS; }
  size_t size() const { return spans_.size(); }
  const ImageTextSpan& operator[](const size_t i) const { return spans_[i]; }

  // A position counted the old way with this layout's drawn descriptions, counted as the layout does now. One inside
  // a description becomes its place.
  uint32_t visibleWithout(const uint32_t offset) const {
    return without(offset, &ImageTextSpan::visibleOffset, [](const auto& span) { return span.visibleLength; });
  }
  uint32_t sourceWithout(const uint32_t offset) const {
    return without(offset, &ImageTextSpan::sourceOffset,
                   [](const auto& span) { return span.drawn ? span.sourceLength : uint16_t{0}; });
  }
  // The same for a position counted with every description drawn, as Images = Placeholder does.
  uint32_t sourceWithoutAll(const uint32_t offset) const {
    return without(offset, &ImageTextSpan::sourceOffset, [](const auto& span) { return span.sourceLength; });
  }

  // Tells apart the lists that convert source positions differently.
  uint32_t signature() const {
    uint32_t hash = 2166136261U;
    for (const auto& span : spans_)
      for (const uint32_t value : {span.sourceOffset, uint32_t{span.sourceLength}, uint32_t{span.drawn}})
        hash = (hash ^ value) * 16777619U;
    return hash;
  }

 private:
  template <typename Length>
  uint32_t without(const uint32_t offset, uint32_t ImageTextSpan::*at, Length&& length) const {
    uint32_t counted = 0;  // by the descriptions before `offset`
    for (const auto& span : spans_) {
      const uint32_t start = span.*at + counted;
      if (offset <= start) break;
      if (offset < start + length(span)) return span.*at;
      counted += length(span);
    }
    return offset - counted;
  }

  std::vector<ImageTextSpan> spans_;
};
