#pragma once

#include <VanQuyenBattle.h>
#include <VanQuyenGame.h>

#include <cstddef>
#include <cstdint>

// xteink-pokemon: the game's names in the reader's language. lib/VanQuyen keeps its Vietnamese names for the
// tests and the log; every screen takes them from here (STR_VQ_REALM_0.., STR_VQ_SPECIES_0.. in the I18n tables).
namespace vqtext {

const char* realmName(uint8_t realm);
void subStageName(uint8_t realm, uint8_t stage, char* out, size_t outSize);
const char* elementName(vanquyen::Element element);
const char* lifeTitle(uint8_t lives);  // "" for the first life
const char* gradeName(vanquyen::Grade grade);
const char* speciesName(uint8_t species);
const char* herbName(vanquyen::Element element);
// Linh điền: the bad weather of a plant's overcoming season ("Sương giá" for Hỏa).
const char* weatherName(vanquyen::Element plant);
const char* pillName(vanquyen::Pill pill);
const char* loDanName(uint8_t lo);
void phapBaoName(uint8_t item, char* out, size_t outSize);
const char* phapBaoGradeName(uint8_t grade);
void moveName(const vanquyen::Move& move, char* out, size_t outSize);
// A bí tịch (VanQuyenSect.h): its name and what it does.
const char* biTichName(uint8_t index);
const char* biTichEffect(uint8_t index);
// Tiết khí 0..23 from Xuân phân; a lễ's name and what it gives ("" for None).
const char* termName(uint8_t term);
const char* festivalName(vanquyen::Festival festival);
const char* festivalEffect(vanquyen::Festival festival);
const char* biCanhName(vanquyen::Element element);
const char* yeuVuongName(vanquyen::Element element);

}  // namespace vqtext
