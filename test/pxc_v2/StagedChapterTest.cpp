#include <StagedChapter.h>
#include <gtest/gtest.h>
#include <zlib.h>

#include <algorithm>
#include <string>
#include <vector>

#include "esp_heap_caps.h"

namespace {

void le(std::vector<uint8_t>& out, const uint32_t value, const int bytes) {
  for (int i = 0; i < bytes; ++i) out.push_back(static_cast<uint8_t>(value >> (8 * i)));
}

std::vector<uint8_t> deflated(const std::string& text) {
  z_stream stream{};
  EXPECT_EQ(deflateInit2(&stream, 8, Z_DEFLATED, -15, 8, Z_DEFAULT_STRATEGY), Z_OK);
  std::vector<uint8_t> out(deflateBound(&stream, text.size()));
  stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data()));
  stream.avail_in = static_cast<uInt>(text.size());
  stream.next_out = out.data();
  stream.avail_out = static_cast<uInt>(out.size());
  EXPECT_EQ(deflate(&stream, Z_FINISH), Z_STREAM_END);
  out.resize(stream.total_out);
  deflateEnd(&stream);
  return out;
}

std::vector<uint8_t> zipOf(const std::string& name, const std::string& text, const bool deflate) {
  const auto data = deflate ? deflated(text) : std::vector<uint8_t>(text.begin(), text.end());
  std::vector<uint8_t> out;
  const auto common = [&] {
    le(out, 0, 2);
    le(out, deflate ? 8 : 0, 2);
    le(out, 0, 4);
    le(out, 0, 4);
    le(out, data.size(), 4);
    le(out, text.size(), 4);
    le(out, name.size(), 2);
    le(out, 0, 2);
  };
  le(out, 0x04034b50, 4);
  le(out, 20, 2);
  common();
  out.insert(out.end(), name.begin(), name.end());
  out.insert(out.end(), data.begin(), data.end());
  const auto directory = out.size();
  le(out, 0x02014b50, 4);
  le(out, 20, 2);
  le(out, 20, 2);
  common();
  le(out, 0, 2);
  le(out, 0, 2);
  le(out, 0, 2);
  le(out, 0, 4);
  le(out, 0, 4);
  out.insert(out.end(), name.begin(), name.end());
  const auto end = out.size();
  le(out, 0x06054b50, 4);
  le(out, 0, 4);
  le(out, 1, 2);
  le(out, 1, 2);
  le(out, end - directory, 4);
  le(out, directory, 4);
  le(out, 0, 2);
  return out;
}

class StagedChapterTest : public testing::Test {
 protected:
  static constexpr auto BOOK = "book.epub";
  static constexpr auto NAME = "OEBPS/ch1.xhtml";
  static constexpr auto FILE = "ch1.tmp";
  std::string text;

  void SetUp() override {
    Storage.reset();
    fakeheap::reset();
    for (int i = 0; text.size() < 400000; ++i)
      text += "<p>Sentence " + std::to_string(i * 7919) + " of a long chapter, number " + std::to_string(i) + ".</p>\n";
  }
  void TearDown() override { EXPECT_TRUE(fakeheap::live.empty()); }
  bool begin(StagedChapter& chapter) { return chapter.zip.begin(BOOK, NAME, 4096, nullptr, true); }
  std::string written() const {
    const auto& bytes = Storage.bytes(FILE);
    return {bytes.begin(), bytes.end()};
  }
};

