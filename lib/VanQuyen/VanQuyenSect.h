#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstdint>

#include "VanQuyenGame.h"

// Tông môn (docs/development/vanquyen-tong-mon.md): the sect, its weekly
// quest board, the quest items (vật phẩm nhiệm vụ) and their place in the
// Phường thị (phase 1); the Tàng Kinh Các and its bí tịch (phase 2). Rank,
// cống hiến, items and the bí tịch learned stay across chuyển thế.
namespace vanquyen {

// Ranks: 0 = not joined, 1 ngoại môn .. 4 trưởng lão.
constexpr uint8_t SECT_JOIN_REALM = 1;  // Trúc Cơ
constexpr uint8_t SECT_RANK_REALM[SECT_RANK_COUNT] = {0, 1, 2, 4, 6};
constexpr uint32_t SECT_RANK_TOTAL[SECT_RANK_COUNT] = {0, 0, 300, 1000, 2500};

// Quest items: kind * QUEST_ITEM_GRADES + grade.
enum class QuestItemKind : uint8_t { KhoangThach = 0, YeuCot, LinhMoc };
constexpr uint16_t QUEST_ITEM_PRICE[QUEST_ITEM_GRADES] = {30, 120, 400};
// The lowest rank that may buy each grade in the Phường thị.
constexpr uint8_t QUEST_ITEM_SHOP_RANK[QUEST_ITEM_GRADES] = {1, 2, 3};
// Drops (percent of a chance), by grade; Thượng phẩm only from QUEST_ITEM_TOP_REALM.
constexpr uint8_t QUEST_ITEM_TOP_REALM = 3;  // Nguyên Anh
constexpr uint8_t CHEST_DROP_PERCENT[QUEST_ITEM_GRADES] = {40, 10, 3};
constexpr uint8_t WIN_DROP_PERCENT[QUEST_ITEM_GRADES] = {20, 5, 1};
constexpr uint8_t HERB_TILE_DROP_PERCENT[QUEST_ITEM_GRADES] = {30, 8, 2};
// Nộp thêm: cống hiến for an extra item, at most DONATE_WEEK_MAX a week.
constexpr uint8_t DONATE_CONG_HIEN[QUEST_ITEM_GRADES] = {2, 8, 25};
constexpr uint8_t DONATE_WEEK_MAX = 50;

// Quest targets and cống hiến by tier (the rank the board was made for).
constexpr uint16_t QUEST_READ_MINUTES[SECT_RANK_COUNT] = {0, 60, 100, 140, 180};
constexpr uint16_t QUEST_WINS[SECT_RANK_COUNT] = {0, 3, 5, 8, 10};
constexpr uint16_t QUEST_PILLS[SECT_RANK_COUNT] = {0, 2, 3, 5, 6};
constexpr uint16_t QUEST_CHESTS[SECT_RANK_COUNT] = {0, 3, 5, 6, 8};
constexpr uint16_t QUEST_COLLECT[SECT_RANK_COUNT] = {0, 3, 3, 2, 3};
constexpr uint8_t QUEST_COLLECT_GRADE[SECT_RANK_COUNT] = {0, 0, 1, 2, 2};
constexpr uint16_t QUEST_REWARD[SECT_RANK_COUNT] = {0, 40, 55, 70, 80};
constexpr uint16_t QUEST_COLLECT_REWARD[SECT_RANK_COUNT] = {0, 60, 80, 100, 120};
constexpr uint8_t QUEST_YEU_VUONG_TIER = 3;  // from Chân truyền a bí cảnh quest may ask for a yêu vương

bool inSect(const State& state);
bool canJoinSect(const State& state);
bool joinSect(State& state);
// The realm and the cống hiến ever earned allow the next rank.
bool canPromote(const State& state);
// The next rank's needs (rank SECT_RANK_COUNT - 1 has none: false).
bool nextRankNeeds(const State& state, uint8_t& realm, uint32_t& total);
// Raises the rank as far as the realm and the cống hiến allow; the ranks gained.
uint8_t promote(State& state);
void addCongHien(State& state, uint32_t amount);

// The board for the week of `day` (Monday-Sunday): a new one each week once in
// the sect; the old one's unfinished quests are gone. True when a new board
// was made now.
bool refreshQuests(State& state, uint32_t day);
uint16_t questReward(const Quest& quest);
bool questDone(const Quest& quest);
// Progress of every quest of `kind` (QuestKind::Read: only for `element`).
// Finished quests pay their cống hiến at once (Collect: see submitQuest).
// Returns the quests finished now.
uint8_t noteQuest(State& state, QuestKind kind, uint16_t amount = 1, uint8_t element = 0xFF);
// Hands over the items a Collect quest asks for; false when not all are held.
bool submitQuest(State& state, uint8_t slot);

uint8_t questItemCount(const State& state, uint8_t item);
uint16_t questItemPrice(uint8_t item);
bool canBuyQuestItem(const State& state, uint8_t item);
bool buyQuestItem(State& state, uint8_t item);
uint8_t donateLeft(const State& state);
// One extra item for cống hiến (capped by the week's limit); false when not allowed.
bool donateQuestItem(State& state, uint8_t item);

// A drop roll against `percents` (by grade) of an item of `kind`; the item
// (1 + index) or 0. Nothing before joining the sect.
uint8_t rollQuestItem(State& state, QuestItemKind kind, const uint8_t (&percents)[QUEST_ITEM_GRADES]);
// One more `item` when there is room (in the sect only); the item (1 + index) or 0.
uint8_t giveQuestItem(State& state, uint8_t item);

// Tàng Kinh Các: five elements × three tầng, bought with cống hiến (never
// linh thạch). A bí tịch works only while the element's linh căn
// (rootLinhKhi, which chuyển thế clears) reaches its tầng's level.
// Tầng 1 is a move (it takes Quyền cước's place, VanQuyenBattle); tầng 2
// and 3 change a system:
//   Kim: chests show through the fog within BI_TICH_CHEST_SIGHT steps; a chest always holds a khoáng thạch.
//   Mộc: pills succeed BI_TICH_PILL_PERCENT more, each tầng (at most PILL_SUCCESS_MAX_PERCENT).
//   Thủy: wounds heal at BI_TICH_HEAL_PERCENT; a won fight heals BI_TICH_WIN_HEAL percent.
//   Hỏa: hợp kích one turn sooner; Hỏa moves hit BI_TICH_HOA_PERCENT.
//   Thổ: thể lực max +THE_LUC_BI_TICH; a bí cảnh step is free BI_TICH_FREE_STEP_PERCENT of the time.
constexpr uint8_t BI_TICH_TANG = 3;
constexpr uint8_t BI_TICH_COUNT = ELEMENT_COUNT * BI_TICH_TANG;
constexpr uint8_t BI_TICH_RANK[BI_TICH_TANG] = {1, 2, 3};
constexpr uint16_t BI_TICH_COST[BI_TICH_TANG] = {150, 400, 900};
constexpr uint32_t BI_TICH_ROOT[BI_TICH_TANG] = {2000, 8000, 20000};
constexpr uint8_t BI_TICH_MOVE_POWER = 60;  // 120 against the element it overcomes
constexpr uint8_t BI_TICH_CHEST_SIGHT = 2;
constexpr uint8_t BI_TICH_PILL_PERCENT = 5;
constexpr uint8_t BI_TICH_HEAL_PERCENT = 150;
constexpr uint8_t BI_TICH_WIN_HEAL = 10;
constexpr uint8_t BI_TICH_HOA_PERCENT = 110;
constexpr uint8_t BI_TICH_FREE_STEP_PERCENT = 25;

// A bí tịch's index: element * BI_TICH_TANG + tầng - 1 (tầng 1..3).
uint8_t biTichIndex(Element element, uint8_t tang);
Element biTichElement(uint8_t index);
uint8_t biTichTang(uint8_t index);  // 1..3
const char* biTichName(uint8_t index);  // "Canh Kim Kiếm Quyết".."Súc Địa Thuật"
bool biTichLearned(const State& state, uint8_t index);
// Learned, and the element's linh căn is high enough.
bool biTichActive(const State& state, Element element, uint8_t tang);
bool canLearnBiTich(const State& state, uint8_t index);
// Spends the cống hiến; false when not allowed.
bool learnBiTich(State& state, uint8_t index);

}  // namespace vanquyen

#endif
