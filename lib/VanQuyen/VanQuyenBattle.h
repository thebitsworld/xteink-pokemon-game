#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstddef>
#include <cstdint>

#include "VanQuyenGame.h"

// Vạn Quyển combat (phase 4b): turn-based fights of the cultivator and one
// spirit beast against a yêu thú met while reading, or the thiên kiếp boss
// that closes the reading trial. Pure logic, host-tested in
// test/vanquyen_game. Design: docs/development/vanquyen-plan.md ("Combat").
// A Battle lives only in RAM: leaving the screen mid-fight drops it, and
// finishBattle() writes the outcome back into the State.
namespace vanquyen {

struct Stats {
  uint32_t hp = 0;
  uint32_t cong = 0;
  uint32_t thu = 0;
  uint32_t toc = 0;
};

// The cultivator's stats at a realm and sub-stage (GAME.md's table, each
// sub-stage an even share of the way to the next realm), before pháp bảo.
Stats realmStats(uint8_t realm, uint8_t subStage);
// The cultivator now: the realm's stats plus the equipped pháp bảo's percent.
Stats cultivatorStats(const State& state);
// A beast: a share of the cultivator's realm stats, 40% + 0.6% a level + 5% a grade.
uint8_t beastStatPercent(const Beast& beast);
Stats beastStats(const State& state, const Beast& beast);
// HP now, outside a fight: the maximum less the wound (percent lost); 0 only at a full wound.
uint32_t cultivatorHp(const State& state);
uint32_t beastHp(const State& state, const Beast& beast);

// Damage multiplier in percent of `attack` against `defend` (ngũ hành): 200
// when it overcomes it, 50 when overcome, else 100. `none` (no element) is 100.
uint16_t elementPercent(Element attack, bool attackHasElement, Element defend, bool defendHasElement);
// One element feeds the other (tương sinh), either way: hợp kích opens.
bool elementsAllied(Element a, Element b);

constexpr uint8_t COMBAT_MOVES = 5;        // four công pháp and Quyền cước
constexpr uint32_t DAMAGE_PER_MILLE = 20;  // damage scale, tuned in VanQuyenPace --battle
constexpr uint8_t QUYEN_CUOC_POWER = 40;
constexpr uint8_t BEAST_POWER = 60;
constexpr uint8_t ENEMY_POWER = 60;
constexpr uint8_t BOSS_POWER = 70;
constexpr uint8_t HOP_KICH_PERCENT = 150;
constexpr uint8_t HOP_KICH_WAIT = 3;  // turns before hợp kích again
constexpr uint8_t ENEMY_HITS_BEAST_PERCENT = 30;
constexpr uint8_t CAPTURE_BELOW_PERCENT = 25;  // of the yêu thú's HP
constexpr uint8_t CAPTURE_BASE_PERCENT = 50;
constexpr uint8_t CAPTURE_GRADE_PENALTY = 15;
// The lôi kiếp: percent of the stats of the realm it leads into, by that realm,
// tuned in VanQuyenPace --battle so a plain player wins about half the first tries.
constexpr uint8_t BOSS_PERCENT[REALM_COUNT] = {0, 130, 128, 135, 132, 137, 142, 137, 130, 125};
// Damage rolls 90-110%; in the thiên kiếp fights (lôi kiếp, tâm ma) 75-125%, so a player a
// little short of the boss still has a chance and one a little over can still lose.
constexpr uint8_t DAMAGE_SPREAD_PERCENT = 10;
constexpr uint8_t TRIAL_DAMAGE_SPREAD_PERCENT = 25;
// Yêu thú stats in percent of the cultivator's realm stats, by grade.
constexpr uint8_t ENEMY_PERCENT[GRADE_COUNT] = {70, 75, 80, 85, 90};

struct Move {
  uint32_t bookHash = 0;  // 0 = Quyền cước, or the bí tịch move when biTich
  uint8_t biTich = 0;     // 1 + bí tịch index (tầng 1, VanQuyenSect.h); 0 = none
  uint8_t tang = 0;
  uint8_t power = QUYEN_CUOC_POWER;
  Element element = Element::Kim;
  bool hasElement = false;
};
// "Liệt Hỏa Quyết" for a book's công pháp, the bí tịch's name, "Quyền cước" for the bare hands.
void moveName(const Move& move, char* out, size_t outSize);

// Encounter: a yêu thú that came while reading; BiCanh: one on a bí cảnh
// tile; YeuVuong: the bí cảnh's lord; Tribulation: the thiên kiếp boss;
// TamMa: the tâm ma kiếp ahead of it (tamMaDue); Tower: a floor of Trấn Yêu
// Tháp (VanQuyenTower.h).
enum class BattleKind : uint8_t { Encounter, Tribulation, BiCanh, YeuVuong, TamMa, Tower };
enum class Command : uint8_t { HoThe, TroCong, HopKich, ThuPhuc };
enum class Outcome : uint8_t { Ongoing, Won, Lost, Captured, Fled };

struct Fighter {
  Stats stats;
  uint32_t hp = 0;  // current
  Element element = Element::Kim;
  bool hasElement = false;
};

// What the last turn did, for the screen.
struct TurnLog {
  uint32_t cultivatorDamage = 0;  // the cultivator's hit (with hợp kích: the joint hit)
  uint32_t beastDamage = 0;       // the beast's trợ công hit
  uint32_t enemyDamage = 0;
  uint16_t movePercent = 100;  // ngũ hành of the cultivator's hit
  bool enemyFirst = false;
  bool enemyHitBeast = false;
  bool blocked = false;  // hộ thể took the hit
  bool hopKich = false;
  bool captureTried = false;
  bool beastFainted = false;
  uint32_t enemyHealed = 0;  // Trường Sinh Trận
  uint32_t burn = 0;         // Liệt Diễm Trận: the cultivator's HP lost at the turn's end
};

struct Battle {
  BattleKind kind = BattleKind::Encounter;
  uint8_t encounterSlot = 0;
  uint8_t enemySpecies = 0;  // Encounter, BiCanh; the element for YeuVuong
  uint8_t enemyGrade = 0;
  uint8_t tile = 0;           // BiCanh, YeuVuong: the bí cảnh tile fought for
  uint8_t captureBonus = 0;   // percent more thu phục (Tuyết Hồ)
  bool guardQuarter = false;  // hộ thể takes a quarter (Ngân Giáp Tê)
  uint8_t wardPercent = 0;    // less damage to the cultivator (Hộ Sơn Trận)
  uint8_t towerFloor = 0;     // Tower: the floor fought
  uint8_t towerTrap = 0;      // Tower: the trấn thủ's TowerTrap (0 = none)
  Fighter cultivator;
  Fighter beast;
  Fighter enemy;
  bool hasBeast = false;  // a beast came; it may have fainted since (beast.hp 0)
  uint8_t beastIndex = 0;
  Move moves[COMBAT_MOVES];
  uint8_t moveCount = 0;
  uint8_t hopKichWait = 0;
  uint8_t hopKichRest = HOP_KICH_WAIT;  // turns between hợp kích (one fewer with the Hỏa bí tịch of tầng 2)
  bool hoaPower = false;                // Hỏa moves hit harder (the Hỏa bí tịch of tầng 3)
  uint16_t turn = 0;
  uint32_t rng = 1;
  Outcome outcome = Outcome::Ongoing;
  TurnLog log;
};

// The beast that fights: the hộ pháp when it can, else the first contracted
// beast that can; -1 for none.
int battleBeast(const State& state);
// Starts a fight with the yêu thú waiting in `slot`; false when there is none
// or the cultivator has no HP left.
bool startEncounter(const State& state, uint8_t slot, Battle& out);
// The thiên kiếp boss, once the trial is passed (canBreakthrough); the tâm ma
// first when tamMaDue.
bool startTribulation(const State& state, Battle& out);
// For fights set up elsewhere (the tower): the beast's jobs, the formations,
// the cultivator and the beast; then, once the enemy is set, the moves.
void prepareBattle(const State& state, Battle& out);
void loadBattleMoves(const State& state, Battle& out);

bool beastAlive(const Battle& battle);
bool hopKichReady(const Battle& battle, uint8_t move);
bool captureAllowed(const State& state, const Battle& battle);
uint8_t captureChance(const Battle& battle);
// Plays one turn: the cultivator's move and the beast's command, then the
// enemy's hit (the faster side first). A command the turn does not allow
// falls back: hợp kích to trợ công, thu phục to trợ công, any to nothing
// without a beast.
void playTurn(Battle& battle, const State& state, uint8_t move, Command command);
// Running away: a yêu thú leaves; from the thiên kiếp it is a loss.
void flee(Battle& battle);

struct BattleReward {
  uint32_t beastExp = 0;
  uint8_t beastLevels = 0;
  uint32_t linhThach = 0;
  bool brokeThrough = false;
  bool captured = false;
  bool trialSetBack = false;  // the thiên kiếp was lost: one more trial day
  uint8_t yeuDan = 0;         // yêu vương
  uint8_t phapBao = 0;        // 1 + item (yêu vương)
  bool biCanhDone = false;    // the yêu vương fell: the map is done
  bool tamMaWon = false;      // the tâm ma is beaten: the lôi kiếp is next
  uint8_t questItem = 0;      // 1 + quest item dropped (a yêu cốt from a won fight)
  uint8_t towerFloor = 0;     // Trấn Yêu Tháp: the floor just cleared
};
// Writes a finished fight into the state: wounds, the yêu thú leaves the
// queue, rewards, the contract, the breakthrough or the trial's lost day.
// False (state unchanged) while the fight is still on.
bool finishBattle(State& state, const Battle& battle, BattleReward& reward);

// Rewards of a won fight at `realm`.
uint32_t winExp(uint8_t realm);
uint32_t winLinhThach(uint8_t realm);

}  // namespace vanquyen

#endif
