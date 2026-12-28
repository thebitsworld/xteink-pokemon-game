#include "ReadingSpeedStore.h"

#include <HalStorage.h>
#include <Logging.h>

namespace reading_speed {
ReadingSpeed load(const std::string& cachePath) {
  ReadingSpeed speed;
  const std::string path = cachePath + reading_speed_file::NAME;
  FsFile file;
  if (!Storage.exists(path.c_str()) || !Storage.openFileForRead("STATS", path, file)) return speed;
  uint8_t data[reading_speed_file::SIZE] = {};
  const bool ok = file.read(data, sizeof(data)) == static_cast<int>(sizeof(data)) &&
                  reading_speed_file::decode(data, speed);
  file.close();
  if (!ok) LOG_ERR("STATS", "Reading speed file not readable, starting again");
  return ok ? speed : ReadingSpeed{};
}

bool add(const std::string& cachePath, const ReadingSpeed& read) {
  ReadingSpeed total = load(cachePath);
  total.add(read);
  uint8_t data[reading_speed_file::SIZE] = {};
  reading_speed_file::encode(total, data);
  FsFile file;
  if (!Storage.openFileForWrite("STATS", cachePath + reading_speed_file::NAME, file)) return false;
  const bool written = file.write(data, sizeof(data)) == sizeof(data);
  return file.close() && written;
}
}  // namespace reading_speed
