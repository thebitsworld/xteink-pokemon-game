#include "DarkModeScheduler.h"

#include <HalClock.h>
#include <Logging.h>

#include "CrossPointSettings.h"
#include "util/DarkModeSchedule.h"

namespace dark_schedule {
namespace {
Clock readClock(int64_t& utcMinutes) {
  if (!halClock.isAvailable()) return Clock::None;
  uint16_t year = 0;
  uint8_t month = 0, day = 0, hour = 0, minute = 0;
  if (!SETTINGS.clockDateHasBeenSynced || !halClock.getDateTime(year, month, day, hour, minute) ||
      year < DarkModeSchedule::kMinClockYear) {
    return Clock::NotSet;
  }
  utcMinutes = DarkModeSchedule::utcMinutes(year, month, day, hour, minute);
  return Clock::Ready;
}
}  // namespace

Clock clockState() {
  int64_t now = 0;
  return readClock(now);
}

bool apply() {
  if (!SETTINGS.darkModeScheduleEnabled) {
    SETTINGS.darkModeAppliedBoundary = 0;  // turned on again later, it is applied at once
    return false;
  }
  int64_t now = 0;
  if (readClock(now) != Clock::Ready) return false;
  const auto boundary = DarkModeSchedule::latestBoundary(now, SETTINGS.clockUtcOffsetQ, SETTINGS.darkModeOnAt,
                                                         SETTINGS.darkModeOffAt);
  if (!boundary.isNew(SETTINGS.darkModeAppliedBoundary)) return false;
  const bool changed = (SETTINGS.screenInverted != 0) != boundary.on;
  SETTINGS.screenInverted = boundary.on ? 1 : 0;
  SETTINGS.darkModeAppliedBoundary = boundary.key;
  LOG_INF("DARK", "Schedule: Dark Mode %s%s", boundary.on ? "on" : "off", changed ? "" : " (already)");
  return true;
}
}  // namespace dark_schedule
