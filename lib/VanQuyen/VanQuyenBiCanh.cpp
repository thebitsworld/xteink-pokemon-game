#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenBiCanh.h"

#include "VanQuyenSect.h"

#include <algorithm>

namespace vanquyen {

namespace {

struct BiCanhInfo {
  const char* name;
  const char* boss;
  const char* bossSlug;
};

constexpr BiCanhInfo BI_CANH[ELEMENT_COUNT] = {
    {"Kim Sơn Cốc", "Kim Giác Yêu Vương", "kim-giac-yeu-vuong"},
    {"Vạn Mộc Lâm", "Thiên Niên Thụ Yêu", "thien-nien-thu-yeu"},
    {"Huyền Thủy Đàm", "Cửu Đầu Thủy Xà", "cuu-dau-thuy-xa"},
    {"Xích Diễm Sơn", "Viêm Ma Bằng", "viem-ma-bang"},
    {"Hoàng Sa Mạc", "Hoàng Tuyền Cự Hạt", "hoang-tuyen-cu-hat"},
};

constexpr uint8_t BOSS_TILE = BI_CANH_TILES - 1;

uint8_t el(const Element e) {
  const auto v = static_cast<uint8_t>(e);
  return v < ELEMENT_COUNT ? v : 0;
}

uint32_t mix(uint32_t x) {
  x ^= x >> 16;
  x *= 0x7FEB352DU;
  x ^= x >> 15;
  x *= 0x846CA68BU;
  x ^= x >> 16;
  return x;
}

// The tiles of the map: Start in the top-left corner, the yêu vương in the
// bottom-right one, the rest shuffled from the seed.
void layout(const State& state, Tile (&out)[BI_CANH_TILES]) {
  uint8_t order[BI_CANH_TILES - 2];
  for (uint8_t i = 0; i < sizeof(order); ++i) order[i] = static_cast<uint8_t>(i + 1);
  uint32_t r = mix(state.biCanhSeed ^ (0x9E3779B9U * state.biCanh));
  for (uint8_t i = sizeof(order) - 1; i > 0; --i) {
    r = mix(r + i);
    std::swap(order[i], order[r % (i + 1U)]);
  }
  for (Tile& t : out) t = Tile::Empty;
  uint8_t n = 0;
  const auto place = [&](const Tile tile, const uint8_t count) {
    for (uint8_t i = 0; i < count && n < sizeof(order); ++i) out[order[n++]] = tile;
  };
  place(Tile::YeuThu, BI_CANH_YEU_THU_TILES);
  place(Tile::Herb, BI_CANH_HERB_TILES);
  place(Tile::Chest, BI_CANH_CHEST_TILES);
  place(Tile::Spring, BI_CANH_SPRING_TILES);
  out[0] = Tile::Start;
  out[BOSS_TILE] = Tile::Boss;
}

void markVisited(State& state, const uint8_t index) {
  if (index < BI_CANH_TILES) state.biCanhVisited[index / 8] |= static_cast<uint8_t>(1U << (index % 8));
}

bool neighbour(const uint8_t index, const Direction d, uint8_t& out) {
  const int row = index / BI_CANH_COLS;
  const int col = index % BI_CANH_COLS;
  int r = row;
  int c = col;
  switch (d) {
    case Direction::Up:
      --r;
      break;
    case Direction::Right:
      ++c;
      break;
    case Direction::Down:
      ++r;
      break;
    case Direction::Left:
      --c;
      break;
  }
  if (r < 0 || c < 0 || r >= BI_CANH_ROWS || c >= BI_CANH_COLS) return false;
  out = static_cast<uint8_t>(r * BI_CANH_COLS + c);
  return true;
}

void openChest(State& state, StepOutcome& out) {
  noteQuest(state, QuestKind::Chest);
  out.questItem = rollQuestItem(state, QuestItemKind::KhoangThach, CHEST_DROP_PERCENT);
  // The Kim bí tịch of tầng 3: never an empty hand.
  if (out.questItem == 0 && biTichActive(state, Element::Kim, 3)) {
    out.questItem = giveQuestItem(state, static_cast<uint8_t>(QuestItemKind::KhoangThach) * QUEST_ITEM_GRADES);
  }
  const uint32_t pick = gameRandom(state) % 100U;
  if (pick < 60) {
    out.linhThach = 20U + 10U * state.realm;
    state.linhThach += out.linhThach;
  } else if (pick < 85) {
    const uint8_t type =
        static_cast<uint8_t>(el(biCanhElement(state)) * PHAP_BAO_KINDS + gameRandom(state) % PHAP_BAO_KINDS);
    if (addPhapBao(state, type, 0)) out.phapBao = static_cast<uint8_t>(type * PHAP_BAO_GRADES + 1);
  } else {
    Grade grade = Grade::Pham;
    if (addRolledEgg(state, &grade)) out.egg = static_cast<uint8_t>(static_cast<uint8_t>(grade) + 1);
  }
}

}  // namespace

const char* biCanhName(const Element element) { return BI_CANH[el(element)].name; }
const char* yeuVuongName(const Element element) { return BI_CANH[el(element)].boss; }
const char* yeuVuongSlug(const Element element) { return BI_CANH[el(element)].bossSlug; }

bool biCanhOpen(const State& state) { return state.realm >= BI_CANH_MIN_REALM; }
bool inBiCanh(const State& state) { return state.biCanh != 0 && state.biCanh <= ELEMENT_COUNT; }
Element biCanhElement(const State& state) { return static_cast<Element>(inBiCanh(state) ? state.biCanh - 1 : 0); }

bool enterBiCanh(State& state, const Element element) {
  if (!biCanhOpen(state) || inBiCanh(state) || el(element) != static_cast<uint8_t>(element)) return false;
  state.biCanh = static_cast<uint8_t>(static_cast<uint8_t>(element) + 1);
  state.biCanhSeed = gameRandom(state) | 1U;
  state.biCanhPos = 0;
  for (uint8_t& v : state.biCanhVisited) v = 0;
  markVisited(state, 0);
  return true;
}

bool abandonBiCanh(State& state) {
  if (!inBiCanh(state)) return false;
  state.biCanh = 0;
  state.biCanhPos = 0;
  for (uint8_t& v : state.biCanhVisited) v = 0;
  return true;
}

Tile biCanhTile(const State& state, const uint8_t index) {
  if (index >= BI_CANH_TILES) return Tile::Empty;
  Tile tiles[BI_CANH_TILES];
  layout(state, tiles);
  return tiles[index];
}

bool tileVisited(const State& state, const uint8_t index) {
  return index < BI_CANH_TILES && (state.biCanhVisited[index / 8] & (1U << (index % 8))) != 0;
}

bool tileVisible(const State& state, const uint8_t index) {
  if (index >= BI_CANH_TILES) return false;
  if (tileVisited(state, index) || index == BOSS_TILE) return true;
  for (const Direction d : {Direction::Up, Direction::Right, Direction::Down, Direction::Left}) {
    uint8_t n = 0;
    if (neighbour(index, d, n) && tileVisited(state, n)) return true;
  }
  if (biCanhTile(state, index) != Tile::Chest) return false;
  if (hasJob(state, KIM_THU)) return true;
  // The Kim bí tịch of tầng 2: chests a few steps away.
  if (!biTichActive(state, Element::Kim, 2)) return false;
  const int dr = static_cast<int>(index / BI_CANH_COLS) - static_cast<int>(state.biCanhPos / BI_CANH_COLS);
  const int dc = static_cast<int>(index % BI_CANH_COLS) - static_cast<int>(state.biCanhPos % BI_CANH_COLS);
  return (dr < 0 ? -dr : dr) + (dc < 0 ? -dc : dc) <= BI_TICH_CHEST_SIGHT;
}

uint8_t stepCost(const State& state) { return hasJob(state, PHONG_LANG) ? 1 : BI_CANH_STEP_COST; }

void tileYeuThu(const State& state, const uint8_t index, uint8_t& species, Grade& grade) {
  const uint32_t h = mix(state.biCanhSeed + 0x51ED27U * (index + 1U));
  species =
      static_cast<uint8_t>(YEU_THU_FIRST + el(biCanhElement(state)) * YEU_THU_PER_ELEMENT + h % YEU_THU_PER_ELEMENT);
  grade = gradeForRoll(state.realm, h >> 8);
}

StepOutcome stepBiCanh(State& state, const Direction direction) {
  StepOutcome out;
  if (!inBiCanh(state)) return out;
  uint8_t target = 0;
  if (!neighbour(state.biCanhPos, direction, target)) return out;
  const uint8_t cost = stepCost(state);
  if (state.theLuc < cost) {
    out.result = StepResult::NoTheLuc;
    return out;
  }
  out.target = target;
  out.tile = biCanhTile(state, target);
  out.firstVisit = !tileVisited(state, target);
  // The Thổ bí tịch of tầng 3: some steps are free.
  const bool free = biTichActive(state, Element::Tho, 3) && gameRandom(state) % 100U < BI_TICH_FREE_STEP_PERCENT;
  if (!free) state.theLuc = static_cast<uint8_t>(state.theLuc - cost);
  if (out.firstVisit && out.tile == Tile::YeuThu) {
    out.result = StepResult::Fight;
    return out;
  }
  if (out.firstVisit && out.tile == Tile::Boss) {
    out.result = StepResult::Boss;
    return out;
  }
  out.result = StepResult::Moved;
  state.biCanhPos = target;
  markVisited(state, target);
  if (!out.firstVisit) return out;
  switch (out.tile) {
    case Tile::Herb: {
      uint8_t& held = state.herbs[el(biCanhElement(state))];
      const uint8_t n = static_cast<uint8_t>(std::min<uint32_t>(1U + gameRandom(state) % 2U, HERB_MAX - held));
      held = static_cast<uint8_t>(held + n);
      out.herbs = n;
      out.questItem = rollQuestItem(state, QuestItemKind::LinhMoc, HERB_TILE_DROP_PERCENT);
      break;
    }
    case Tile::Chest:
      openChest(state, out);
      break;
    case Tile::Spring:
      state.wound = state.wound > SPRING_HEAL_PERCENT ? static_cast<uint8_t>(state.wound - SPRING_HEAL_PERCENT) : 0;
      for (uint8_t i = 0; i < state.beastCount; ++i) {
        Beast& b = state.beasts[i];
        b.wound = b.wound > SPRING_HEAL_PERCENT ? static_cast<uint8_t>(b.wound - SPRING_HEAL_PERCENT) : 0;
        if (b.wound == 0) b.flags &= static_cast<uint8_t>(~BEAST_FAINTED);
      }
      out.healed = true;
      break;
    default:
      break;
  }
  return out;
}

void biCanhAfterBattle(State& state, const Battle& battle, BattleReward& reward) {
  if (!inBiCanh(state)) return;
  if (battle.kind == BattleKind::BiCanh) {
    if (battle.outcome == Outcome::Won || battle.outcome == Outcome::Captured) {
      state.biCanhPos = battle.tile;
      markVisited(state, battle.tile);
    }
    return;
  }
  if (battle.kind != BattleKind::YeuVuong || battle.outcome != Outcome::Won) return;
  const uint8_t e = el(biCanhElement(state));
  reward.linhThach += YEU_VUONG_LINH_THACH;
  state.linhThach += YEU_VUONG_LINH_THACH;
  reward.yeuDan = YEU_VUONG_YEU_DAN;
  state.yeuDan = static_cast<uint16_t>(std::min<uint32_t>(0xFFFFU, state.yeuDan + YEU_VUONG_YEU_DAN));
  const uint8_t type = static_cast<uint8_t>(e * PHAP_BAO_KINDS + gameRandom(state) % PHAP_BAO_KINDS);
  if (addPhapBao(state, type, YEU_VUONG_PHAP_BAO_GRADE)) {
    reward.phapBao = static_cast<uint8_t>(type * PHAP_BAO_GRADES + YEU_VUONG_PHAP_BAO_GRADE + 1);
  }
  if (state.biCanhWins < 0xFFFFU) ++state.biCanhWins;
  noteQuest(state, QuestKind::YeuVuong);
  reward.biCanhDone = true;
  abandonBiCanh(state);  // the map is done: the next one is new
}

}  // namespace vanquyen

#endif
