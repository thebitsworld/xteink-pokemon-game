#pragma once

// Words of one laid-out page, ready for the read-aloud sentence splitter (CROSSINK_TTS; xteink-pokemon, after
// EchoPoint's ReadAloudPageWords, MIT, adapted to CrossInk's Page and TextBlock).

#if CROSSINK_TTS

#include <Epub/Page.h>
#include <ReadAloudText.h>

#include <vector>

namespace readaloud {

// Scratch flags the collector sets on a word for orderPageWords(), which clears them again.
constexpr uint8_t PAGE_SUPERSCRIPT = 8;  // the word is in superscript style
constexpr uint8_t PAGE_IN_LINK = 16;     // the word is part of a link

// Puts the words from index `first` on, the words of one page, in source order (a right-to-left line is stored in
// visual order), and marks the ones that are not spoken as SKIP: list markers, image alt text, footnote references.
// A paragraph start on a skipped word moves to the next spoken word. A page with a word of unknown source offset
// keeps the order it came in.
void orderPageWords(std::vector<Word>& words, size_t first);

// Appends the words of `page`, spoken or not, in source order (table cells included). CrossInk's lines do not record
// where a paragraph starts, so a line's first word starts one when the line is indented (an em-space prefix or a
// first-line indent), set apart (a gap above it or another block style), or follows the line before it with no
// gap in the source offsets (two blocks; a hyphenated word carries its hyphen instead).
void collectPageWords(const Page& page, std::vector<Word>& out);

}  // namespace readaloud

#endif
