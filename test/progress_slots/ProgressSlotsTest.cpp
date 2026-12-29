#include <gtest/gtest.h>

#include "EpubReaderUtils.h"

void ProgressBookIterator::rememberPath(const std::string&, const std::string&) {}
#include <OwnedFileRead.h>

#include "TwoSlotFile.h"

class ProgressSlotsTest : public testing::Test {
 protected:
  Epub epub;
  EpubReaderUtils::Progress loaded;
  const std::string path = "/epub/progress.bin";
  void SetUp() override { Storage.reset(); }
};
TEST_F(ProgressSlotsTest, AlternatesAndRestoresOffsetsFromNewestSlot) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 100));
  const auto first = Storage.data(path).bytes;
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 3, 4, 20, 200));
  EXPECT_EQ(Storage.data(path).bytes, first);
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.spineIndex, 3);
  EXPECT_EQ(loaded.pageNumber, 4);
  EXPECT_EQ(loaded.visibleTextOffset, 200u);
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 3, 5, 20));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 5);
  EXPECT_FALSE(loaded.hasVisibleTextOffset);
}
TEST_F(ProgressSlotsTest, CorruptionAndInterruptedWritesRetainPreviousPosition) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  Storage.data(path).writeLimit = 5;
  EXPECT_FALSE(EpubReaderUtils::saveProgress(epub, 1, 4, 10));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 3);
  Storage.data(path + ".bak").bytes[3] ^= 1;
  EXPECT_FALSE(EpubReaderUtils::loadProgress(epub, loaded));
}
TEST_F(ProgressSlotsTest, UnreadableIsNotMissing) {
  using EpubReaderUtils::ProgressRead;
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Missing);
  Storage.open(path.c_str(), O_RDWR | O_CREAT).close();  // created, then the power went: nothing was ever in it
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Missing);
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Loaded);
  // One failed read in passing is tried again.
  Storage.data(path).failReads = 1;
  loaded = {};
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Loaded);
  EXPECT_EQ(loaded.pageNumber, 2);
  Storage.data(path).failReads = 2;
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Unreadable);
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Loaded);
  // Only the backup is there, and torn.
  ASSERT_TRUE(Storage.rename(path.c_str(), (path + ".bak").c_str()));
  Storage.data(path + ".bak").bytes[3] ^= 1;
  EXPECT_EQ(EpubReaderUtils::readProgressPath(path, loaded), ProgressRead::Unreadable);
}
TEST_F(ProgressSlotsTest, ASaveOverUnreadableSlotsStaysTheNewest) {
  for (int page = 1; page <= 5; ++page) ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, page, 10));
  Storage.data(path).failReads = 2;
  Storage.data(path + ".bak").failReads = 2;
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 0, 7, 9));
  // Both read well again: neither may bring the old place back.
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.spineIndex, 0);
  EXPECT_EQ(loaded.pageNumber, 7);
}
TEST_F(ProgressSlotsTest, SwappedFilesTellUnreadableFromMissing) {
  using OwnedFileSwap::ReadResult;
  uint8_t data[6];
  size_t length = 0;
  const auto read = [&] { return OwnedFileSwap::read("TEST", path, data, sizeof(data), 2, length); };
  EXPECT_EQ(read(), ReadResult::Missing);
  const uint8_t saved[] = {9, 0, 1, 2};
  ASSERT_TRUE(OwnedFileSwap::save("TEST", path, saved, sizeof(saved)));
  EXPECT_EQ(read(), ReadResult::Loaded);
  EXPECT_EQ(length, 4u);
  EXPECT_EQ(data[0], 9);
  Storage.data(path).failReads = 1;
  EXPECT_EQ(read(), ReadResult::Loaded);
  Storage.data(path).failReads = 2;
  EXPECT_EQ(read(), ReadResult::Unreadable);
  Storage.data(path).bytes.resize(1);
  EXPECT_EQ(read(), ReadResult::Unreadable);
}
TEST_F(ProgressSlotsTest, SoleLegacySnapshotSurvivesFirstUpgradeFailure) {
  auto legacy = Storage.open(path.c_str(), O_RDWR | O_CREAT);
  const uint8_t bytes[] = {1, 0, 2, 0, 10, 0};
  legacy.write(bytes, sizeof(bytes));
  legacy.close();
  auto backup = Storage.open((path + ".bak").c_str(), O_RDWR | O_CREAT);
  backup.close();
  Storage.data(path + ".bak").writeLimit = 5;
  EXPECT_FALSE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 2);
  Storage.data(path + ".bak").writeLimit = SIZE_MAX;
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 3);
}
TEST_F(ProgressSlotsTest, SequenceWrapAndUnknownFlags) {
  progress_record::Fields fields{1, 2, 10, true, 0, false};
  uint8_t bytes[progress_record::RECORD_BYTES];
  progress_record::encode(fields, UINT32_MAX, bytes);
  auto primary = progress_record::decode(bytes, sizeof(bytes));
  progress_record::encode(fields, 0, bytes);
  auto backup = progress_record::decode(bytes, sizeof(bytes));
  EXPECT_EQ(progress_record::newest(primary, backup), progress_record::BACKUP);
  EXPECT_EQ(progress_record::target(primary, backup), progress_record::PRIMARY);
  bytes[11] = 2;
  progress_record::writeU32(bytes + 16, progress_record::crc32(bytes, 16));
  EXPECT_EQ(progress_record::decode(bytes, sizeof(bytes)).kind, progress_record::SlotKind::Invalid);
}
TEST_F(ProgressSlotsTest, GlobalSizedPayloadRoundTripsWithoutChangingPayloadBytes) {
  uint8_t bytes[159] = {3};
  bytes[158] = 79;
  ASSERT_TRUE(two_slot::write("TEST", path.c_str(), (path + ".bak").c_str(), bytes, sizeof(bytes)));
  bytes[100] = 17;
  ASSERT_TRUE(two_slot::write("TEST", path.c_str(), (path + ".bak").c_str(), bytes, sizeof(bytes)));
  uint8_t result[two_slot::MAX_PAYLOAD_BYTES] = {};
  ASSERT_EQ(two_slot::read(
                "TEST", path.c_str(), (path + ".bak").c_str(), sizeof(bytes),
                [](const uint8_t* data, size_t size) { return size == 159 && data[0] == 3; }, result),
            sizeof(bytes));
  EXPECT_EQ(memcmp(bytes, result, sizeof(bytes)), 0);
}

