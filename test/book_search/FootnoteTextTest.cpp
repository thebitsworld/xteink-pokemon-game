#include <FootnoteText.h>
#include <gtest/gtest.h>

#include <string>

using booksearch::FootnoteTextExtractor;

namespace {

std::string extract(const std::string& anchor, const std::string& html, const size_t chunk = 5) {
  FootnoteTextExtractor extractor(anchor);
  for (size_t i = 0; i < html.size(); i += chunk) {
    const size_t n = std::min(chunk, html.size() - i);
    if (!extractor.feed(reinterpret_cast<const uint8_t*>(html.data() + i), n)) break;
  }
  return extractor.text();
}

}  // namespace

TEST(FootnoteText, AsideNoteWithParagraphs) {
  const std::string html =
      "<html><head><title>x</title><style>p{}</style></head><body><p>Body<a href=\"#fn1\">1</a></p>"
      "<aside epub:type=\"footnote\" id=\"fn1\"><p>First &amp; <em>second</em> line.</p>"
      "<p>Next   paragraph&#160;here.</p></aside><aside id=\"fn2\"><p>Other note</p></aside></body></html>";
  EXPECT_EQ(extract("fn1", html), "First & second line.\nNext paragraph here.");
  EXPECT_EQ(extract("fn2", html), "Other note");
}

TEST(FootnoteText, EmptyMarkerRunsToTheEndOfItsBlock) {
  const std::string html =
      "<div><p><a id=\"n3\"/>3. Ghi ch\xC3\xBA v\xE1\xBB\x81 <b>Vi\xE1\xBB\x87t</b> Nam.</p><p>Not this.</p></div>";
  EXPECT_EQ(extract("n3", html), "3. Ghi ch\xC3\xBA v\xE1\xBB\x81 Vi\xE1\xBB\x87t Nam.");
  const std::string named = "<p><a name='n4'></a>Named anchor note.</p><p>After.</p>";
  EXPECT_EQ(extract("n4", named), "Named anchor note.");
}

TEST(FootnoteText, BackLinkNumberAloneTakesTheParentBlock) {
  const std::string html =
      "<p class=\"note\"><a id=\"fn7\" href=\"ch1.xhtml#r7\">7</a> The real text of the note.</p><p>Next.</p>";
  EXPECT_EQ(extract("fn7", html), "7 The real text of the note.");
}

TEST(FootnoteText, MissingAnchorGivesNothing) {
  FootnoteTextExtractor extractor("nope");
  const std::string html = "<p id=\"other\">text</p>";
  extractor.feed(reinterpret_cast<const uint8_t*>(html.data()), html.size());
  EXPECT_FALSE(extractor.found());
  EXPECT_TRUE(extractor.text().empty());
}

TEST(FootnoteText, LongNotesAreCut) {
  std::string html = "<p id=\"long\">";
  for (int i = 0; i < 1000; ++i) html += "word ";
  html += "</p>";
  const std::string text = extract("long", html, 64);
  EXPECT_LE(text.size(), FootnoteTextExtractor::MAX_TEXT_BYTES + 3);
  EXPECT_EQ(text.substr(text.size() - 3), "\xE2\x80\xA6");
}

TEST(FootnoteText, XmlIdAndSimilarNamesDoNotMatch) {
  const std::string html = "<p xml:id=\"fn1\" data-id=\"fn1\">wrong</p><p id='fn1'>right one</p>";
  EXPECT_EQ(extract("fn1", html), "right one");
}
