#include "PlusBatteryHistory.h"

#include <Arduino.h>
#include <HalStorage.h>

#include <cstdlib>
#include <cstring>
#include <ctime>

#include "PlusBattery.h"

namespace plus_battery_history {
namespace {

namespace bh = battery_history;
namespace pb = plus_battery;

constexpr const char* kPath = "/.crosspoint/battery-history.csv";
constexpr const char* kTmpPath = "/.crosspoint/battery-history.tmp";
// About a week of samples every 5 minutes (~22 bytes a line) fits in 64 KB; past kTrimAt the oldest half goes.
constexpr size_t kTrimAt = 96 * 1024;
constexpr size_t kKeep = 48 * 1024;

unsigned long s_lastSampleMs = 0;
bool s_sampled = false;

bool takeSample(const char ev, bh::Sample& out) {
  if (!pb::supported()) return false;
  const time_t now = time(nullptr);
  if (now < static_cast<time_t>(bh::MIN_VALID_TIME)) return false;
  pb::Reading r;
  if (!pb::read(r) || !r.socKnown) return false;
  const pb::Charge c = pb::chargeState(r);
  out.t = static_cast<uint32_t>(now);
  out.soc = static_cast<uint8_t>(r.soc > 100 ? 100 : r.soc);
  out.mah = r.remainingKnown ? r.remainingMah : 0;
  out.ev = ev;
  out.charging = c == pb::Charge::Charging || c == pb::Charge::Full || c == pb::Charge::NotCharging;
  return true;
}

// Keeps the newest kKeep bytes, from a line start.
void trim() {
  HalFile in = Storage.open(kPath, O_RDONLY);
  if (!in) return;
  const size_t size = in.size();
  if (size <= kTrimAt) return;
  char* buf = static_cast<char*>(malloc(kKeep));
  if (!buf) return;
  in.seek(size - kKeep);
  const int got = in.read(buf, kKeep);
  in.close();
  if (got > 0) {
    const char* nl = static_cast<const char*>(memchr(buf, '\n', static_cast<size_t>(got)));
    const size_t from = nl ? static_cast<size_t>(nl - buf) + 1 : 0;
    HalFile out = Storage.open(kTmpPath, O_WRONLY | O_CREAT | O_TRUNC);
    if (out) {
      out.write(buf + from, static_cast<size_t>(got) - from);
      out.close();
      Storage.remove(kPath);
      Storage.rename(kTmpPath, kPath);
    }
  }
  free(buf);
}

void append(const bh::Sample& s) {
  char line[48];
  const int len = bh::formatLine(line, sizeof(line), s);
  if (len <= 0 || static_cast<size_t>(len) >= sizeof(line)) return;
  HalFile f = Storage.open(kPath, O_WRONLY | O_CREAT | O_APPEND);
  if (!f) return;
  f.write(line, static_cast<size_t>(len));
  f.close();
}

void record(const char ev) {
  bh::Sample s;
  if (!Storage.ready() || !takeSample(ev, s)) return;
  append(s);
  s_lastSampleMs = millis();
  s_sampled = true;
}

}  // namespace

void onBoot(const bool afterStandby) {
  if (!pb::supported() || !Storage.ready()) return;
  trim();
  record(afterStandby ? bh::EV_WAKE : bh::EV_BOOT);
}

void tick(const bool storageFree) {
  if (!storageFree) return;
  const unsigned long now = millis();
  // The first periodic sample waits a full period after start-up (Desk's battery ticks are awake for a second or
  // two, every minute: none of them should write one).
  if (now - (s_sampled ? s_lastSampleMs : 0) < bh::SAMPLE_PERIOD_S * 1000UL) return;
  record(bh::EV_AWAKE);
  s_lastSampleMs = now;  // also when nothing was written (no clock, no gauge): try again next period
  s_sampled = true;
}

void onSleep() { record(bh::EV_SLEEP); }

bool load(std::vector<bh::Sample>& out, const uint32_t since) {
  out.clear();
  if (!Storage.ready()) return false;
  HalFile f = Storage.open(kPath, O_RDONLY);
  if (!f) return false;
  char line[64];
  size_t used = 0;
  char chunk[256];
  for (;;) {
    const int got = f.read(chunk, sizeof(chunk));
    if (got <= 0) break;
    for (int i = 0; i < got; ++i) {
      const char c = chunk[i];
      if (c == '\n') {
        line[used] = '\0';
        bh::Sample s;
        if (bh::parseLine(line, s) && s.t >= since && (out.empty() || s.t >= out.back().t)) out.push_back(s);
        used = 0;
      } else if (used + 1 < sizeof(line)) {
        line[used++] = c;
      }
    }
  }
  f.close();
  return !out.empty();
}

}  // namespace plus_battery_history
