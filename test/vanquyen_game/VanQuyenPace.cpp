// Vạn Quyển pace: how many days a reader needs for each realm, run on the
// game's own rules (lib/VanQuyen) and the lunar calendar (lib/Desk).
// Build: the VanQuyenPace target of test/; run: build/vanquyen_game/VanQuyenPace
// "--battle": the boss and yêu vương odds; "--economy": linh thạch by source and
// realm (docs/development/vanquyen-tong-mon.md); "--tower": Trấn Yêu Tháp floors
// by days at Phi Thăng (docs/development/vanquyen-tran-yeu-thap.md); "--disciples":
// đệ tử, days to xuất sư and their gifts (docs/development/vanquyen-de-tu.md). Any other
// argument calibrates the realm thresholds instead.
// Table and decisions: docs/development/vanquyen-plan.md ("Balance").

#include <Lunar.h>
#include <VanQuyenBattle.h>
#include <VanQuyenBiCanh.h>
#include <VanQuyenDisciple.h>
#include <VanQuyenField.h>
#include <VanQuyenFormation.h>
#include <VanQuyenGame.h>
#include <VanQuyenSect.h>
#include <VanQuyenTower.h>

#include <cstdio>
#include <cstdlib>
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

// VQ_NO_SEASON=1 measures without tiết khí and lễ (rằm and mùng một only).
bool noSeason() { return std::getenv("VQ_NO_SEASON") != nullptr; }

uint8_t lunarBonus(const uint32_t day) {
  int d = 0, m = 0, y = 0;
  desk::gregorianFromJulianDay(static_cast<int32_t>(day) + UNIX_EPOCH_JDN, d, m, y);
  const desk::LunarDate lunar = desk::solarToLunar(d, m, y, 7.0);
  if (noSeason()) return lunar.day == 1 || lunar.day == 15 ? LUNAR_BONUS_PERCENT : 100;
  return lunarDatePercent(lunar.day, lunar.month, lunar.leap);
}

// Today's tiết khí and lễ, as the device's service computes them (UTC+7).
DayContext dayContextOf(const uint32_t day) {
  DayContext out;
  if (day == 0 || noSeason()) return out;
  const auto jdn = static_cast<int32_t>(day) + UNIX_EPOCH_JDN;
  int d = 0, m = 0, y = 0;
  desk::gregorianFromJulianDay(jdn, d, m, y);
  const desk::LunarDate lunar = desk::solarToLunar(d, m, y, 7.0);
  out.known = true;
  out.season = seasonElement(desk::sunLongitudeAtDayEnd(jdn, 7.0));
  out.term = static_cast<uint8_t>(desk::solarTermOf(jdn, 7.0));
  out.termDay = desk::solarTermOf(jdn - 1, 7.0) != out.term;
  out.festival = festivalOf(lunar.day, lunar.month, lunar.leap);
  return out;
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

// Linh điền, the fastest case: ripe plants harvested at once, an empty plot
// sown with the herb the season feeds (else the most held one it does not
// overcome). VQ_NO_FIELD=1 measures without it.
void tendField(State& s) {
  if (std::getenv("VQ_NO_FIELD") != nullptr) return;
  for (uint8_t plot = 0; plot < fieldPlots(s); ++plot) {
    FieldHarvest h;
    harvestField(s, plot, h);
    if (plotPlanted(s, plot)) continue;
    int best = -1;
    for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
      const auto el = static_cast<Element>(e);
      if (s.herbs[e] == 0) continue;
      if (s.today.known && fieldSeasonFor(s.today.season, el) == FieldSeason::Overcomes) continue;
      if (s.today.known && fieldSeasonFor(s.today.season, el) == FieldSeason::Feeds) {
        best = e;
        break;
      }
      if (best < 0 || s.herbs[e] > s.herbs[best]) best = e;
    }
    if (best >= 0) plantField(s, plot, static_cast<Element>(best));
  }
}

bool useItems = true;  // off with "--no-items": the pace before phase 4

// Trận pháp. The pace tables have no linh thạch, so there every level is set
// up the day its realm comes (the fastest case); the economy run buys them:
// Hộ Sơn, then Tụ Linh, then Thanh Tâm, each as soon as there is linh thạch.
// VQ_NO_FORMATION=1 measures without them. Returns the linh thạch spent.
uint32_t tendFormations(State& s, const bool pay) {
  if (std::getenv("VQ_NO_FORMATION") != nullptr) return 0;
  uint32_t spent = 0;
  // VQ_FORMATION_ONLY=<0-2> buys only that one (0 Tụ Linh, 1 Hộ Sơn, 2 Thanh Tâm).
  static const char* only = std::getenv("VQ_FORMATION_ONLY");
  for (const Formation f : {Formation::HoSon, Formation::TuLinh, Formation::ThanhTam}) {
    if (only != nullptr && static_cast<int>(f) != std::atoi(only)) continue;
    if (!pay) {
      s.linhThach += formationNextPrice(s, f);
      if (!buyFormation(s, f)) s.linhThach -= formationNextPrice(s, f);
      continue;
    }
    const uint32_t price = formationNextPrice(s, f);
    if (buyFormation(s, f)) spent += price;
  }
  return spent;
}

