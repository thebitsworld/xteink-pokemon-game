#include <BookTextSearch.h>
#include <gtest/gtest.h>

#include <string>
#include <vector>

using booksearch::ChapterScanner;
using booksearch::Hit;

namespace {

// Feeds `html` in chunks of `chunk` bytes, so tags, entities and UTF-8
// sequences are split across calls.
std::vector<Hit> scan(const std::string& query, const std::string& html, const size_t chunk = 7,
                      const size_t maxHits = 50) {
  const std::string folded = booksearch::foldQuery(query);
  std::vector<Hit> hits;
  ChapterScanner scanner(folded, hits, maxHits);
  scanner.begin(3);
  for (size_t i = 0; i < html.size(); i += chunk) {
    const size_t n = std::min(chunk, html.size() - i);
    scanner.feed(reinterpret_cast<const uint8_t*>(html.data() + i), n);
  }
  scanner.finish();
  return hits;
}

}  // namespace

TEST(BookTextSearch, QueryWithoutAccentsFindsVietnameseText) {
  const std::string html =
      "<html><head><title>Ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t</title><style>p{}</style></head><body>"
      "<p>H\xE1\xBB\x8D n\xC3\xB3i <i>ti\xE1\xBA\xBFng</i> Vi\xE1\xBB\x87t r\xE1\xBA\xA5t hay.</p>"
      "<p>\xC4\x90\xC6\xB0\xE1\xBB\x9Dng v\xE1\xBB\x81 nh\xC3\xA0.</p></body></html>";
  auto hits = scan("tieng viet", html);
  ASSERT_EQ(hits.size(), 1u);  // the <title> in <head> is not book text
  EXPECT_EQ(hits[0].spineIndex, 3);
  EXPECT_NE(hits[0].snippet.find("ti\xE1\xBA\xBFng Vi\xE1\xBB\x87t"), std::string::npos) << hits[0].snippet;
  EXPECT_NE(hits[0].snippet.find("hay."), std::string::npos) << hits[0].snippet;

  hits = scan("duong", html);
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_GT(hits[0].progress, 0.5f);

  // Case and accents in the query are folded too.
  EXPECT_EQ(scan("TI\xE1\xBA\xBENG vi\xE1\xBB\x86T", html).size(), 1u);
}

TEST(BookTextSearch, DecomposedTextAndEntitiesMatch) {
  // "Việt" with combining marks, and "tiếng" written as numeric entities.
  const std::string html = "<p>ti&#7871;ng Vie\xCC\xA3\xCC\x82t &amp; caf&eacute;</p>";
  EXPECT_EQ(scan("tieng viet", html).size(), 1u);
  EXPECT_EQ(scan("cafe", html).size(), 1u);
  EXPECT_EQ(scan("& cafe", html).size(), 1u);
}

TEST(BookTextSearch, EveryOccurrenceIsAHitWithItsPosition) {
  std::string html = "<body>";
  for (int i = 0; i < 40; ++i) html += "<p>Lorem ipsum dolor sit amet, consectetur.</p>";
  html += "</body>";
  const auto hits = scan("dolor", html, 13);
  ASSERT_EQ(hits.size(), 40u);
  EXPECT_LT(hits[0].progress, 0.05f);
  EXPECT_GT(hits[39].progress, 0.9f);
  for (size_t i = 1; i < hits.size(); ++i) EXPECT_GT(hits[i].progress, hits[i - 1].progress);
  EXPECT_EQ(hits[0].snippet, "Lorem ipsum dolor sit amet, consectetur. Lorem ipsum");
}

TEST(BookTextSearch, StopsAtTheHitLimit) {
  std::string html;
  for (int i = 0; i < 100; ++i) html += "word ";
  EXPECT_EQ(scan("word", html, 5, 10).size(), 10u);
}

TEST(BookTextSearch, ScriptAndStyleAreSkippedAndBlockTagsSeparateWords) {
  const std::string html =
      "<script>var x = 'needle';</script><style>.needle{}</style><p>hay</p><p>stack</p><span>ne</span>edle";
  const auto hits = scan("needle", html);
  ASSERT_EQ(hits.size(), 1u);  // only the inline-split one
  EXPECT_TRUE(scan("haystack", html).empty());
  EXPECT_EQ(scan("hay stack", html).size(), 1u);
}

TEST(BookTextSearch, OneLetterQueriesAndEmptyChaptersFindNothing) {
  EXPECT_TRUE(scan("a", "<p>a a a</p>").empty());
  EXPECT_TRUE(scan("abc", "").empty());
  EXPECT_TRUE(scan("abc", "<p>&bogus</p>").empty());
}

TEST(BookTextSearch, LongChaptersKeepMatchingAcrossTheWindow) {
  std::string html = "<p>";
  for (int i = 0; i < 3000; ++i) html += "filler" + std::to_string(i) + " ";
  html += "target phrase here</p>";
  const auto hits = scan("target phrase", html, 64);
  ASSERT_EQ(hits.size(), 1u);
  EXPECT_GT(hits[0].progress, 0.99f);
  EXPECT_LE(hits[0].snippet.size(), booksearch::SNIPPET_MAX_BYTES + 3);
}
