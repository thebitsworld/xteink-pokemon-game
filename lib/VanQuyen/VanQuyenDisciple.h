#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstddef>
#include <cstdint>

#include "VanQuyenGame.h"

// Đệ tử (docs/development/vanquyen-de-tu.md): from Nguyên Anh a sect member
// takes disciples, one more at Luyện Hư and at Đại Thừa. They cultivate on the
// master's verified reading minutes (their own linh khí, never the master's),
// run errands that bring gifts home every DISCIPLE_ERRAND_MINUTES, and
// graduate (xuất sư) at Nguyên Anh, leaving a Thượng phẩm pháp bảo and linh
// thạch. They stay through chuyển thế; new ones come only while the realm
// allows them.
namespace vanquyen {

constexpr uint8_t DISCIPLE_REALM[DISCIPLE_SLOTS] = {3, 5, 7};  // Nguyên Anh, Luyện Hư, Đại Thừa
constexpr uint32_t DISCIPLE_LINH_KHI_PER_MINUTE = 11;           // half the master's
constexpr uint8_t DISCIPLE_SAME_ELEMENT_TIMES = 2;              // a book of its element
constexpr uint8_t DISCIPLE_BE_QUAN_PERCENT = 150;               // bế quan: no errand
constexpr uint8_t DISCIPLE_GRADUATE_REALM = 3;                  // Nguyên Anh: xuất sư
constexpr uint16_t DISCIPLE_ERRAND_MINUTES = 120;
constexpr uint8_t DISCIPLE_HERBS = 2;                 // hái thuốc: + its realm
constexpr uint8_t DISCIPLE_LINH_MOC_ONE_IN = 3;       // hái thuốc: a linh mộc one return in three
constexpr uint8_t DISCIPLE_YEU_DAN = 1;               // săn yêu: one more from Kết Đan
constexpr uint32_t DISCIPLE_LINH_THACH = 15;          // khai khoáng
constexpr uint32_t DISCIPLE_LINH_THACH_PER_REALM = 10;
constexpr uint8_t DISCIPLE_GRADUATE_PHAP_BAO_GRADE = 2;  // Thượng phẩm
constexpr uint32_t DISCIPLE_GRADUATE_LINH_THACH = 100;
constexpr uint32_t DISCIPLE_GUIDE_LINH_KHI = TU_KHI_LINH_KHI;  // chỉ điểm: one Tụ Khí Đan a day
constexpr uint8_t DISCIPLE_FAMILIES = 8;
constexpr uint8_t DISCIPLE_GIVEN_NAMES = 16;

// Disciples the realm allows now (0 before Nguyên Anh or outside the sect).
uint8_t discipleSlots(const State& state);
uint8_t discipleCount(const State& state);
bool discipleActive(const State& state, uint8_t slot);
Element discipleElement(const Disciple& disciple);
// "Lâm Thanh Vân" (a Vietnamese proper noun in every language).
void discipleName(uint8_t name, char* out, size_t outSize);
// Linh khí a disciple at `realm` needs for the next realm (Nguyên Anh: xuất sư).
uint32_t discipleNextLinhKhi(uint8_t realm);
// Someone asks to join and there is room.
bool candidateWaits(const State& state);

// Verified minutes (called by creditMinutes): `percentUnits` are the minutes'
// percents after the daily cap, `element` the book's.
void creditDisciples(State& state, uint16_t minutes, uint32_t percentUnits, Element element, CreditEvents& events);
// A reading day: someone asks to join when none waits, the sect is joined and
// the realm has room. True when one came now.
bool rollCandidate(State& state);

// Player actions; false (state unchanged) when not allowed.
bool acceptCandidate(State& state);
bool declineCandidate(State& state);  // the next reading day brings another
bool setErrand(State& state, uint8_t slot, Errand errand);
bool canGuideDisciple(const State& state, uint8_t slot, uint32_t today);
bool guideDisciple(State& state, uint8_t slot, uint32_t today);  // one Tụ Khí Đan, one a day for all
bool dismissDisciple(State& state, uint8_t slot);               // leaves, no gift
// The news shown: the gifts, or (`graduation`) who graduated and what it left.
void clearDiscipleNews(State& state, bool graduation = false);

}  // namespace vanquyen

#endif
