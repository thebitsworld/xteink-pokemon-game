#if defined(CROSSINK_ENABLE_VANQUYEN)

#include "VanQuyenDisciple.h"

#include <algorithm>
#include <cstdio>

#include "VanQuyenFormation.h"
#include "VanQuyenSect.h"

namespace vanquyen {

namespace {

// Hán Việt names, none of a well-known novel's character.
constexpr const char* FAMILIES[DISCIPLE_FAMILIES] = {"Lâm", "Tô", "Diệp", "Hàn", "Lục", "Mạc", "Tần", "Bạch"};
constexpr const char* GIVEN_NAMES[DISCIPLE_GIVEN_NAMES] = {
    "Thanh Vân",    "Tiểu Ngư", "Nguyệt Hoa", "Minh Viễn", "Tử Yên",  "Thiên Hành", "Như Tuyết", "Hạo Nhiên",
    "Linh Nhi",     "Trường Phong", "Mộng Dao", "Tử Kỳ",  "Ngọc Đình", "Kiếm Tâm", "Thư Ngữ",   "Vô Song",
};

uint8_t addCapped(uint8_t& held, const uint8_t max, const uint32_t amount) {
  const uint32_t room = held < max ? static_cast<uint32_t>(max - held) : 0U;
  const auto given = static_cast<uint8_t>(std::min(room, amount));
  held = static_cast<uint8_t>(held + given);
  return given;
}

void addNews8(uint8_t& field, const uint32_t amount) {
  field = static_cast<uint8_t>(std::min<uint32_t>(0xFFU, field + amount));
}

// One errand comes back: its gift goes straight into the stores.
void errandReturns(State& state, const Disciple& d, CreditEvents& events) {
  DiscipleNews& news = state.discipleNews;
  const uint8_t r = std::min<uint8_t>(d.realm, QUEST_ITEM_GRADES - 1);
  const auto e = static_cast<uint8_t>(discipleElement(d));
  const auto item = [&](const QuestItemKind kind) {
    if (giveQuestItem(state, static_cast<uint8_t>(static_cast<uint8_t>(kind) * QUEST_ITEM_GRADES + r)) != 0) {
      addNews8(news.items, 1);
    }
  };
  switch (static_cast<Errand>(d.errand)) {
    case Errand::HaiThuoc:
      addNews8(news.herbs, addCapped(state.herbs[e], HERB_MAX, DISCIPLE_HERBS + r));
      if (gameRandom(state) % DISCIPLE_LINH_MOC_ONE_IN == 0) item(QuestItemKind::LinhMoc);
      break;
    case Errand::SanYeu: {
      const uint32_t dan = DISCIPLE_YEU_DAN + (d.realm >= 2 ? 1U : 0U);
      const uint32_t room = 0xFFFFU - state.yeuDan;
      const uint32_t given = std::min(room, dan);
      state.yeuDan = static_cast<uint16_t>(state.yeuDan + given);
      addNews8(news.yeuDan, given);
      item(QuestItemKind::YeuCot);
      break;
    }
    case Errand::KhaiKhoang: {
      const uint32_t got = addLinhThach(state, DISCIPLE_LINH_THACH + DISCIPLE_LINH_THACH_PER_REALM * d.realm);
      news.linhThach = static_cast<uint16_t>(std::min<uint32_t>(0xFFFFU, news.linhThach + got));
      item(QuestItemKind::KhoangThach);
      break;
    }
    case Errand::BeQuan:
      return;
  }
  addNews8(news.returns, 1);
  if (events.discipleReturns < 0xFF) ++events.discipleReturns;
}

// Breakthroughs on the disciple's own linh khí; Nguyên Anh is xuất sư.
void advance(State& state, const uint8_t slot, CreditEvents* events) {
  Disciple& d = state.disciples[slot];
  while (d.element != 0 && d.linhKhi >= discipleNextLinhKhi(d.realm)) {
    if (d.realm + 1 < DISCIPLE_GRADUATE_REALM) {
      ++d.realm;
      continue;
    }
    // Xuất sư: a Thượng phẩm pháp bảo of its element and linh thạch, and the slot is free.
    DiscipleNews& news = state.discipleNews;
    const Element element = discipleElement(d);
    const uint8_t type = phapBaoType(element, static_cast<PhapBaoKind>(gameRandom(state) % PHAP_BAO_KINDS));
    news.graduateItem = addPhapBao(state, type, DISCIPLE_GRADUATE_PHAP_BAO_GRADE)
                            ? static_cast<uint8_t>(phapBaoItem(type, DISCIPLE_GRADUATE_PHAP_BAO_GRADE) + 1)
                            : 0;
    addLinhThach(state, DISCIPLE_GRADUATE_LINH_THACH);
    news.graduateName = static_cast<uint8_t>(d.name + 1);
    if (state.graduated < 0xFFFFU) ++state.graduated;
    state.sectNews |= SECT_NEWS_DISCIPLE;
    d = Disciple{};
    if (events != nullptr) events->discipleGraduated = true;
    return;
  }
}

}  // namespace

uint8_t discipleSlots(const State& state) {
  if (!inSect(state)) return 0;
  uint8_t slots = 0;
  for (const uint8_t realm : DISCIPLE_REALM) slots = static_cast<uint8_t>(slots + (state.realm >= realm ? 1 : 0));
  return slots;
}

uint8_t discipleCount(const State& state) {
  uint8_t n = 0;
  for (const Disciple& d : state.disciples) n = static_cast<uint8_t>(n + (d.element != 0 ? 1 : 0));
  return n;
}

bool discipleActive(const State& state, const uint8_t slot) {
  return slot < DISCIPLE_SLOTS && state.disciples[slot].element != 0;
}

Element discipleElement(const Disciple& disciple) {
  return static_cast<Element>(disciple.element == 0 ? 0 : (disciple.element - 1) % ELEMENT_COUNT);
}

void discipleName(const uint8_t name, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  std::snprintf(out, outSize, "%s %s", FAMILIES[(name >> 4) % DISCIPLE_FAMILIES],
                GIVEN_NAMES[(name & 0x0F) % DISCIPLE_GIVEN_NAMES]);
}

uint32_t discipleNextLinhKhi(const uint8_t realm) {
  return realmInfo(static_cast<uint8_t>(std::min<uint8_t>(realm, DISCIPLE_GRADUATE_REALM - 1) + 1)).threshold;
}

bool candidateWaits(const State& state) {
  return state.candidate != 0 && discipleCount(state) < discipleSlots(state);
}

void creditDisciples(State& state, const uint16_t minutes, const uint32_t percentUnits, const Element element,
                     CreditEvents& events) {
  for (uint8_t slot = 0; slot < DISCIPLE_SLOTS; ++slot) {
    Disciple& d = state.disciples[slot];
    if (d.element == 0) continue;
    const bool beQuan = d.errand == static_cast<uint8_t>(Errand::BeQuan);
    uint32_t percent = discipleElement(d) == element ? 100U * DISCIPLE_SAME_ELEMENT_TIMES : 100U;
    if (beQuan) percent = percent * DISCIPLE_BE_QUAN_PERCENT / 100U;
    const uint64_t gain = static_cast<uint64_t>(DISCIPLE_LINH_KHI_PER_MINUTE) * percentUnits * percent / 10000U;
    d.linhKhi = static_cast<uint32_t>(std::min<uint64_t>(UINT32_MAX, d.linhKhi + gain));
    if (!beQuan) {
      uint32_t errand = static_cast<uint32_t>(d.errandMinutes) + minutes;
      while (errand >= DISCIPLE_ERRAND_MINUTES) {
        errand -= DISCIPLE_ERRAND_MINUTES;
        errandReturns(state, d, events);
      }
      d.errandMinutes = static_cast<uint16_t>(errand);
    }
    advance(state, slot, &events);
  }
}

bool rollCandidate(State& state) {
  if (state.candidate != 0 || discipleCount(state) >= discipleSlots(state)) return false;
  uint8_t name = 0;
  for (int tries = 0; tries < 4; ++tries) {
    const uint32_t roll = gameRandom(state);
    name = static_cast<uint8_t>(((roll % DISCIPLE_FAMILIES) << 4) | ((roll / DISCIPLE_FAMILIES) % DISCIPLE_GIVEN_NAMES));
    bool taken = false;
    for (const Disciple& d : state.disciples) taken = taken || (d.element != 0 && d.name == name);
    if (!taken) break;
  }
  state.candidate = static_cast<uint8_t>(name + 1);
  state.candidateElement = static_cast<uint8_t>(gameRandom(state) % ELEMENT_COUNT);
  state.sectNews |= SECT_NEWS_DISCIPLE;
  return true;
}

bool acceptCandidate(State& state) {
  if (!candidateWaits(state)) return false;
  for (Disciple& d : state.disciples) {
    if (d.element != 0) continue;
    d = Disciple{};
    d.name = static_cast<uint8_t>(state.candidate - 1);
    d.element = static_cast<uint8_t>(state.candidateElement % ELEMENT_COUNT + 1);
    d.errand = static_cast<uint8_t>(Errand::HaiThuoc);
    state.candidate = 0;
    state.candidateElement = 0;
    return true;
  }
  return false;
}

bool declineCandidate(State& state) {
  if (state.candidate == 0) return false;
  state.candidate = 0;
  state.candidateElement = 0;
  return true;
}

bool setErrand(State& state, const uint8_t slot, const Errand errand) {
  if (!discipleActive(state, slot) || static_cast<uint8_t>(errand) >= ERRAND_COUNT ||
      state.disciples[slot].errand == static_cast<uint8_t>(errand)) {
    return false;
  }
  state.disciples[slot].errand = static_cast<uint8_t>(errand);
  return true;
}

bool canGuideDisciple(const State& state, const uint8_t slot, const uint32_t today) {
  return discipleActive(state, slot) && today != 0 && state.guideDay != today &&
         state.pills[static_cast<uint8_t>(Pill::TuKhi)] > 0;
}

bool guideDisciple(State& state, const uint8_t slot, const uint32_t today) {
  if (!canGuideDisciple(state, slot, today)) return false;
  --state.pills[static_cast<uint8_t>(Pill::TuKhi)];
  state.guideDay = today;
  Disciple& d = state.disciples[slot];
  d.linhKhi = static_cast<uint32_t>(std::min<uint64_t>(UINT32_MAX, static_cast<uint64_t>(d.linhKhi) + DISCIPLE_GUIDE_LINH_KHI));
  advance(state, slot, nullptr);
  return true;
}

bool dismissDisciple(State& state, const uint8_t slot) {
  if (!discipleActive(state, slot)) return false;
  state.disciples[slot] = Disciple{};
  return true;
}

void clearDiscipleNews(State& state, const bool graduation) {
  DiscipleNews& n = state.discipleNews;
  if (graduation) {
    n.graduateName = 0;
    n.graduateItem = 0;
    return;
  }
  n.returns = 0;
  n.herbs = 0;
  n.yeuDan = 0;
  n.linhThach = 0;
  n.items = 0;
}

}  // namespace vanquyen

#endif
