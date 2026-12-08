#pragma once

// Battery history for the battery page (Metalio Plus), without I/O: the sample line format, what happened between two
// samples, the "since last charge" totals and the chart's segments. Host test: test/plus_battery.
//
// src/platform/PlusBatteryHistory writes one sample every few minutes while the reader is awake, one before it sleeps
// and one at each start-up, to /.crosspoint/battery-history.csv:
//   <unix time>,<percent>,<mAh left>,<event>,<charging 0/1>
// Events: 'a' awake (periodic), 's' going to sleep (standby or power-off), 'w' started again after a standby (the
// chip kept running), 'b' cold start (after a power-off or a reset). Nothing is sampled while asleep or off: the gaps
// are classified from the events around them.

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

namespace battery_history {

enum Ev : char { EV_AWAKE = 'a', EV_SLEEP = 's', EV_WAKE = 'w', EV_BOOT = 'b' };

struct Sample {
  uint32_t t = 0;  // unix time, UTC
  uint8_t soc = 0;
  uint16_t mah = 0;
  char ev = EV_AWAKE;
  bool charging = false;
};

// What an interval between two samples was.
enum class Kind : uint8_t { ScreenOn, Standby, Off, Charging };

// Awake samples come every SAMPLE_PERIOD_S; a longer gap after one is counted as on for at most AWAKE_GAP_MAX_S and
// standby for the rest (Desk's battery saver sleeps without a sample, a crash restarts without one).
constexpr uint32_t SAMPLE_PERIOD_S = 5 * 60;
constexpr uint32_t AWAKE_GAP_MAX_S = SAMPLE_PERIOD_S + 60;
// Clocks before this are not set (the RTC lost its time): no sample is written then.
constexpr uint32_t MIN_VALID_TIME = 1735689600;  // 2025-01-01
// A charge that reached this level counts as a full charge (the gauge may stop short of 100%).
constexpr uint8_t FULL_SOC = 95;
// Standby length to use for a sleep that ended in a cold start when the setting says "never".
constexpr uint32_t STANDBY_UNLIMITED = 0xFFFFFFFFu;

inline int formatLine(char* out, const size_t size, const Sample& s) {
  return snprintf(out, size, "%lu,%u,%u,%c,%d\n", static_cast<unsigned long>(s.t), static_cast<unsigned>(s.soc),
                  static_cast<unsigned>(s.mah), s.ev, s.charging ? 1 : 0);
}

// Parses one line (without its newline or with it); false for anything malformed.
inline bool parseLine(const char* line, Sample& out) {
  char* end = nullptr;
  const unsigned long t = strtoul(line, &end, 10);
  if (end == line || *end != ',' || t < MIN_VALID_TIME) return false;
  const char* p = end + 1;
  const unsigned long soc = strtoul(p, &end, 10);
  if (end == p || *end != ',' || soc > 100) return false;
  p = end + 1;
  const unsigned long mah = strtoul(p, &end, 10);
  if (end == p || *end != ',' || mah > 65535) return false;
  p = end + 1;
  const char ev = *p;
  if (ev != EV_AWAKE && ev != EV_SLEEP && ev != EV_WAKE && ev != EV_BOOT) return false;
  if (p[1] != ',' || (p[2] != '0' && p[2] != '1')) return false;
  out.t = static_cast<uint32_t>(t);
  out.soc = static_cast<uint8_t>(soc);
  out.mah = static_cast<uint16_t>(mah);
  out.ev = ev;
  out.charging = p[2] == '1';
  return true;
}

// The parts of the interval a -> b (b after a). standbyLimitS: how long a standby lasts before the unit powers off
// (0 = powers off at once, STANDBY_UNLIMITED = never).
struct Split {
  uint32_t on = 0, standby = 0, off = 0, charging = 0;
};

inline Split splitInterval(const Sample& a, const Sample& b, const uint32_t standbyLimitS) {
  Split s;
  if (b.t <= a.t) return s;
  const uint32_t gap = b.t - a.t;
  // Charging: the earlier sample was on a charger, or the level rose while nothing was sampled (charged asleep or
  // off). The gauge's percent wobbles by one, hence the 2.
  if (a.charging || b.soc >= a.soc + 2) {
    s.charging = gap;
    return s;
  }
  if (a.ev != EV_SLEEP) {
    s.on = gap < AWAKE_GAP_MAX_S ? gap : AWAKE_GAP_MAX_S;
    s.standby = gap - s.on;
    return s;
  }
  if (b.ev == EV_WAKE) {  // the standby ended with Power: the unit never went off
    s.standby = gap;
    return s;
  }
  s.standby = gap < standbyLimitS ? gap : standbyLimitS;
  s.off = gap - s.standby;
  return s;
}

struct Summary {
  bool any = false;          // at least one sample
  bool chargingNow = false;  // the last sample was on a charger
  bool fromCharge = false;   // sinceT is the end of a full charge (else the first sample: none recorded)
  uint32_t sinceT = 0;
  uint8_t socSince = 0;
  uint16_t mahSince = 0;
  uint32_t on = 0, standby = 0, off = 0;  // seconds since sinceT, charging excluded
  uint16_t socUsed = 0, mahUsed = 0;      // what the reader drew since sinceT (partial charges in between not counted)
};

// Totals since the end of the last full charge (FULL_SOC): one battery cycle, as Android's "since last full charge".
// A charge going on now does not end the cycle: it is the cycle's own end. Partial charges in between show as
// charging and are left out of the totals. now: the reader is awake, so the time after the last sample counts as on.
inline Summary summarize(const Sample* s, const size_t n, const uint32_t now, const uint32_t standbyLimitS) {
  Summary out;
  if (n == 0) return out;
  out.any = true;
  out.chargingNow = s[n - 1].charging;
  auto charged = [&](const size_t i) { return splitInterval(s[i - 1], s[i], standbyLimitS).charging != 0; };
  size_t end = n - 1;
  while (end > 0 && charged(end)) --end;  // the charge going on now
  size_t start = 0;
  for (size_t i = end; i > 0; --i) {
    if (charged(i) && s[i].soc >= FULL_SOC) {
      start = i;
      out.fromCharge = true;
      break;
    }
  }
  out.sinceT = s[start].t;
  out.socSince = s[start].soc;
  out.mahSince = s[start].mah;
  for (size_t i = start; i + 1 < n; ++i) {
    const Split p = splitInterval(s[i], s[i + 1], standbyLimitS);
    out.on += p.on;
    out.standby += p.standby;
    out.off += p.off;
    if (!p.charging && s[i].soc > s[i + 1].soc) out.socUsed += s[i].soc - s[i + 1].soc;
    if (!p.charging && s[i].mah > s[i + 1].mah && s[i + 1].mah) out.mahUsed += s[i].mah - s[i + 1].mah;
  }
  if (now > s[n - 1].t && !out.chargingNow) {
    Sample cur = s[n - 1];
    cur.t = now;
    cur.ev = EV_AWAKE;
    Sample last = s[n - 1];
    if (last.ev == EV_SLEEP) last.ev = EV_AWAKE;  // we are awake now, whatever the last line says
    const Split p = splitInterval(last, cur, standbyLimitS);
    out.on += p.on;
    out.standby += p.standby;
    out.off += p.off;
  }
  return out;
}

// Calls emit(t0, t1, soc0, soc1, kind) for every interval overlapping [from, to], clipped to it (the level
// interpolated at a clipped end). The chart draws the level line and the screen-on / charging strips from these.
template <typename Emit>
void forEachSegment(const Sample* s, const size_t n, const uint32_t from, const uint32_t to,
                    const uint32_t standbyLimitS, Emit&& emit) {
  auto levelAt = [](const Sample& a, const Sample& b, const uint32_t t) {
    if (b.t <= a.t) return static_cast<int>(a.soc);
    return static_cast<int>(a.soc) +
           (static_cast<int>(b.soc) - static_cast<int>(a.soc)) * static_cast<int>(t - a.t) / static_cast<int>(b.t - a.t);
  };
  for (size_t i = 0; i + 1 < n; ++i) {
    const Sample& a = s[i];
    const Sample& b = s[i + 1];
    if (b.t <= from || a.t >= to || b.t <= a.t) continue;
    const uint32_t t0 = a.t < from ? from : a.t;
    const uint32_t t1 = b.t > to ? to : b.t;
    const Split p = splitInterval(a, b, standbyLimitS);
    const int l0 = levelAt(a, b, t0);
    const int l1 = levelAt(a, b, t1);
    if (p.charging) {
      emit(t0, t1, l0, l1, Kind::Charging);
    } else if (p.on && !p.standby && !p.off) {
      emit(t0, t1, l0, l1, Kind::ScreenOn);
    } else {
      // On first, then standby, then off, in that order inside the gap.
      uint32_t at = a.t;
      const struct {
        uint32_t len;
        Kind kind;
      } parts[] = {{p.on, Kind::ScreenOn}, {p.standby, Kind::Standby}, {p.off, Kind::Off}};
      for (const auto& part : parts) {
        if (part.len == 0) continue;
        const uint32_t p0 = at, p1 = at + part.len;
        at = p1;
        if (p1 <= t0 || p0 >= t1) continue;
        const uint32_t c0 = p0 < t0 ? t0 : p0, c1 = p1 > t1 ? t1 : p1;
        emit(c0, c1, levelAt(a, b, c0), levelAt(a, b, c1), part.kind);
      }
    }
  }
}

}  // namespace battery_history
