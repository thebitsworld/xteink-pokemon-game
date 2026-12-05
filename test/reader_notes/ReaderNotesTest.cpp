#include <ReaderNotes.h>
#include <gtest/gtest.h>

#include <sstream>
#include <vector>

using namespace readernotes;

namespace {
std::vector<KindleEntry> parseAll(const std::string& file, bool merge = false) {
  std::vector<KindleEntry> out;
  KindleParser parser;
  KindleNoteMerger merger;
  KindleEntry e, m;
  std::istringstream in(file);
  std::string line;
  const auto take = [&](KindleEntry&& entry) {
    if (!merge) {
      out.push_back(std::move(entry));
    } else if (merger.push(std::move(entry), m)) {
      out.push_back(m);
    }
  };
  while (std::getline(in, line))
    if (parser.feedLine(line, e)) take(std::move(e));
  if (parser.finish(e)) take(std::move(e));
  if (merge && merger.flush(m)) out.push_back(m);
  return out;
}
}  // namespace

TEST(ReaderNotesMarkdown, FileNameIsSafe) {
  EXPECT_EQ(markdownFileName("Dune: Part 1/2?"), "Dune_ Part 1_2_.md");
  EXPECT_EQ(markdownFileName("  "), "Untitled.md");
  EXPECT_EQ(markdownFileName("...x. "), "x.md");
  EXPECT_EQ(markdownFileName("Chí Phèo"), "Chí Phèo.md");
  const std::string longTitle(200, 'a');
  EXPECT_EQ(markdownFileName(longTitle).size(), 80u + 3u);
  // A cut never splits a UTF-8 sequence.
  std::string viet;
  for (int i = 0; i < 60; ++i) viet += "ệ";  // 3 bytes each
  const std::string name = markdownFileName(viet);
  EXPECT_EQ((name.size() - 3) % 3, 0u);
}

TEST(ReaderNotesMarkdown, HeaderHighlightAndBookmark) {
  EXPECT_EQ(markdownHeader("Dune", "Frank Herbert"), "# Dune\n\n*Frank Herbert*\n\n");
  EXPECT_EQ(markdownHeader("Dune", ""), "# Dune\n\n");
  Highlight h;
  h.chapter = "Chapter 3";
  h.page = 12;
  h.unixTime = 1764900180;  // 2025-12-05 02:03 UTC
  h.utcOffsetMinutes = 7 * 60;
  h.text = "First line\n\nSecond line\n\nNote: my thought";
  EXPECT_EQ(markdownHighlight(h),
            "### Chapter 3 - p. 12 - 2025-12-05 09:03\n\n> First line\n>\n> Second line\n\n**Note:** my thought\n\n");
  Highlight bare;
  bare.text = "Only text";
  EXPECT_EQ(markdownHighlight(bare, "Ghi chú", "tr."), "### -\n\n> Only text\n\n");
  Highlight noteOnly;
  noteOnly.text = "Note: an answer";
  EXPECT_EQ(markdownHighlight(noteOnly, "Ghi chú"), "### -\n\n**Ghi chú:** an answer\n\n");
  Bookmark b;
  b.chapter = "One";
  b.percent = 40;
  b.snippet = "It was\na dark night";
  EXPECT_EQ(markdownBookmark(b), "- One (40%): It was a dark night\n");
  EXPECT_EQ(markdownBookmark({}), "- -\n");
}

TEST(ReaderNotesMarkdown, LocalDate) {
  EXPECT_EQ(formatLocalDate(0, 0), "");
  EXPECT_EQ(formatLocalDate(951782400, 0), "2000-02-29 00:00");  // leap day
  EXPECT_EQ(formatLocalDate(951782400, -60), "2000-02-28 23:00");
}

TEST(ReaderNotesKindle, TitleAndAuthor) {
  std::string t, a;
  splitTitleAuthor("\xEF\xBB\xBFThe Hobbit (Tolkien, J. R. R.)\r", t, a);
  EXPECT_EQ(t, "The Hobbit");
  EXPECT_EQ(a, "Tolkien, J. R. R.");
  splitTitleAuthor("Book (Vol. 2) (Some (Odd) Author)", t, a);
  EXPECT_EQ(t, "Book (Vol. 2)");
  EXPECT_EQ(a, "Some (Odd) Author");
  splitTitleAuthor("No author here", t, a);
  EXPECT_EQ(t, "No author here");
  EXPECT_EQ(a, "");
}

TEST(ReaderNotesKindle, MetaLines) {
  KindleEntry e;
  ASSERT_TRUE(parseKindleMeta("- Your Highlight on page 12 | location 100-102 | Added on Monday, December 5, 2022 2:03:04 PM", e));
  EXPECT_EQ(e.kind, KindleKind::Highlight);
  EXPECT_EQ(e.page, 12);
  EXPECT_EQ(e.locStart, 100);
  EXPECT_EQ(e.locEnd, 102);
  EXPECT_EQ(e.localTime, 1670248984u);  // 2022-12-05 14:03:04
  ASSERT_TRUE(parseKindleMeta("- Your Note Location 101 | Added on Saturday, 5 December 2022 14:03:04", e));
  EXPECT_EQ(e.kind, KindleKind::Note);
  EXPECT_EQ(e.page, -1);
  EXPECT_EQ(e.locStart, 101);
  EXPECT_EQ(e.localTime, 1670248984u);
  // This firmware's own lines.
  ASSERT_TRUE(parseKindleMeta("- Your Highlight on Page 3 | Chapter 1 | Added on Monday, December 5, 2022, 12:05 AM", e));
  EXPECT_EQ(e.page, 3);
  EXPECT_EQ(e.localTime, 1670198700u);  // 00:05
  ASSERT_TRUE(parseKindleMeta("- Your Bookmark on page 7 | Loc. 55", e));
  EXPECT_EQ(e.kind, KindleKind::Bookmark);
  EXPECT_EQ(e.locStart, 55);
  EXPECT_EQ(e.localTime, 0u);
  EXPECT_FALSE(parseKindleMeta("Just text", e));
  EXPECT_EQ(parseKindleAddedOn("sometime"), 0u);
}

