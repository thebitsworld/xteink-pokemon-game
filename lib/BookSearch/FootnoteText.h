#pragma once

// xteink-pokemon: the text of one footnote, read straight from the chapter's
// XHTML so the reader can show it in a sheet over the page instead of laying
// out the note's whole chapter. Streams (a chunk at a time, nothing but the
// note kept), finds the element whose id (or <a name>) is the link's anchor and
// keeps its text: tags dropped, entities decoded, white space folded, block
// ends as line breaks. When that element holds next to nothing (an empty
// <a id="fn1"/> marker, or only the back-link number) the text runs on to the
// end of its parent block, which is how many books mark their notes.
//
// Pure C++ over bytes: host-tested in test/book_search.

#include <cstddef>
#include <cstdint>
#include <string>

namespace booksearch {

class FootnoteTextExtractor {
 public:
  static constexpr size_t MAX_TEXT_BYTES = 2000;

  explicit FootnoteTextExtractor(std::string anchor);

  // Feeds the next bytes; returns false once the note is complete (stop feeding).
  bool feed(const uint8_t* data, size_t len);
  // The note's text (trimmed); empty when the anchor was not found or held no text.
  std::string text() const;
  bool found() const { return found_; }
  bool done() const { return done_; }

 private:
  enum class Mode : uint8_t { Text, Tag, Entity, Skip };

  void byte(uint8_t c);
  void endTag();
  void decodeEntity();
  void put(const char* s, size_t n);
  void space();
  void lineBreak();
  void finishCapture();
  size_t visibleBytes() const;

  std::string anchor_;
  Mode mode_ = Mode::Text;
  std::string tag_;  // the whole tag between < and > (bounded)
  std::string entity_;
  std::string skipEnd_;
  size_t skipMatched_ = 0;

  int depth_ = 0;
  bool capturing_ = false;
  bool extended_ = false;  // running on to the end of the parent block
  int captureDepth_ = 0;   // depth of the captured element's parent
  bool pendingSpace_ = false;
  bool found_ = false;
  bool done_ = false;
  std::string out_;
};

}  // namespace booksearch