TEST_F(StagedChapterTest, FirstPartCostsAFractionAndTheRestIsTheSameFile) {
  for (const bool deflate : {true, false}) {
    Storage.reset();
    Storage.put(BOOK, zipOf(NAME, text, deflate));
    struct File : Print {
      HalFile out;
      size_t write(uint8_t v) override { return write(&v, 1); }
      size_t write(const uint8_t* data, size_t n) override { return out.write(data, n); }
    } whole;
    ASSERT_TRUE(Storage.openFileForWrite("T", "whole", whole.out));
    ASSERT_TRUE(ZipFile(BOOK).readFileToStream(NAME, whole, 4096));
    whole.out.close();
    const size_t wholeRead = Storage.bytesRead(BOOK);

    Storage.put(BOOK, zipOf(NAME, text, deflate));
    StagedChapter chapter(FILE);
    ASSERT_TRUE(begin(chapter));
    ASSERT_TRUE(chapter.start());
    const size_t firstRead = Storage.bytesRead(BOOK);
    EXPECT_EQ(chapter.written(), StagedChapter::CHUNK);
    EXPECT_EQ(written(), text.substr(0, StagedChapter::CHUNK));
    printf("[counts] %s: before the first page %zu bytes read and %zu written, was %zu and %zu\n",
           deflate ? "deflated" : "stored", firstRead, chapter.written(), wholeRead, text.size());
    EXPECT_LT(firstRead * 5, wholeRead);

    // Nothing stays open between the parts: sleep, USB Drive, a remount or a deleted book need no closing.
    EXPECT_EQ(Storage.openHandles(BOOK), 0U);
    EXPECT_EQ(Storage.openHandles(FILE), 0U);

    ASSERT_TRUE(chapter.extend(20000));
    EXPECT_GE(chapter.written(), 20000U);
    const size_t before = chapter.written();
    const size_t opens = Storage.opens;
    ASSERT_TRUE(chapter.extend(before - 5));  // already there
    EXPECT_EQ(Storage.opens, opens);
    int parts = 0;
    while (!chapter.complete()) {
      ASSERT_TRUE(chapter.advance());
      ASSERT_LT(++parts, 20);
    }
    EXPECT_LE(Storage.opens - opens, 2U * parts);
    EXPECT_EQ(written(), text);
    EXPECT_EQ(Storage.bytes(FILE), Storage.bytes("whole"));
    EXPECT_TRUE(fakeheap::live.empty());  // the unpacker's memory goes back while the layout goes on
    EXPECT_FALSE(chapter.extend(text.size() + 1));
  }
}

TEST_F(StagedChapterTest, OneCallToTheEndReportsCompletion) {
  Storage.put(BOOK, zipOf(NAME, text, true));
  StagedChapter chapter(FILE);
  ASSERT_TRUE(begin(chapter));
  ASSERT_TRUE(chapter.start());
  ASSERT_TRUE(chapter.extend(chapter.total()));
  EXPECT_TRUE(chapter.complete());
  EXPECT_EQ(written(), text);
}

TEST_F(StagedChapterTest, NoPsramOrAShortChapterLeavesTheOldPath) {
  Storage.put(BOOK, zipOf(NAME, text, true));
  {
    fakeheap::reset(false);
    StagedChapter chapter(FILE);
    EXPECT_FALSE(begin(chapter));
  }
  fakeheap::reset();
  Storage.put(BOOK, zipOf(NAME, text.substr(0, StagedChapter::MIN_CHAPTER_SIZE - 1), true));
  StagedChapter chapter(FILE);
  ASSERT_TRUE(begin(chapter));
  EXPECT_FALSE(chapter.start());
  EXPECT_FALSE(Storage.exists(FILE));
}

TEST_F(StagedChapterTest, FailuresStayFailures) {
  // The book goes away between two parts.
  Storage.put(BOOK, zipOf(NAME, text, true));
  {
    StagedChapter chapter(FILE);
    ASSERT_TRUE(begin(chapter));
    ASSERT_TRUE(chapter.start());
    Storage.remove(BOOK);
    EXPECT_FALSE(chapter.advance());
    EXPECT_TRUE(chapter.failed());
    EXPECT_FALSE(chapter.complete());
    EXPECT_FALSE(chapter.extend(100));
  }
  // A damaged second half.
  Storage.remove(FILE);
  auto bytes = zipOf(NAME, text, true);
  std::fill(bytes.begin() + bytes.size() / 2, bytes.begin() + bytes.size() / 2 + 400, 0xFF);
  Storage.put(BOOK, bytes);
  {
    StagedChapter chapter(FILE);
    ASSERT_TRUE(begin(chapter));
    ASSERT_TRUE(chapter.start());
    int parts = 0;
    while (chapter.advance()) ASSERT_LT(++parts, 20);
    EXPECT_FALSE(chapter.complete());
  }
  // A full card.
  Storage.remove(FILE);
  Storage.put(BOOK, zipOf(NAME, text, true));
  StagedChapter chapter(FILE);
  ASSERT_TRUE(begin(chapter));
  ASSERT_TRUE(chapter.start());
  Storage.failWritesAt(FILE, 30000);
  EXPECT_FALSE(chapter.advance());
}

}  // namespace
