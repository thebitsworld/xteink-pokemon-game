#include <PcmQueue.h>
#include <RecordingNames.h>
#include <WavFile.h>
#include <gtest/gtest.h>

#include <numeric>
#include <vector>

using namespace voicerec;

namespace {
// A card in memory: `onCard` is what a power cut leaves (what was there at the last sync).
struct MemorySink : RecordingSink {
  std::vector<uint8_t> file, onCard;
  size_t at = 0;
  size_t capacity = SIZE_MAX;
  int syncs = 0;

  bool write(const void* data, const size_t bytes) override {
    if (at + bytes > capacity) return false;
    if (file.size() < at + bytes) file.resize(at + bytes);
    memcpy(file.data() + at, data, bytes);
    at += bytes;
    return true;
  }
  bool seek(const uint32_t position) override {
    at = position;
    return position <= file.size();
  }
  bool sync() override {
    ++syncs;
    onCard = file;
    return true;
  }
};

WavInfo parse(const std::vector<uint8_t>& file) {
  return parseWav(file.data(), std::min(file.size(), WAV_PROBE_BYTES), file.size());
}

std::vector<int16_t> ramp(const size_t n) {
  std::vector<int16_t> samples(n);
  std::iota(samples.begin(), samples.end(), int16_t(0));
  return samples;
}

void record(RecordingWriter& writer, const uint32_t seconds) {
  const auto second = ramp(WAV_RATE);
  for (uint32_t i = 0; i < seconds; ++i) ASSERT_EQ(writer.append(second.data(), second.size()), RecordingWriter::Status::Ok);
}
}  // namespace

TEST(WavHeader, IsTheStandardOne) {
  uint8_t header[WAV_HEADER_BYTES];
  buildWavHeader(header, 0x12345678);
  const uint8_t expected[WAV_HEADER_BYTES] = {'R',  'I',  'F',  'F',  0x9C, 0x56, 0x34, 0x12, 'W', 'A', 'V',
                                              'E',  'f',  'm',  't',  ' ',  16,   0,    0,    0,   1,   0,
                                              1,    0,    0x80, 0x3E, 0,    0,    0,    0x7D, 0,   0,   2,
                                              0,    16,   0,    'd',  'a',  't',  'a',  0x78, 0x56, 0x34, 0x12};
  EXPECT_EQ(0, memcmp(header, expected, sizeof(header)));
}

TEST(RecordingWriter, WritesAPlayableFile) {
  MemorySink sink;
  RecordingWriter writer(sink);
  ASSERT_TRUE(writer.begin());
  EXPECT_EQ(sink.onCard.size(), WAV_HEADER_BYTES);  // the empty file is on the card before the first sample
  const auto samples = ramp(1000);
  EXPECT_EQ(writer.append(samples.data(), samples.size()), RecordingWriter::Status::Ok);
  ASSERT_TRUE(writer.finish());
  ASSERT_EQ(sink.onCard.size(), WAV_HEADER_BYTES + 2000u);
  EXPECT_EQ(0, memcmp(sink.onCard.data() + WAV_HEADER_BYTES, samples.data(), 2000));
  const WavInfo info = parse(sink.onCard);
  EXPECT_TRUE(info.playable);
  EXPECT_FALSE(info.needsRepair);
  EXPECT_EQ(info.dataBytes, 2000u);
  EXPECT_EQ(info.lengthMs(), 62u);
}

TEST(RecordingWriter, APowerCutLosesAtMostFiveSecondsAndIsRepaired) {
  for (const uint32_t seconds : {4u, 5u, 59u, 60u, 61u, 124u}) {
    MemorySink sink;
    RecordingWriter writer(sink);
    ASSERT_TRUE(writer.begin());
    record(writer, seconds);
    std::vector<uint8_t> left = sink.onCard;  // no finish()
    WavInfo info = parse(left);
    ASSERT_TRUE(info.playable) << seconds;
    EXPECT_EQ(info.dataBytes, seconds / 5 * 5 * WAV_BYTES_PER_SECOND) << seconds;
    EXPECT_EQ(info.needsRepair, info.dataBytes != 0) << seconds;
    buildWavHeader(left.data(), info.dataBytes);
    info = parse(left);
    EXPECT_FALSE(info.needsRepair);
    EXPECT_EQ(info.dataBytes, left.size() - WAV_HEADER_BYTES);
  }
}

