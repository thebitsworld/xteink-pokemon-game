#include <Arduino.h>
#include <FirmwareBoardTag.h>
#include <FirmwareFlasher.h>
#include <HalStorage.h>
#include <OtaBootSwitch.h>
#include <esp_ota_ops.h>
#include <gtest/gtest.h>
#include <openssl/sha.h>

#include <cstring>
#include <utility>
#include <vector>

using firmware_flash::Result;
using firmware_flash::ValidatedImage;

namespace {
constexpr uint8_t CHIP = 5;
constexpr size_t SLOT_SIZE = 0x30000;
esp_partition_t running{0x10000, SLOT_SIZE, "app0"};
esp_partition_t inactive{0x40000, SLOT_SIZE, "app1"};
std::vector<uint8_t> flash;
size_t failReadAt, corruptAt;
unsigned switches, erases;
size_t bytesReadBack;
bool switchOk;
}  // namespace

const esp_partition_t* esp_ota_get_running_partition() { return &running; }
const esp_partition_t* esp_ota_get_next_update_partition(const esp_partition_t*) { return &inactive; }

int esp_partition_read(const esp_partition_t* p, size_t offset, void* dst, size_t n) {
  if (p == &running) {
    EXPECT_EQ(offset, 12u);
    std::memset(dst, 0, n);
    static_cast<uint8_t*>(dst)[0] = CHIP;
    return ESP_OK;
  }
  EXPECT_LE(offset + n, p->size);
  EXPECT_LE(n, 4096u);  // a small buffer: the C3 has little RAM to spare
  if (failReadAt >= offset && failReadAt < offset + n) return -1;
  std::memcpy(dst, flash.data() + offset, n);
  bytesReadBack += n;
  return ESP_OK;
}

int esp_partition_erase_range(const esp_partition_t* p, size_t offset, size_t n) {
  EXPECT_EQ(p, &inactive);
  ++erases;
  std::fill_n(flash.begin() + offset, n, 0xff);
  return ESP_OK;
}

int esp_partition_write(const esp_partition_t* p, size_t offset, const void* src, size_t n) {
  EXPECT_EQ(p, &inactive);
  std::memcpy(flash.data() + offset, src, n);
  if (corruptAt >= offset && corruptAt < offset + n) flash[corruptAt] ^= 1;
  return ESP_OK;  // the driver reports success: only reading back can tell
}

bool ota_boot::switchTo(const esp_partition_t* p) {
  EXPECT_EQ(p, &inactive);
  ++switches;
  return switchOk;
}

class FirmwareFlashIntegrity : public testing::Test {
 protected:
  std::vector<uint8_t> image;
  std::vector<std::pair<size_t, size_t>> progress;

  void SetUp() override {
    flash.assign(SLOT_SIZE, 0xa5);
    failReadAt = corruptAt = SIZE_MAX;
    switches = erases = 0;
    bytesReadBack = 0;
    switchOk = true;
    Storage.sd = &image;
    build(true);
  }

  void build(const bool trailer, const uint32_t payload = 0x1fd81) {
    image.assign(32 + payload, 0);
    image[0] = 0xe9;
    image[1] = 1;
    image[12] = CHIP;
    image[23] = trailer;
    std::memcpy(&image[28], &payload, sizeof(payload));
    for (size_t i = 32; i < image.size(); ++i) image[i] = static_cast<uint8_t>(i + i / 256);
    std::memcpy(image.data() + 32 + 4090, board_tag::TAG, std::strlen(board_tag::TAG));
    uint8_t checksum = 0xef;
    for (size_t i = 32; i < image.size(); ++i) checksum ^= image[i];
    image.resize((image.size() + 16) & ~size_t{15}, 0);
    image.back() = checksum;
    if (trailer) {
      uint8_t digest[32];
      SHA256(image.data(), image.size(), digest);
      image.insert(image.end(), digest, digest + sizeof(digest));
    }
  }

  Result flashIt() {
    progress.clear();
    return firmware_flash::flashFromSdPath(
        "update.bin",
        [](const size_t written, const size_t total, void* ctx) {
          static_cast<FirmwareFlashIntegrity*>(ctx)->progress.emplace_back(written, total);
        },
        this);
  }
};