constexpr uint16_t SESSION_MINUTES = 60;

// One reader: the book in hand and how far in it is.
struct Reader {
  uint32_t book = 1;
  uint32_t bookMinutes = 0;

  void readDay(State& s, const uint32_t day, const uint16_t minutes, const uint16_t bookLength) {
    const uint8_t bonus = lunarBonus(day);
    s.today = dayContextOf(day);
    // Reading sessions of up to SESSION_MINUTES (a break after each): đốn ngộ in the longer ones.
    uint16_t session = 0;
    for (uint16_t done = 0; done < minutes; done += 5) {
      if (done % SESSION_MINUTES == 0) session = 0;
      creditMinutes(s, 5, elementForHash(book), day, bonus, nullptr, &session);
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
      if (useItems) {
        tendField(s);
        tendItems(s, day);
      }
    }
  }
};

// A breakthrough as the reader makes it: the tâm ma kiếp counted as beaten (the
// battle tables, --battle, measure the fights).
bool advance(State& s) {
  if (tamMaDue(s)) s.tamMaDone = static_cast<uint8_t>(s.realm + 1);
  return breakthrough(s);
}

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
    if (useItems) tendFormations(s, false);
    while (advance(s)) reached[s.realm] = i + 1;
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
    while (advance(s)) {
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
    if (useItems) tendFormations(s, false);
    while (advance(s)) {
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

// --- Combat (phase 4b): "--battle" ---

// A plain player: the move that hits hardest, hợp kích when it is ready,
// hộ thể when the cultivator is low, trợ công otherwise; thu phục when allowed
// and there is room.
void autoTurn(Battle& b, const State& s) {
  uint8_t best = 0;
  uint32_t bestHit = 0;
  for (uint8_t i = 0; i < b.moveCount; ++i) {
    const Move& m = b.moves[i];
    const uint32_t hitPower = m.power * elementPercent(m.element, m.hasElement, b.enemy.element, b.enemy.hasElement);
    if (hitPower > bestHit) {
      bestHit = hitPower;
      best = i;
    }
  }
  Command c = Command::TroCong;
  if (captureAllowed(s, b)) {
    c = Command::ThuPhuc;
  } else if (hopKichReady(b, best)) {
    c = Command::HopKich;
  } else if (beastAlive(b) && b.cultivator.hp * 100U < b.cultivator.stats.hp * 35U) {
    c = Command::HoThe;
  }
  playTurn(b, s, best, c);
}

Outcome autoBattle(Battle& b, const State& s, uint16_t& turns) {
  turns = 0;
  while (b.outcome == Outcome::Ongoing && turns < 200) {
    autoTurn(b, s);
    ++turns;
  }
  if (b.outcome == Outcome::Ongoing) flee(b);
  return b.outcome;
}

struct BossTally {
  uint32_t tries = 0, wins = 0, turns = 0, hpLeft = 0;  // played
  uint32_t mcWins = 0, mcTurns = 0, mcHpLeft = 0;       // 200 fresh fights at the trial's end
  uint32_t mcNoBeastWins = 0;
  uint32_t mcTamMaWins = 0, mcTamMaNoBeast = 0;  // the tâm ma ahead of every third realm's lôi kiếp
  bool tamMa = false;
  uint32_t day = 0;
  bool measured = false;
};

// The yêu vương's odds at full health, averaged over the five maps.
uint32_t yeuVuongOdds(const State& s, uint32_t fights) {
  State fresh = s;
  fresh.wound = 0;
  for (uint8_t k = 0; k < fresh.beastCount; ++k) {
    fresh.beasts[k].wound = 0;
    fresh.beasts[k].flags &= static_cast<uint8_t>(~BEAST_FAINTED);
  }
  uint32_t wins = 0;
  for (uint32_t k = 0; k < fights; ++k) {
    fresh.biCanh = static_cast<uint8_t>(1 + k % ELEMENT_COUNT);
    Battle b;
    if (!startYeuVuong(fresh, b)) return 0;
    b.rng = 0x2468ACEU + k * 6151U;
    uint16_t turns;
    if (autoBattle(b, fresh, turns) == Outcome::Won) ++wins;
  }
  return wins * 100U / fights;
}

void battleRun(const Profile& p) {
  constexpr uint32_t MC = 200;
  State s{};
  Reader reader;
  BossTally tally[REALM_COUNT] = {};
  uint32_t yvStart[REALM_COUNT] = {}, yvEnd[REALM_COUNT] = {};
  uint8_t lastRealm = 0;
  uint32_t firstRare = 0;
  uint8_t firstRareRealm = 0;
  uint32_t encounters = 0, won = 0, lost = 0, fled = 0, captured = 0;
  for (uint32_t i = 0; i < MAX_DAYS && s.realm < LAST_REALM; ++i) {
    const uint32_t day = START_DAY + i;
    if (!(p.skipSunday && day % 7 == 3)) reader.readDay(s, day, p.minutesPerDay, p.bookMinutes);
    if (firstRare == 0) {
      for (uint8_t k = 0; k < s.beastCount; ++k) {
        if (isRareSpecies(s.beasts[k].species)) {
          firstRare = i + 1;
          firstRareRealm = s.realm;
        }
      }
    }
    if (s.realm != lastRealm) {
      lastRealm = s.realm;
      yvStart[s.realm] = yeuVuongOdds(s, MC);
    }
    // Fight the yêu thú while healthy.
    while (encounterCount(s) > 0 && s.wound <= 30) {
      Battle b;
      if (!startEncounter(s, 0, b)) break;
      uint16_t turns;
      const Outcome o = autoBattle(b, s, turns);
      ++encounters;
      won += o == Outcome::Won;
      lost += o == Outcome::Lost;
      fled += o == Outcome::Fled;
      captured += o == Outcome::Captured;
      BattleReward r;
      finishBattle(s, b, r);
    }
    while (canBreakthrough(s)) {
      const uint8_t into = static_cast<uint8_t>(s.realm + 1);
      BossTally& t = tally[into];
      if (!t.measured) {
        t.measured = true;
        yvEnd[s.realm] = yeuVuongOdds(s, MC);
        // The odds at full health, with and without the beast.
        State fresh = s;
        fresh.wound = 0;
        for (uint8_t k = 0; k < fresh.beastCount; ++k) {
          fresh.beasts[k].wound = 0;
          fresh.beasts[k].flags &= static_cast<uint8_t>(~BEAST_FAINTED);
        }
        // The lôi kiếp itself: before every third realm the tâm ma comes first and is
        // measured on its own.
        t.tamMa = tamMaDue(fresh);
        State lk = fresh;
        lk.tamMaDone = into;
        if (std::getenv("VQ_PACE_DEBUG")) {
          Battle d;
          startTribulation(lk, d);
          std::printf("lôi kiếp into %u: us hp %u cong %u thu %u toc %u, moves:", into, d.cultivator.stats.hp,
                      d.cultivator.stats.cong, d.cultivator.stats.thu, d.cultivator.stats.toc);
          for (uint8_t m = 0; m < d.moveCount; ++m) std::printf(" %u", d.moves[m].power);
          std::printf("; beast %u (hp %u cong %u, lv %u); boss hp %u cong %u thu %u toc %u\n", d.hasBeast ? 1 : 0,
                      d.beast.stats.hp, d.beast.stats.cong, s.beastCount ? s.beasts[0].level : 0, d.enemy.stats.hp,
                      d.enemy.stats.cong, d.enemy.stats.thu, d.enemy.stats.toc);
        }
        if (std::getenv("VQ_PACE_DEBUG") && t.tamMa) {
          Battle d;
          startTribulation(fresh, d);
          std::printf("tâm ma into %u: us hp %u cong %u thu %u toc %u, moves %u (first power %u), tâm ma hp %u cong %u thu %u toc %u\n",
                      into, d.cultivator.stats.hp, d.cultivator.stats.cong, d.cultivator.stats.thu, d.cultivator.stats.toc,
                      d.moveCount, d.moves[0].power, d.enemy.stats.hp, d.enemy.stats.cong, d.enemy.stats.thu,
                      d.enemy.stats.toc);
          for (const uint8_t dao : {0, 50, 100}) {
            State td = fresh;
            td.daoTam = dao;
            uint32_t w = 0, alone = 0;
            for (uint32_t k = 0; k < MC; ++k) {
              Battle b;
              uint16_t turns;
              startTribulation(td, b);
              b.rng = 0x1234567U + k * 7919U;
              if (autoBattle(b, td, turns) == Outcome::Won) ++w;
              startTribulation(td, b);
              b.rng = 0x7654321U + k * 104729U;
              b.hasBeast = false;
              if (autoBattle(b, td, turns) == Outcome::Won) ++alone;
            }
            std::printf("  dao tam %u (%u%%): won %u%%, alone %u%%\n", dao, tamMaPercent(td), w * 100U / MC,
                        alone * 100U / MC);
          }
          std::printf("  this reader's dao tam: %u\n", fresh.daoTam);
        }
        for (uint32_t k = 0; k < MC && t.tamMa; ++k) {
          Battle b;
          startTribulation(fresh, b);
          b.rng = 0x1234567U + k * 7919U;
          uint16_t turns;
          if (autoBattle(b, fresh, turns) == Outcome::Won) ++t.mcTamMaWins;
          startTribulation(fresh, b);
          b.rng = 0x7654321U + k * 104729U;
          b.hasBeast = false;
          if (autoBattle(b, fresh, turns) == Outcome::Won) ++t.mcTamMaNoBeast;
        }
        for (uint32_t k = 0; k < MC; ++k) {
          Battle b;
          startTribulation(lk, b);
          b.rng = 0x1234567U + k * 7919U;
          uint16_t turns;
          if (autoBattle(b, lk, turns) == Outcome::Won) {
            ++t.mcWins;
            t.mcTurns += turns;
            t.mcHpLeft += b.cultivator.hp * 100U / b.cultivator.stats.hp;
          }
          startTribulation(lk, b);
          b.rng = 0x7654321U + k * 104729U;
          b.hasBeast = false;
          if (autoBattle(b, lk, turns) == Outcome::Won) ++t.mcNoBeastWins;
        }
      }
      if (s.wound > 20) break;  // heal first: read on
      Battle b;
      if (!startTribulation(s, b)) break;
      uint16_t turns;
      const Outcome o = autoBattle(b, s, turns);
      ++t.tries;
      if (o == Outcome::Won) {
        ++t.wins;
        t.turns += turns;
        t.hpLeft += b.cultivator.hp * 100U / b.cultivator.stats.hp;
        t.day = i + 1;
      }
      BattleReward r;
      finishBattle(s, b, r);
      if (o != Outcome::Won) break;
    }
  }
  std::printf("%s, boss at %u%% of the next realm:\n\n", p.name, BOSS_PERCENT);
  std::printf("| Into       | day   | tries | win%% fresh | no beast | turns | HP left | tâm ma (alone) |\n");
  for (uint8_t r = 1; r < REALM_COUNT; ++r) {
    const BossTally& t = tally[r];
    const uint32_t w = t.mcWins > 0 ? t.mcWins : 1;
    char tamMa[24] = "-";
    if (t.tamMa) std::snprintf(tamMa, sizeof(tamMa), "%u%% (%u%%)", t.mcTamMaWins * 100U / MC, t.mcTamMaNoBeast * 100U / MC);
    std::printf("| %-10s | %5u | %5u | %9u%% | %7u%% | %5.1f | %6u%% | %14s |\n", realmName(r), t.day, t.tries,
                t.mcWins * 100U / MC, t.mcNoBeastWins * 100U / MC, static_cast<double>(t.mcTurns) / w, t.mcHpLeft / w,
                tamMa);
  }
  std::printf("\nYêu vương (%u%% of the next realm), win%% at full health:\n\n", YEU_VUONG_PERCENT);
  std::printf("| Realm      | entering | ready to break |\n");
  for (uint8_t r = 1; r < LAST_REALM; ++r) {
    std::printf("| %-10s | %7u%% | %13u%% |\n", realmName(r), yvStart[r], yvEnd[r]);
  }
  uint32_t rareHeld = 0;
  for (uint8_t k = 0; k < s.beastCount; ++k) rareHeld += isRareSpecies(s.beasts[k].species);
  std::printf("\nThú quý: first on day %u (%s), %u held at the end of the life\n", firstRare,
              firstRare ? realmName(firstRareRealm) : "-", rareHeld);
  std::printf("\nYêu thú: %u fights, %u won, %u lost, %u fled, %u contracted; linh thạch %u, beasts %u\n\n", encounters,
              won, lost, fled, captured, s.linhThach, s.beastCount);
}

// --- Trấn Yêu Tháp: "--tower" ---

// Before a climb the player sends the strongest beast able to fight as hộ pháp.
void strongestHoPhap(State& s) {
  int best = -1;
  for (uint8_t i = 0; i < s.beastCount; ++i) {
    if (!beastCanFight(s.beasts[i])) continue;
    if (best < 0 || beastStatPercent(s.beasts[i]) > beastStatPercent(s.beasts[best])) best = i;
  }
  if (best < 0 || s.hoPhap == best + 1) return;
  if ((s.beasts[best].flags & BEAST_CONTRACTED) == 0 && !contractBeast(s, static_cast<uint8_t>(best))) {
    for (uint8_t j = 0; j < s.beastCount; ++j) {
      if (j != best && (s.beasts[j].flags & BEAST_CONTRACTED) != 0 && sendToVien(s, j)) break;
    }
    if (!contractBeast(s, static_cast<uint8_t>(best))) return;
  }
  setHoPhap(s, static_cast<uint8_t>(best));
}

// Reads to Phi Thăng (`rebirths` lives first, chuyển thế at once), then on:
// yêu thú fought while healthy, the tower climbed while healthy and thể lực
// allows. Prints the record after some days at Phi Thăng.
void towerRun(const Profile& p, const uint8_t rebirths) {
  constexpr uint32_t MARKS[] = {7, 30, 60, 90, 180, 365};
  State s{};
  Reader reader;
  uint32_t atTop = 0, climbs = 0, wins = 0;
  size_t mark = 0;
  std::printf("  %-12s life %u", p.name, rebirths + 1U);
  for (uint32_t i = 0; i < MAX_DAYS && mark < sizeof(MARKS) / sizeof(MARKS[0]); ++i) {
    const uint32_t day = START_DAY + i;
    if (!(p.skipSunday && day % 7 == 3)) reader.readDay(s, day, p.minutesPerDay, p.bookMinutes);
    if (useItems) tendFormations(s, false);
    while (encounterCount(s) > 0 && s.wound <= 30) {
      Battle b;
      if (!startEncounter(s, 0, b)) break;
      uint16_t turns;
      autoBattle(b, s, turns);
      BattleReward r;
      finishBattle(s, b, r);
    }
    while (canBreakthrough(s)) {
      if (s.wound > 20) break;
      Battle b;
      if (!startTribulation(s, b)) break;
      uint16_t turns;
      const Outcome o = autoBattle(b, s, turns);
      BattleReward r;
      finishBattle(s, b, r);
      if (o != Outcome::Won) break;
    }
    if (s.realm < LAST_REALM) continue;
    if (s.lives < rebirths) {
      chuyenThe(s);
      continue;
    }
    ++atTop;
    while (towerBlock(s) == TowerBlock::None && s.wound <= 30) {
      strongestHoPhap(s);
      Battle b;
      if (!startTowerFloor(s, b)) break;
      uint16_t turns;
      ++climbs;
      wins += autoBattle(b, s, turns) == Outcome::Won;
      BattleReward r;
      finishBattle(s, b, r);
    }
    while (mark < sizeof(MARKS) / sizeof(MARKS[0]) && atTop >= MARKS[mark]) {
      std::printf(" | %3u", s.towerBest);
      ++mark;
    }
  }
  std::printf(" | %u climbs, %u%% won\n", climbs, climbs ? wins * 100U / climbs : 0U);
}

// --- Economy (Tông môn proposal): "--economy" ---
// Linh thạch in and out over one life: the yêu thú fought, every cơ duyên
// opened, the bí cảnh walked to the end (nearest fog tile first, the yêu vương
// last), the tribulations as in --battle, and a better lò đan bought as soon as
// it can be. Nothing else is bought: the rest is what a Tông môn sink must take.

enum Source : uint8_t { SRC_ENCOUNTER, SRC_BI_CANH_FIGHT, SRC_CHEST, SRC_YEU_VUONG, SRC_CO_DUYEN, SRC_COUNT };
const char* const SOURCE_NAMES[SRC_COUNT] = {"yêu thú", "bc fight", "bc chest", "yêu vương", "cơ duyên"};

struct RealmMoney {
  uint32_t days = 0;
  uint32_t in[SRC_COUNT] = {};
  uint32_t spent = 0;
  uint32_t held = 0;  // at the end of the realm
  uint32_t yeuVuong = 0, chests = 0, fights = 0;
  uint32_t steps = 0, restDays = 0, noTheLuc = 0, hurt = 0;
  uint32_t sectSpent = 0, congHien = 0;  // tông môn: linh thạch on quest items, cống hiến earned
  uint32_t formationSpent = 0;            // trận pháp bought
};

// The tông môn as a player who finishes the board: the Collect quest bought
// when the drops fall short, the drops donated, and with `donor` linh thạch
// above a reserve turned into Hạ phẩm items to donate up to the weekly limit.
constexpr uint32_t DONOR_RESERVE = 500;
void tendSect(State& s, const uint32_t day, const bool donor, RealmMoney& m) {
  if (canJoinSect(s)) {
    joinSect(s);
    refreshQuests(s, day);
  }
  if (!inSect(s)) return;
  const uint32_t before = s.linhThach;
  const uint32_t earned = s.congHienTotal;
  Quest& q = s.quests[2];
  if (q.kind == static_cast<uint8_t>(QuestKind::Collect) && !questDone(q)) {
    while (questItemCount(s, q.arg) < q.target && buyQuestItem(s, q.arg)) {
    }
    submitQuest(s, 2);
  }
  for (uint8_t item = 0; item < QUEST_ITEM_COUNT && donateLeft(s) > 0; ++item) {
    // Keep what this week's Collect quest still needs.
    const uint8_t keep = !questDone(q) && q.arg == item ? static_cast<uint8_t>(q.target) : 0;
    while (questItemCount(s, item) > keep && donateLeft(s) > 0) donateQuestItem(s, item);
  }
  while (donor && donateLeft(s) > 0 && s.linhThach >= DONOR_RESERVE + questItemPrice(0) && buyQuestItem(s, 0)) {
    donateQuestItem(s, 0);
  }
  m.sectSpent += before > s.linhThach ? before - s.linhThach : 0;
  m.congHien += s.congHienTotal - earned;
  // Tàng Kinh Các: the lowest tầng first, of the element with the strongest root (so it works).
  // VQ_BI_TICH_MASK=<bits> limits it to those bí tịch (bit = index), to weigh each one.
  static const char* maskText = std::getenv("VQ_BI_TICH_MASK");
  static const uint32_t mask = maskText != nullptr ? static_cast<uint32_t>(std::strtoul(maskText, nullptr, 0)) : 0x7FFFU;
  for (;;) {
    int pick = -1;
    for (uint8_t i = 0; i < BI_TICH_COUNT; ++i) {
      if ((mask & (1U << i)) == 0 || !canLearnBiTich(s, i)) continue;
      if (pick < 0 || biTichTang(i) < biTichTang(static_cast<uint8_t>(pick)) ||
          (biTichTang(i) == biTichTang(static_cast<uint8_t>(pick)) &&
           s.rootLinhKhi[static_cast<uint8_t>(biTichElement(i))] >
               s.rootLinhKhi[static_cast<uint8_t>(biTichElement(static_cast<uint8_t>(pick)))])) {
        pick = i;
      }
    }
    if (pick < 0 || !learnBiTich(s, static_cast<uint8_t>(pick))) break;
  }
}

uint8_t biTichCount(const State& s, const bool activeOnly) {
  uint8_t n = 0;
  for (uint8_t i = 0; i < BI_TICH_COUNT; ++i) {
    if (activeOnly ? biTichActive(s, biTichElement(i), biTichTang(i)) : biTichLearned(s, i)) ++n;
  }
  return n;
}

bool neighbourTile(const uint8_t index, const uint8_t d, uint8_t& out) {
  int r = index / BI_CANH_COLS, c = index % BI_CANH_COLS;
  r += d == 2 ? 1 : d == 0 ? -1 : 0;
  c += d == 1 ? 1 : d == 3 ? -1 : 0;
  if (r < 0 || c < 0 || r >= BI_CANH_ROWS || c >= BI_CANH_COLS) return false;
  out = static_cast<uint8_t>(r * BI_CANH_COLS + c);
  return true;
}

// The first step towards the nearest unvisited tile (the yêu vương only when
// nothing else is left), over visited tiles; -1 when none.
int nextDirection(const State& s) {
  constexpr uint8_t BOSS = BI_CANH_TILES - 1;
  for (int allowBoss = 0; allowBoss < 2; ++allowBoss) {
    int first[BI_CANH_TILES];
    bool seen[BI_CANH_TILES] = {};
    uint8_t queue[BI_CANH_TILES];
    uint8_t head = 0, tail = 0;
    queue[tail++] = s.biCanhPos;
    seen[s.biCanhPos] = true;
    first[s.biCanhPos] = -1;
    while (head < tail) {
      const uint8_t at = queue[head++];
      for (uint8_t d = 0; d < 4; ++d) {
        uint8_t n = 0;
        if (!neighbourTile(at, d, n) || seen[n]) continue;
        seen[n] = true;
        first[n] = at == s.biCanhPos ? d : first[at];
        if (!tileVisited(s, n)) {
          if (n != BOSS || allowBoss) return first[n];
          continue;
        }
        queue[tail++] = n;
      }
    }
  }
  return -1;
}

void economyRun(const Profile& p, const bool donor) {
  State s{};
  // VQ_SEED=<n> starts the game's dice elsewhere, to average over runs.
  if (const char* seed = std::getenv("VQ_SEED")) s.rng = static_cast<uint32_t>(std::strtoul(seed, nullptr, 0)) | 1U;
  Reader reader;
  RealmMoney money[REALM_COUNT] = {};
  uint8_t nextMap = 0;
  for (uint32_t i = 0; i < MAX_DAYS && s.realm < LAST_REALM; ++i) {
    const uint32_t day = START_DAY + i;
    ++money[s.realm].days;
    if (!(p.skipSunday && day % 7 == 3)) reader.readDay(s, day, p.minutesPerDay, p.bookMinutes);
    // The tribulations, as in --battle, first: a reader breaks through before wandering off.
    while (canBreakthrough(s) && s.wound <= 20) {
      Battle b;
      if (!startTribulation(s, b)) break;
      uint16_t turns;
      const Outcome o = autoBattle(b, s, turns);
      BattleReward r;
      finishBattle(s, b, r);
      if (o != Outcome::Won) break;
      if (s.realm != 0 && money[s.realm - 1].held == 0) money[s.realm - 1].held = s.linhThach;
    }
    // Wounded and ready to break through: rest (read on) instead of fighting.
    const bool resting = canBreakthrough(s);
    money[s.realm].restDays += resting;
    RealmMoney& m = money[s.realm];
    uint32_t before = s.linhThach;
    CoDuyenReward cd;
    if (claimCoDuyen(s, cd)) m.in[SRC_CO_DUYEN] += s.linhThach - before;
    while (!resting && encounterCount(s) > 0 && s.wound <= 30) {
      Battle b;
      if (!startEncounter(s, 0, b)) break;
      uint16_t turns;
      autoBattle(b, s, turns);
      BattleReward r;
      before = s.linhThach;
      finishBattle(s, b, r);
      m.in[SRC_ENCOUNTER] += s.linhThach - before;
    }
    // The bí cảnh, while there is thể lực and the cultivator is healthy.
    for (uint16_t guard = 0; !resting && biCanhOpen(s) && guard < 200 && s.wound <= 30; ++guard) {
      if (!inBiCanh(s)) {
        enterBiCanh(s, static_cast<Element>(nextMap));
        nextMap = static_cast<uint8_t>((nextMap + 1) % ELEMENT_COUNT);
      }
      const int d = nextDirection(s);
      if (d < 0) {
        abandonBiCanh(s);
        continue;
      }
      before = s.linhThach;
      const StepOutcome o = stepBiCanh(s, static_cast<Direction>(d));
      if (o.result == StepResult::NoTheLuc || o.result == StepResult::Blocked) {
        m.noTheLuc += o.result == StepResult::NoTheLuc;
        break;
      }
      ++m.steps;
      if (o.result == StepResult::Moved) {
        if (o.firstVisit && o.tile == Tile::Chest) {
          m.in[SRC_CHEST] += s.linhThach - before;
          ++m.chests;
        }
        continue;
      }
      Battle b;
      const bool boss = o.result == StepResult::Boss;
      if (!(boss ? startYeuVuong(s, b) : startBiCanhFight(s, o.target, b))) break;
      uint16_t turns;
      const Outcome out = autoBattle(b, s, turns);
      BattleReward r;
      before = s.linhThach;
      finishBattle(s, b, r);
      m.in[boss ? SRC_YEU_VUONG : SRC_BI_CANH_FIGHT] += s.linhThach - before;
      if (out == Outcome::Won || out == Outcome::Captured) (boss ? m.yeuVuong : m.fights) += 1;
      if (out == Outcome::Lost || out == Outcome::Fled) break;  // heal first
    }
    if (biCanhOpen(s) && !resting && s.wound > 30) ++m.hurt;
    tendSect(s, day, donor, m);
    // A better lò đan.
    for (uint8_t lo = static_cast<uint8_t>(s.loDan + 1); lo < LO_DAN_COUNT; ++lo) {
      if (canBuyLoDan(s, lo)) {
        m.spent += LO_DAN_PRICE[lo];
        buyLoDan(s, lo);
      }
    }
    m.formationSpent += tendFormations(s, true);
  }
  if (s.realm == LAST_REALM) money[LAST_REALM].held = s.linhThach;
  std::printf("%s%s: linh thạch per day spent in each realm, by source\n\n", p.name, donor ? ", donating" : "");
  std::printf("| Realm      | days |");
  for (const char* n : SOURCE_NAMES) std::printf(" %9s |", n);
  std::printf(" total/day | sect/day | ch/week | lò bought | held after | yv | chests | steps | rest d | no tl d | hurt d |\n");
  uint32_t allIn = 0, allDays = 0, formationSpent = 0;
  for (uint8_t r = 0; r < REALM_COUNT; ++r) {
    const RealmMoney& m = money[r];
    if (m.days == 0) continue;
    uint32_t total = 0;
    std::printf("| %-10s | %4u |", realmName(r), m.days);
    for (const uint32_t v : m.in) {
      std::printf(" %9.1f |", static_cast<double>(v) / m.days);
      total += v;
    }
    allIn += total;
    formationSpent += m.formationSpent;
    allDays += m.days;
    std::printf(" %9.1f | %8.1f | %7.0f | %9u | %10u | %2u | %6u | %5u | %6u | %7u | %6u |\n",
                static_cast<double>(total) / m.days, static_cast<double>(m.sectSpent) / m.days,
                m.congHien * 7.0 / m.days, m.spent, m.held, m.yeuVuong, m.chests, m.steps, m.restDays, m.noTheLuc,
                m.hurt);
  }
  std::printf(
      "\nWhole life: %u linh thạch in %u days, %.1f a day; held at the end %u; sect rank %u, cống hiến %u;"
      " bí tịch %u learned, %u working; trận pháp %u/%u/%u for %u\n\n",
      allIn, allDays, static_cast<double>(allIn) / allDays, s.linhThach, s.sectRank, s.congHienTotal,
      biTichCount(s, false), biTichCount(s, true), s.formations[0], s.formations[1], s.formations[2],
      formationSpent);
}

}  // namespace

// --- Đệ tử: "--disciples" ---

// From the first day the realm allows a disciple, 180 days: every one asking is
// taken and sent on `errand`; `guide` gives one a Tụ Khí Đan each day.
void discipleRun(const Profile& p, const Errand errand, const bool guide) {
  State s{};
  Reader reader;
  uint32_t start = 0;
  uint32_t taken[DISCIPLE_SLOTS] = {};  // day each slot's disciple came
  uint32_t graduations = 0;
  uint32_t graduateDays = 0;
  uint32_t herbs = 0, yeuDan = 0, stones = 0, items = 0, returns = 0;
  for (uint32_t i = 0; i < MAX_DAYS; ++i) {
    const uint32_t day = START_DAY + i;
    reader.readDay(s, day, p.minutesPerDay, p.bookMinutes);
    if (useItems) tendFormations(s, false);
    while (advance(s)) {
    }
    if (canJoinSect(s)) joinSect(s);
    if (start == 0 && discipleSlots(s) > 0) start = i + 1;
    if (start == 0) continue;
    // Graduations: the slots that emptied (nobody is dismissed here), before a new one takes the slot.
    const auto countGraduations = [&]() {
      for (uint8_t k = 0; k < DISCIPLE_SLOTS; ++k) {
        if (taken[k] != 0 && !discipleActive(s, k)) {
          ++graduations;
          graduateDays += i + 1 - taken[k];
          taken[k] = 0;
        }
      }
    };
    countGraduations();
    if (candidateWaits(s)) {
      bool before[DISCIPLE_SLOTS];
      for (uint8_t k = 0; k < DISCIPLE_SLOTS; ++k) before[k] = discipleActive(s, k);
      acceptCandidate(s);
      for (uint8_t k = 0; k < DISCIPLE_SLOTS; ++k) {
        if (before[k] || !discipleActive(s, k)) continue;
        setErrand(s, k, errand);
        taken[k] = i + 1;
      }
    }
    if (guide) {
      if (s.pills[static_cast<uint8_t>(Pill::TuKhi)] == 0) s.pills[static_cast<uint8_t>(Pill::TuKhi)] = 1;
      for (uint8_t k = 0; k < DISCIPLE_SLOTS && !guideDisciple(s, k, day); ++k) {
      }
    }
    countGraduations();
    const DiscipleNews& n = s.discipleNews;
    herbs += n.herbs;
    yeuDan += n.yeuDan;
    stones += n.linhThach;
    items += n.items;
    returns += n.returns;
    clearDiscipleNews(s);
    if (i + 1 - start >= 180) break;
  }
  static const char* const ERRANDS[ERRAND_COUNT] = {"hai thuoc", "san yeu", "khai khoang", "be quan"};
  std::printf("| %-11s | %-11s | %-5s | %3u | %5.1f | %3u | %5.1f | %5.1f | %5.1f | %5.1f |\n", p.name,
              ERRANDS[static_cast<uint8_t>(errand)], guide ? "yes" : "no", start,
              graduations ? static_cast<double>(graduateDays) / graduations : 0.0, graduations, returns / 180.0,
              herbs / 180.0, (yeuDan + items) / 180.0, stones / 180.0);
}

int main(int argc, char** argv) {
  if (argc > 1 && std::string(argv[argc - 1]) == "--no-items") {
    useItems = false;
    --argc;
  }
  if (argc > 1 && std::string(argv[1]) == "--economy") {
    for (const bool donor : {false, true}) {
      economyRun({"30 min/day", 30, AVERAGE_BOOK_MINUTES, false}, donor);
      economyRun({"60 min/day", 60, AVERAGE_BOOK_MINUTES, false}, donor);
      economyRun({"120 min/day", 120, AVERAGE_BOOK_MINUTES, false}, donor);
    }
    return 0;
  }
  if (argc > 1 && std::string(argv[1]) == "--tower") {
    std::printf("Trấn Yêu Tháp record after days at Phi Thăng: 7 | 30 | 60 | 90 | 180 | 365\n");
    for (const uint8_t rebirths : {0, 2}) {
      towerRun({"30 min/day", 30, AVERAGE_BOOK_MINUTES, false}, rebirths);
      towerRun({"60 min/day", 60, AVERAGE_BOOK_MINUTES, false}, rebirths);
      towerRun({"120 min/day", 120, AVERAGE_BOOK_MINUTES, false}, rebirths);
    }
    return 0;
  }
  if (argc > 1 && std::string(argv[1]) == "--disciples") {
    std::printf("Đệ tử, 180 days from the first slot (Nguyên Anh), every candidate taken\n\n");
    std::printf("| Reader      | Errand      | Guide | Day | Days to graduate | Graduated | Returns/day | Herbs/day |"
                " Yêu đan+items/day | Linh thạch/day |\n");
    for (const uint16_t minutes : {30, 60, 120}) {
      char name[24];
      std::snprintf(name, sizeof(name), "%u min/day", static_cast<unsigned>(minutes));
      const Profile p{name, minutes, AVERAGE_BOOK_MINUTES, false};
      discipleRun(p, Errand::HaiThuoc, false);
      discipleRun(p, Errand::KhaiKhoang, false);
      discipleRun(p, Errand::BeQuan, false);
      discipleRun(p, Errand::HaiThuoc, true);
    }
    return 0;
  }
  if (argc > 1 && std::string(argv[1]) == "--battle") {
    battleRun({"60 min/day", 60, AVERAGE_BOOK_MINUTES, false});
    battleRun({"30 min/day", 30, AVERAGE_BOOK_MINUTES, false});
    return 0;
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