TEST(RecordingWriter, PutsTheHeaderRightEveryMinute) {
  MemorySink sink;
  RecordingWriter writer(sink);
  ASSERT_TRUE(writer.begin());
  record(writer, 65);
  // A program that trusts the header plays the first minute.
  uint32_t declared;
  memcpy(&declared, sink.onCard.data() + 40, 4);
  EXPECT_EQ(declared, 60 * WAV_BYTES_PER_SECOND);
  // The samples after it went to the end, not over the start.
  EXPECT_EQ(sink.file.size(), WAV_HEADER_BYTES + 65u * WAV_BYTES_PER_SECOND);
}

TEST(RecordingWriter, StopsAtTheLimit) {
  MemorySink sink;
  RecordingWriter writer(sink, 3000);
  ASSERT_TRUE(writer.begin());
  const auto samples = ramp(1000);
  EXPECT_EQ(writer.append(samples.data(), 1000), RecordingWriter::Status::Ok);
  EXPECT_EQ(writer.append(samples.data(), 1000), RecordingWriter::Status::Limit);
  EXPECT_EQ(writer.append(samples.data(), 1000), RecordingWriter::Status::Limit);
  ASSERT_TRUE(writer.finish());
  EXPECT_EQ(sink.file.size(), WAV_HEADER_BYTES + 3000u);
  static_assert(uint64_t(MAX_RECORDING_BYTES) + WAV_HEADER_BYTES < UINT32_MAX);
}

TEST(RecordingWriter, AFullCardKeepsWhatWasWritten) {
  MemorySink sink;
  RecordingWriter writer(sink);
  ASSERT_TRUE(writer.begin());
  sink.capacity = WAV_HEADER_BYTES + 2500;
  const auto samples = ramp(1000);
  EXPECT_EQ(writer.append(samples.data(), 1000), RecordingWriter::Status::Ok);
  EXPECT_EQ(writer.append(samples.data(), 1000), RecordingWriter::Status::Failed);
  ASSERT_TRUE(writer.finish());
  EXPECT_FALSE(parse(sink.onCard).needsRepair);
  EXPECT_EQ(parse(sink.onCard).dataBytes, 2000u);
}

TEST(ParseWav, LeavesOtherProgramsFilesAlone) {
  std::vector<uint8_t> file(WAV_HEADER_BYTES + 100);
  buildWavHeader(file.data(), 80);
  file[4] = 100 + 36;  // the RIFF size counts 20 bytes of tags after the samples
  WavInfo info = parse(file);
  EXPECT_TRUE(info.playable);
  EXPECT_FALSE(info.needsRepair);
  EXPECT_EQ(info.dataBytes, 80u);

  // Bytes after the samples that no size counts, and a file cut short: read, never rewritten.
  std::vector<uint8_t> loose(WAV_HEADER_BYTES + 100);
  buildWavHeader(loose.data(), 80);
  info = parse(loose);
  EXPECT_FALSE(info.needsRepair);
  EXPECT_EQ(info.dataBytes, 80u);
  buildWavHeader(loose.data(), 5000);
  info = parse(loose);
  EXPECT_FALSE(info.needsRepair);
  EXPECT_EQ(info.dataBytes, 100u);

  // A chunk before the samples.
  std::vector<uint8_t> tagged(file.begin(), file.begin() + 36);
  const uint8_t list[] = {'L', 'I', 'S', 'T', 3, 0, 0, 0, 'a', 'b', 'c', 0};
  tagged.insert(tagged.end(), list, list + sizeof(list));
  tagged.insert(tagged.end(), file.begin() + 36, file.end());
  info = parse(tagged);
  EXPECT_TRUE(info.playable);
  EXPECT_EQ(info.dataOffset, 56u);
  EXPECT_EQ(info.dataBytes, 80u);
}

TEST(ParseWav, RefusesWhatItCannotPlay) {
  std::vector<uint8_t> file(WAV_HEADER_BYTES + 100);
  buildWavHeader(file.data(), 100);
  auto stereo = file;
  stereo[22] = 2;
  EXPECT_FALSE(parse(stereo).playable);
  auto fast = file;
  fast[24] = 0x44, fast[25] = 0xAC;
  EXPECT_FALSE(parse(fast).playable);
  EXPECT_FALSE(parse({}).playable);
  EXPECT_FALSE(parse(std::vector<uint8_t>(600, 0xFF)).playable);
  // Cut inside its header; a chunk size that points past everything.
  EXPECT_FALSE(parse(std::vector<uint8_t>(file.begin(), file.begin() + 30)).playable);
  auto wild = file;
  memset(wild.data() + 16, 0xFF, 4);
  EXPECT_FALSE(parse(wild).playable);
  // An odd byte at the end is no sample.
  auto odd = file;
  odd.push_back(1);
  EXPECT_EQ(parse(odd).dataBytes, 100u);
  EXPECT_FALSE(parse(odd).needsRepair);
}

