#include "BookTextSearch.h"

#include <Epub/htmlEntities.h>
#include <LibraryText.h>
#include <Utf8.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace booksearch {
namespace {

constexpr size_t MAX_WORD_BYTES = 256;
constexpr size_t MAX_TAG_NAME = 12;
constexpr size_t MAX_ENTITY = 10;
constexpr size_t RECENT_WORDS = 24;
constexpr size_t FOLDED_WINDOW = 512;
constexpr uint8_t WORDS_BEFORE = 3;
constexpr uint8_t WORDS_AFTER = 5;

bool isSpace(const uint8_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

bool isBlockTag(const std::string& name) {
  static const char* const BLOCK[] = {"p",  "br", "div", "li", "h1", "h2",         "h3",      "h4",    "h5", "h6",
                                      "tr", "td", "th",  "dt", "dd", "blockquote", "section", "title", "hr", "pre"};
  for (const char* tag : BLOCK) {
    if (name == tag) return true;
  }
  return false;
}

// Cuts `text` to at most `max` bytes without splitting a UTF-8 sequence.
void truncateUtf8(std::string& text, const size_t max) {
  if (text.size() <= max) return;
  size_t cut = max;
  while (cut > 0 && (static_cast<uint8_t>(text[cut]) & 0xC0) == 0x80) --cut;
  text.resize(cut);
  text += "...";
}

}  // namespace

std::string foldQuery(const std::string_view query) { return library::fold(query); }

ChapterScanner::ChapterScanner(const std::string_view foldedQuery, std::vector<Hit>& out, const size_t maxHits)
    : query_(foldedQuery), out_(out), maxHits_(maxHits) {}

void ChapterScanner::begin(const uint16_t spineIndex) {
  spine_ = spineIndex;
  chapterFirstHit_ = out_.size();
  mode_ = Mode::Text;
  tag_.clear();
  entity_.clear();
  word_.clear();
  folded_.clear();
  foldedBase_ = 0;
  foldedTotal_ = 0;
  searchFrom_ = 0;
  recent_.clear();
  pending_.clear();
  hitOffsets_.clear();
}

void ChapterScanner::feed(const uint8_t* data, const size_t len) {
  for (size_t i = 0; i < len; ++i) byte(data[i]);
}

void ChapterScanner::byte(const uint8_t c) {
  switch (mode_) {
    case Mode::Text:
      if (c == '<') {
        mode_ = Mode::Tag;
        tag_.clear();
        tagClosing_ = false;
        tagNameDone_ = false;
        tagSelfClosing_ = false;
        prevTagChar_ = 0;
      } else if (c == '&') {
        mode_ = Mode::Entity;
        entity_.clear();
      } else if (isSpace(c)) {
        flushWord();
      } else {
        const char ch = static_cast<char>(c);
        appendText(&ch, 1);
      }
      return;
    case Mode::Tag:
      if (c == '>') {
        tagSelfClosing_ = prevTagChar_ == '/';
        mode_ = Mode::Text;
        endTag();
        return;
      }
      if (!tagNameDone_) {
        if (tag_.empty() && c == '/' && !tagClosing_) {
          tagClosing_ = true;
        } else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
          if (tag_.size() < MAX_TAG_NAME) tag_.push_back(static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c));
        } else {
          tagNameDone_ = true;
        }
      }
      prevTagChar_ = static_cast<char>(c);
      return;
    case Mode::Entity:
      if (c == ';') {
        mode_ = Mode::Text;
        decodeEntity();
        return;
      }
      if (entity_.size() < MAX_ENTITY &&
          ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '#')) {
        entity_.push_back(static_cast<char>(c));
        return;
      }
      // Not an entity after all: keep the text as written and read `c` again.
      mode_ = Mode::Text;
      appendText("&", 1);
      appendText(entity_.data(), entity_.size());
      byte(c);
      return;
    case Mode::Skip: {
      const char lower = static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c);
      if (lower == skipEnd_[skipMatched_]) {
        if (++skipMatched_ == skipEnd_.size()) {
          mode_ = Mode::Tag;
          tag_ = skipEnd_.substr(2);
          tagClosing_ = true;
          tagNameDone_ = true;
          prevTagChar_ = 0;
        }
      } else {
        skipMatched_ = lower == '<' ? 1 : 0;
      }
      return;
    }
  }
}

void ChapterScanner::endTag() {
  if (!tagClosing_ && !tagSelfClosing_ && (tag_ == "head" || tag_ == "script" || tag_ == "style")) {
    flushWord();
    mode_ = Mode::Skip;
    skipEnd_ = "</" + tag_;
    skipMatched_ = 0;
    return;
  }
  if (isBlockTag(tag_)) flushWord();
}

