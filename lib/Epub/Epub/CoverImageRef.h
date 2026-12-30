#pragma once

#include <FsHelpers.h>

#include <cstddef>
#include <string>
#include <string_view>

// Finds the picture a cover page or an SVG wrapper shows: the first href="..." (xlink:href too) or src="..." that names
// a JPEG, PNG or GIF. Fed a byte at a time, so the document is never held in memory (PLAN 248, CrossPoint #4952).
class CoverImageRef {
 public:
  // Without its query and fragment; empty while there is none.
  const std::string& found() const { return found_; }

  void feed(const char c) {
    if (!found_.empty()) return;
    if (quote_ != '\0') {
      if (c == quote_) {
        finish();
      } else if (candidate_.size() < MAX_LENGTH) {
        candidate_.push_back(c);
      } else {
        reset();  // an embedded picture (data:), not a name
      }
      return;
    }
    if (named_) {
      named_ = false;
      if (c == '"' || c == '\'') {
        quote_ = c;
        return;
      }
    }
    href_ = advance("href=", href_, c);
    src_ = advance("src=", src_, c);
    if (href_ == 5 || src_ == 4) {
      href_ = src_ = 0;
      named_ = true;
    }
  }

  // `ref` as a path in the book. `documentPath` is decoded already; only `ref` still carries URI escapes.
  static std::string resolve(const std::string& documentPath, std::string_view ref) {
    while (ref.substr(0, 2) == "./") ref.remove_prefix(2);
    const size_t slash = documentPath.rfind('/');
    const std::string folder = slash == std::string::npos ? "" : documentPath.substr(0, slash + 1);
    return FsHelpers::normalisePath(folder + FsHelpers::decodeUriEscapes(std::string(ref)));
  }

 private:
  static constexpr size_t MAX_LENGTH = 512;

  std::string found_;
  std::string candidate_;
  size_t href_ = 0;
  size_t src_ = 0;
  bool named_ = false;  // right after href= or src=
  char quote_ = '\0';   // inside a value

  static size_t advance(const std::string_view name, const size_t matched, const char c) {
    return c == name[matched] ? matched + 1 : (c == name[0] ? 1 : 0);
  }
  void reset() {
    candidate_.clear();
    quote_ = '\0';
  }
  void finish() {
    const std::string_view ref = std::string_view(candidate_).substr(0, candidate_.find_first_of("?#"));
    if (FsHelpers::hasJpgExtension(ref) || FsHelpers::hasPngExtension(ref) || FsHelpers::hasGifExtension(ref)) {
      found_ = ref;
    }
    reset();
  }
};
