#include <gtest/gtest.h>

#include <string>

#include "util/QuoteLine.h"

using quotes::LineKind;
using quotes::parseLine;

namespace {
LineKind parse(const std::string& line, std::string& text, std::string& author) {
  std::string_view t, a;
  const LineKind kind = parseLine(line, t, a);
  text = std::string(t);
  author = std::string(a);
  return kind;
}
}  // namespace

TEST(QuoteLine, SplitsAtTheLastDash) {
  std::string text, author;
  EXPECT_EQ(parse("Học mà không nghĩ thì mờ mịt. — Khổng Tử\r", text, author), LineKind::Quote);
  EXPECT_EQ(text, "Học mà không nghĩ thì mờ mịt.");
  EXPECT_EQ(author, "Khổng Tử");
  EXPECT_EQ(parse("Courage — not absence of fear — Mark Twain", text, author), LineKind::Quote);
  EXPECT_EQ(text, "Courage — not absence of fear");
  EXPECT_EQ(author, "Mark Twain");
  EXPECT_EQ(parse("An en dash too – Someone", text, author), LineKind::Quote);
  EXPECT_EQ(author, "Someone");
}

TEST(QuoteLine, DropsQuoteMarksAndByteOrderMark) {
  std::string text, author;
  EXPECT_EQ(parse("\xEF\xBB\xBF\xE2\x80\x9C" "Books.\xE2\x80\x9D — Cicero", text, author), LineKind::Quote);
  EXPECT_EQ(text, "Books.");
  EXPECT_EQ(parse("\"Plain.\" — X", text, author), LineKind::Quote);
  EXPECT_EQ(text, "Plain.");
}

TEST(QuoteLine, IgnoresBlankAndCommentLines) {
  std::string text, author;
  EXPECT_EQ(parse("   ", text, author), LineKind::Ignored);
  EXPECT_EQ(parse("# my quotes", text, author), LineKind::Ignored);
}

TEST(QuoteLine, BadLines) {
  std::string text, author;
  EXPECT_EQ(parse("No author here", text, author), LineKind::Bad);
  EXPECT_EQ(parse("Hyphen is not a dash - Someone", text, author), LineKind::Bad);
  EXPECT_EQ(parse(" — Only an author", text, author), LineKind::Bad);
  EXPECT_EQ(parse("Only text —", text, author), LineKind::Bad);
  std::string longLine(quotes::MAX_LINE_CHARS, 'a');
  EXPECT_EQ(parse(longLine + " — Me", text, author), LineKind::Bad);
  std::string fits(quotes::MAX_LINE_CHARS - 5, 'a');
  EXPECT_EQ(parse(fits + " — Me", text, author), LineKind::Quote);
}

TEST(QuoteLine, NoteCutKeepsWholeCharacters) {
  const std::string note = "ăâ" + std::string(300, 'x');
  EXPECT_EQ(quotes::noteCutBytes(note), 2 * 2 + 198u);
  EXPECT_EQ(quotes::noteCutBytes("ngắn"), std::string("ngắn").size());
  EXPECT_EQ(quotes::noteCutBytes("ăăă", 2), 4u);
}
