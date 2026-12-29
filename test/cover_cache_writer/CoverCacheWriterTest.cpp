#include <gtest/gtest.h>

#include "CoverCacheWriter.h"

TEST(CoverCacheWriter, PublishesOnlyWholeCovers) {
  constexpr char target[] = "cover.bmp";
  constexpr char staged[] = "cover.bmp.cover.tmp";
  const uint8_t expected[] = {10, 20, 30, 40};
  {
    CoverCacheWriter writer("TEST", target);
    ASSERT_TRUE(writer.open());
    ASSERT_TRUE(writer.write(expected, sizeof(expected)) == sizeof(expected));
    ASSERT_TRUE(!Storage.exists(target));
    ASSERT_TRUE(writer.publish(true));
  }
  ASSERT_TRUE(files[target] == std::vector<uint8_t>(expected, expected + sizeof(expected)));
  ASSERT_TRUE(!Storage.exists(staged));
  // Existing final cache is never modified, even if a second writer ran.
  {
    CoverCacheWriter writer("TEST", target);
    ASSERT_TRUE(writer.open());
    writer.write(static_cast<uint8_t>(7));
    ASSERT_TRUE(writer.publish(true));
  }
  ASSERT_TRUE(files[target] == std::vector<uint8_t>(expected, expected + sizeof(expected)));
  ASSERT_TRUE(!Storage.exists(staged));

  files.clear();
  // Interrupted prior attempt is discarded when opening the stage.
  files[staged] = {1, 2};
  {
    CoverCacheWriter writer("TEST", target);
    ASSERT_TRUE(writer.open());
    ASSERT_TRUE(writer.write(expected, sizeof(expected)) == sizeof(expected));
    ASSERT_TRUE(!Storage.exists(target));
    ASSERT_TRUE(writer.publish(true));
  }
  ASSERT_TRUE(files[target] == std::vector<uint8_t>(expected, expected + sizeof(expected)));
  for (int scenario = 0; scenario < 5; ++scenario) {
    files.clear();
    failOpen = scenario == 0;
    shortWrite = scenario == 1;
    failClose = scenario == 2;
    failRename = scenario == 3;
    const bool conversionComplete = scenario != 4;
    {
      CoverCacheWriter writer("TEST", target);
      const bool opened = writer.open();
      ASSERT_TRUE(opened == !failOpen);
      if (opened) writer.write(expected, sizeof(expected));
      ASSERT_TRUE(!writer.publish(conversionComplete));
    }
    ASSERT_TRUE(!Storage.exists(target));
    ASSERT_TRUE(!Storage.exists(staged));
  }
}
