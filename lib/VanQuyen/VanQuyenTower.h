#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstdint>

#include "VanQuyenBattle.h"
#include "VanQuyenGame.h"

// Trấn Yêu Tháp (docs/development/vanquyen-tran-yeu-thap.md): 99 floors open at
// Phi Thăng, one fight each, every floor harder than the last. Every tenth
// floor (and the last) holds a trấn thủ, a yêu vương with a trận of its
// element. A climb costs thể lực whatever the outcome; only the floor after
// the record can be fought, so every win is a first clear. The record
// (State::towerBest, save v16) stays through chuyển thế; the tower closes
// until the next Phi Thăng.
namespace vanquyen {

constexpr uint8_t TOWER_FLOORS = 99;
constexpr uint8_t TOWER_THE_LUC = 20;              // a climb, won or not
constexpr uint16_t TOWER_BASE_PERMILLE = 800;      // floor 1: 80% of Phi Thăng's stats
constexpr uint16_t TOWER_STEP_PERMILLE = 11;       // +1.1% a floor (VanQuyenPace --tower)
constexpr uint16_t TOWER_WARDEN_PERCENT = 115;     // trấn thủ floors
constexpr uint32_t TOWER_LINH_THACH = 20;          // each floor's first clear
constexpr uint32_t TOWER_WARDEN_LINH_THACH = 100;  // more on a trấn thủ floor
constexpr uint8_t TOWER_WARDEN_YEU_DAN = 3;
constexpr uint8_t TOWER_PHAP_BAO_EVERY = 30;   // floors 30, 60, 90: a Cực phẩm pháp bảo
constexpr uint8_t TOWER_PHAP_BAO_GRADE = 3;    // Cực phẩm
constexpr uint8_t TOWER_EXP_WARDEN_TIMES = 3;  // a trấn thủ's beast exp, as a yêu vương's

// The trấn thủ's trận, by the floor's element.
enum class TowerTrap : uint8_t {
  None = 0,
  KimCuong,    // Kim: the trấn thủ's Thủ +30%
  TruongSinh,  // Mộc: the trấn thủ heals 5% of its HP each turn
  HuyenBang,   // Thủy: the beast hits 40% softer (trợ công, its share of hợp kích)
  LietDiem,    // Hỏa: the cultivator loses 3% of its HP each turn
  HauTho,      // Thổ: hộ thể takes the whole hit
};
constexpr uint8_t TOWER_TRAP_COUNT = 6;
constexpr uint8_t KIM_CUONG_THU_PERCENT = 130;
constexpr uint8_t TRUONG_SINH_HEAL_PERCENT = 5;
constexpr uint8_t HUYEN_BANG_BEAST_PERCENT = 60;
constexpr uint8_t LIET_DIEM_BURN_PERCENT = 3;

struct TowerFloor {
  uint8_t floor = 0;  // 1..TOWER_FLOORS
  Element element = Element::Kim;
  uint8_t species = 0;  // the yêu thú (not a trấn thủ)
  Grade grade = Grade::Pham;
  uint16_t permille = 0;  // of Phi Thăng's realm stats, the trấn thủ's ×1.15 in it
  bool warden = false;
  TowerTrap trap = TowerTrap::None;
  bool phapBao = false;  // its first clear gives a Cực phẩm pháp bảo
};

TowerFloor towerFloor(uint8_t floor);
bool towerWardenFloor(uint8_t floor);
// Open at Phi Thăng (every life).
bool towerOpen(const State& state);
// The floor to fight next; 0 when all are cleared.
uint8_t towerNextFloor(const State& state);

enum class TowerBlock : uint8_t { None, Closed, Done, NoTheLuc, Wounded };
TowerBlock towerBlock(const State& state);
// Linh thạch a floor's first clear gives (before the trận pháp upkeep).
uint32_t towerLinhThach(uint8_t floor);

// The fight with the next floor; false when towerBlock says no.
bool startTowerFloor(const State& state, Battle& out);
// Called by finishBattle for BattleKind::Tower: the thể lực, the record and
// the floor's rewards (the beast's exp is finishBattle's).
void towerAfterBattle(State& state, const Battle& battle, BattleReward& reward);

}  // namespace vanquyen

#endif
