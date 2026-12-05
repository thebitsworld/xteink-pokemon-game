#pragma once

// xteink-pokemon: search inside a book. A chapter's XHTML is streamed through
// ChapterScanner a chunk at a time (no whole chapter in RAM: the X3 has ~90 KB
// of heap), its text folded like the Library search (library::fold: case,
// accents and đ dropped, punctuation as one space), and every place the folded
// text contains the folded query becomes a hit with a short snippet of the
// book's own words and its position in the chapter (0..1).
//
// "tieng viet" finds "tiếng Việt", "Tiếng việt" and "TIẾNG VIỆT"; "duong"
// finds "đường". Matching is a substring test on the folded text, so a query
// may start or end inside a word.
//
// Pure C++ over bytes: host-tested in test/book_search.

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace booksearch {

// Shortest folded query searched (one letter would match nearly every page).
inline constexpr size_t MIN_QUERY_BYTES = 2;
// Longest snippet kept per hit, in bytes (cut on a UTF-8 boundary).
inline constexpr size_t SNIPPET_MAX_BYTES = 96;

// The fold applied to both the query and the book's text.
std::string foldQuery(std::string_view query);

struct Hit {
  uint16_t spineIndex = 0;
  // Where the hit starts in the chapter's folded text, 0..1 once the chapter ends.
  float progress = 0.0f;
  std::string snippet;
};

class ChapterScanner {
 public:
  // `foldedQuery` must come from foldQuery() and outlive the scanner. Hits are
  // appended to `out` until it holds `maxHits`.
  ChapterScanner(std::string_view foldedQuery, std::vector<Hit>& out, size_t maxHits);

  // Starts a chapter (resets the HTML state and the chapter's hit positions).
  void begin(uint16_t spineIndex);
  // Feeds the next bytes of the chapter's XHTML.
  void feed(const uint8_t* data, size_t len);
  // Ends the chapter: finishes the last word and snippets, turns hit offsets into progress.
  void finish();

  bool full() const { return out_.size() >= maxHits_; }

 private:
  enum class Mode : uint8_t { Text, Tag, Entity, Skip };
  struct Word {
    std::string text;
    uint32_t foldedStart = 0;  // absolute offset in the chapter's folded text
    uint32_t foldedEnd = 0;
  };
  struct PendingSnippet {
    size_t hitIndex;
    uint8_t wordsLeft;
  };

  void byte(uint8_t c);
  void endTag();
  void decodeEntity();
  void appendText(const char* s, size_t n);
  void separate();
  void flushWord();
  void appendToSnippet(size_t hitIndex, const std::string& word);

  std::string_view query_;
  std::vector<Hit>& out_;
  size_t maxHits_;
  uint16_t spine_ = 0;
  size_t chapterFirstHit_ = 0;

  Mode mode_ = Mode::Text;
  std::string tag_;     // tag name being read (lowercase, bounded)
  bool tagClosing_ = false;
  bool tagNameDone_ = false;
  bool tagSelfClosing_ = false;
  char prevTagChar_ = 0;
  std::string entity_;  // entity body being read (bounded)
  std::string skipEnd_; // "</script" etc. while skipping
  size_t skipMatched_ = 0;

  std::string word_;        // original UTF-8 of the word being read
  std::string folded_;      // rolling window of the chapter's folded text
  uint32_t foldedBase_ = 0; // absolute offset of folded_[0]
  uint32_t foldedTotal_ = 0;
  size_t searchFrom_ = 0;   // index into folded_ where the next search starts
  std::vector<Word> recent_;  // the last few words (ring by erase; small)
  std::vector<PendingSnippet> pending_;
  std::vector<uint32_t> hitOffsets_;  // absolute folded offsets of this chapter's hits
};

}  // namespace booksearch
