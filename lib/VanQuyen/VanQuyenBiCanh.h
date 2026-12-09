#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstddef>
#include <cstdint>

#include "VanQuyenBattle.h"
#include "VanQuyenGame.h"

// Bí cảnh (phase 4c, docs/development/vanquyen-plan.md): one map per element,
// 6 × 8 tiles under a fog, from Trúc Cơ. Each step costs thể lực, which only
// reading brings back. The tiles come from the map's seed (only the seed, the
// position and the tiles stood on are saved); the yêu vương waits in the far
// corner, and beating it closes the map.
namespace vanquyen {

constexpr uint8_t BI_CANH_COLS = 6;
constexpr uint8_t BI_CANH_ROWS = 8;
constexpr uint8_t BI_CANH_TILES = BI_CANH_COLS * BI_CANH_ROWS;
constexpr uint8_t BI_CANH_MIN_REALM = 1;  // Trúc Cơ
constexpr uint8_t BI_CANH_STEP_COST = 2;  // 1 with a Phong Lang (tọa kỵ)
constexpr uint8_t BI_CANH_YEU_THU_TILES = 12;
constexpr uint8_t BI_CANH_HERB_TILES = 7;
constexpr uint8_t BI_CANH_CHEST_TILES = 5;
constexpr uint8_t BI_CANH_SPRING_TILES = 2;
constexpr uint8_t SPRING_HEAL_PERCENT = 30;
constexpr uint16_t YEU_VUONG_PERCENT = 110;  // of the next realm's stats
constexpr uint32_t YEU_VUONG_LINH_THACH = 100;
constexpr uint8_t YEU_VUONG_YEU_DAN = 3;
constexpr uint8_t YEU_VUONG_PHAP_BAO_GRADE = 2;  // Thượng phẩm

enum class Tile : uint8_t { Empty, Start, YeuThu, Herb, Chest, Spring, Boss };
enum class Direction : uint8_t { Up, Right, Down, Left };

const char* biCanhName(Element element);    // "Kim Sơn Cốc".."Hoàng Sa Mạc"
const char* yeuVuongName(Element element);  // "Kim Giác Yêu Vương".."Hoàng Tuyền Cự Hạt"
const char* yeuVuongSlug(Element element);  // art: yeuvuong-<slug>

bool biCanhOpen(const State& state);  // the realm allows it
bool inBiCanh(const State& state);
Element biCanhElement(const State& state);
// Starts a map of `element` (only when none is being explored).
bool enterBiCanh(State& state, Element element);
// Gives the map up (it starts over next time).
bool abandonBiCanh(State& state);

Tile biCanhTile(const State& state, uint8_t index);
bool tileVisited(const State& state, uint8_t index);
// Visited, next to a visited tile, or a chest with a Kim Thử (tầm bảo).
bool tileVisible(const State& state, uint8_t index);
uint8_t stepCost(const State& state);
// The yêu thú on a bí cảnh tile: its species and grade (from the seed).
void tileYeuThu(const State& state, uint8_t index, uint8_t& species, Grade& grade);

enum class StepResult : uint8_t { Blocked, NoTheLuc, Moved, Fight, Boss };
struct StepOutcome {
  StepResult result = StepResult::Blocked;
  Tile tile = Tile::Empty;
  uint8_t target = 0;
  bool firstVisit = false;
  uint8_t herbs = 0;  // Herb: thảo dược of the map's element
  // Chest: one of these.
  uint32_t linhThach = 0;
  uint8_t phapBao = 0;  // 1 + item
  uint8_t egg = 0;      // 1 + Grade
  bool healed = false;  // Spring
  uint8_t questItem = 0;  // 1 + quest item (tông môn): khoáng thạch from a chest, linh mộc from herbs
};
// One step. Pays the thể lực; Fight and Boss do not move (the fight decides).
StepOutcome stepBiCanh(State& state, Direction direction);

// A fight with the yêu thú on `tile` or the yêu vương; false when not allowed.
bool startBiCanhFight(const State& state, uint8_t tile, Battle& out);
bool startYeuVuong(const State& state, Battle& out);
// Called by finishBattle for BattleKind::BiCanh and YeuVuong.
void biCanhAfterBattle(State& state, const Battle& battle, BattleReward& reward);

}  // namespace vanquyen

#endif
