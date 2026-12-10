#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenTower.h"

#include <algorithm>

#include "VanQuyenFormation.h"

namespace vanquyen {

namespace {

uint32_t permilleOf(const uint32_t value, const uint32_t permille) {
  return std::max<uint32_t>(1, static_cast<uint32_t>(static_cast<uint64_t>(value) * permille / 1000U));
}

}  // namespace

bool towerWardenFloor(const uint8_t floor) { return floor == TOWER_FLOORS || (floor > 0 && floor % 10 == 0); }

TowerFloor towerFloor(uint8_t floor) {
  floor = std::max<uint8_t>(1, std::min<uint8_t>(floor, TOWER_FLOORS));
  TowerFloor f;
  f.floor = floor;
  f.warden = towerWardenFloor(floor);
  // Floors take the elements in turn; the trấn thủ take them in turn too
  // (floor 10 Kim, 20 Mộc, ..., 50 Thổ, 60 Kim, ..., 99 Thổ), else every tenth
  // floor would share one.
  const uint8_t e = static_cast<uint8_t>(f.warden ? ((floor + 9) / 10 - 1) % ELEMENT_COUNT : (floor - 1) % ELEMENT_COUNT);
  f.element = static_cast<Element>(e);
  f.species = static_cast<uint8_t>(YEU_THU_FIRST + e * YEU_THU_PER_ELEMENT + ((floor - 1) / ELEMENT_COUNT) % YEU_THU_PER_ELEMENT);
  f.grade = static_cast<Grade>(std::min<uint8_t>((floor - 1) / 20, GRADE_COUNT - 1));
  uint32_t permille = TOWER_BASE_PERMILLE + TOWER_STEP_PERMILLE * (floor - 1U);
  if (f.warden) {
    permille = permille * TOWER_WARDEN_PERCENT / 100U;
    f.trap = static_cast<TowerTrap>(e + 1);
  }
  f.permille = static_cast<uint16_t>(permille);
  f.phapBao = floor % TOWER_PHAP_BAO_EVERY == 0;
  return f;
}

bool towerOpen(const State& state) { return state.realm >= LAST_REALM; }

uint8_t towerNextFloor(const State& state) {
  return state.towerBest >= TOWER_FLOORS ? 0 : static_cast<uint8_t>(state.towerBest + 1);
}

TowerBlock towerBlock(const State& state) {
  if (!towerOpen(state)) return TowerBlock::Closed;
  if (towerNextFloor(state) == 0) return TowerBlock::Done;
  if (!cultivatorCanFight(state)) return TowerBlock::Wounded;
  if (state.theLuc < TOWER_THE_LUC) return TowerBlock::NoTheLuc;
  return TowerBlock::None;
}

uint32_t towerLinhThach(const uint8_t floor) {
  return TOWER_LINH_THACH + (towerWardenFloor(floor) ? TOWER_WARDEN_LINH_THACH : 0U);
}

bool startTowerFloor(const State& state, Battle& out) {
  if (towerBlock(state) != TowerBlock::None) return false;
  // Set up as any yêu thú fight, then made the floor's.
  Battle b;
  prepareBattle(state, b);
  const TowerFloor f = towerFloor(towerNextFloor(state));
  b.kind = BattleKind::Tower;
  b.towerFloor = f.floor;
  b.towerTrap = static_cast<uint8_t>(f.trap);
  b.enemySpecies = f.warden ? static_cast<uint8_t>(f.element) : f.species;
  b.enemyGrade = static_cast<uint8_t>(f.grade);
  const Stats base = realmStats(LAST_REALM, 0);
  b.enemy.stats = {permilleOf(base.hp, f.permille), permilleOf(base.cong, f.permille), permilleOf(base.thu, f.permille),
                   permilleOf(base.toc, f.permille)};
  if (f.trap == TowerTrap::KimCuong) b.enemy.stats.thu = permilleOf(b.enemy.stats.thu, KIM_CUONG_THU_PERCENT * 10U);
  b.enemy.hp = b.enemy.stats.hp;
  b.enemy.element = f.element;
  b.enemy.hasElement = true;
  loadBattleMoves(state, b);  // after the enemy: the bí tịch move looks at its element
  b.rng = (state.rng ^ (state.lifetimeMinutes * 2654435761U) ^ (f.floor * 2246822519U)) | 1U;
  out = b;
  return true;
}

void towerAfterBattle(State& state, const Battle& battle, BattleReward& reward) {
  state.theLuc = static_cast<uint8_t>(state.theLuc > TOWER_THE_LUC ? state.theLuc - TOWER_THE_LUC : 0);
  if (battle.outcome != Outcome::Won || battle.towerFloor != towerNextFloor(state)) return;
  const TowerFloor f = towerFloor(battle.towerFloor);
  state.towerBest = f.floor;
  reward.towerFloor = f.floor;
  reward.linhThach = addLinhThach(state, towerLinhThach(f.floor));
  if (f.warden) {
    reward.yeuDan = TOWER_WARDEN_YEU_DAN;
    state.yeuDan = static_cast<uint16_t>(std::min<uint32_t>(0xFFFFU, state.yeuDan + TOWER_WARDEN_YEU_DAN));
  }
  if (f.phapBao) {
    const uint8_t type =
        static_cast<uint8_t>(static_cast<uint8_t>(f.element) * PHAP_BAO_KINDS + gameRandom(state) % PHAP_BAO_KINDS);
    if (addPhapBao(state, type, TOWER_PHAP_BAO_GRADE)) {
      reward.phapBao = static_cast<uint8_t>(type * PHAP_BAO_GRADES + TOWER_PHAP_BAO_GRADE + 1);
    }
  }
}

}  // namespace vanquyen

#endif
