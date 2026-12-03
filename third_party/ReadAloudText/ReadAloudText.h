#pragma once

// Pure helpers for read-aloud: cut the words of a chapter into sentences
// (utterances) for the speech engine, and pick the voice language.
// No Arduino and no firmware headers, so it builds and tests on the host.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace readaloud {

constexpr uint32_t UNKNOWN_OFFSET = UINT32_MAX;

enum WordFlags : uint8_t {
  PARAGRAPH_START = 1,  // first word of a paragraph
  DISC_HYPHEN = 2,      // text ends with a visible hyphen that is not part of the word
  SKIP = 4,             // not spoken (page furniture, markers)
};

// One laid-out word. start/end are chapter codepoint offsets, end exclusive;
// UNKNOWN_OFFSET means the position is not known.
struct Word {
  std::string text;
  uint32_t start = UNKNOWN_OFFSET;
  uint32_t end = UNKNOWN_OFFSET;
  uint8_t flags = 0;
};

// One sentence to speak. start/end are the chapter codepoint offsets of its
// first and last word, for highlighting.
struct Utterance {
  uint32_t id = 0;
  uint16_t spine = 0;
  uint32_t start = 0;
  uint32_t end = 0;
  bool paragraphStart = false;  // its first word starts a paragraph
  // xteink-pokemon: index in the caller's word array of its last word (the reader keeps its place by words).
  size_t lastWord = 0;
  std::string text;
};

// Appends the sentences found in `w[0..n)` (words in reading order) to `out`
// and returns how many words it used. Ids come from `nextId`.
//
// A sentence ends at a word ending in . ! ? ; or an ellipsis (closing quotes
// and brackets may follow), except after a known abbreviation or a single
// capital initial. A paragraph start also ends the sentence before it. A
// sentence longer than `maxCodepoints` is cut after the last word ending in
// , : or a dash, else at the last word boundary. A word is never cut from a
// word glued to it (previous end equals next start, e.g. a hyphenation split).
// Words after the last finished sentence are left unused, unless
// `inputEndsChapter` is set, which emits them as a last sentence.
// `maxCodepoints` 0 means no limit. An oversized glued word stays whole.
size_t splitUtterances(const Word* w, size_t n, bool inputEndsChapter, uint16_t maxCodepoints, uint16_t spine,
                       uint32_t& nextId, std::vector<Utterance>& out);

// Where a paragraph skip from chapter offset `from` lands, given `sentences` in reading order.
// Back: the start of the paragraph holding `from`, or of the one before when `from` is its start.
// Forward: the next paragraph start after `from`. UNKNOWN_OFFSET when `sentences` hold none.
uint32_t paragraphSkipTarget(const std::vector<Utterance>& sentences, uint32_t from, bool forward);

enum class Voice : uint8_t { Unknown, En, Vi };

// From a language tag such as "vi", "vi-VN", "vie", "en", "en_US", "eng".
Voice voiceForTag(std::string_view tag);

// Vi when Vietnamese-only letters are at least 5% of all letters, else En.
// Unknown when the text has no letters. Expects precomposed (NFC) text.
Voice detectFromText(std::string_view utf8);

}  // namespace readaloud
