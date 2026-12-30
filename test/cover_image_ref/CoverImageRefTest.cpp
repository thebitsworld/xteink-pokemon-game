#include <CoverImageRef.h>
#include <gtest/gtest.h>

namespace {
std::string find(const std::string& document) {
  CoverImageRef ref;
  for (const char c : document) ref.feed(c);
  return ref.found();
}
}  // namespace

TEST(CoverImageRef, FindsThePictureInAnSvg) {
  EXPECT_EQ(find("<svg xmlns:xlink=\"http://www.w3.org/1999/xlink\"><image xlink:href=\"cover.jpg\"/></svg>"), "cover.jpg");
  EXPECT_EQ(find("<svg><image href='cover.JPEG'/></svg>"), "cover.JPEG");
  EXPECT_EQ(find("<use xlink:href=\"#clip\"/><image xlink:href=\"a.png\"/>"), "a.png");
  EXPECT_EQ(find("<image xlink:href=\"cover.jpg?v=1#a\"/>"), "cover.jpg");
}

TEST(CoverImageRef, FindsThePictureOfACoverPage) {
  EXPECT_EQ(find("<link href=\"style.css\"/><img alt=\"x\" src=\"../images/a.gif\"/>"), "../images/a.gif");
  EXPECT_EQ(find("<img src=\"x.svg\"/><img src=\"y.png\"/><img src=\"z.png\"/>"), "y.png");
}

TEST(CoverImageRef, IsEmptyWithoutAPicture) {
  EXPECT_EQ(find(""), "");
  EXPECT_EQ(find("<svg><path d=\"M0 0\"/></svg>"), "");
  EXPECT_EQ(find("<image xlink:href=\"cover.jpg"), "");
  EXPECT_EQ(find("href = \"a.jpg\""), "");
  EXPECT_EQ(find("<image xlink:href=\"data:image/png;base64," + std::string(5000, 'A') + "\"/>"), "");
  EXPECT_EQ(find("<image xlink:href=\"data:," + std::string(5000, 'A') + "\"/><image href=\"b.jpg\"/>"), "b.jpg");
}

TEST(CoverImageRef, ResolvesAgainstTheDocument) {
  EXPECT_EQ(CoverImageRef::resolve("item/image/cover.svg", "cover.jpg"), "item/image/cover.jpg");
  EXPECT_EQ(CoverImageRef::resolve("OEBPS/text/cover.xhtml", "../images/my%20cover.jpg"), "OEBPS/images/my cover.jpg");
  EXPECT_EQ(CoverImageRef::resolve("OEBPS/cover.svg", "./cover.jpg"), "OEBPS/cover.jpg");
  EXPECT_EQ(CoverImageRef::resolve("cover.svg", "cover.jpg"), "cover.jpg");
  EXPECT_EQ(CoverImageRef::resolve("a%20b/cover.svg", "c%20d.jpg"), "a%20b/c d.jpg");
}
