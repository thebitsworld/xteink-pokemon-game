// Vạn Quyển pace: how many days a reader needs for each realm, run on the
// game's own rules (lib/VanQuyen) and the lunar calendar (lib/Desk).
// Build: the VanQuyenPace target of test/; run: build/vanquyen_game/VanQuyenPace
// With any argument it calibrates the realm thresholds instead.
// Table and decisions: docs/development/vanquyen-plan.md ("Balance").

#include <Lunar.h>
#include <VanQuyenGame.h>

#include <cstdio>
#include <string>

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

// The player keeps the beasts busy, the slowest case for the cultivator: eggs
// fused by threes and the best one incubated, and a hộ pháp that still grows
// (so it always draws its share of the linh khí).
void tendBeasts(State& s) {
  for (uint8_t g = 0; g + 1 < GRADE_COUNT; ++g) {
    while (fuseEggs(s, static_cast<Grade>(g))) {
    }
  }
  for (int g = GRADE_COUNT - 1; g >= 0; --g) {
    while (placeEgg(s, static_cast<Grade>(g))) {
    }
  }
  clearNewBeasts(s);
  const auto growing = [&s](const uint8_t i) {
    return s.beasts[i].level < levelCap(static_cast<Grade>(s.beasts[i].grade));
  };
  const Beast* hoPhap = hoPhapBeast(s);
  if (hoPhap != nullptr && growing(static_cast<uint8_t>(s.hoPhap - 1))) return;
  for (uint8_t i = 0; i < s.beastCount; ++i) {
    if (growing(i) && ((s.beasts[i].flags & BEAST_CONTRACTED) != 0 || contractBeast(s, i))) {
      setHoPhap(s, i);
      return;
    }
  }
  // Every slot holds a capped beast: swap one for a growing beast from Linh Thú Viên.
  for (uint8_t i = 0; i < s.beastCount; ++i) {
    if (!growing(i) || (s.beasts[i].flags & BEAST_CONTRACTED) != 0) continue;
    for (uint8_t j = 0; j < s.beastCount; ++j) {
      if (sendToVien(s, j) && contractBeast(s, i)) {
        setHoPhap(s, i);
        return;
      }
    }
  }
}

// Đan dược and pháp bảo, the fastest case for the cultivator: every three
// herbs of an element become a Tụ Khí Đan (taken up to the daily limit), pháp
// bảo are fused by threes and the best are equipped.
void tendItems(State& s, const uint32_t day) {
  for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
    while (craftPill(s, Pill::TuKhi, static_cast<Element>(e)) != CraftResult::NotAllowed) {
    }
  }
  while (useTuKhi(s, day)) {
  }
  for (uint8_t item = 0; item < PHAP_BAO_ITEMS; ++item) {
    while (fusePhapBao(s, item)) {
    }
  }
  for (uint8_t slot = 0; slot < PHAP_BAO_SLOTS; ++slot) unequipPhapBao(s, slot);
  for (int grade = PHAP_BAO_GRADES - 1; grade >= 0; --grade) {
    for (uint8_t type = 0; type < PHAP_BAO_TYPES; ++type) {
      while (equipPhapBao(s, phapBaoItem(type, static_cast<uint8_t>(grade)))) {
      }
    }
  }
}

bool useItems = true;  // off with "--no-items": the pace before phase 4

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
      tendBeasts(s);
      if (useItems) tendItems(s, day);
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
// the target day: the thresholds. Rewards do not grow with the realm, but egg
// grades and contract slots do (and with them the hộ pháp's draw), so the
// reader breaks through on the current thresholds: rerun after updating them
// until the numbers settle.
void calibrate() {
  State s{};
  Reader reader;
  std::printf("Calibration (%u min/day, breaking through on the current thresholds):\n", CALIBRATION_MINUTES);
  uint8_t next = 1;
  for (uint32_t i = 0; next < REALM_COUNT; ++i) {
    reader.readDay(s, START_DAY + i, CALIBRATION_MINUTES, AVERAGE_BOOK_MINUTES);
    while (breakthrough(s)) {
    }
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
      uint32_t eggs = s.incubators[0].grade != 0 ? 1 : 0;
      for (const uint8_t n : s.eggBag) eggs += n;
      std::printf(" | %5.1f wk %2u/%u", (i + 1 - lifeStart) / 7.0, s.beastCount, eggs);
      lifeStart = i + 1;
      chuyenThe(s);
    }
  }
  std::printf("\n");
}

}  // namespace

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[argc - 1]) == "--no-items") {
    useItems = false;
    --argc;
  }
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
  std::printf("\n\nWeeks per life (chuyển thế at Phi Thăng), lives 1-5; beasts / eggs held at its end:\n");
  for (const Profile& p : profiles) lives(p);
  std::printf("\nProfiles:\n");
  for (size_t i = 0; i < COUNT; ++i) std::printf("  %c: %s\n", static_cast<char>('A' + i), profiles[i].name);
  return 0;
}
