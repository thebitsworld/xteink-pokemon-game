#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "AudioByteSource.h"
#include "AudiobookProgress.h"
#include "Mp3Reader.h"

using namespace audiobook;

namespace {

class MemorySource final : public ByteSource {
 public:
  explicit MemorySource(std::vector<uint8_t> data) : data_(std::move(data)) {}
  int readAt(const uint64_t pos, uint8_t* dst, const size_t len) override {
    if (pos >= data_.size()) return 0;
    const size_t n = std::min<size_t>(len, data_.size() - pos);
    std::memcpy(dst, data_.data() + pos, n);
    return static_cast<int>(n);
  }
  uint64_t size() const override { return data_.size(); }

 private:
  std::vector<uint8_t> data_;
};

// MPEG-1 Layer III, 128 kb/s, 44.1 kHz, stereo, no padding: 417-byte frames.
constexpr size_t FRAME = 417;

std::vector<uint8_t> cbrStream(const size_t frames, const size_t id3Bytes, const bool id3v1) {
  std::vector<uint8_t> data;
  if (id3Bytes > 0) {
    const uint32_t size = static_cast<uint32_t>(id3Bytes);
    const uint8_t header[10] = {'I', 'D', '3', 3, 0, 0, static_cast<uint8_t>((size >> 21) & 0x7F),
                                static_cast<uint8_t>((size >> 14) & 0x7F), static_cast<uint8_t>((size >> 7) & 0x7F),
                                static_cast<uint8_t>(size & 0x7F)};
    data.insert(data.end(), header, header + 10);
    data.insert(data.end(), id3Bytes, 0xAA);
  }
  for (size_t i = 0; i < frames; ++i) {
    const size_t start = data.size();
    data.resize(start + FRAME, 0);
    data[start] = 0xFF;
    data[start + 1] = 0xFB;
    data[start + 2] = 0x90;
    data[start + 3] = 0x00;
  }
  if (id3v1) {
    data.push_back('T');
    data.push_back('A');
    data.push_back('G');
    data.insert(data.end(), 125, 0x20);
  }
  return data;
}

}  // namespace

TEST(AudiobookProgress, RoundTrip) {
  std::vector<BookProgress> books;
  BookProgress a;
  a.folder = "Sherlock Holmes";
  a.chapter = 3;
  a.chapterCount = 12;
  a.positionMs = 123456;
  a.positionByte = 5000000000ULL;
  a.chapterMs = 600000;
  a.speedIndex = 4;
  upsertProgress(books, a);
  BookProgress b;
  b.folder = "Truyện Kiều";
  b.finished = true;
  upsertProgress(books, b);

  const auto parsed = parseProgress(formatProgress(books));
  ASSERT_EQ(parsed.size(), 2u);
  EXPECT_EQ(parsed[0].folder, "Sherlock Holmes");
  EXPECT_EQ(parsed[0].chapter, 3);
  EXPECT_EQ(parsed[0].chapterCount, 12);
  EXPECT_EQ(parsed[0].positionMs, 123456u);
  EXPECT_EQ(parsed[0].positionByte, 5000000000ULL);
  EXPECT_EQ(parsed[0].chapterMs, 600000u);
  EXPECT_EQ(parsed[0].speedIndex, 4);
  EXPECT_FALSE(parsed[0].finished);
  EXPECT_EQ(parsed[1].folder, "Truyện Kiều");
  EXPECT_TRUE(parsed[1].finished);
}

TEST(AudiobookProgress, UpsertReplacesAndBadInputIsIgnored) {
  std::vector<BookProgress> books;
  BookProgress a;
  a.folder = "A";
  a.chapter = 1;
  upsertProgress(books, a);
  a.chapter = 2;
  upsertProgress(books, a);
  ASSERT_EQ(books.size(), 1u);
  EXPECT_EQ(findProgress(books, "A")->chapter, 2);
  EXPECT_EQ(findProgress(books, "B"), nullptr);

  EXPECT_TRUE(parseProgress("something else\nA\t1\t2\t3\t4\t5\t1\t0\n").empty());
  const auto parsed = parseProgress("AB1\r\nA\t1\t2\r\nB\t1\t2\t3\t4\t5\t99\t0\r\n");
  ASSERT_EQ(parsed.size(), 1u);  // the short line is skipped
  EXPECT_EQ(parsed[0].folder, "B");
  EXPECT_EQ(parsed[0].speedIndex, NORMAL_SPEED_INDEX);  // out of range
}

TEST(AudiobookProgress, Percent) {
  BookProgress p;
  EXPECT_EQ(bookPercent(p), 0);
  p.chapterCount = 4;
  p.chapter = 1;
  p.chapterMs = 1000;
  p.positionMs = 500;
  EXPECT_EQ(bookPercent(p), 37);  // (1 + 0.5) / 4
  p.chapterMs = 0;                // length unknown: the chapter's start
  EXPECT_EQ(bookPercent(p), 25);
  p.finished = true;
  EXPECT_EQ(bookPercent(p), 100);
}

