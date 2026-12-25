#pragma once

#include <cstdint>
#include <optional>
#include <string>

// Where the text of an element with an id starts, in the two coordinates a chapter layout keeps. The layout also
// counts the description (alt) of an image it draws as text (in tables, Images = Placeholder, unreadable images),
// which the HTML does not tell: after such images both offsets are too low, and a link lands on an earlier page.
struct AnchorTextPosition {
  // Counted like ChapterHtmlSlimParser::visibleTextOffset, except that text hidden by a stylesheet still counts:
  // good for the page LUT, a page or so off in books that hide text.
  uint32_t visibleOffset = 0;
  // Counted like ChapterHtmlSlimParser::sourceTextOffset: without such images before it, it names one word exactly
  // (TextBlock::wordSourceRange).
  uint32_t sourceOffset = 0;
};

// Finds the first drawn character at or after the element with this id by streaming the chapter's HTML, without
// storing any other id. An id with no text after it gives the last drawn character. Returns nullopt when the id
// (or any text) is missing.
std::optional<AnchorTextPosition> findAnchorTextPosition(const std::string& htmlPath, const std::string& anchor);
