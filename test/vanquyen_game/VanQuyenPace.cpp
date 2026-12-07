// Vạn Quyển pace: how many days a reader needs for each realm, run on the
// game's own rules (lib/VanQuyen) and the lunar calendar (lib/Desk).
// Build: the VanQuyenPace target of test/; run: build/vanquyen_game/VanQuyenPace
// Table and decisions: docs/development/vanquyen-plan.md ("Balance").

#include <Lunar.h>
#include <VanQuyenGame.h>

#include <cstdio>

using namespace vanquyen;

namespace {

constexpr uint32_t START_DAY = 20458;  // Monday 2026-01-05
constexpr uint32_t MAX_DAYS = 365 * 8;
constexpr uint32_t BOOK_MINUTES = 318;  // 70,000 words at 220 words a minute
constexpr int32_t UNIX_EPOCH_JDN = 2440588;

struct Profile {
  const char* name;
  uint16_t minutesPerDay;
  bool skipSunday;  // one day off a week
  bool stretch;     // reads longer while a thiên kiếp trial asks for more
};

uint8_t lunarBonus(const uint32_t day) {
  int d = 0, m = 0, y = 0;
  desk::gregorianFromJulianDay(static_cast<int32_t>(day) + UNIX_EPOCH_JDN, d, m, y);
  const int lunar = desk::solarToLunar(d, m, y, 7.0).day;
  return lunar == 1 || lunar == 15 ? LUNAR_BONUS_PERCENT : 100;
}

void run(const Profile& p, uint32_t (&reached)[REALM_COUNT], uint32_t& linhKhiFirstMonth) {
  State s{};
  for (uint32_t& r : reached) r = 0;
  linhKhiFirstMonth = 0;
  uint32_t book = 1;
  uint32_t bookMinutes = 0;
  for (uint32_t i = 0; i < MAX_DAYS && s.realm < LAST_REALM; ++i) {
    const uint32_t day = START_DAY + i;
    if (p.skipSunday && day % 7 == 3) continue;  // day 3 = Sunday (day 0 = Thursday)
    uint16_t minutes = p.minutesPerDay;
    if (p.stretch && trialOpen(s)) {
      const uint8_t need = trialFor(s.realm + 1).minutesPerDay;
      if (need > minutes) minutes = need;
    }
    const uint8_t bonus = lunarBonus(day);
    for (uint16_t done = 0; done < minutes; done += 5) {
      creditMinutes(s, 5, elementForHash(book), day, bonus);
      bookMinutes += 5;
      const uint32_t pct = bookMinutes >= BOOK_MINUTES ? 100 : bookMinutes * 100 / BOOK_MINUTES;
      noteCongPhap(s, book, static_cast<uint8_t>(pct));
      noteBookProgress(s, book, static_cast<uint8_t>(pct));
      if (pct >= 100) {
        ++book;
        bookMinutes = 0;
      }
    }
    while (breakthrough(s)) reached[s.realm] = i + 1;
    if (i == 29) linhKhiFirstMonth = s.linhKhi;
  }
}

void printDays(const uint32_t days) {
  if (days == 0) {
    std::printf(" | %9s", "-");
  } else if (days < 60) {
    std::printf(" | %6u d ", days);
  } else {
    std::printf(" | %5.1f mo ", days / 30.44);
  }
}

}  // namespace

// Target day to enter each realm at 30 minutes a day (the design's table,
// tools/game_balance.py in inkdex). Prints the linh khí a 30-minute reader has
// when the trial must start so it ends on the target day: the thresholds.
void calibrate() {
  constexpr uint32_t TARGET_DAYS[REALM_COUNT] = {0, 15, 60, 150, 300, 480, 700, 1000, 1350, 1800};
  State s{};
  uint32_t book = 1;
  uint32_t bookMinutes = 0;
  std::printf("\nCalibration (30 min/day, realm held at 0):\n");
  uint8_t next = 1;
  for (uint32_t i = 0; i < TARGET_DAYS[LAST_REALM] && next < REALM_COUNT; ++i) {
    const uint32_t day = START_DAY + i;
    for (uint16_t done = 0; done < 30; done += 5) {
      creditMinutes(s, 5, elementForHash(book), day, lunarBonus(day));
      bookMinutes += 5;
      const uint32_t pct = bookMinutes >= BOOK_MINUTES ? 100 : bookMinutes * 100 / BOOK_MINUTES;
      noteCongPhap(s, book, static_cast<uint8_t>(pct));
      noteBookProgress(s, book, static_cast<uint8_t>(pct));
      if (pct >= 100) {
        ++book;
        bookMinutes = 0;
      }
    }
    s.realm = 0;
    while (next < REALM_COUNT && i + 1 + trialFor(next).days >= TARGET_DAYS[next]) {
      std::printf("  %-10s day %4u: linh khí %u, books %u\n", realmName(next), i + 1, s.linhKhi, s.booksFinished);
      ++next;
    }
  }
}

int main(int argc, char**) {
  if (argc > 1) {
    calibrate();
    return 0;
  }
  const Profile profiles[] = {
      {"30 min/day", 30, false, false},
      {"30 min/day, stretch for trials", 30, false, true},
      {"30 min, 6 days/week, stretch", 30, true, true},
      {"60 min/day", 60, false, false},
      {"120 min/day", 120, false, false},
  };
  std::printf("Days to enter each realm (from 2026-01-05)\n\n| Realm      ");
  for (const auto& p : profiles) std::printf(" | %-9.9s", p.name);
  std::printf("\n");
  uint32_t results[sizeof(profiles) / sizeof(profiles[0])][REALM_COUNT];
  uint32_t firstMonth[sizeof(profiles) / sizeof(profiles[0])];
  for (size_t i = 0; i < sizeof(profiles) / sizeof(profiles[0]); ++i) run(profiles[i], results[i], firstMonth[i]);
  for (uint8_t r = 1; r < REALM_COUNT; ++r) {
    std::printf("| %-10s", realmName(r));
    for (size_t i = 0; i < sizeof(profiles) / sizeof(profiles[0]); ++i) printDays(results[i][r]);
    std::printf("\n");
  }
  std::printf("\nLinh khí after 30 days:");
  for (size_t i = 0; i < sizeof(profiles) / sizeof(profiles[0]); ++i) std::printf(" %u", firstMonth[i]);
  std::printf("\n\nProfiles:\n");
  for (const auto& p : profiles) std::printf("  %s\n", p.name);
  return 0;
}
