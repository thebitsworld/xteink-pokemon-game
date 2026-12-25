#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Descriptions (alt) a chapter's layout drew in place of images. They are not text of the book, so the chapter's
// text positions pass over them. Up to section cache 161 / 0xA2 they were counted: a position saved then lies that
// much too far, and this list takes it back to the same word.
struct ImageTextSpan {
  uint32_t visibleOffset = 0;  // where it is drawn, in reading progress positions (page table)
  uint32_t sourceOffset = 0;   // and in the words' source positions (clippings)
  uint16_t visibleLength = 0;  // characters the old count added to each
  uint16_t sourceLength = 0;
};

class ImageTextSpans {
 public:
  // About 3 KB for a chapter full of drawn descriptions; positions past the last kept one stay a little too far.
  static constexpr size_t MAX_SPANS = 256;

  void add(const ImageTextSpan& span) {
    if (!span.visibleLength && !span.sourceLength) return;
    if (spans_.size() >= MAX_SPANS) return;
    spans_.push_back(span);
  }
  void clear() { std::vector<ImageTextSpan>().swap(spans_); }
  bool empty() const { return spans_.empty(); }
  size_t size() const { return spans_.size(); }
  const ImageTextSpan& operator[](const size_t i) const { return spans_[i]; }

  // A position counted the old way, counted as the layout does now. One inside a description becomes its place.
  uint32_t visibleWithout(const uint32_t offset) const {
    return without(offset, &ImageTextSpan::visibleOffset, &ImageTextSpan::visibleLength);
  }
  uint32_t sourceWithout(const uint32_t offset) const {
    return without(offset, &ImageTextSpan::sourceOffset, &ImageTextSpan::sourceLength);
  }

 private:
  uint32_t without(const uint32_t offset, uint32_t ImageTextSpan::*at, uint16_t ImageTextSpan::*length) const {
    uint32_t counted = 0;  // by the descriptions before `offset`
    for (const auto& span : spans_) {
      const uint32_t start = span.*at + counted;
      if (offset <= start) break;
      if (offset < start + span.*length) return span.*at;
      counted += span.*length;
    }
    return offset - counted;
  }

  std::vector<ImageTextSpan> spans_;
};
