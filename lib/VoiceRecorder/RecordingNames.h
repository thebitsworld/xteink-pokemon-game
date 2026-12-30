#pragma once

// The names of recordings: "2026-12-31 14-05.wav" (local time) when the clock is set, else the next number
// ("0007.wav"). A second one in the same minute gets " (2)".

#include <cstdint>
#include <string>
#include <vector>

namespace voicerec {

struct LocalTime {
  uint16_t year = 0;
  uint8_t month = 0, day = 0, hour = 0, minute = 0;
};

bool isWavName(const std::string& name);
std::string stemOf(const std::string& name);  // without ".wav"

// `now` null: no clock. Never a name in `existing` (letter case ignored, as on the card).
std::string newRecordingName(const LocalTime* now, const std::vector<std::string>& existing);

// How a name shows: a dated one as "2026-12-31 14:05", any other without its extension. `number` gets a numbered
// recording's number (the caller writes "Recording 7"), else 0.
std::string displayName(const std::string& name, uint32_t& number);

struct RecordingEntry {
  std::string name;
  uint32_t modified = 0;  // packed FAT date and time, 0 unknown
};
// Newest first.
bool recordingBefore(const RecordingEntry& a, const RecordingEntry& b);

// "0:07", "12:34", "1:02:03".
void formatLength(uint32_t ms, char* out, size_t size);

}  // namespace voicerec
