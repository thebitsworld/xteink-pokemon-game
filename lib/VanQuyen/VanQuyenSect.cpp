#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenSect.h"

#include <algorithm>

namespace vanquyen {

namespace {

uint8_t itemGrade(const uint8_t item) { return item % QUEST_ITEM_GRADES; }

// In Element order, tầng 1..3 each.
constexpr const char* BI_TICH_NAMES[BI_TICH_COUNT] = {
    "Canh Kim Kiếm Quyết", "Tầm Kim Thuật",  "Kim Thạch Lục",     "Thanh Mộc Chưởng", "Bách Thảo Kinh",
    "Đan Đỉnh Chân Giải",  "Huyền Thủy Chỉ", "Hồi Xuân Quyết",    "Thủy Nguyệt Kinh", "Liệt Hỏa Đao",
    "Song Diễm Quyết",     "Phần Thiên Quyết", "Hậu Thổ Quyền",   "Bàn Thạch Công",   "Súc Địa Thuật",
};

// Two quests of different kinds for the board, then the Collect quest.
QuestKind pickKind(State& state, const uint8_t tier, const QuestKind other) {
  for (;;) {
    QuestKind k = static_cast<QuestKind>(1 + gameRandom(state) % 4U);  // Read, Win, Craft, Chest
    if (k == QuestKind::Chest && tier >= QUEST_YEU_VUONG_TIER && gameRandom(state) % 2U == 0) {
      k = QuestKind::YeuVuong;
    }
    if (k != other) return k;
  }
}

Quest makeQuest(State& state, const QuestKind kind, const uint8_t tier) {
  Quest q;
  q.kind = static_cast<uint8_t>(kind);
  q.tier = tier;
  switch (kind) {
    case QuestKind::Read:
      q.arg = static_cast<uint8_t>(gameRandom(state) % ELEMENT_COUNT);
      q.target = QUEST_READ_MINUTES[tier];
      break;
    case QuestKind::Win:
      q.target = QUEST_WINS[tier];
      break;
    case QuestKind::Craft:
      q.target = QUEST_PILLS[tier];
      break;
    case QuestKind::Chest:
      q.target = QUEST_CHESTS[tier];
      break;
    case QuestKind::YeuVuong:
      q.target = 1;
      break;
    case QuestKind::Collect:
      q.arg = static_cast<uint8_t>((gameRandom(state) % QUEST_ITEM_KINDS) * QUEST_ITEM_GRADES +
                                   QUEST_COLLECT_GRADE[tier]);
      q.target = QUEST_COLLECT[tier];
      break;
    case QuestKind::None:
      break;
  }
  return q;
}

void finish(State& state, Quest& q) {
  q.flags |= QUEST_DONE;
  state.sectNews |= SECT_NEWS_DONE;
  addCongHien(state, questReward(q));
}

}  // namespace

bool inSect(const State& state) { return state.sectRank > 0; }
bool canJoinSect(const State& state) { return !inSect(state) && state.realm >= SECT_JOIN_REALM; }

bool joinSect(State& state) {
  if (!canJoinSect(state)) return false;
  state.sectRank = 1;
  state.sectNews |= SECT_NEWS_RANK;
  state.questWeek = 0;  // the first board comes with the next refresh
  return true;
}

bool nextRankNeeds(const State& state, uint8_t& realm, uint32_t& total) {
  if (!inSect(state) || state.sectRank + 1 >= SECT_RANK_COUNT) return false;
  realm = SECT_RANK_REALM[state.sectRank + 1];
  total = SECT_RANK_TOTAL[state.sectRank + 1];
  return true;
}

bool canPromote(const State& state) {
  uint8_t realm = 0;
  uint32_t total = 0;
  return nextRankNeeds(state, realm, total) && state.realm >= realm && state.congHienTotal >= total;
}

uint8_t promote(State& state) {
  uint8_t gained = 0;
  while (canPromote(state)) {
    ++state.sectRank;
    ++gained;
  }
  if (gained > 0) state.sectNews |= SECT_NEWS_RANK;
  return gained;
}

void addCongHien(State& state, const uint32_t amount) {
  state.congHien += amount;
  state.congHienTotal += amount;
  promote(state);
}

bool refreshQuests(State& state, const uint32_t day) {
  if (!inSect(state) || day == 0) return false;
  promote(state);
  const uint32_t week = weekOf(day);
  if (state.questWeek == week) return false;
  state.questWeek = week;
  state.donatedWeek = 0;
  const uint8_t tier = state.sectRank;
  const QuestKind first = pickKind(state, tier, QuestKind::None);
  state.quests[0] = makeQuest(state, first, tier);
  state.quests[1] = makeQuest(state, pickKind(state, tier, first), tier);
  state.quests[2] = makeQuest(state, QuestKind::Collect, tier);
  state.sectNews |= SECT_NEWS_BOARD;
  return true;
}

uint16_t questReward(const Quest& quest) {
  const uint8_t tier = quest.tier < SECT_RANK_COUNT ? quest.tier : 0;
  return quest.kind == static_cast<uint8_t>(QuestKind::Collect) ? QUEST_COLLECT_REWARD[tier] : QUEST_REWARD[tier];
}

bool questDone(const Quest& quest) { return (quest.flags & QUEST_DONE) != 0; }

uint8_t noteQuest(State& state, const QuestKind kind, const uint16_t amount, const uint8_t element) {
  if (!inSect(state) || kind == QuestKind::Collect || amount == 0) return 0;
  uint8_t finished = 0;
  for (Quest& q : state.quests) {
    if (q.kind != static_cast<uint8_t>(kind) || questDone(q)) continue;
    if (kind == QuestKind::Read && q.arg != element) continue;
    q.progress = static_cast<uint16_t>(std::min<uint32_t>(q.target, static_cast<uint32_t>(q.progress) + amount));
    if (q.progress >= q.target) {
      finish(state, q);
      ++finished;
    }
  }
  return finished;
}

bool submitQuest(State& state, const uint8_t slot) {
  if (!inSect(state) || slot >= QUEST_SLOTS) return false;
  Quest& q = state.quests[slot];
  if (q.kind != static_cast<uint8_t>(QuestKind::Collect) || questDone(q) || q.arg >= QUEST_ITEM_COUNT) return false;
  if (state.questItems[q.arg] < q.target) return false;
  state.questItems[q.arg] = static_cast<uint8_t>(state.questItems[q.arg] - q.target);
  q.progress = q.target;
  finish(state, q);
  return true;
}

uint8_t questItemCount(const State& state, const uint8_t item) {
  return item < QUEST_ITEM_COUNT ? state.questItems[item] : 0;
}

uint16_t questItemPrice(const uint8_t item) { return QUEST_ITEM_PRICE[itemGrade(item)]; }

bool canBuyQuestItem(const State& state, const uint8_t item) {
  return inSect(state) && item < QUEST_ITEM_COUNT && state.sectRank >= QUEST_ITEM_SHOP_RANK[itemGrade(item)] &&
         state.questItems[item] < QUEST_ITEM_MAX && state.linhThach >= questItemPrice(item);
}

bool buyQuestItem(State& state, const uint8_t item) {
  if (!canBuyQuestItem(state, item)) return false;
  state.linhThach -= questItemPrice(item);
  ++state.questItems[item];
  return true;
}

uint8_t donateLeft(const State& state) {
  return state.donatedWeek >= DONATE_WEEK_MAX ? 0 : static_cast<uint8_t>(DONATE_WEEK_MAX - state.donatedWeek);
}

bool donateQuestItem(State& state, const uint8_t item) {
  if (!inSect(state) || item >= QUEST_ITEM_COUNT || state.questItems[item] == 0 || donateLeft(state) == 0) {
    return false;
  }
  const uint8_t points = std::min(DONATE_CONG_HIEN[itemGrade(item)], donateLeft(state));
  --state.questItems[item];
  state.donatedWeek = static_cast<uint8_t>(state.donatedWeek + points);
  addCongHien(state, points);
  return true;
}

uint8_t giveQuestItem(State& state, const uint8_t item) {
  if (!inSect(state) || item >= QUEST_ITEM_COUNT || state.questItems[item] >= QUEST_ITEM_MAX) return 0;
  ++state.questItems[item];
  return static_cast<uint8_t>(item + 1);
}

uint8_t biTichIndex(const Element element, const uint8_t tang) {
  const auto e = static_cast<uint8_t>(element);
  const uint8_t t = tang < 1 ? 1 : (tang > BI_TICH_TANG ? BI_TICH_TANG : tang);
  return static_cast<uint8_t>((e < ELEMENT_COUNT ? e : 0) * BI_TICH_TANG + t - 1);
}

Element biTichElement(const uint8_t index) {
  return static_cast<Element>(index < BI_TICH_COUNT ? index / BI_TICH_TANG : 0);
}

uint8_t biTichTang(const uint8_t index) {
  return static_cast<uint8_t>((index < BI_TICH_COUNT ? index % BI_TICH_TANG : 0) + 1);
}

const char* biTichName(const uint8_t index) { return BI_TICH_NAMES[index < BI_TICH_COUNT ? index : 0]; }

bool biTichLearned(const State& state, const uint8_t index) {
  return index < BI_TICH_COUNT && (state.biTich & (1U << index)) != 0;
}

bool biTichActive(const State& state, const Element element, const uint8_t tang) {
  const auto e = static_cast<uint8_t>(element);
  if (e >= ELEMENT_COUNT || tang < 1 || tang > BI_TICH_TANG) return false;
  return biTichLearned(state, biTichIndex(element, tang)) && state.rootLinhKhi[e] >= BI_TICH_ROOT[tang - 1];
}

bool canLearnBiTich(const State& state, const uint8_t index) {
  if (!inSect(state) || index >= BI_TICH_COUNT || biTichLearned(state, index)) return false;
  const uint8_t t = biTichTang(index) - 1;
  return state.sectRank >= BI_TICH_RANK[t] && state.congHien >= BI_TICH_COST[t];
}

bool learnBiTich(State& state, const uint8_t index) {
  if (!canLearnBiTich(state, index)) return false;
  state.congHien -= BI_TICH_COST[biTichTang(index) - 1];
  state.biTich = static_cast<uint16_t>(state.biTich | (1U << index));
  return true;
}

uint8_t rollQuestItem(State& state, const QuestItemKind kind, const uint8_t (&percents)[QUEST_ITEM_GRADES]) {
  if (!inSect(state)) return 0;
  const uint32_t roll = gameRandom(state) % 100U;
  uint32_t edge = 0;
  for (int g = QUEST_ITEM_GRADES - 1; g >= 0; --g) {
    if (g == QUEST_ITEM_GRADES - 1 && state.realm < QUEST_ITEM_TOP_REALM) continue;
    edge += percents[g];
    if (roll < edge) {
      const uint8_t item = static_cast<uint8_t>(static_cast<uint8_t>(kind) * QUEST_ITEM_GRADES + g);
      if (state.questItems[item] >= QUEST_ITEM_MAX) return 0;
      ++state.questItems[item];
      return static_cast<uint8_t>(item + 1);
    }
  }
  return 0;
}

}  // namespace vanquyen

#endif
