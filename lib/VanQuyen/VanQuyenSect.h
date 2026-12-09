#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstdint>

#include "VanQuyenGame.h"

// Tông môn (docs/development/vanquyen-tong-mon.md, phase 1): the sect, its
// weekly quest board, the quest items (vật phẩm nhiệm vụ) and their place in
// the Phường thị. Rank, cống hiến and items stay across chuyển thế.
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

}  // namespace vanquyen

#endif
