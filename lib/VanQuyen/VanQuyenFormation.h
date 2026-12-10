#pragma once

#if defined(CROSSINK_ENABLE_VANQUYEN)

#include <cstdint>

#include "VanQuyenGame.h"

// Trận pháp (docs/development/vanquyen-tran-phap.md): three formations in the
// động phủ, three levels each, bought with linh thạch from a realm on. A level
// bought stays through chuyển thế, but in a new life a level runs only from its
// realm again. Every running level keeps FORMATION_UPKEEP_PERCENT of the linh
// thạch the player receives (addLinhThach), so upkeep is never owed.
namespace vanquyen {

enum class Formation : uint8_t { TuLinh, HoSon, ThanhTam };

constexpr uint8_t FORMATION_LEVELS = 3;
constexpr uint32_t FORMATION_PRICE[FORMATION_COUNT][FORMATION_LEVELS] = {
    {150, 450, 1000},  // Tụ Linh Trận
    {100, 350, 900},   // Hộ Sơn Trận
    {125, 400, 750},   // Thanh Tâm Trận
};
constexpr uint8_t FORMATION_REALM[FORMATION_COUNT][FORMATION_LEVELS] = {
    {1, 3, 5},  // Trúc Cơ, Nguyên Anh, Luyện Hư
    {1, 2, 4},  // Trúc Cơ, Kết Đan, Hóa Thần
    {2, 4, 6},  // Kết Đan, Hóa Thần, Hợp Thể
};
constexpr uint8_t FORMATION_FIRST_REALM = 1;
constexpr uint8_t TU_LINH_PERCENT[FORMATION_LEVELS + 1] = {0, 2, 3, 5};      // more linh khí from reading
constexpr uint8_t HO_SON_PERCENT[FORMATION_LEVELS + 1] = {0, 5, 8, 10};      // less damage to the cultivator
constexpr uint8_t THANH_TAM_PERCENT[FORMATION_LEVELS + 1] = {0, 5, 10, 15};  // off the tâm ma's stats
constexpr uint8_t HO_SON_FIELD_LEVEL = 2;     // covers every plot of the linh điền from the weather
constexpr uint8_t THANH_TAM_DAO_LEVEL = 2;    // a broken streak costs half the đạo tâm
constexpr uint8_t FORMATION_UPKEEP_PERCENT = 2;  // of linh thạch received, per running level

// Levels bought (0-3) and levels running now (capped by the realm).
uint8_t formationLevel(const State& state, Formation f);
uint8_t formationActive(const State& state, Formation f);
// The next level's price and realm; 0 / 0xFF when all are bought.
uint32_t formationNextPrice(const State& state, Formation f);
uint8_t formationNextRealm(const State& state, Formation f);
// The next level can be bought now (realm reached, linh thạch enough).
bool canBuyFormation(const State& state, Formation f);
bool buyFormation(State& state, Formation f);
// Percent of linh thạch received that the running formations keep (2 a level).
uint8_t formationUpkeepPercent(const State& state);
// Adds linh thạch received, less the formations' upkeep; returns what was kept by the player.
uint32_t addLinhThach(State& state, uint32_t amount);

}  // namespace vanquyen

#endif
