#include <gtest/gtest.h>

#include "IssueLink.h"

TEST(IssueLink, EncodesQueryValues) {
  EXPECT_EQ(issue_link::encode("abc-XYZ_0.9~"), "abc-XYZ_0.9~");
  EXPECT_EQ(issue_link::encode("a b&c=d/e?\n"), "a%20b%26c%3Dd%2Fe%3F%0A");
  EXPECT_EQ(issue_link::encode("\xE1\xBB\x87"), "%E1%BB%87");
}

TEST(IssueLink, NewIssueUrlCarriesVersionAndDevice) {
  const std::string url = issue_link::newIssueUrl("thebitsworld/xteink-pokemon-game", "2.2.0", "634d99d", "x4pro",
                                                  "Xteink X4 Pro", "/crossink-support.json");
  EXPECT_EQ(url.rfind("https://github.com/thebitsworld/xteink-pokemon-game/issues/new?title=", 0), 0u);
  EXPECT_NE(url.find("title=%5Bx4pro%202.2.0%5D%20&body="), std::string::npos);
  EXPECT_NE(url.find("2.2.0%20%28634d99d%29"), std::string::npos);
  EXPECT_NE(url.find("Xteink%20X4%20Pro"), std::string::npos);
  EXPECT_NE(url.find("%2Fcrossink-support.json"), std::string::npos);
  // Nothing a URL would cut: no raw spaces, newlines or ampersands past the one between the fields.
  EXPECT_EQ(url.find(' '), std::string::npos);
  EXPECT_EQ(url.find('\n'), std::string::npos);
  EXPECT_EQ(url.find('&'), url.rfind('&'));
  EXPECT_LT(url.size(), 1000u);  // a QR code the reader draws at a scannable size
}

TEST(IssueLink, MissingFieldsReadUnknown) {
  const std::string url = issue_link::newIssueUrl("o/r", nullptr, "", nullptr, "", nullptr);
  EXPECT_NE(url.find("unknown"), std::string::npos);
  EXPECT_EQ(url.rfind("https://github.com/o/r/issues/new?", 0), 0u);
}
