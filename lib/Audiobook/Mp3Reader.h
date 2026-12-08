#pragma once

// Frame-by-frame MP3 reader for the audiobook player (xteink-pokemon; from EchoPoint's lib/Audiobook/Mp3Reader, MIT,
// hva-org/echopoint): skips ID3v2 tags, stops at ID3v1/APE tags, reads the Xing/Info or VBRI header for the length
// and (Xing TOC) VBR seeking; otherwise seeks by the average bitrate. Added here: seekToByte() for an exact resume.

#include "AudioByteSource.h"

namespace audiobook {

// MP3 frames are at most 1441 bytes (MPEG-1 320 kb/s at 32 kHz, padded).
inline constexpr size_t MAX_MP3_FRAME_BYTES = 2048;

struct Mp3FrameHeader {
  uint32_t sampleRate = 0;
  uint32_t bitrate = 0;  // bits per second
  uint16_t samplesPerFrame = 0;
  uint16_t length = 0;  // bytes, including the 4-byte header
  uint8_t channels = 0;
  uint8_t version = 0;  // 1 = MPEG-1, 2 = MPEG-2, 25 = MPEG-2.5
};

// Parses an MPEG audio Layer III frame header. Free-format and Layer I/II frames are rejected.
bool parseMp3Header(const uint8_t* h, Mp3FrameHeader& out);

class Mp3Reader {
 public:
  // Parses the headers. `cache` must outlive the reader and be initialized.
  bool open(CachedReader& cache);

  uint32_t sampleRate() const { return first_.sampleRate; }
  uint8_t channels() const { return first_.channels; }
  uint64_t durationMs() const { return durationMs_; }

  // Moves to the frame that starts near `ms`; `actualMs` receives that frame's start time.
  bool seekMs(uint64_t ms, uint64_t& actualMs);
  // Moves to the first frame at or after byte `pos` (a position saved from nextFrame()), taken to start at `ms`.
  bool seekToByte(uint64_t pos, uint64_t ms);

  // Copies the next frame into `dst`. Returns its size, 0 at end of track, <0 on a read error or a lost sync.
  // `startMs` and `frameByte` receive where the frame starts.
  int nextFrame(uint8_t* dst, size_t capacity, uint64_t& startMs, uint64_t& frameByte);

 private:
  bool findFrame(uint64_t pos, uint64_t limit, uint64_t& found, Mp3FrameHeader& header);
  bool frameAt(uint64_t pos, Mp3FrameHeader& header);
  uint64_t skipId3(uint64_t pos);
  uint64_t frameStartMs(uint64_t frameIndex) const;

  CachedReader* cache_ = nullptr;
  Mp3FrameHeader first_;
  uint64_t audioStart_ = 0;  // first audio frame (after any Xing frame)
  uint64_t audioEnd_ = 0;    // excludes trailing tags
  uint64_t totalFrames_ = 0;
  uint64_t durationMs_ = 0;
  uint8_t toc_[100] = {};
  bool hasToc_ = false;

  uint64_t position_ = 0;
  uint64_t frameIndex_ = 0;
};

}  // namespace audiobook
