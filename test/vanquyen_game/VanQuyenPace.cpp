// Vạn Quyển pace: how many days a reader needs for each realm, run on the
// game's own rules (lib/VanQuyen) and the lunar calendar (lib/Desk).
// Build: the VanQuyenPace target of test/; run: build/vanquyen_game/VanQuyenPace
// With any argument it calibrates the realm thresholds instead.
// Table and decisions: docs/development/vanquyen-plan.md ("Balance").

#include <Lunar.h>
#include <VanQuyenGame.h>

#include <cstdio>

using namespace vanquyen;

namespace {

constexpr uint32_t START_DAY = 20458;  // Monday 2026-01-05
constexpr uint32_t MAX_DAYS = 365 * 8;
constexpr uint16_t AVERAGE_BOOK_MINUTES = 318;  // 70,000 words at 220 words a minute
constexpr uint16_t NOVEL_MINUTES = 6000;        // a web novel of ~1,300 chapters (100 hours)
constexpr int32_t UNIX_EPOCH_JDN = 2440588;

// The design target: one hour a day reaches each realm on these days (~3 months
// to Phi Thăng). Index = realm.
constexpr uint16_t CALIBRATION_MINUTES = 60;
constexpr uint32_t TARGET_DAYS[REALM_COUNT] = {0, 5, 12, 22, 35, 47, 58, 70, 80, 91};

struct Profile {
  const char* name;
  uint16_t minutesPerDay;
  uint16_t bookMinutes;  // length of every book read
  bool skipSunday;       // one day off a week
};

uint8_t lunarBonus(const uint32_t day) {
  int d = 0, m = 0, y = 0;
  desk::gregorianFromJulianDay(static_cast<int32_t>(day) + UNIX_EPOCH_JDN, d, m, y);
  const int lunar = desk::solarToLunar(d, m, y, 7.0).day;
  return lunar == 1 || lunar == 15 ? LUNAR_BONUS_PERCENT : 100;
}

// One reader: the book in hand and how far in it is.
struct Reader {
  uint32_t book = 1;
  uint32_t bookMinutes = 0;

  void readDay(State& s, const uint32_t day, const uint16_t minutes, const uint16_t bookLength) {
    const uint8_t bonus = lunarBonus(day);
    for (uint16_t done = 0; done < minutes; done += 5) {
      creditMinutes(s, 5, elementForHash(book), day, bonus);
      bookMinutes += 5;
      const uint32_t pct = bookMinutes >= bookLength ? 100 : bookMinutes * 100 / bookLength;
      noteCongPhap(s, book, static_cast<uint8_t>(pct));
      noteBookMinutes(s, book, 5);
      noteBookProgress(s, book, static_cast<uint8_t>(pct));
      if (pct >= 100) {
        ++book;
        bookMinutes = 0;
      }
    }
  }
};

void run(const Profile& p, uint32_t (&reached)[REALM_COUNT], uint32_t& linhKhiFirstMonth) {
  State s{};
  Reader reader;
  for (uint32_t& r : reached) r = 0;
  linhKhiFirstMonth = 0;
  for (uint32_t i = 0; i < MAX_DAYS && s.realm < LAST_REALM; ++i) {
    const uint32_t day = START_DAY + i;
    if (!(p.skipSunday && day % 7 == 3)) {  // day 3 = Sunday (day 0 = Thursday)
      reader.readDay(s, day, p.minutesPerDay, p.bookMinutes);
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

// The linh khí a one-hour reader holds when the trial must start so it ends on
// the target day: the thresholds. Rewards do not grow with the realm, so the
// realm is held at 0.
void calibrate() {
  State s{};
  Reader reader;
  std::printf("Calibration (%u min/day, realm held at 0):\n", CALIBRATION_MINUTES);
  uint8_t next = 1;
  for (uint32_t i = 0; next < REALM_COUNT; ++i) {
    reader.readDay(s, START_DAY + i, CALIBRATION_MINUTES, AVERAGE_BOOK_MINUTES);
    while (next < REALM_COUNT && i + 1 + trialFor(next).days >= TARGET_DAYS[next]) {
      std::printf("  %-12s day %4u: linh khí %7u, quyển %u\n", realmName(next), i + 1, s.linhKhi, s.booksFinished);
      ++next;
    }
  }
}

// Weeks each life takes from Luyện Khí to Phi Thăng, chuyển thế right after.
void lives(const Profile& p) {
  constexpr uint8_t LIVES = 5;
  State s{};
  Reader reader;
  uint32_t lifeStart = 0;
  std::printf("  %-24s", p.name);
  for (uint32_t i = 0; i < MAX_DAYS && s.lives < LIVES; ++i) {
    const uint32_t day = START_DAY + i;
    if (!(p.skipSunday && day % 7 == 3)) reader.readDay(s, day, p.minutesPerDay, p.bookMinutes);
    while (breakthrough(s)) {
    }
    if (canChuyenThe(s)) {
      std::printf(" | %5.1f wk", (i + 1 - lifeStart) / 7.0);
      lifeStart = i + 1;
      chuyenThe(s);
    }
  }
  std::printf("\n");
}

}  // namespace

int main(int argc, char**) {
  if (argc > 1) {
    calibrate();
    return 0;
  }
  const Profile profiles[] = {
      {"30 min/day", 30, AVERAGE_BOOK_MINUTES, false},         {"60 min/day", 60, AVERAGE_BOOK_MINUTES, false},
      {"60 min, 6 days/week", 60, AVERAGE_BOOK_MINUTES, true}, {"60 min/day, web novels", 60, NOVEL_MINUTES, false},
      {"120 min/day", 120, AVERAGE_BOOK_MINUTES, false},
  };
  constexpr size_t COUNT = sizeof(profiles) / sizeof(profiles[0]);
  std::printf("Days to enter each realm (from 2026-01-05)\n\n| Realm      ");
  for (size_t i = 0; i < COUNT; ++i) std::printf(" | %-9c", static_cast<char>('A' + i));
  std::printf("\n");
  uint32_t results[COUNT][REALM_COUNT];
  uint32_t firstMonth[COUNT];
  for (size_t i = 0; i < COUNT; ++i) run(profiles[i], results[i], firstMonth[i]);
  for (uint8_t r = 1; r < REALM_COUNT; ++r) {
    std::printf("| %-10s", realmName(r));
    for (size_t i = 0; i < COUNT; ++i) printDays(results[i][r]);
    std::printf("\n");
  }
  std::printf("\nLinh khí after 30 days:");
  for (size_t i = 0; i < COUNT; ++i) std::printf(" %u", firstMonth[i]);
  std::printf("\n\nWeeks per life (chuyển thế at Phi Thăng), lives 1-5:\n");
  for (const Profile& p : profiles) lives(p);
  std::printf("\nProfiles:\n");
  for (size_t i = 0; i < COUNT; ++i) std::printf("  %c: %s\n", static_cast<char>('A' + i), profiles[i].name);
  return 0;
}
