#include "PlusGlass.h"

#include <BoardConfig.h>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
#include <EpdiyLcd.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <esp_system.h>

namespace plus_glass {
namespace {
constexpr char DIR[] = "/.crosspoint";
constexpr char FILE_PATH[] = "/.crosspoint/plus-glass.g4";

int s_lastRestore = 0;

size_t frameBytes() {
  return static_cast<size_t>(BoardConfig::ACTIVE.displayWidth) * BoardConfig::ACTIVE.displayHeight / 2;
}
}  // namespace

bool saveBeforeSleep() {
  const unsigned long t0 = millis();
  const uint8_t* glass = freeink::epdiyLcdGlass4bpp();
  if (glass == nullptr || !Storage.ready()) return false;
  // Written in place, no temp file: a torn file only fails the CRC at the wake.
  Storage.mkdir(DIR);
  HalFile f;
  if (!Storage.openFileForWrite("GLS", FILE_PATH, f)) return false;
  bool ok = f.write(glass, frameBytes()) == frameBytes();
  ok = f.sync() && ok;
  ok = f.close() && ok;
  ok = ok && freeink::epdiyLcdSealGlass();
  LOG_INF("GLS", "glass saved=%d in %lu ms", ok ? 1 : 0, millis() - t0);
  return ok;
}

bool restoreAfterWake() {
  // Only the standby's restart (Power, or the end of a Desk tick) keeps the RTC record; a power-on has none.
  s_lastRestore = 0;
  if (!HalPowerManager::plusStandbyWake() && !HalPowerManager::plusDeskTickWake()) return false;
  s_lastRestore = 2;
  if (!Storage.ready()) return false;
  const unsigned long t0 = millis();
  uint8_t* frame = freeink::epdiyLcdFrame4bpp();
  HalFile f;
  if (frame == nullptr || !Storage.openFileForRead("GLS", FILE_PATH, f)) return false;
  // Ask for the rebuild before reading: once a push has run it refuses and the frame being drawn stays intact.
  bool matched = freeink::epdiyLcdRebuildNext();
  s_lastRestore = 3;
  if (matched) {
    f.read(frame, frameBytes());
    matched = freeink::epdiyLcdDraw4bpp(frame, freeink::EpdiyLcdGray::Clean, false);
    s_lastRestore = matched ? 1 : 4;
  }
  f.close();
  LOG_INF("GLS", "glass restored=%d in %lu ms", matched ? 1 : 0, millis() - t0);
  return matched;
}

int lastRestore() { return s_lastRestore; }

}  // namespace plus_glass
#else
namespace plus_glass {
bool saveBeforeSleep() { return false; }
bool restoreAfterWake() { return false; }
int lastRestore() { return 0; }
}  // namespace plus_glass
#endif