void ChapterScanner::decodeEntity() {
  if (entity_.empty()) {
    appendText("&;", 2);
    return;
  }
  if (entity_[0] == '#') {
    const bool hex = entity_.size() > 1 && (entity_[1] == 'x' || entity_[1] == 'X');
    const unsigned long cp = std::strtoul(entity_.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
    if (cp == 0xA0 || cp == 0x2009 || cp == 0x200A || cp == 0x2002 || cp == 0x2003 || cp == 0 || cp > 0x10FFFF) {
      flushWord();
      return;
    }
    std::string utf8;
    utf8AppendCodepoint(static_cast<uint32_t>(cp), utf8);
    appendText(utf8.data(), utf8.size());
    return;
  }
  const std::string full = "&" + entity_ + ";";
  const char* value = lookupHtmlEntity(full.c_str(), full.size());
  if (!value || std::strcmp(value, "\xC2\xA0") == 0) {
    flushWord();
    return;
  }
  appendText(value, std::strlen(value));
}

void ChapterScanner::appendText(const char* s, const size_t n) {
  if (word_.size() + n > MAX_WORD_BYTES) flushWord();
  word_.append(s, n);
}

void ChapterScanner::flushWord() {
  if (word_.empty()) return;
  std::string folded = library::fold(word_);
  if (folded.empty()) {
    // Punctuation on its own ("—", "…"): it still shows in snippets.
    for (auto& p : pending_) appendToSnippet(p.hitIndex, word_);
    word_.clear();
    return;
  }

  if (!folded_.empty()) {
    folded_.push_back(' ');
    ++foldedTotal_;
  }
  Word word;
  word.text = std::move(word_);
  word_.clear();
  word.foldedStart = foldedTotal_;
  folded_ += folded;
  foldedTotal_ += static_cast<uint32_t>(folded.size());
  word.foldedEnd = foldedTotal_;

  // Words still owed to earlier hits' snippets.
  for (auto it = pending_.begin(); it != pending_.end();) {
    appendToSnippet(it->hitIndex, word.text);
    if (--it->wordsLeft == 0) {
      it = pending_.erase(it);
    } else {
      ++it;
    }
  }

  if (recent_.size() == RECENT_WORDS) recent_.erase(recent_.begin());
  recent_.push_back(std::move(word));

  if (query_.size() >= MIN_QUERY_BYTES) {
    while (!full()) {
      const size_t at = folded_.find(query_.data(), searchFrom_, query_.size());
      if (at == std::string::npos) break;
      const uint32_t start = foldedBase_ + static_cast<uint32_t>(at);
      searchFrom_ = at + query_.size();

      // Snippet: the words the match touches, a few before it, more as they arrive.
      size_t first = recent_.size() - 1;
      while (first > 0 && recent_[first - 1].foldedEnd > start) --first;
      first = first >= WORDS_BEFORE ? first - WORDS_BEFORE : 0;
      Hit hit;
      hit.spineIndex = spine_;
      for (size_t i = first; i < recent_.size(); ++i) {
        if (!hit.snippet.empty()) hit.snippet.push_back(' ');
        hit.snippet += recent_[i].text;
      }
      out_.push_back(std::move(hit));
      hitOffsets_.push_back(start);
      pending_.push_back({out_.size() - 1, WORDS_AFTER});
    }
  }

  // Keep the window bounded, holding enough to match a query across words.
  if (folded_.size() > FOLDED_WINDOW) {
    const size_t drop = folded_.size() - std::max(query_.size(), static_cast<size_t>(1));
    folded_.erase(0, drop);
    foldedBase_ += static_cast<uint32_t>(drop);
    searchFrom_ = searchFrom_ > drop ? searchFrom_ - drop : 0;
  }
}

void ChapterScanner::appendToSnippet(const size_t hitIndex, const std::string& word) {
  if (hitIndex >= out_.size()) return;
  auto& snippet = out_[hitIndex].snippet;
  if (snippet.size() >= SNIPPET_MAX_BYTES) return;
  snippet.push_back(' ');
  snippet += word;
}

void ChapterScanner::finish() {
  if (mode_ == Mode::Text || mode_ == Mode::Entity) flushWord();
  pending_.clear();
  const float total = foldedTotal_ > 0 ? static_cast<float>(foldedTotal_) : 1.0f;
  for (size_t i = chapterFirstHit_, k = 0; i < out_.size() && k < hitOffsets_.size(); ++i, ++k) {
    out_[i].progress = static_cast<float>(hitOffsets_[k]) / total;
    truncateUtf8(out_[i].snippet, SNIPPET_MAX_BYTES);
  }
  hitOffsets_.clear();
}

}  // namespace booksearch
