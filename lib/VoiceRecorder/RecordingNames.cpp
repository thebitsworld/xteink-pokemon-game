#include "RecordingNames.h"

#include <strings.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace voicerec {
namespace {
constexpr size_t EXT = 4;              // ".wav"
constexpr size_t DATED = 16;           // "2026-12-31 14-05"
constexpr size_t MAX_NUMBER_DIGITS = 6;

bool allDigits(const std::string& s) {
  return !s.empty() && std::all_of(s.begin(), s.end(), [](const char c) { return c >= '0' && c <= '9'; });
}

uint32_t numberOf(const std::string& stem) {
  return allDigits(stem) && stem.size() <= MAX_NUMBER_DIGITS ? std::strtoul(stem.c_str(), nullptr, 10) : 0;
}

bool isDated(const std::string& stem) {
  static constexpr char SHAPE[] = "dddd-dd-dd dd-dd";
  if (stem.size() < DATED || (stem.size() > DATED && stem.compare(DATED, 2, " (") != 0)) return false;
  for (size_t i = 0; i < DATED; ++i) {
    if (SHAPE[i] == 'd' ? (stem[i] < '0' || stem[i] > '9') : stem[i] != SHAPE[i]) return false;
  }
  return true;
}
}  // namespace

bool isWavName(const std::string& name) {
  // "._x.wav" is what a Mac leaves beside a copied file.
  return name.size() > EXT && name[0] != '.' && strcasecmp(name.c_str() + name.size() - EXT, ".wav") == 0;
}

std::string stemOf(const std::string& name) { return isWavName(name) ? name.substr(0, name.size() - EXT) : name; }

std::string newRecordingName(const LocalTime* now, const std::vector<std::string>& existing) {
  char stem[48];
  if (!now) {
    uint32_t last = 0;
    for (const auto& name : existing) last = std::max(last, numberOf(stemOf(name)));
    std::snprintf(stem, sizeof(stem), "%04u.wav", static_cast<unsigned>(last + 1));
    return stem;
  }
  for (unsigned copy = 1;; ++copy) {
    const int n = std::snprintf(stem, sizeof(stem), "%04u-%02u-%02u %02u-%02u", now->year, now->month, now->day,
                                now->hour, now->minute);
    if (copy > 1) std::snprintf(stem + n, sizeof(stem) - n, " (%u)", copy);
    const std::string name = std::string(stem) + ".wav";
    const bool taken = std::any_of(existing.begin(), existing.end(), [&](const std::string& other) {
      return strcasecmp(other.c_str(), name.c_str()) == 0;
    });
    if (!taken) return name;
  }
}

std::string displayName(const std::string& name, uint32_t& number) {
  std::string stem = stemOf(name);
  number = numberOf(stem);
  if (isDated(stem)) stem[13] = ':';
  return stem;
}

bool recordingBefore(const RecordingEntry& a, const RecordingEntry& b) {
  if (a.modified != b.modified) return a.modified > b.modified;
  return a.name > b.name;
}

void formatLength(const uint32_t ms, char* out, const size_t size) {
  const unsigned s = ms / 1000;
  if (s >= 3600) {
    std::snprintf(out, size, "%u:%02u:%02u", s / 3600, s / 60 % 60, s % 60);
  } else {
    std::snprintf(out, size, "%u:%02u", s / 60, s % 60);
  }
}

}  // namespace voicerec
