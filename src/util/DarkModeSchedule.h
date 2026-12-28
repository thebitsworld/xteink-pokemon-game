#pragma once

#include <cstdint>

// Dark Mode by the clock (PLAN 213, after CrossInk 8adcb91f): on at one local time of day, off at another. Each switch
// time is applied once; its key is kept with the settings, so a change made by hand holds until the next one.
namespace DarkModeSchedule {
constexpr uint16_t kMinutesPerDay = 24 * 60;
constexpr uint16_t kDefaultOn = 22 * 60;
constexpr uint16_t kDefaultOff = 7 * 60;
constexpr uint16_t kMinClockYear = 2025;  // a clock before this was never set

struct Boundary {
  uint64_t key = 0;  // 0: no valid clock or schedule
  bool on = false;

  constexpr bool isNew(const uint64_t applied) const { return key != 0 && key != applied; }
};

// Minutes since 1970 of a UTC calendar time.
constexpr int64_t utcMinutes(const uint16_t year, const uint8_t month, const uint8_t day, const uint8_t hour,
                             const uint8_t minute) {
  const int y = year - (month <= 2 ? 1 : 0);
  const int yoe = y % 400;
  const int doy = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
  const int64_t days = (y / 400) * 146097LL + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return days * kMinutesPerDay + hour * 60 + minute;
}

// The last switch time at or before `utcNowMinutes`. utcOffsetQ is SETTINGS.clockUtcOffsetQ (quarter hours, 48 = UTC).
constexpr Boundary latestBoundary(const int64_t utcNowMinutes, const uint8_t utcOffsetQ, const uint16_t onAt,
                                  const uint16_t offAt) {
  if (utcNowMinutes <= kMinutesPerDay || utcOffsetQ > 104 || onAt >= kMinutesPerDay || offAt >= kMinutesPerDay ||
      onAt == offAt) {
    return {};
  }
  const int64_t local = utcNowMinutes + (static_cast<int>(utcOffsetQ) - 48) * 15;
  const int today = static_cast<int>(local % kMinutesPerDay);
  const int sinceOn = (today - onAt + kMinutesPerDay) % kMinutesPerDay;
  const int sinceOff = (today - offAt + kMinutesPerDay) % kMinutesPerDay;
  const bool on = sinceOn < sinceOff;
  // The times and the offset are part of the key: a changed schedule is applied at once.
  const uint64_t config = (static_cast<uint64_t>(utcOffsetQ) * kMinutesPerDay + onAt) * kMinutesPerDay + offAt;
  return {static_cast<uint64_t>(utcNowMinutes - (on ? sinceOn : sinceOff)) * (105ULL * kMinutesPerDay * kMinutesPerDay) +
              config,
          on};
}
}  // namespace DarkModeSchedule
