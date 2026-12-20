#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenBattle.h"

#include <algorithm>
#include <cstdio>

#include "VanQuyenBiCanh.h"
#include "VanQuyenFormation.h"
#include "VanQuyenSect.h"
#include "VanQuyenTower.h"

namespace vanquyen {

namespace {

// GAME.md "Chỉ số tu sĩ" (about +55% a realm), Phi Thăng carried on at the same rate.
constexpr Stats REALM_STATS[REALM_COUNT] = {
    {120, 20, 14, 10},    {186, 31, 22, 12},    {288, 48, 34, 14},    {447, 74, 52, 16},    {693, 115, 81, 18},
    {1074, 179, 125, 20}, {1664, 277, 194, 22}, {2579, 430, 301, 24}, {3998, 666, 466, 26}, {6197, 1032, 722, 28},
};

// Ngũ hành, in Element order (Kim, Mộc, Thủy, Hỏa, Thổ): what each overcomes and feeds.
constexpr uint8_t OVERCOMES[ELEMENT_COUNT] = {1, 4, 3, 0, 2};  // Kim>Mộc, Mộc>Thổ, Thủy>Hỏa, Hỏa>Kim, Thổ>Thủy
constexpr uint8_t FEEDS[ELEMENT_COUNT] = {2, 3, 1, 4, 0};      // Kim>Thủy, Mộc>Hỏa, Thủy>Mộc, Hỏa>Thổ, Thổ>Kim

constexpr const char* MOVE_PREFIX[ELEMENT_COUNT] = {"Canh Kim", "Thanh Mộc", "Huyền Thủy", "Liệt Hỏa", "Hậu Thổ"};
constexpr const char* MOVE_KIND[4] = {"Quyết", "Kinh", "Pháp", "Công"};

uint8_t idx(const Element e) {
  const auto v = static_cast<uint8_t>(e);
  return v < ELEMENT_COUNT ? v : 0;
}

uint32_t scale(const uint32_t value, const uint32_t percent) {
  return static_cast<uint32_t>(static_cast<uint64_t>(value) * percent / 100U);
}

Stats scaled(const Stats& s, const uint32_t percent) {
  return {std::max<uint32_t>(1, scale(s.hp, percent)), std::max<uint32_t>(1, scale(s.cong, percent)),
          std::max<uint32_t>(1, scale(s.thu, percent)), std::max<uint32_t>(1, scale(s.toc, percent))};
}

uint32_t rand32(Battle& b) {
  uint32_t x = b.rng != 0 ? b.rng : 0x9E3779B9U;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  b.rng = x;
  return x;
}

uint32_t hpLeft(const Stats& s, const uint8_t wound) {
  return wound >= 100 ? 0 : std::max<uint32_t>(1, scale(s.hp, 100U - wound));
}

// Percent of HP lost, rounded up so a scratch never reads as full health.
uint8_t woundOf(const Fighter& f) {
  if (f.stats.hp == 0 || f.hp >= f.stats.hp) return 0;
  const uint64_t lost = static_cast<uint64_t>(f.stats.hp - f.hp) * 100U;
  return static_cast<uint8_t>(std::min<uint64_t>(100, (lost + f.stats.hp - 1) / f.stats.hp));
}

uint32_t damage(Battle& b, const uint32_t power, const Fighter& attacker, const Element element, const bool hasElement,
                const Fighter& defender, uint16_t* percentOut = nullptr) {
  const uint16_t percent = elementPercent(element, hasElement, defender.element, defender.hasElement);
  if (percentOut != nullptr) *percentOut = percent;
  const uint64_t atk = attacker.stats.cong;
  const uint64_t def = defender.stats.thu;
  // uy lực × Công/(Công+Thủ) × Công × DAMAGE_PER_MILLE/1000: it grows with Công as HP grows,
  // so every realm's fights take about as many turns.
  uint64_t d = static_cast<uint64_t>(power) * atk * atk * DAMAGE_PER_MILLE / ((atk + def) * 1000U);
  d = d * percent / 100U;
  const bool trial = b.kind == BattleKind::Tribulation || b.kind == BattleKind::TamMa;
  const uint32_t spread = trial ? TRIAL_DAMAGE_SPREAD_PERCENT : DAMAGE_SPREAD_PERCENT;
  d = d * (100U - spread + rand32(b) % (2U * spread + 1U)) / 100U;
  return static_cast<uint32_t>(std::max<uint64_t>(1, d));
}

void hit(Fighter& f, const uint32_t amount) { f.hp = amount >= f.hp ? 0 : f.hp - amount; }

void loadMoves(const State& state, Battle& b) {
  // The four công pháp with the highest tầng whose linh căn is enough, then Quyền cước.
  const CongPhap* picked[4] = {};
  uint8_t count = 0;
  for (const CongPhap& c : state.congPhap) {
    if (c.bookHash == 0 || c.tang == 0 || !congPhapMoveReady(state, c.bookHash, c.tang)) continue;
    uint8_t at = count < 4 ? count : 4;
    while (at > 0 && picked[at - 1]->tang < c.tang) {
      if (at < 4) picked[at] = picked[at - 1];
      --at;
    }
    if (at < 4) {
      picked[at] = &c;
      if (count < 4) ++count;
    }
  }
  b.moveCount = 0;
  for (uint8_t i = 0; i < count; ++i) {
    Move m;
    m.bookHash = picked[i]->bookHash;
    m.tang = picked[i]->tang;
    m.power = static_cast<uint8_t>(40 + 6 * m.tang);
    m.element = elementForHash(m.bookHash);
    m.hasElement = true;
    b.moves[b.moveCount++] = m;
  }
  // Quyền cước, or in its place the bí tịch move: of the active tầng-1
  // elements, the one the enemy fears most, ties to the strongest linh căn;
  // never one the enemy overcomes (it would hit softer than Quyền cước).
  Move last;
  int bestPercent = 99;
  for (uint8_t e = 0; e < ELEMENT_COUNT; ++e) {
    const auto element = static_cast<Element>(e);
    if (!biTichActive(state, element, 1)) continue;
    const int percent = elementPercent(element, true, b.enemy.element, b.enemy.hasElement);
    if (percent > bestPercent || (percent == bestPercent && state.rootLinhKhi[e] > state.rootLinhKhi[idx(last.element)])) {
      bestPercent = percent;
      last = Move{};
      last.biTich = static_cast<uint8_t>(biTichIndex(element, 1) + 1);
      last.power = BI_TICH_MOVE_POWER;
      last.element = element;
      last.hasElement = true;
    }
  }
  b.moves[b.moveCount++] = last;
  // The Hỏa bí tịch of tầng 2 and 3.
  if (biTichActive(state, Element::Hoa, 2)) b.hopKichRest = HOP_KICH_WAIT - 1;
  b.hoaPower = biTichActive(state, Element::Hoa, 3);
}

void setBeast(const State& state, Battle& b) {
  const int i = battleBeast(state);
  b.hasBeast = i >= 0;
  if (!b.hasBeast) return;
  const Beast& beast = state.beasts[i];
  b.beastIndex = static_cast<uint8_t>(i);
  b.beast.stats = beastStats(state, beast);
  b.beast.hp = hpLeft(b.beast.stats, beast.wound);
  b.beast.element = speciesElement(beast.species);
  b.beast.hasElement = true;
}

// Jobs of the contracted beasts that change a fight.
void setJobs(const State& state, Battle& b) {
  b.captureBonus = hasJob(state, THANH_LONG) ? THANH_LONG_CAPTURE_PERCENT : 0;
  b.guardQuarter = hasJob(state, HUYEN_VU);
  b.wardPercent = HO_SON_PERCENT[formationActive(state, Formation::HoSon)];
}

void setCultivator(const State& state, Battle& b) {
  b.cultivator.stats = cultivatorStats(state);
  b.cultivator.hp = hpLeft(b.cultivator.stats, state.wound);
  b.cultivator.hasElement = false;
}

}  // namespace

Stats realmStats(const uint8_t realm, const uint8_t subStage) {
  const uint8_t r = realm > LAST_REALM ? LAST_REALM : realm;
  if (r == LAST_REALM) return REALM_STATS[r];
  const Stats& a = REALM_STATS[r];
  const Stats& b = REALM_STATS[r + 1];
  const uint32_t stages = realmInfo(r).subStages;
  const uint32_t s = subStage < stages ? subStage : stages - 1;
  return {a.hp + (b.hp - a.hp) * s / stages, a.cong + (b.cong - a.cong) * s / stages,
          a.thu + (b.thu - a.thu) * s / stages, a.toc + (b.toc - a.toc) * s / stages};
}

uint32_t cultivatorHp(const State& state) { return hpLeft(cultivatorStats(state), state.wound); }

uint32_t beastHp(const State& state, const Beast& beast) { return hpLeft(beastStats(state, beast), beast.wound); }

Stats cultivatorStats(const State& state) {
  Stats s = realmStats(state.realm, subStage(state));
  uint32_t hp = 100, cong = 100, thu = 100, toc = 100;
  for (uint8_t slot = 0; slot < PHAP_BAO_SLOTS; ++slot) {
    if (state.equipped[slot] == 0) continue;
    const CombatBonus bonus = phapBaoCombat(static_cast<uint8_t>(state.equipped[slot] - 1));
    hp += bonus.hp;
    cong += bonus.cong;
    thu += bonus.thu;
    toc += bonus.toc;
  }
  return {scale(s.hp, hp), scale(s.cong, cong), scale(s.thu, thu), scale(s.toc, toc)};
}

uint8_t beastStatPercent(const Beast& beast) {
  const uint32_t p = 40U + 6U * beast.level / 10U + 5U * (beast.grade < GRADE_COUNT ? beast.grade : 0);
  return static_cast<uint8_t>(std::min<uint32_t>(100, p));
}

Stats beastStats(const State& state, const Beast& beast) {
  return scaled(realmStats(state.realm, subStage(state)), beastStatPercent(beast));
}

uint16_t elementPercent(const Element attack, const bool attackHasElement, const Element defend,
                        const bool defendHasElement) {
  if (!attackHasElement || !defendHasElement) return 100;
  if (OVERCOMES[idx(attack)] == idx(defend)) return 200;
  if (OVERCOMES[idx(defend)] == idx(attack)) return 50;
  return 100;
}

bool elementsAllied(const Element a, const Element b) {
  return a == b || FEEDS[idx(a)] == idx(b) || FEEDS[idx(b)] == idx(a);
}

void moveName(const Move& move, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  if (move.biTich != 0) {
    std::snprintf(out, outSize, "%s", biTichName(static_cast<uint8_t>(move.biTich - 1)));
    return;
  }
  if (move.bookHash == 0) {
    std::snprintf(out, outSize, "Quyền cước");
    return;
  }
  std::snprintf(out, outSize, "%s %s", MOVE_PREFIX[idx(move.element)], MOVE_KIND[(move.bookHash / 5U) % 4U]);
}

int battleBeast(const State& state) {
  if (state.hoPhap != 0 && state.hoPhap <= state.beastCount && beastCanFight(state.beasts[state.hoPhap - 1])) {
    return state.hoPhap - 1;
  }
  for (uint8_t i = 0; i < state.beastCount; ++i) {
    if (beastCanFight(state.beasts[i])) return i;
  }
  return -1;
}

void prepareBattle(const State& state, Battle& out) {
  setJobs(state, out);
  setCultivator(state, out);
  setBeast(state, out);
}

void loadBattleMoves(const State& state, Battle& out) { loadMoves(state, out); }

bool startEncounter(const State& state, const uint8_t slot, Battle& out) {
  if (slot >= ENCOUNTER_MAX || state.encounters[slot].species == 0 || !cultivatorCanFight(state)) return false;
  Battle b;
  b.kind = BattleKind::Encounter;
  b.encounterSlot = slot;
  b.enemySpecies = static_cast<uint8_t>(state.encounters[slot].species - 1);
  b.enemyGrade = state.encounters[slot].grade < GRADE_COUNT ? state.encounters[slot].grade : 0;
  setJobs(state, b);
  setCultivator(state, b);
  setBeast(state, b);
  b.enemy.stats = scaled(realmStats(state.realm, subStage(state)), ENEMY_PERCENT[b.enemyGrade]);
  b.enemy.hp = b.enemy.stats.hp;
  b.enemy.element = speciesElement(b.enemySpecies);
  b.enemy.hasElement = true;
  loadMoves(state, b);
  b.rng = (state.rng ^ (state.lifetimeMinutes * 2654435761U) ^ (slot + 1U)) | 1U;
  out = b;
  return true;
}

bool startTribulation(const State& state, Battle& out) {
  if (!canBreakthrough(state) || !cultivatorCanFight(state)) return false;
  Battle b;
  const bool tamMa = tamMaDue(state);
  b.kind = tamMa ? BattleKind::TamMa : BattleKind::Tribulation;
  setJobs(state, b);
  setCultivator(state, b);
  setBeast(state, b);
  b.enemy.stats = tamMa ? scaled(cultivatorStats(state), tamMaPercent(state))
                        : scaled(realmStats(static_cast<uint8_t>(state.realm + 1), 0),
                                 BOSS_PERCENT[state.realm + 1 < REALM_COUNT ? state.realm + 1 : LAST_REALM]);
  b.enemy.hp = b.enemy.stats.hp;
  b.enemy.hasElement = false;
  loadMoves(state, b);
  b.rng = (state.rng ^ (state.lifetimeMinutes * 2246822519U) ^ state.trialDays) | 1U;
  out = b;
  return true;
}

bool startBiCanhFight(const State& state, const uint8_t tile, Battle& out) {
  if (!inBiCanh(state) || tile >= BI_CANH_TILES || tileVisited(state, tile) ||
      biCanhTile(state, tile) != Tile::YeuThu || !cultivatorCanFight(state)) {
    return false;
  }
  Battle b;
  b.kind = BattleKind::BiCanh;
  b.tile = tile;
  Grade grade = Grade::Pham;
  tileYeuThu(state, tile, b.enemySpecies, grade);
  b.enemyGrade = static_cast<uint8_t>(grade);
  setJobs(state, b);
  setCultivator(state, b);
  setBeast(state, b);
  b.enemy.stats = scaled(realmStats(state.realm, subStage(state)), ENEMY_PERCENT[b.enemyGrade]);
  b.enemy.hp = b.enemy.stats.hp;
  b.enemy.element = speciesElement(b.enemySpecies);
  b.enemy.hasElement = true;
  loadMoves(state, b);
  b.rng = (state.rng ^ (state.lifetimeMinutes * 2654435761U) ^ (tile * 40503U)) | 1U;
  out = b;
  return true;
}

bool startYeuVuong(const State& state, Battle& out) {
  if (!inBiCanh(state) || !cultivatorCanFight(state)) return false;
  Battle b;
  b.kind = BattleKind::YeuVuong;
  b.tile = BI_CANH_TILES - 1;
  b.enemySpecies = static_cast<uint8_t>(biCanhElement(state));
  setJobs(state, b);
  setCultivator(state, b);
  setBeast(state, b);
  const uint8_t next = state.realm < LAST_REALM ? static_cast<uint8_t>(state.realm + 1) : LAST_REALM;
  b.enemy.stats = scaled(realmStats(next, 0), YEU_VUONG_PERCENT);
  b.enemy.hp = b.enemy.stats.hp;
  b.enemy.element = biCanhElement(state);
  b.enemy.hasElement = true;
  loadMoves(state, b);
  b.rng = (state.rng ^ (state.lifetimeMinutes * 2246822519U) ^ state.biCanhSeed) | 1U;
  out = b;
  return true;
}

bool beastAlive(const Battle& battle) { return battle.hasBeast && battle.beast.hp > 0; }

bool hopKichReady(const Battle& battle, const uint8_t move) {
  if (!beastAlive(battle) || battle.hopKichWait > 0 || move >= battle.moveCount) return false;
  const Move& m = battle.moves[move];
  return m.hasElement && elementsAllied(battle.beast.element, m.element);
}

uint8_t captureChance(const Battle& battle) {
  const int chance = CAPTURE_BASE_PERCENT + battle.captureBonus - CAPTURE_GRADE_PENALTY * battle.enemyGrade;
  return static_cast<uint8_t>(std::max(5, chance));
}

bool captureAllowed(const State& state, const Battle& battle) {
  return (battle.kind == BattleKind::Encounter || battle.kind == BattleKind::BiCanh) &&
         battle.outcome == Outcome::Ongoing && roomForBeast(state) &&
         battle.enemy.hp * 100U <= static_cast<uint64_t>(battle.enemy.stats.hp) * CAPTURE_BELOW_PERCENT;
}

void playTurn(Battle& b, const State& state, uint8_t move, Command command) {
  if (b.outcome != Outcome::Ongoing) return;
  b.log = TurnLog{};
  if (move >= b.moveCount) move = static_cast<uint8_t>(b.moveCount - 1);
  if (!beastAlive(b)) command = Command::TroCong;  // nothing happens without a beast
  if (command == Command::HopKich && !hopKichReady(b, move)) command = Command::TroCong;
  if (command == Command::ThuPhuc && !captureAllowed(state, b)) command = Command::TroCong;
  ++b.turn;
  const auto trap = static_cast<TowerTrap>(b.towerTrap);

  const auto playerActs = [&]() {
    if (command == Command::ThuPhuc) {
      b.log.captureTried = true;
      if (rand32(b) % 100U < captureChance(b)) b.outcome = Outcome::Captured;
      return;
    }
    const Move& m = b.moves[move];
    uint32_t dealt = damage(b, m.power, b.cultivator, m.element, m.hasElement, b.enemy, &b.log.movePercent);
    if (b.hoaPower && m.hasElement && m.element == Element::Hoa) dealt = scale(dealt, BI_TICH_HOA_PERCENT);
    const auto beastHit = [&]() {
      const uint32_t d = damage(b, BEAST_POWER, b.beast, b.beast.element, true, b.enemy);
      return trap == TowerTrap::HuyenBang ? std::max<uint32_t>(1, scale(d, HUYEN_BANG_BEAST_PERCENT)) : d;
    };
    if (command == Command::HopKich) {
      const uint32_t joint = dealt + beastHit();
      dealt = scale(joint, HOP_KICH_PERCENT);
      b.log.hopKich = true;
      b.hopKichWait = b.hopKichRest;
    } else if (command == Command::TroCong && beastAlive(b)) {
      b.log.beastDamage = beastHit();
      hit(b.enemy, b.log.beastDamage);
    }
    b.log.cultivatorDamage = dealt;
    hit(b.enemy, dealt);
    if (b.enemy.hp == 0) b.outcome = Outcome::Won;
  };
  const auto enemyActs = [&]() {
    const bool boss =
        b.kind == BattleKind::Tribulation || b.kind == BattleKind::YeuVuong || b.kind == BattleKind::TamMa;
    // The tâm ma is the cultivator's shadow: it strikes with the cultivator's best move.
    uint8_t power = boss ? BOSS_POWER : ENEMY_POWER;
    if (b.kind == BattleKind::TamMa) {
      power = QUYEN_CUOC_POWER;
      for (uint8_t i = 0; i < b.moveCount; ++i) power = std::max(power, b.moves[i].power);
    }
    const bool guard = command == Command::HoThe && beastAlive(b);
    const bool atBeast = guard || (beastAlive(b) && rand32(b) % 100U < ENEMY_HITS_BEAST_PERCENT);
    Fighter& target = atBeast ? b.beast : b.cultivator;
    uint32_t d = damage(b, power, b.enemy, b.enemy.element, b.enemy.hasElement, target);
    // Hậu Thổ Trận: hộ thể takes the whole hit.
    if (guard && trap != TowerTrap::HauTho) d = std::max<uint32_t>(1, b.guardQuarter ? d / 4 : d / 2);
    // Hộ Sơn Trận shields the cultivator.
    if (!atBeast && b.wardPercent > 0) d = std::max<uint32_t>(1, d - d * b.wardPercent / 100U);
    b.log.enemyDamage = d;
    b.log.enemyHitBeast = atBeast;
    b.log.blocked = guard;
    hit(target, d);
    if (atBeast && b.beast.hp == 0) b.log.beastFainted = true;
    if (b.cultivator.hp == 0) b.outcome = Outcome::Lost;
  };

  b.log.enemyFirst = b.enemy.stats.toc > b.cultivator.stats.toc;
  if (b.log.enemyFirst) {
    enemyActs();
    if (b.outcome == Outcome::Ongoing) playerActs();
  } else {
    playerActs();
    if (b.outcome == Outcome::Ongoing) enemyActs();
  }
  // The trấn thủ's trận at the turn's end.
  if (b.outcome == Outcome::Ongoing && trap == TowerTrap::TruongSinh && b.enemy.hp < b.enemy.stats.hp) {
    const uint32_t heal = std::max<uint32_t>(1, scale(b.enemy.stats.hp, TRUONG_SINH_HEAL_PERCENT));
    b.log.enemyHealed = std::min(heal, b.enemy.stats.hp - b.enemy.hp);
    b.enemy.hp += b.log.enemyHealed;
  }
  if (b.outcome == Outcome::Ongoing && trap == TowerTrap::LietDiem) {
    b.log.burn = std::max<uint32_t>(1, scale(b.cultivator.stats.hp, LIET_DIEM_BURN_PERCENT));
    hit(b.cultivator, b.log.burn);
    if (b.cultivator.hp == 0) b.outcome = Outcome::Lost;
  }
  if (b.hopKichWait > 0 && !b.log.hopKich) --b.hopKichWait;
}

void flee(Battle& battle) {
  if (battle.outcome != Outcome::Ongoing) return;
  const bool kiep = battle.kind == BattleKind::Tribulation || battle.kind == BattleKind::TamMa;
  battle.outcome = kiep ? Outcome::Lost : Outcome::Fled;
}

uint32_t winExp(const uint8_t realm) { return 120U + 40U * realm; }

uint32_t winLinhThach(const uint8_t realm) { return 10U + 5U * realm; }

bool finishBattle(State& state, const Battle& b, BattleReward& reward) {
  reward = BattleReward{};
  if (b.outcome == Outcome::Ongoing) return false;
  state.wound = woundOf(b.cultivator);
  // The Thủy bí tịch of tầng 3: a won fight heals a little.
  if (b.outcome == Outcome::Won && biTichActive(state, Element::Thuy, 3)) {
    state.wound = state.wound > BI_TICH_WIN_HEAL ? static_cast<uint8_t>(state.wound - BI_TICH_WIN_HEAL) : 0;
  }
  if (b.hasBeast && b.beastIndex < state.beastCount) {
    Beast& beast = state.beasts[b.beastIndex];
    beast.wound = woundOf(b.beast);
    if (b.beast.hp == 0) beast.flags |= BEAST_FAINTED;
  }
  if (b.kind == BattleKind::Tower) {
    if (b.outcome == Outcome::Won) {
      if (state.battlesWon < 0xFFFFU) ++state.battlesWon;
      noteQuest(state, QuestKind::Win);
      reward.questItem = rollQuestItem(state, QuestItemKind::YeuCot, WIN_DROP_PERCENT);
      if (b.hasBeast && b.beastIndex < state.beastCount) {
        reward.beastExp = winExp(state.realm) * (towerWardenFloor(b.towerFloor) ? TOWER_EXP_WARDEN_TIMES : 1U);
        reward.beastLevels = giveBeastExp(state.beasts[b.beastIndex], reward.beastExp);
      }
    }
    towerAfterBattle(state, b, reward);
    return true;
  }
  if (b.kind == BattleKind::Encounter || b.kind == BattleKind::BiCanh || b.kind == BattleKind::YeuVuong) {
    if (b.outcome == Outcome::Won && b.kind != BattleKind::YeuVuong) {
      reward.linhThach = winLinhThach(state.realm);
      // Đoan ngọ, the day to rid the land of pests.
      if (state.today.known && state.today.festival == Festival::DoanNgo) reward.linhThach *= DOAN_NGO_LINH_THACH_TIMES;
      reward.linhThach = addLinhThach(state, reward.linhThach);
      if (state.battlesWon < 0xFFFFU) ++state.battlesWon;
      noteQuest(state, QuestKind::Win);
      reward.questItem = rollQuestItem(state, QuestItemKind::YeuCot, WIN_DROP_PERCENT);
      if (b.hasBeast && b.beastIndex < state.beastCount) {
        reward.beastExp = winExp(state.realm);
        reward.beastLevels = giveBeastExp(state.beasts[b.beastIndex], reward.beastExp);
      }
    } else if (b.outcome == Outcome::Won) {
      // The yêu vương: the beast's exp, the rest in biCanhAfterBattle.
      if (state.battlesWon < 0xFFFFU) ++state.battlesWon;
      noteQuest(state, QuestKind::Win);
      if (b.hasBeast && b.beastIndex < state.beastCount) {
        reward.beastExp = winExp(state.realm) * 3U;
        reward.beastLevels = giveBeastExp(state.beasts[b.beastIndex], reward.beastExp);
      }
    } else if (b.outcome == Outcome::Captured) {
      reward.captured = addBeast(state, b.enemySpecies, static_cast<Grade>(b.enemyGrade));
    }
    if (b.kind == BattleKind::Encounter) {
      removeEncounter(state, b.encounterSlot);  // won, lost, fled or contracted: it is gone
    } else {
      biCanhAfterBattle(state, b, reward);
    }
    return true;
  }
  if (b.kind == BattleKind::TamMa) {
    // Won: the lôi kiếp may come; lost: đạo tâm falls, the trial days stay.
    if (b.outcome == Outcome::Won) {
      state.tamMaDone = static_cast<uint8_t>(state.realm + 1);
      addDaoTam(state, DAO_TAM_TAM_MA);
      reward.tamMaWon = true;
    } else {
      addDaoTam(state, -static_cast<int>(DAO_TAM_TAM_MA));
    }
    return true;
  }
  if (b.outcome == Outcome::Won) {
    reward.brokeThrough = breakthrough(state);
  } else if (state.trialDays > 0) {
    // Lost: the trial needs one more reading day before the next try.
    --state.trialDays;
    reward.trialSetBack = true;
  }
  return true;
}

}  // namespace vanquyen

#endif
