// Compiled against the real SdFat SdSpiCard.cpp by test_sdfat_patches.py: reads from an SD card that answers byte by
// byte, while the clock runs on without the reading task (it lost the core) or the card leaves a read unanswered.
#include <SdCard/SdSpiCard/SdSpiCard.h>

#include <array>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>

namespace {
unsigned long now = 0;
bool selected = false;
}  // namespace

unsigned long millis() { return now; }
void sdCsInit(SdCsPin_t) {}
void sdCsWrite(SdCsPin_t, bool level) { selected = !level; }

class Card : public SdSpiBaseClass {
 public:
  unsigned waitBytes = 20;     // before each data block
  int loseCoreAt = -1;         // this many bytes from now the task loses the core for `lostMs`
  unsigned lostMs = 400;       // longer than SD_READ_TIMEOUT and SD_CMD_TIMEOUT
  bool answers = true;         // false: reads get no data
  unsigned bytes = 0;

  void begin(SdSpiConfig) override {}
  uint8_t receive() override {
    const uint8_t value = clockOut();
    tick();
    return value;
  }
  uint8_t receive(uint8_t* buf, size_t count) override {
    for (size_t i = 0; i < count; ++i) buf[i] = clockOut();
    tick();
    return 0;
  }
  void send(uint8_t data) override {
    if (!selected) return;
    clockOut();
    if (frameLength == 0 && (data & 0xC0) != 0x40) return;
    frame[frameLength++] = data;
    if (frameLength == frame.size()) {
      frameLength = 0;
      command(frame[0] & 0x3F, uint32_t(frame[1]) << 24 | frame[2] << 16 | frame[3] << 8 | frame[4]);
    }
  }
  void send(const uint8_t* buf, size_t count) override {
    for (size_t i = 0; i < count; ++i) send(buf[i]);
  }

 private:
  std::deque<uint8_t> out;
  std::array<uint8_t, 6> frame{};
  size_t frameLength = 0;
  bool reading = false;
  uint32_t sector = 0;
  unsigned waited = 0;

  void tick() {
    if (++bytes % 100 == 0) ++now;
    if (loseCoreAt >= 0 && loseCoreAt-- == 0) {
      now += lostMs;
      waited = waitBytes;  // the card works on meanwhile
    }
  }
  uint8_t clockOut() {
    if (!selected) return 0xFF;
    if (out.empty() && reading && answers) {
      if (waited < waitBytes) {
        ++waited;
        return 0xFF;
      }
      waited = 0;
      out.push_back(0xFE);
      for (unsigned i = 0; i < 512; ++i) out.push_back(uint8_t(sector * 7 + i));
      out.push_back(0x12);
      out.push_back(0x34);
      ++sector;
    }
    if (out.empty()) return 0xFF;
    const uint8_t value = out.front();
    out.pop_front();
    return value;
  }
  void command(const uint8_t number, const uint32_t argument) {
    out.assign({0xFF});
    reading = false;
    const auto reply = [this](std::initializer_list<int> values) {
      for (const int value : values) out.push_back(uint8_t(value));
    };
    switch (number) {
      case 0:
      case 55:
        return reply({0x01});
      case 8:
        return reply({0x01, 0x00, 0x00, 0x01, 0xAA});
      case 58:
        return reply({0x00, 0xC0, 0xFF, 0x80, 0x00});
      case 12:
        return reply({0x00, 0x00, 0x00});  // busy for two bytes
      case 18:
        reading = true;
        waited = 0;
        sector = argument;
        return reply({0x00});
      default:
        return reply({0x00});
    }
  }
};

namespace {
bool readRight(SdSpiCard& sd, const uint32_t sector) {
  std::array<uint8_t, 512> data{};
  if (!sd.readSector(sector, data.data())) return false;
  for (unsigned i = 0; i < data.size(); ++i) assert(data[i] == uint8_t(sector * 7 + i));
  return true;
}
}  // namespace

int main() {
  Card card;
  SdSpiCard sd;
  assert(sd.begin(SdSpiConfig(1, SHARED_SPI, 40000000, &card)));
  assert(readRight(sd, 5) && readRight(sd, 6) && readRight(sd, 5));

  // The core lost after every single byte of a read, the card answering in time each time.
  const unsigned before = card.bytes;
  assert(readRight(sd, 9));
  const unsigned bytes = card.bytes - before;
  unsigned lostReads = 0;
  for (unsigned at = 0; at < bytes; ++at) {
    card.loseCoreAt = static_cast<int>(at);
    if (!readRight(sd, 10 + at % 3)) ++lostReads;
    card.loseCoreAt = -1;
    readRight(sd, 100);  // another sector, so that each round starts alike
    readRight(sd, 101);
  }

  // A card that gives no data: the read ends within its time, with its cause; then the card answers again.
  unsigned retriesFailed = 0;
  for (int round = 0; round < 3; ++round) {
    card.answers = false;
    const unsigned long start = now;
    assert(!readRight(sd, 20));
    assert(now - start >= 290 && now - start < 400);
    assert(sd.errorCode() == SD_CARD_ERROR_READ_TIMEOUT);
    card.answers = true;
    for (int retry = 0; retry < 3; ++retry) {
      if (readRight(sd, 20)) break;
      ++retriesFailed;
    }
    readRight(sd, 100);
    assert(readRight(sd, 101));
  }
  std::printf("bytes=%u lost_reads=%u retries_failed=%u\n", bytes, lostReads, retriesFailed);
}
