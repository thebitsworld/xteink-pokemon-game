#pragma once

#include <cstdint>
#include <optional>
#include <string>

// Where the text of an element with an id starts, in the two coordinates a chapter layout keeps. The layout also
// counts the description (alt) of every image it draws as text, which depends on settings and on the image, so both
// offsets are lower bounds after such images: the real ones are up to `imageText` higher.
struct AnchorTextPosition {
  // Counted like ChapterHtmlSlimParser::visibleTextOffset, except that text hidden by a stylesheet still counts:
  // good for the page LUT, a page or so off in books that hide text.
  uint32_t visibleOffset = 0;
  // Counted like ChapterHtmlSlimParser::sourceTextOffset. Without image descriptions before it (imageText is 0) it
  // names one word exactly (TextBlock::wordSourceRange).
  uint32_t sourceOffset = 0;
  // Most characters the images before the anchor can have added.
  uint32_t imageText = 0;
  // Start of the anchor's first word, to tell its page when imageText is not 0. Empty for an id with no text after it.
  std::string word;
};

// Finds the first drawn character at or after the element with this id by streaming the chapter's HTML, without
// storing any other id. An id with no text after it gives the last drawn character. Returns nullopt when the id
// (or any text) is missing.
std::optional<AnchorTextPosition> findAnchorTextPosition(const std::string& htmlPath, const std::string& anchor);
