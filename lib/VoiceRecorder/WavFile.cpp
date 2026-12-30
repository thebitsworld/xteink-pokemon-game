#include "WavFile.h"

#include <algorithm>
#include <cstring>

namespace voicerec {
namespace {
constexpr uint32_t RIFF_EXTRA = WAV_HEADER_BYTES - 8;  // the RIFF size counts everything after itself

void put16(uint8_t* p, const uint16_t v) {
  p[0] = static_cast<uint8_t>(v);
  p[1] = static_cast<uint8_t>(v >> 8);
}
void put32(uint8_t* p, const uint32_t v) {
  put16(p, static_cast<uint16_t>(v));
  put16(p + 2, static_cast<uint16_t>(v >> 16));
}
uint16_t get16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
uint32_t get32(const uint8_t* p) { return get16(p) | (static_cast<uint32_t>(get16(p + 2)) << 16); }
}  // namespace

void buildWavHeader(uint8_t out[WAV_HEADER_BYTES], const uint32_t dataBytes) {
  memcpy(out, "RIFF", 4);
  put32(out + 4, dataBytes + RIFF_EXTRA);
  memcpy(out + 8, "WAVEfmt ", 8);
  put32(out + 16, 16);
  put16(out + 20, 1);  // PCM
  put16(out + 22, 1);  // mono
  put32(out + 24, WAV_RATE);
  put32(out + 28, WAV_BYTES_PER_SECOND);
  put16(out + 32, 2);
  put16(out + 34, 16);
  memcpy(out + 36, "data", 4);
  put32(out + 40, dataBytes);
}

WavInfo parseWav(const uint8_t* head, const size_t headBytes, const uint64_t fileSize) {
  WavInfo info;
  if (headBytes < 12 || memcmp(head, "RIFF", 4) != 0 || memcmp(head + 8, "WAVE", 4) != 0) return info;
  bool format = false;
  uint64_t at = 12;
  while (at + 8 <= headBytes) {
    const uint32_t size = get32(head + at + 4);
    const uint64_t body = at + 8;
    if (memcmp(head + at, "fmt ", 4) == 0 && body + 16 <= headBytes) {
      const uint8_t* f = head + body;
      format = get16(f) == 1 && get16(f + 2) == 1 && get32(f + 4) == WAV_RATE && get16(f + 14) == 16;
    } else if (memcmp(head + at, "data", 4) == 0) {
      const uint64_t there = fileSize > body ? std::min<uint64_t>(fileSize - body, UINT32_MAX - RIFF_EXTRA - 1) : 0;
      info.playable = format;
      info.dataOffset = static_cast<uint32_t>(body);
      // Only what this recorder leaves behind when it is cut short is repaired: its layout, a header that counts
      // whole minutes (or nothing yet), and more samples than that. Another program's file is never rewritten.
      const bool cut = format && body == WAV_HEADER_BYTES && get32(head + 4) == size + RIFF_EXTRA &&
                       size % HEADER_EVERY_BYTES == 0 && (there & ~uint64_t{1}) > size;
      info.dataBytes = static_cast<uint32_t>(cut ? there : std::min<uint64_t>(there, size)) & ~1u;
      info.needsRepair = cut;
      return info;
    }
    at = body + size + (size & 1);
  }
  return info;
}

bool RecordingWriter::putHeader(const uint32_t dataBytes) {
  uint8_t header[WAV_HEADER_BYTES];
  buildWavHeader(header, dataBytes);
  return sink_.seek(0) && sink_.write(header, sizeof(header)) && sink_.seek(WAV_HEADER_BYTES + dataBytes_);
}

bool RecordingWriter::begin() { return putHeader(0) && sink_.sync(); }

RecordingWriter::Status RecordingWriter::append(const int16_t* samples, const size_t count) {
  const uint32_t bytes = static_cast<uint32_t>(std::min<uint64_t>(uint64_t(count) * 2, maxBytes_ - dataBytes_));
  if (bytes > 0) {
    if (!sink_.write(samples, bytes)) return Status::Failed;
    dataBytes_ += bytes;
  }
  if (dataBytes_ - synced_ >= SYNC_EVERY_BYTES) {
    // The samples reach the card before the header that counts them.
    if (!sink_.sync()) return Status::Failed;
    synced_ = dataBytes_;
    if (dataBytes_ - headed_ >= HEADER_EVERY_BYTES) {
      headed_ = dataBytes_ / HEADER_EVERY_BYTES * HEADER_EVERY_BYTES;
      if (!putHeader(headed_)) return Status::Failed;
    }
  }
  return dataBytes_ >= maxBytes_ ? Status::Limit : Status::Ok;
}

bool RecordingWriter::finish() { return putHeader(dataBytes_) && sink_.sync(); }

}  // namespace voicerec