TEST_F(FirmwareFlashIntegrity, SwitchesOnlyAfterReadingTheWholeImageBack) {
  for (const bool trailer : {false, true}) {
    // The second payload puts the appended digest across a 4 KiB read.
    for (const uint32_t payload : {0x1fd81u, 0x1ffd0u - 32u}) {
      SCOPED_TRACE(testing::Message() << "trailer " << trailer << " payload " << payload);
      SetUp();
      build(trailer, payload);
      EXPECT_EQ(flashIt(), Result::OK);
      EXPECT_EQ(switches, 1u);
      EXPECT_EQ(bytesReadBack, image.size());
      EXPECT_TRUE(std::equal(image.begin(), image.end(), flash.begin()));
    }
  }
}

TEST_F(FirmwareFlashIntegrity, OneWrongByteAnywhereKeepsTheRunningFirmware) {
  for (const bool trailer : {false, true}) {
    build(trailer);
    for (const size_t at : {size_t{0}, size_t{4096}, size_t{0x10000}, image.size() - 33, image.size() - 1}) {
      SCOPED_TRACE(testing::Message() << "trailer " << trailer << " byte " << at);
      corruptAt = at;
      switches = 0;
      EXPECT_EQ(flashIt(), Result::VERIFY_FAIL);
      EXPECT_EQ(switches, 0u);
    }
  }
  EXPECT_STREQ(firmware_flash::resultName(Result::VERIFY_FAIL), "VERIFY_FAIL");
}

TEST_F(FirmwareFlashIntegrity, UnreadableFlashKeepsTheRunningFirmware) {
  for (const size_t at : {size_t{0}, size_t{0x10001}, image.size() - 1}) {
    failReadAt = at;
    EXPECT_EQ(flashIt(), Result::VERIFY_FAIL);
    EXPECT_EQ(switches, 0u);
  }
}

// The card is removable: a file that changed after validation must not boot either.
TEST_F(FirmwareFlashIntegrity, FileChangedAfterValidationIsRefused) {
  HalFile file;
  ASSERT_TRUE(Storage.openFileForRead("", "", file));
  ValidatedImage validated;
  ASSERT_EQ(firmware_flash::validateOpenImageFile(file, SLOT_SIZE, validated), Result::OK);
  image[300] ^= 1;
  image[301] ^= 1;  // the same size and XOR checksum
  EXPECT_EQ(firmware_flash::flashValidatedFile(file, validated, nullptr, nullptr), Result::VERIFY_FAIL);
  EXPECT_EQ(switches, 0u);

  erases = 0;
  image.pop_back();
  EXPECT_EQ(firmware_flash::flashValidatedFile(file, validated, nullptr, nullptr), Result::BAD_SIZE);
  EXPECT_EQ(firmware_flash::flashValidatedFile(file, ValidatedImage{}, nullptr, nullptr), Result::BAD_SIZE);
  EXPECT_EQ(erases, 0u);
}

TEST_F(FirmwareFlashIntegrity, BadFileNeverTouchesFlash) {
  image.back() ^= 1;
  EXPECT_EQ(flashIt(), Result::BAD_SHA);
  build(false);
  image.back() ^= 1;
  EXPECT_EQ(flashIt(), Result::BAD_CHECKSUM);
  EXPECT_EQ(erases, 0u);
  EXPECT_EQ(switches, 0u);
}

TEST_F(FirmwareFlashIntegrity, ProgressGrowsThroughTheReadBackAndYields) {
  delayCalls = 0;
  ASSERT_EQ(flashIt(), Result::OK);
  size_t last = 0;
  for (const auto& [written, total] : progress) {
    EXPECT_EQ(total, image.size());
    EXPECT_GE(written, last);
    last = written;
  }
  EXPECT_EQ(last, image.size());
  const size_t chunks = (image.size() + 4095) / 4096;
  const size_t blocks = (image.size() + 0xffff) / 0x10000;
  EXPECT_EQ(progress.size(), chunks + blocks);
  EXPECT_LT(progress[chunks - 1].first, image.size());  // not 100% before the check
  EXPECT_EQ(delayCalls, chunks + blocks);

  corruptAt = 77;
  ASSERT_EQ(flashIt(), Result::VERIFY_FAIL);
}

TEST_F(FirmwareFlashIntegrity, FailedSwitchIsReportedAsSuch) {
  switchOk = false;
  EXPECT_EQ(flashIt(), Result::OTADATA_FAIL);
}
