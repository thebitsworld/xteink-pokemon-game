#pragma once

#include <cstdint>

// xteink-pokemon: the Paragraph Indentation setting (PLAN 241). 0 and 1 are the old Force Paragraph Indents off and on
// and lay out exactly as those did: 0 leaves the book's indents (hidden while Extra Paragraph Spacing is on), 1 gives
// 1 em to each <p> that has none. 2-7 give every paragraph 0-5 spaces instead of the book's indent.
namespace ParagraphIndent {
constexpr uint8_t BOOK_STYLE = 0;
constexpr uint8_t AUTO = 1;
constexpr uint8_t FIRST_CHOSEN = 2;
constexpr uint8_t COUNT = 8;

constexpr bool isChosen(const uint8_t value) { return value >= FIRST_CHOSEN && value < COUNT; }
constexpr int spaces(const uint8_t value) { return isChosen(value) ? value - FIRST_CHOSEN : 0; }
}  // namespace ParagraphIndent
