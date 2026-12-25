#include <gtest/gtest.h>

#include <vector>

#include "activities/reader/EpubReaderUtils.h"

namespace {
class EpubProgressPersistenceTest : public testing::Test {
 protected:
  Epub epub{"/books/test.epub", "/cache"};
  void SetUp() override { Storage.reset(); }
};

TEST_F(EpubProgressPersistenceTest, IdenticalSavesDoNotWriteOrRotateTheBackup) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 123));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10, 456));
  const auto backup = Storage.bytes("/cache/progress.bin.bak");
  const auto writes = Storage.writeOpens;
  const auto removes = Storage.removes;
  const auto renames = Storage.renames;
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10, 456));
  EXPECT_EQ(Storage.writeOpens, writes);
  EXPECT_EQ(Storage.removes, removes);
  EXPECT_EQ(Storage.renames, renames);
  EXPECT_EQ(Storage.bytes("/cache/progress.bin.bak"), backup);
}

TEST_F(EpubProgressPersistenceTest, EveryPersistedFieldAndOptionalOffsetChangesTheSave) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  EXPECT_EQ(Storage.writeOpens, 1U);
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 2, 2, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 2, 3, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 2, 3, 11));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 2, 3, 11, 0));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 2, 3, 11, 500));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 2, 3, 11));
  EXPECT_EQ(Storage.writeOpens, 7U);
  EpubReaderUtils::Progress progress;
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_EQ(progress.spineIndex, 2);
  EXPECT_EQ(progress.pageNumber, 3);
  EXPECT_EQ(progress.pageCount, 11);
  EXPECT_FALSE(progress.hasVisibleTextOffset);
}

TEST_F(EpubProgressPersistenceTest, MissingOrTruncatedFilesAreRecreated) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 123));
  Storage.remove("/cache/progress.bin");
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 123));
  Storage.put("/cache/progress.bin", {1, 0, 2, 0});
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 123));
  EXPECT_EQ(Storage.writeOpens, 3U);
  EXPECT_EQ(Storage.bytes("/cache/progress.bin.bak").size(), 20U);
  EpubReaderUtils::Progress progress;
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_EQ(progress.visibleTextOffset, 123U);
}

TEST_F(EpubProgressPersistenceTest, FailedWritesKeepTheOldPositionAndRemainRetryable) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  const auto original = Storage.bytes("/cache/progress.bin");
  Storage.failWrite = true;
  EXPECT_FALSE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  EXPECT_EQ(Storage.bytes("/cache/progress.bin"), original);
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  EpubReaderUtils::Progress progress;
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_EQ(progress.pageNumber, 3);
}

TEST_F(EpubProgressPersistenceTest, SavesDoNotDependOnRenameOrRemove) {
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10));
  Storage.failRenameFrom = "/cache/progress.bin.tmp";
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 3, 10));
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 4, 10));
  EXPECT_EQ(Storage.renames, 0U);
  EXPECT_EQ(Storage.removes, 0U);
  EpubReaderUtils::Progress progress;
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_EQ(progress.pageNumber, 4);
}

std::vector<uint8_t> oldRecord(const progress_record::Fields& fields, const uint32_t seq) {
  std::vector<uint8_t> bytes(progress_record::RECORD_BYTES);
  progress_record::encode(fields, seq, bytes.data());
  return bytes;
}

TEST_F(EpubProgressPersistenceTest, OffsetsOfOlderFirmwareAreToldApartUntilSavedAgain) {
  const progress_record::Fields fields{1, 2, 10, true, 500, true};
  EpubReaderUtils::Progress progress;
  uint8_t legacy[progress_record::LEGACY_RECORD_BYTES];
  Storage.put("/cache/progress.bin", {legacy, legacy + progress_record::encodeLegacy(fields, legacy)});
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_TRUE(progress.offsetCountsImageText);
  for (const uint32_t seq : {1U, 2U, 77U}) {
    Storage.put("/cache/progress.bin", oldRecord(fields, seq));
    ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
    EXPECT_TRUE(progress.offsetCountsImageText) << seq;
  }
  // The same number counted the new way is another position, so it is written.
  ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, 500));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_FALSE(progress.offsetCountsImageText);
  EXPECT_EQ(progress.visibleTextOffset, 500U);
  for (uint32_t offset = 501; offset < 510; ++offset) {
    ASSERT_TRUE(EpubReaderUtils::saveProgress(epub, 1, 2, 10, offset));
    ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
    EXPECT_FALSE(progress.offsetCountsImageText);
    EXPECT_EQ(progress.visibleTextOffset, offset);
  }
  // A position that came from an older reader keeps its count.
  auto received = fields;
  received.offsetCountsImageText = true;
  ASSERT_TRUE(EpubReaderUtils::saveProgressFields("/books/test.epub", "/cache", received));
  ASSERT_TRUE(EpubReaderUtils::loadProgress(epub, progress));
  EXPECT_TRUE(progress.offsetCountsImageText);
  EXPECT_EQ(progress.visibleTextOffset, 500U);
}

// Going back to v2.19.x and on again: that firmware adds one to the newest number, and reads every record.
TEST_F(EpubProgressPersistenceTest, OlderAndNewerFirmwareTakeTurns) {
  using namespace progress_record;
  Slot primary, backup;
  uint32_t last = 0;
  for (uint32_t i = 0; i < 300; ++i) {
    const bool older = i % 7 < 3;
    Fields fields{1, static_cast<uint16_t>(i), 400, true, 500 + i * 31, true, i % 5 == 0 || older};
    const uint32_t seq = older ? nextSeq(primary, backup) : nextProgressSeq(primary, backup, fields);
    EXPECT_TRUE(seqNewer(seq, last)) << i;
    last = seq;
    auto& slot = target(primary, backup) == PRIMARY ? primary : backup;
    slot = decode(oldRecord(fields, seq).data(), RECORD_BYTES);
    ASSERT_EQ(slot.kind, SlotKind::Versioned);
    EXPECT_EQ(slot.fields.offsetCountsImageText, fields.offsetCountsImageText) << i;
    EXPECT_EQ(slot.fields.visibleTextOffset, fields.visibleTextOffset);
    EXPECT_EQ(newest(primary, backup), &slot == &primary ? PRIMARY : BACKUP);
  }
}
}  // namespace