TEST(ReaderNotesKindle, ParsesRecords) {
  const std::string file =
      "\xEF\xBB\xBF"
      "Dune (Frank Herbert)\r\n"
      "- Your Highlight on page 5 | location 70-71 | Added on Monday, December 5, 2022 2:03:04 PM\r\n"
      "\r\n"
      "Fear is the mind-killer.\r\n"
      "==========\r\n"
      "Dune (Frank Herbert)\r\n"
      "- Your Note on page 5 | location 71 | Added on Monday, December 5, 2022 2:04:00 PM\r\n"
      "\r\n"
      "Litany\r\n"
      "==========\r\n"
      "Other Book (Someone)\r\n"
      "- Your Highlight on page 1 | Added on Monday, December 5, 2022 3:00:00 PM\r\n"
      "\r\n"
      "Line one\r\n"
      "Line two\r\n"
      "==========\r\n"
      "Dune (Frank Herbert)\r\n"
      "- Your Bookmark on page 9 | location 120 | Added on Monday, December 5, 2022 4:00:00 PM\r\n"
      "\r\n"
      "\r\n"
      "==========\r\n"
      "Tail (No Separator)\r\n"
      "- Your Highlight on page 2\r\n"
      "\r\n"
      "last\r\n";
  const auto raw = parseAll(file);
  ASSERT_EQ(raw.size(), 5u);
  EXPECT_EQ(raw[0].title, "Dune");
  EXPECT_EQ(raw[0].author, "Frank Herbert");
  EXPECT_EQ(raw[0].text, "Fear is the mind-killer.");
  EXPECT_EQ(raw[1].kind, KindleKind::Note);
  EXPECT_EQ(raw[2].text, "Line one\nLine two");
  EXPECT_EQ(raw[3].kind, KindleKind::Bookmark);
  EXPECT_EQ(raw[3].text, "");
  EXPECT_EQ(raw[4].title, "Tail");
  EXPECT_EQ(raw[4].text, "last");

  const auto merged = parseAll(file, true);
  ASSERT_EQ(merged.size(), 4u);
  EXPECT_EQ(merged[0].text, "Fear is the mind-killer.\n\nNote: Litany");
  EXPECT_EQ(merged[0].localTime, 1670248984u + 56u);
  EXPECT_EQ(merged[1].title, "Other Book");
}

TEST(ReaderNotesKindle, NoteBeforeItsHighlight) {
  const std::string file =
      "B (A)\n- Your Note on page 4\n\nmine\n==========\n"
      "B (A)\n- Your Highlight on page 4\n\npassage\n==========\n"
      "B (A)\n- Your Note on page 9\n\nalone\n==========\n";
  const auto merged = parseAll(file, true);
  ASSERT_EQ(merged.size(), 2u);
  EXPECT_EQ(merged[0].text, "passage\n\nNote: mine");
  EXPECT_EQ(merged[1].kind, KindleKind::Note);
  std::string_view quote, note;
  splitNote(merged[0].text, quote, note);
  EXPECT_EQ(quote, "passage");
  EXPECT_EQ(note, "mine");
}

TEST(ReaderNotesKindle, TextIsCappedOnUtf8) {
  KindleParser parser;
  parser.setMaxTextBytes(5);
  KindleEntry e;
  parser.feedLine("T (A)", e);
  parser.feedLine("- Your Highlight on page 1", e);
  parser.feedLine("", e);
  parser.feedLine("abcệ", e);  // 'ệ' would end at byte 6
  ASSERT_TRUE(parser.feedLine("==========", e));
  EXPECT_EQ(e.text, "abc");
}

TEST(ReaderNotesKindle, BookMatching) {
  EXPECT_TRUE(kindleBookMatches("Dune", "Frank Herbert", "DUNE", "Herbert, Frank"));
  EXPECT_TRUE(kindleBookMatches("Dune", "Frank Herbert", "Dune", ""));
  EXPECT_TRUE(kindleBookMatches("Dune", "", "Dune: Deluxe Edition", "Frank Herbert"));
  EXPECT_FALSE(kindleBookMatches("Dune", "Frank Herbert", "Dune Messiah", "Frank Herbert"));
  EXPECT_FALSE(kindleBookMatches("Dune", "Frank Herbert", "Dune", "Brian Herbert Kevin Anderson"));
  EXPECT_TRUE(kindleBookMatches("The Hobbit", "Tolkien, J.R.R.", "The Hobbit", "J.R.R. Tolkien"));
  EXPECT_FALSE(kindleBookMatches("", "", "Dune", ""));
}

TEST(ReaderNotesKindle, PassageKey) {
  EXPECT_EQ(passageKey("  text\r\nmore  "), passageKey("text\nmore"));
  EXPECT_NE(passageKey("text"), passageKey("texts"));
  const std::string longText(3000, 'x');
  EXPECT_EQ(passageKey(longText), passageKey(longText.substr(0, 2000)));
}