TEST(AudiobookProgress, Labels) {
  char text[32];
  formatClock(0, text, sizeof(text));
  EXPECT_STREQ(text, "0:00");
  formatClock(245000, text, sizeof(text));
  EXPECT_STREQ(text, "4:05");
  formatClock(3729999, text, sizeof(text));
  EXPECT_STREQ(text, "1:02:09");
  formatSpeed(0, text, sizeof(text));
  EXPECT_STREQ(text, "0.8x");
  formatSpeed(NORMAL_SPEED_INDEX, text, sizeof(text));
  EXPECT_STREQ(text, "1.0x");
  formatSpeed(4, text, sizeof(text));
  EXPECT_STREQ(text, "1.75x");
  EXPECT_FLOAT_EQ(speedAt(99), 1.0f);
  EXPECT_EQ(sleepTimerMinutes(SleepTimer::Min30), 30u);
  EXPECT_EQ(sleepTimerMinutes(SleepTimer::EndOfChapter), 0u);

  EXPECT_TRUE(isMp3Name("01 Intro.mp3"));
  EXPECT_TRUE(isMp3Name("CHAPTER.MP3"));
  EXPECT_FALSE(isMp3Name("._01.mp3"));
  EXPECT_FALSE(isMp3Name("cover.jpg"));
  EXPECT_FALSE(isMp3Name(".mp3"));
  EXPECT_EQ(chapterTitle("01 Intro.mp3"), "01 Intro");
}

TEST(Mp3Reader, HeaderParse) {
  const uint8_t h[4] = {0xFF, 0xFB, 0x90, 0x00};
  Mp3FrameHeader header;
  ASSERT_TRUE(parseMp3Header(h, header));
  EXPECT_EQ(header.sampleRate, 44100u);
  EXPECT_EQ(header.bitrate, 128000u);
  EXPECT_EQ(header.length, FRAME);
  EXPECT_EQ(header.channels, 2);
  EXPECT_EQ(header.samplesPerFrame, 1152);
  const uint8_t layer2[4] = {0xFF, 0xFD, 0x90, 0x00};
  EXPECT_FALSE(parseMp3Header(layer2, header));
}

TEST(Mp3Reader, ReadsSkipsTagsAndSeeks) {
  constexpr size_t FRAMES = 100;
  constexpr size_t ID3 = 1000;
  MemorySource source(cbrStream(FRAMES, ID3, true));
  CachedReader cache;
  ASSERT_TRUE(cache.init(&source, 4096));
  Mp3Reader reader;
  ASSERT_TRUE(reader.open(cache));
  EXPECT_EQ(reader.sampleRate(), 44100u);
  EXPECT_NEAR(static_cast<double>(reader.durationMs()), 2612.0, 15.0);

  const uint64_t start = 10 + ID3;
  std::vector<uint8_t> frame(MAX_MP3_FRAME_BYTES);
  uint64_t ms = 0, byte = 0;
  size_t count = 0;
  int len = 0;
  while ((len = reader.nextFrame(frame.data(), frame.size(), ms, byte)) > 0) {
    EXPECT_EQ(byte, start + count * FRAME);
    EXPECT_EQ(len, static_cast<int>(FRAME));
    ++count;
  }
  EXPECT_EQ(len, 0);
  EXPECT_EQ(count, FRAMES);

  uint64_t actual = 0;
  ASSERT_TRUE(reader.seekMs(1000, actual));
  EXPECT_NEAR(static_cast<double>(actual), 1000.0, 40.0);
  ASSERT_GT(reader.nextFrame(frame.data(), frame.size(), ms, byte), 0);
  EXPECT_EQ((byte - start) % FRAME, 0u);

  // Resume at a saved frame: the first frame at or after the byte.
  ASSERT_TRUE(reader.seekToByte(start + 10 * FRAME + 5, 261));
  ASSERT_GT(reader.nextFrame(frame.data(), frame.size(), ms, byte), 0);
  EXPECT_EQ(byte, start + 11 * FRAME);
  ASSERT_TRUE(reader.seekToByte(start + 10 * FRAME, 261));
  ASSERT_GT(reader.nextFrame(frame.data(), frame.size(), ms, byte), 0);
  EXPECT_EQ(byte, start + 10 * FRAME);
  EXPECT_NEAR(static_cast<double>(ms), 261.0, 27.0);
}

TEST(Mp3Reader, RejectsNonMp3) {
  MemorySource source(std::vector<uint8_t>(5000, 0x11));
  CachedReader cache;
  ASSERT_TRUE(cache.init(&source, 4096));
  Mp3Reader reader;
  EXPECT_FALSE(reader.open(cache));
}
