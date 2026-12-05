#include "FootnoteText.h"

#include <Epub/htmlEntities.h>
#include <Utf8.h>

#include <cstdlib>
#include <cstring>

namespace booksearch {
namespace {

constexpr size_t MAX_TAG_BYTES = 512;
constexpr size_t MAX_ENTITY = 10;
// Fewer visible bytes than this in the anchor's own element: run on to the parent's end.
constexpr size_t MIN_NOTE_BYTES = 4;

bool isSpace(const uint8_t c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }
char lower(const char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

bool isVoidTag(const std::string& name) {
  static const char* const VOID[] = {"br", "img", "hr", "meta", "link", "input", "col", "area", "base", "wbr", "source"};
  for (const char* tag : VOID) {
    if (name == tag) return true;
  }
  return false;
}

bool isBlockTag(const std::string& name) {
  static const char* const BLOCK[] = {"p",  "br", "div", "li", "h1", "h2", "h3",         "h4",      "h5",    "h6",
                                      "tr", "dt", "dd",  "ol", "ul", "dl", "blockquote", "section", "aside", "pre"};
  for (const char* tag : BLOCK) {
    if (name == tag) return true;
  }
  return false;
}

// The value of attribute `name` in a tag's text, or empty. Accepts "x", 'x' and bare values; a prefixed name
// ("xml:id") does not count as "id".
std::string attribute(const std::string& tag, const char* name) {
  const size_t n = std::strlen(name);
  size_t i = 0;
  while (i < tag.size()) {
    // Skip to an attribute name.
    while (i < tag.size() && (isSpace(static_cast<uint8_t>(tag[i])) || tag[i] == '/')) ++i;
    const size_t start = i;
    while (i < tag.size() && tag[i] != '=' && !isSpace(static_cast<uint8_t>(tag[i])) && tag[i] != '/') ++i;
    const size_t end = i;
    while (i < tag.size() && isSpace(static_cast<uint8_t>(tag[i]))) ++i;
    std::string value;
    if (i < tag.size() && tag[i] == '=') {
      ++i;
      while (i < tag.size() && isSpace(static_cast<uint8_t>(tag[i]))) ++i;
      if (i < tag.size() && (tag[i] == '"' || tag[i] == '\'')) {
        const char quote = tag[i++];
        const size_t valueStart = i;
        while (i < tag.size() && tag[i] != quote) ++i;
        value = tag.substr(valueStart, i - valueStart);
        if (i < tag.size()) ++i;
      } else {
        const size_t valueStart = i;
        while (i < tag.size() && !isSpace(static_cast<uint8_t>(tag[i])) && tag[i] != '/') ++i;
        value = tag.substr(valueStart, i - valueStart);
      }
    }
    if (end - start == n) {
      bool same = true;
      for (size_t k = 0; k < n; ++k) {
        if (lower(tag[start + k]) != name[k]) same = false;
      }
      if (same) return value;
    }
    if (end == start && i == start) ++i;  // guard against a stray character
  }
  return {};
}

}  // namespace

FootnoteTextExtractor::FootnoteTextExtractor(std::string anchor) : anchor_(std::move(anchor)) {}

bool FootnoteTextExtractor::feed(const uint8_t* data, const size_t len) {
  for (size_t i = 0; i < len && !done_; ++i) byte(data[i]);
  return !done_;
}

void FootnoteTextExtractor::byte(const uint8_t c) {
  switch (mode_) {
    case Mode::Text:
      if (c == '<') {
        mode_ = Mode::Tag;
        tag_.clear();
      } else if (!capturing_) {
        return;
      } else if (c == '&') {
        mode_ = Mode::Entity;
        entity_.clear();
      } else if (isSpace(c)) {
        space();
      } else {
        const char ch = static_cast<char>(c);
        put(&ch, 1);
      }
      return;
    case Mode::Tag:
      if (c == '>') {
        mode_ = Mode::Text;
        endTag();
      } else if (tag_.size() < MAX_TAG_BYTES) {
        tag_.push_back(static_cast<char>(c));
      }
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
      mode_ = Mode::Text;
      put("&", 1);
      put(entity_.data(), entity_.size());
      byte(c);
      return;
    case Mode::Skip: {
      const char l = lower(static_cast<char>(c));
      if (l == skipEnd_[skipMatched_]) {
        if (++skipMatched_ == skipEnd_.size()) {
          mode_ = Mode::Tag;
          tag_ = skipEnd_.substr(1);  // "/script": its '>' closes it like any closing tag
        }
      } else {
        skipMatched_ = l == '<' ? 1 : 0;
      }
      return;
    }
  }
}

void FootnoteTextExtractor::endTag() {
  if (tag_.empty() || tag_[0] == '!' || tag_[0] == '?') return;  // comment, doctype, processing instruction
  const bool closing = tag_[0] == '/';
  size_t i = closing ? 1 : 0;
  std::string name;
  while (i < tag_.size() && !isSpace(static_cast<uint8_t>(tag_[i])) && tag_[i] != '/' && tag_[i] != '>') {
    name.push_back(lower(tag_[i]));
    ++i;
  }
  // "epub:type" style prefixes on the element name are kept; only the local name matters for blocks.
  const size_t colon = name.find(':');
  if (colon != std::string::npos) name = name.substr(colon + 1);
  const bool selfClosing = !closing && !tag_.empty() && tag_.back() == '/';

  if (closing) {
    --depth_;
    if (capturing_) {
      if (isBlockTag(name)) lineBreak();
      if (!extended_ && depth_ == captureDepth_) {
        if (visibleBytes() >= MIN_NOTE_BYTES) {
          finishCapture();
        } else {
          extended_ = true;  // a marker or a lone number: take the rest of the parent block
        }
      } else if (extended_ && depth_ < captureDepth_) {
        finishCapture();
      }
    }
    return;
  }

  if (!capturing_ && (name == "head" || name == "script" || name == "style") && !selfClosing) {
    mode_ = Mode::Skip;
    skipEnd_ = "</" + name;
    skipMatched_ = 0;
    ++depth_;
    return;
  }

  const bool isVoid = selfClosing || isVoidTag(name);
  if (!capturing_ && !anchor_.empty()) {
    const std::string rest = tag_.substr(i);
    if (attribute(rest, "id") == anchor_ || (name == "a" && attribute(rest, "name") == anchor_)) {
      capturing_ = true;
      found_ = true;
      captureDepth_ = depth_;
      if (isVoid) extended_ = true;  // an empty marker: the text follows it
    }
  } else if (capturing_ && isBlockTag(name)) {
    lineBreak();
  }
  if (!isVoid) ++depth_;
}

void FootnoteTextExtractor::decodeEntity() {
  if (!entity_.empty() && entity_[0] == '#') {
    const bool hex = entity_.size() > 1 && (entity_[1] == 'x' || entity_[1] == 'X');
    const unsigned long cp = std::strtoul(entity_.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
    if (cp == 0 || cp > 0x10FFFF || cp == 0xA0) {
      space();
      return;
    }
    std::string utf8;
    utf8AppendCodepoint(static_cast<uint32_t>(cp), utf8);
    put(utf8.data(), utf8.size());
    return;
  }
  const std::string full = "&" + entity_ + ";";
  const char* value = lookupHtmlEntity(full.c_str(), full.size());
  if (!value || std::strcmp(value, "\xC2\xA0") == 0) {
    space();
    return;
  }
  put(value, std::strlen(value));
}

void FootnoteTextExtractor::put(const char* s, const size_t n) {
  if (!capturing_ || n == 0) return;
  if (pendingSpace_ && !out_.empty() && out_.back() != '\n') out_.push_back(' ');
  pendingSpace_ = false;
  out_.append(s, n);
  if (out_.size() >= MAX_TEXT_BYTES) {
    size_t cut = MAX_TEXT_BYTES;
    while (cut > 0 && (static_cast<uint8_t>(out_[cut]) & 0xC0) == 0x80) --cut;
    out_.resize(cut);
    out_ += "\xE2\x80\xA6";  // …
    finishCapture();
  }
}

void FootnoteTextExtractor::space() {
  if (capturing_) pendingSpace_ = true;
}

void FootnoteTextExtractor::lineBreak() {
  pendingSpace_ = false;
  if (!out_.empty() && out_.back() != '\n') out_.push_back('\n');
}

void FootnoteTextExtractor::finishCapture() {
  capturing_ = false;
  done_ = true;
}

size_t FootnoteTextExtractor::visibleBytes() const {
  size_t count = 0;
  for (const char c : out_) {
    if (!isSpace(static_cast<uint8_t>(c))) ++count;
  }
  return count;
}

std::string FootnoteTextExtractor::text() const {
  size_t start = 0;
  size_t end = out_.size();
  while (start < end && isSpace(static_cast<uint8_t>(out_[start]))) ++start;
  while (end > start && isSpace(static_cast<uint8_t>(out_[end - 1]))) --end;
  return out_.substr(start, end - start);
}

}  // namespace booksearch
