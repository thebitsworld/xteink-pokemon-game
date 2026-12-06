#include <gtest/gtest.h>

#include <cstring>
#include <vector>

#include "AudioByteSource.h"
#include "AudiobookProgress.h"
#include "Id3Tags.h"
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

namespace {

void putSize(std::vector<uint8_t>& out, const uint32_t size, const bool syncsafe) {
  if (syncsafe) {
    out.push_back((size >> 21) & 0x7F);
    out.push_back((size >> 14) & 0x7F);
    out.push_back((size >> 7) & 0x7F);
    out.push_back(size & 0x7F);
  } else {
    out.push_back(size >> 24);
    out.push_back((size >> 16) & 0xFF);
    out.push_back((size >> 8) & 0xFF);
    out.push_back(size & 0xFF);
  }
}

// An ID3v2.3/2.4 frame.
void frame(std::vector<uint8_t>& out, const char* id, const std::vector<uint8_t>& body, const uint8_t version) {
  out.insert(out.end(), id, id + 4);
  putSize(out, static_cast<uint32_t>(body.size()), version == 4);
  out.push_back(0);
  out.push_back(0);
  out.insert(out.end(), body.begin(), body.end());
}

std::vector<uint8_t> bytes(std::initializer_list<int> list) {
  std::vector<uint8_t> v;
  for (int b : list) v.push_back(static_cast<uint8_t>(b));
  return v;
}

std::vector<uint8_t> withTag(const std::vector<uint8_t>& frames, const uint8_t version, const size_t padding) {
  std::vector<uint8_t> out = {'I', 'D', '3', version, 0, 0};
  putSize(out, static_cast<uint32_t>(frames.size() + padding), true);
  out.insert(out.end(), frames.begin(), frames.end());
  out.insert(out.end(), padding, 0);
  return out;
}

}  // namespace

TEST(Id3, TextEncodings) {
  const auto latin = bytes({0, 'C', 'a', 'f', 0xE9, ' ', ' '});
  EXPECT_EQ(id3Text(latin.data(), latin.size()), "Caf\xC3\xA9");
  const auto utf16 = bytes({1, 0xFF, 0xFE, 'H', 0, 0xD9, 0x1E, 'i', 0, 0, 0, 'x', 0});  // "Hội", then a second value
  EXPECT_EQ(id3Text(utf16.data(), utf16.size()), "H\xE1\xBB\x99i");
  const auto utf16be = bytes({2, 0, 'A', 0xD8, 0x3D, 0xDE, 0x00});  // "A" + U+1F600
  EXPECT_EQ(id3Text(utf16be.data(), utf16be.size()), "A\xF0\x9F\x98\x80");
  const auto utf8 = bytes({3, 'T', 0xE1, 0xBA, 0xA1, 0});
  EXPECT_EQ(id3Text(utf8.data(), utf8.size()), "T\xE1\xBA\xA1");
}

TEST(Id3, ReadsV23TagWithCoverAndAudioAfterIt) {
  std::vector<uint8_t> frames;
  frame(frames, "TIT2", bytes({1, 0xFF, 0xFE, 'O', 0, 'n', 0, 'e', 0}), 3);
  frame(frames, "TALB", bytes({0, 'B', 'o', 'o', 'k'}), 3);
  frame(frames, "TPE1", bytes({3, 'N', 'g', 'u', 'y', 0xE1, 0xBB, 0x85, 'n'}), 3);
  // A back cover first, then the front cover: the front one wins.
  std::vector<uint8_t> back = {0};
  for (const char c : std::string("image/png")) back.push_back(c);
  back.push_back(0);
  back.push_back(4);
  back.push_back(0);
  back.insert(back.end(), {0x89, 'P', 'N', 'G'});
  frame(frames, "APIC", back, 3);
  std::vector<uint8_t> front = {1};
  for (const char c : std::string("image/jpeg")) front.push_back(c);
  front.push_back(0);
  front.push_back(3);
  front.insert(front.end(), {0xFF, 0xFE, 'c', 0, 0, 0});  // UTF-16 description "c"
  const size_t imageStartInFrame = front.size();
  front.insert(front.end(), {0xFF, 0xD8, 0xFF, 0xE0, 1, 2, 3});
  frame(frames, "APIC", front, 3);

  auto data = withTag(frames, 3, 50);
  const size_t frontBody = data.size() - 50 - front.size();
  const auto audio = cbrStream(5, 0, false);
  data.insert(data.end(), audio.begin(), audio.end());
  MemorySource source(data);

  Id3Info info;
  ASSERT_TRUE(readId3(source, info));
  EXPECT_TRUE(info.found);
  EXPECT_EQ(info.title, "One");
  EXPECT_EQ(info.album, "Book");
  EXPECT_EQ(info.artist, "Nguy\xE1\xBB\x85" "n");
  EXPECT_FALSE(info.picture.png);
  EXPECT_EQ(info.picture.offset, frontBody + imageStartInFrame);
  EXPECT_EQ(info.picture.length, 7u);

  CachedReader cache;
  ASSERT_TRUE(cache.init(&source, 4096));
  Mp3Reader reader;
  ASSERT_TRUE(reader.open(cache));
  std::vector<uint8_t> buffer(MAX_MP3_FRAME_BYTES);
  uint64_t ms = 0, byte = 0;
  ASSERT_GT(reader.nextFrame(buffer.data(), buffer.size(), ms, byte), 0);
  EXPECT_EQ(byte, data.size() - audio.size());
}

