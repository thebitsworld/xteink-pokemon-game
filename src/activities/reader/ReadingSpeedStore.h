#pragma once

#include <string>

#include "ReadingSpeed.h"

// A book's reading speed in its cache folder. Beside the statistics rather than in them: those are synced and read by
// other firmwares, whose format this must not change. BookReadingStats::remove() deletes it with them.
namespace reading_speed {
ReadingSpeed load(const std::string& cachePath);  // empty when there is none
bool add(const std::string& cachePath, const ReadingSpeed& read);
}  // namespace reading_speed
