#pragma once

// The voice recorder's files (PLAN 128): WAV, PCM mono 16 kHz 16-bit, a 44-byte header and the samples. The writer
// keeps a recording usable when the power goes in the middle: the card is flushed every few seconds, the header put
// right every minute, and parseWav() tells what is left to repair.

#include <cstddef>
#include <cstdint>

namespace voicerec {

constexpr uint32_t WAV_HEADER_BYTES = 44;
constexpr uint32_t WAV_RATE = 16000;
constexpr uint32_t WAV_BYTES_PER_SECOND = WAV_RATE * 2;
constexpr uint32_t MAX_RECORDING_SECONDS = 4 * 60 * 60;  // 461 MB: far below what WAV and FAT32 hold (4 GB)
constexpr uint32_t MAX_RECORDING_BYTES = MAX_RECORDING_SECONDS * WAV_BYTES_PER_SECOND;
constexpr uint32_t SYNC_EVERY_BYTES = 5 * WAV_BYTES_PER_SECOND;     // lost at most when the power goes
constexpr uint32_t HEADER_EVERY_BYTES = 60 * WAV_BYTES_PER_SECOND;  // a seek to the start and back; until finish() the
                                                                    // header counts whole ones of these
constexpr size_t WAV_PROBE_BYTES = 512;  // enough of a file's start for parseWav()

void buildWavHeader(uint8_t out[WAV_HEADER_BYTES], uint32_t dataBytes);

struct WavInfo {
  bool playable = false;     // PCM mono 16 kHz 16-bit
  bool needsRepair = false;  // one of ours that finish() never saw, more on the card than it counts: rewrite it
  uint32_t dataOffset = 0;
  uint32_t dataBytes = 0;    // what is really there
  uint32_t lengthMs() const { return static_cast<uint32_t>(uint64_t(dataBytes) * 1000 / WAV_BYTES_PER_SECOND); }
};
// `head`: the file's first bytes (up to WAV_PROBE_BYTES).
WavInfo parseWav(const uint8_t* head, size_t headBytes, uint64_t fileSize);

// Where a recording goes: the card's file, or a test's.
class RecordingSink {
 public:
  virtual ~RecordingSink() = default;
  virtual bool write(const void* data, size_t bytes) = 0;  // all or false
  virtual bool seek(uint32_t position) = 0;
  virtual bool sync() = 0;
};

class RecordingWriter {
 public:
  enum class Status : uint8_t { Ok, Limit, Failed };

  explicit RecordingWriter(RecordingSink& sink, const uint32_t maxBytes = MAX_RECORDING_BYTES)
      : sink_(sink), maxBytes_(maxBytes & ~1u) {}
  // The empty file, on the card at once.
  bool begin();
  // Limit: the last sample that may be kept was written. After Failed the file is left as it is.
  Status append(const int16_t* samples, size_t count);
  // The header for what was written, and a flush.
  bool finish();
  uint32_t dataBytes() const { return dataBytes_; }

 private:
  bool putHeader(uint32_t dataBytes);

  RecordingSink& sink_;
  uint32_t maxBytes_;
  uint32_t dataBytes_ = 0;
  uint32_t synced_ = 0;
  uint32_t headed_ = 0;
};

}  // namespace voicerec