TEST(RecordingNames, UseTheClockWhenItIsSet) {
  const LocalTime now{2026, 12, 31, 9, 5};
  EXPECT_EQ(newRecordingName(&now, {}), "2026-12-31 09-05.wav");
  EXPECT_EQ(newRecordingName(&now, {"2026-12-31 09-05.WAV"}), "2026-12-31 09-05 (2).wav");
  EXPECT_EQ(newRecordingName(&now, {"2026-12-31 09-05.wav", "2026-12-31 09-05 (2).wav"}), "2026-12-31 09-05 (3).wav");
}

TEST(RecordingNames, CountWithoutAClock) {
  EXPECT_EQ(newRecordingName(nullptr, {}), "0001.wav");
  EXPECT_EQ(newRecordingName(nullptr, {"0002.wav", "2026-12-31 09-05.wav", "lecture 9.wav", "0011.WAV"}), "0012.wav");
  EXPECT_EQ(newRecordingName(nullptr, {"20261231.wav"}), "0001.wav");  // somebody's date, not our count
}

TEST(RecordingNames, Show) {
  uint32_t number = 9;
  EXPECT_EQ(displayName("2026-12-31 09-05.wav", number), "2026-12-31 09:05");
  EXPECT_EQ(number, 0u);
  EXPECT_EQ(displayName("2026-12-31 09-05 (2).wav", number), "2026-12-31 09:05 (2)");
  EXPECT_EQ(displayName("0012.wav", number), "0012");
  EXPECT_EQ(number, 12u);
  EXPECT_EQ(displayName("Toán buổi 3.WAV", number), "Toán buổi 3");
  EXPECT_EQ(displayName("2026-12-31 09-05x.wav", number), "2026-12-31 09-05x");
  EXPECT_TRUE(isWavName("a.wav"));
  EXPECT_FALSE(isWavName("._a.wav"));
  EXPECT_FALSE(isWavName(".wav"));
  EXPECT_FALSE(isWavName("a.mp3"));
}

TEST(RecordingNames, NewestFirst) {
  EXPECT_TRUE(recordingBefore({"a.wav", 5}, {"b.wav", 4}));
  EXPECT_TRUE(recordingBefore({"0002.wav", 4}, {"0001.wav", 4}));
  EXPECT_FALSE(recordingBefore({"0001.wav", 4}, {"0001.wav", 4}));
}

TEST(RecordingNames, Length) {
  char text[16];
  formatLength(7999, text, sizeof(text));
  EXPECT_STREQ(text, "0:07");
  formatLength(754000, text, sizeof(text));
  EXPECT_STREQ(text, "12:34");
  formatLength(MAX_RECORDING_SECONDS * 1000 - 1, text, sizeof(text));
  EXPECT_STREQ(text, "3:59:59");
}

TEST(PcmQueue, CountsWhatDoesNotFit) {
  int16_t storage[100];
  PcmQueue queue;
  int16_t out[100];
  EXPECT_EQ(queue.push(out, 5), 0u);  // no storage yet
  queue.attach(storage, 100);
  const auto samples = ramp(250);
  queue.pushOrDrop(samples.data(), 60);
  EXPECT_EQ(queue.pop(out, 40), 40u);
  queue.pushOrDrop(samples.data() + 60, 80);  // over the end of the storage
  EXPECT_EQ(queue.used(), 100u);
  EXPECT_EQ(queue.dropped(), 0u);
  queue.pushOrDrop(samples.data() + 140, 30);
  EXPECT_EQ(queue.dropped(), 30u);
  EXPECT_EQ(queue.pop(out, 100), 100u);
  for (int i = 0; i < 100; ++i) ASSERT_EQ(out[i], 40 + i);
  EXPECT_EQ(queue.used(), 0u);
  EXPECT_EQ(queue.room(), 100u);
  queue.push(samples.data(), 10);
  queue.drop();
  EXPECT_EQ(queue.pop(out, 100), 0u);
  queue.clearDropped();
  EXPECT_EQ(queue.dropped(), 0u);
}