TEST(Id3, ReadsV24AndV22) {
  std::vector<uint8_t> frames;
  frame(frames, "TIT2", bytes({3, 'C', 'h', 'a', 'p', 't', 'e', 'r', ' ', '1', 0}), 4);
  std::vector<uint8_t> pic = {0};
  for (const char c : std::string("image/png")) pic.push_back(c);
  pic.insert(pic.end(), {0, 3, 0, 0x89, 'P', 'N', 'G'});
  frame(frames, "APIC", pic, 4);
  MemorySource v24(withTag(frames, 4, 0));
  Id3Info info;
  ASSERT_TRUE(readId3(v24, info));
  EXPECT_EQ(info.title, "Chapter 1");
  EXPECT_TRUE(info.picture.png);
  EXPECT_EQ(info.picture.length, 4u);

  // v2.2: three-letter ids, three-byte sizes, PIC with a format code.
  std::vector<uint8_t> old = {'T', 'T', '2', 0, 0, 4, 0, 'O', 'l', 'd'};
  old.insert(old.end(), {'P', 'I', 'C', 0, 0, 9, 0, 'J', 'P', 'G', 3, 0, 0xFF, 0xD8, 0xFF});
  std::vector<uint8_t> tag = {'I', 'D', '3', 2, 0, 0};
  putSize(tag, static_cast<uint32_t>(old.size()), true);
  tag.insert(tag.end(), old.begin(), old.end());
  MemorySource v22(tag);
  ASSERT_TRUE(readId3(v22, info));
  EXPECT_EQ(info.title, "Old");
  EXPECT_FALSE(info.picture.png);
  EXPECT_EQ(info.picture.length, 3u);
}

TEST(Id3, NoTag) {
  MemorySource source(cbrStream(3, 0, false));
  Id3Info info;
  EXPECT_FALSE(readId3(source, info));
  EXPECT_FALSE(info.found);
  EXPECT_EQ(info.picture.length, 0u);
}
namespace {
// A CHAP frame body: element id, start/end ms, unused offsets, then a TIT2 sub-frame when `title` is given.
std::vector<uint8_t> chapBody(const std::string& element, const uint32_t startMs, const uint32_t endMs,
                              const std::string& title, const uint8_t version) {
  std::vector<uint8_t> body(element.begin(), element.end());
  body.push_back(0);
  for (const uint32_t v : {startMs, endMs, 0xFFFFFFFFu, 0xFFFFFFFFu}) {
    body.push_back(static_cast<uint8_t>(v >> 24));
    body.push_back(static_cast<uint8_t>(v >> 16));
    body.push_back(static_cast<uint8_t>(v >> 8));
    body.push_back(static_cast<uint8_t>(v));
  }
  if (!title.empty()) {
    std::vector<uint8_t> text = {3};
    text.insert(text.end(), title.begin(), title.end());
    frame(body, "TIT2", text, version);
  }
  return body;
}
}  // namespace