// "Sync with nearby reader": the position travels in the form firmware before the slots stored.
class PortableProgressTest : public ProgressSlotsTest {
 protected:
  const std::string cache = "/epub";
  uint8_t wire[progress_record::LEGACY_RECORD_BYTES] = {};
  size_t send(const uint16_t spine, const uint16_t page, const uint16_t count, const std::optional<uint32_t> offset) {
    return progress_record::encodeLegacy({spine, page, count, true, offset.value_or(0), offset.has_value()}, wire);
  }
  bool receive(const size_t size) {
    return EpubReaderUtils::saveProgressFields("/book.epub", cache, progress_record::decode(wire, size).fields);
  }
  void writeRaw(const std::string& file, const uint8_t* bytes, const size_t size) {
    auto out = Storage.open(file.c_str(), O_RDWR | O_CREAT);
    out.write(bytes, size);
    out.close();
  }
};
TEST_F(PortableProgressTest, IsThePrefixOfTheSlotRecordAndKeepsAnAbsentOffsetAbsent) {
  const progress_record::Fields fields{7, 12, 30, true, 4321, true};
  uint8_t record[progress_record::RECORD_BYTES];
  progress_record::encode(fields, 99, record);
  ASSERT_EQ(progress_record::encodeLegacy(fields, wire), 10u);
  EXPECT_EQ(memcmp(wire, record, 10), 0);
  // The ten bytes do not tell how the offset was counted, so it is taken as older firmware's.
  auto received = fields;
  received.offsetCountsImageText = true;
  EXPECT_TRUE(progress_record::sameFields(progress_record::decode(wire, 10).fields, received));
  // Ten bytes with offset 0 would send the other reader to the start of the chapter.
  ASSERT_EQ(send(7, 12, 30, std::nullopt), 6u);
  EXPECT_FALSE(progress_record::decode(wire, 6).fields.hasVisibleTextOffset);
  EXPECT_EQ(progress_record::encodeLegacy({7, 12, 0, false, 0, false}, wire), 4u);
  EXPECT_EQ(progress_record::decode(wire, 4).fields.pageNumber, 12);
}
TEST_F(PortableProgressTest, AReceivedPositionWinsOverBothSlotsOfTheReceiver) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 100));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10, 200));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 4, 10, 300));
  ASSERT_TRUE(receive(send(5, 6, 20, 777)));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.spineIndex, 5);
  EXPECT_EQ(loaded.pageNumber, 6);
  EXPECT_EQ(loaded.visibleTextOffset, 777u);
  // The next page turn goes on from there.
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 5, 7, 20, 900));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 7);
  // An older place in the book is taken too: the sender's position is the one asked for.
  ASSERT_TRUE(receive(send(0, 1, 8, std::nullopt)));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.spineIndex, 0);
  EXPECT_FALSE(loaded.hasVisibleTextOffset);
}
TEST_F(PortableProgressTest, ATornReceiveKeepsTheReceiversPosition) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  Storage.data(path).writeLimit = 5;
  EXPECT_FALSE(receive(send(5, 6, 20, 777)));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 3);
}
TEST_F(PortableProgressTest, WorksWithoutSlotsAndOverWhatOlderFirmwareWrote) {
  ASSERT_TRUE(receive(send(5, 6, 20, 777)));  // the book was never opened here
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 6);
  Storage.reset();
  const uint8_t legacy[] = {1, 0, 2, 0, 10, 0};
  writeRaw(path, legacy, sizeof(legacy));
  ASSERT_TRUE(receive(send(5, 6, 20, 777)));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.pageNumber, 6);
}
// What a v2.19.x receiver does: progress.bin replaced by the bytes that came. Its other slot wins over them, a save
// older than the one lost: why a sender keeps the position from readers without ADVERTISE_TAKES_BOOK_POSITION.
TEST_F(PortableProgressTest, OverwritingOneSlotAsOlderReceiversDoSetsTheReaderBack) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 4, 10));  // in progress.bin, page 3 in the backup slot
  const size_t size = send(5, 6, 20, 777);
  const auto lost = Storage.data(path).bytes;
  Storage.data(path).bytes.assign(wire, wire + size);
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.spineIndex, 1);
  EXPECT_EQ(loaded.pageNumber, 3);
  // The same record through the slots.
  Storage.data(path).bytes = lost;
  ASSERT_TRUE(receive(size));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, loaded));
  EXPECT_EQ(loaded.spineIndex, 5);
  EXPECT_EQ(loaded.pageNumber, 6);
}