TEST(Id3, ReadsChaptersInTocOrder) {
  for (const uint8_t version : {3, 4}) {
    std::vector<uint8_t> frames;
    frame(frames, "TIT2", bytes({3, 'B', 'o', 'o', 'k'}), version);
    // Stored out of order; the top-level CTOC says ch1, ch0, ch2.
    frame(frames, "CHAP", chapBody("ch0", 0, 60000, "Ch\xC6\xB0\xC6\xA1ng m\xE1\xBB\x99t", version), version);
    frame(frames, "CHAP", chapBody("ch2", 120000, 180000, "", version), version);
    frame(frames, "CHAP", chapBody("ch1", 60000, 120000, "Two", version), version);
    std::vector<uint8_t> toc = {'t', 'o', 'c', 0, 0x03, 3};
    for (const char* e : {"ch1", "ch0", "ch2"}) {
      toc.insert(toc.end(), e, e + 3);
      toc.push_back(0);
    }
    frame(frames, "CTOC", toc, version);
    MemorySource source(withTag(frames, version, 20));
    std::vector<Id3Chapter> chapters;
    ASSERT_TRUE(readId3Chapters(source, chapters));
    ASSERT_EQ(chapters.size(), 3u);
    EXPECT_EQ(chapters[0].title, "Two");
    EXPECT_EQ(chapters[0].startMs, 60000u);
    EXPECT_EQ(chapters[1].title, "Ch\xC6\xB0\xC6\xA1ng m\xE1\xBB\x99t");
    EXPECT_EQ(chapters[2].title, "");
    EXPECT_EQ(chapters[2].endMs, 180000u);
    // The plain tag reader still sees the book's own title.
    Id3Info info;
    ASSERT_TRUE(readId3(source, info));
    EXPECT_EQ(info.title, "Book");
  }
}

TEST(Id3, ChaptersWithoutTocSortByStartAndCap) {
  std::vector<uint8_t> frames;
  frame(frames, "CHAP", chapBody("b", 5000, 9000, "B", 3), 3);
  frame(frames, "CHAP", chapBody("a", 0, 5000, "A", 3), 3);
  frame(frames, "CHAP", chapBody("c", 9000, 12000, "C", 3), 3);
  MemorySource source(withTag(frames, 3, 0));
  std::vector<Id3Chapter> chapters;
  ASSERT_TRUE(readId3Chapters(source, chapters));
  ASSERT_EQ(chapters.size(), 3u);
  EXPECT_EQ(chapters[0].title, "A");
  EXPECT_EQ(chapters[1].title, "B");
  EXPECT_EQ(chapters[2].title, "C");
  ASSERT_TRUE(readId3Chapters(source, chapters, 2));
  EXPECT_EQ(chapters.size(), 2u);

  // No chapters, no tag: nothing.
  std::vector<uint8_t> plain;
  frame(plain, "TIT2", bytes({0, 'X'}), 3);
  MemorySource noChap(withTag(plain, 3, 0));
  EXPECT_FALSE(readId3Chapters(noChap, chapters));
  EXPECT_TRUE(chapters.empty());
  MemorySource noTag(cbrStream(2, 0, false));
  EXPECT_FALSE(readId3Chapters(noTag, chapters));
}

TEST(Id3, ChapterAtAndStep) {
  std::vector<Id3Chapter> c(3);
  c[0].startMs = 0;
  c[1].startMs = 60000;
  c[2].startMs = 120000;
  EXPECT_EQ(id3ChapterAt(c, 0), 0);
  EXPECT_EQ(id3ChapterAt(c, 59999), 0);
  EXPECT_EQ(id3ChapterAt(c, 60000), 1);
  EXPECT_EQ(id3ChapterAt(c, 500000), 2);
  EXPECT_EQ(id3ChapterAt({}, 10), -1);
  // Next: the following chapter, -1 past the last (the next file).
  EXPECT_EQ(id3ChapterStep(c, 1000, 1, 5000), 1);
  EXPECT_EQ(id3ChapterStep(c, 130000, 1, 5000), -1);
  // Previous: own start when well into it, else the one before, -1 before the first (the previous file).
  EXPECT_EQ(id3ChapterStep(c, 90000, -1, 5000), 1);
  EXPECT_EQ(id3ChapterStep(c, 62000, -1, 5000), 0);
  EXPECT_EQ(id3ChapterStep(c, 2000, -1, 5000), -1);
  // A single chapter is no list to step in.
  std::vector<Id3Chapter> one(1);
  EXPECT_EQ(id3ChapterStep(one, 0, 1, 5000), -1);
}
