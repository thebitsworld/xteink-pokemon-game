#include "VanQuyenNames.h"

#include <I18n.h>

#include <cstdio>

namespace vqtext {
namespace {

using vanquyen::Element;

constexpr StrId REALMS[vanquyen::REALM_COUNT] = {
    StrId::STR_VQ_REALM_0, StrId::STR_VQ_REALM_1, StrId::STR_VQ_REALM_2, StrId::STR_VQ_REALM_3, StrId::STR_VQ_REALM_4,
    StrId::STR_VQ_REALM_5, StrId::STR_VQ_REALM_6, StrId::STR_VQ_REALM_7, StrId::STR_VQ_REALM_8, StrId::STR_VQ_REALM_9,
};
constexpr StrId STAGES[4] = {StrId::STR_VQ_STAGE_0, StrId::STR_VQ_STAGE_1, StrId::STR_VQ_STAGE_2,
                             StrId::STR_VQ_STAGE_3};
constexpr StrId ELEMENTS[vanquyen::ELEMENT_COUNT] = {StrId::STR_VQ_ELEM_0, StrId::STR_VQ_ELEM_1, StrId::STR_VQ_ELEM_2,
                                                     StrId::STR_VQ_ELEM_3, StrId::STR_VQ_ELEM_4};
constexpr StrId LIFE_TITLES[4] = {StrId::STR_VQ_LIFE_TITLE_0, StrId::STR_VQ_LIFE_TITLE_1, StrId::STR_VQ_LIFE_TITLE_2,
                                  StrId::STR_VQ_LIFE_TITLE_3};
constexpr StrId GRADES[vanquyen::GRADE_COUNT] = {StrId::STR_VQ_GRADE_0, StrId::STR_VQ_GRADE_1, StrId::STR_VQ_GRADE_2,
                                                 StrId::STR_VQ_GRADE_3, StrId::STR_VQ_GRADE_4};
constexpr StrId SPECIES[vanquyen::SPECIES_COUNT] = {
    StrId::STR_VQ_SPECIES_0,  StrId::STR_VQ_SPECIES_1,  StrId::STR_VQ_SPECIES_2,  StrId::STR_VQ_SPECIES_3,
    StrId::STR_VQ_SPECIES_4,  StrId::STR_VQ_SPECIES_5,  StrId::STR_VQ_SPECIES_6,  StrId::STR_VQ_SPECIES_7,
    StrId::STR_VQ_SPECIES_8,  StrId::STR_VQ_SPECIES_9,  StrId::STR_VQ_SPECIES_10, StrId::STR_VQ_SPECIES_11,
    StrId::STR_VQ_SPECIES_12, StrId::STR_VQ_SPECIES_13, StrId::STR_VQ_SPECIES_14, StrId::STR_VQ_SPECIES_15,
    StrId::STR_VQ_SPECIES_16, StrId::STR_VQ_SPECIES_17, StrId::STR_VQ_SPECIES_18, StrId::STR_VQ_SPECIES_19,
    StrId::STR_VQ_SPECIES_20, StrId::STR_VQ_SPECIES_21, StrId::STR_VQ_SPECIES_22, StrId::STR_VQ_SPECIES_23,
    StrId::STR_VQ_SPECIES_24, StrId::STR_VQ_SPECIES_25, StrId::STR_VQ_SPECIES_26, StrId::STR_VQ_SPECIES_27,
    StrId::STR_VQ_SPECIES_28, StrId::STR_VQ_SPECIES_29,
};
constexpr StrId HERBS[vanquyen::ELEMENT_COUNT] = {StrId::STR_VQ_HERB_0, StrId::STR_VQ_HERB_1, StrId::STR_VQ_HERB_2,
                                                  StrId::STR_VQ_HERB_3, StrId::STR_VQ_HERB_4};
constexpr StrId PILLS[vanquyen::PILL_COUNT] = {StrId::STR_VQ_PILL_0, StrId::STR_VQ_PILL_1, StrId::STR_VQ_PILL_2,
                                               StrId::STR_VQ_PILL_3, StrId::STR_VQ_PILL_4};
// The element words of pháp bảo and of công pháp moves ("Canh Kim" / "Sharp Metal").
constexpr StrId ART_PREFIXES[vanquyen::ELEMENT_COUNT] = {StrId::STR_VQ_ART_PREFIX_0, StrId::STR_VQ_ART_PREFIX_1,
                                                         StrId::STR_VQ_ART_PREFIX_2, StrId::STR_VQ_ART_PREFIX_3,
                                                         StrId::STR_VQ_ART_PREFIX_4};
constexpr StrId PB_KINDS[vanquyen::PHAP_BAO_KINDS] = {StrId::STR_VQ_PB_KIND_0, StrId::STR_VQ_PB_KIND_1,
                                                      StrId::STR_VQ_PB_KIND_2, StrId::STR_VQ_PB_KIND_3,
                                                      StrId::STR_VQ_PB_KIND_4, StrId::STR_VQ_PB_KIND_5};
constexpr StrId PB_GRADES[vanquyen::PHAP_BAO_GRADES] = {StrId::STR_VQ_PB_GRADE_0, StrId::STR_VQ_PB_GRADE_1,
                                                        StrId::STR_VQ_PB_GRADE_2, StrId::STR_VQ_PB_GRADE_3};
constexpr StrId MOVE_KINDS[4] = {StrId::STR_VQ_MOVE_KIND_0, StrId::STR_VQ_MOVE_KIND_1, StrId::STR_VQ_MOVE_KIND_2,
                                 StrId::STR_VQ_MOVE_KIND_3};
constexpr StrId BI_CANH[vanquyen::ELEMENT_COUNT] = {StrId::STR_VQ_BI_CANH_0, StrId::STR_VQ_BI_CANH_1,
                                                    StrId::STR_VQ_BI_CANH_2, StrId::STR_VQ_BI_CANH_3,
                                                    StrId::STR_VQ_BI_CANH_4};
constexpr StrId KINGS[vanquyen::ELEMENT_COUNT] = {StrId::STR_VQ_KING_0, StrId::STR_VQ_KING_1, StrId::STR_VQ_KING_2,
                                                  StrId::STR_VQ_KING_3, StrId::STR_VQ_KING_4};

uint8_t elementIndex(const Element element) {
  const auto e = static_cast<uint8_t>(element);
  return e < vanquyen::ELEMENT_COUNT ? e : 0;
}

}  // namespace

const char* realmName(const uint8_t realm) {
  return I18N.get(REALMS[realm > vanquyen::LAST_REALM ? vanquyen::LAST_REALM : realm]);
}

// Same rule as vanquyen::subStageName: Luyện Khí counts layers, Phi Thăng has no stage.
void subStageName(const uint8_t realm, const uint8_t stage, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  if (realm == 0) {
    std::snprintf(out, outSize, I18N.get(StrId::STR_VQ_LAYER), static_cast<unsigned>(stage) + 1U);
  } else if (realm >= vanquyen::LAST_REALM) {
    out[0] = '\0';
  } else {
    std::snprintf(out, outSize, "%s", I18N.get(STAGES[stage < 4 ? stage : 3]));
  }
}

const char* elementName(const Element element) {
  const auto e = static_cast<uint8_t>(element);
  return e < vanquyen::ELEMENT_COUNT ? I18N.get(ELEMENTS[e]) : "";
}

const char* lifeTitle(const uint8_t lives) {
  if (lives == 0) return "";
  return I18N.get(LIFE_TITLES[lives > 4 ? 3 : lives - 1]);
}

const char* gradeName(const vanquyen::Grade grade) {
  const auto g = static_cast<uint8_t>(grade);
  return I18N.get(GRADES[g < vanquyen::GRADE_COUNT ? g : 0]);
}

const char* speciesName(const uint8_t species) {
  return species < vanquyen::SPECIES_COUNT ? I18N.get(SPECIES[species]) : "";
}

const char* herbName(const Element element) { return I18N.get(HERBS[elementIndex(element)]); }

const char* weatherName(const Element plant) {
  static constexpr StrId WEATHER[vanquyen::ELEMENT_COUNT] = {StrId::STR_VQ_WEATHER_0, StrId::STR_VQ_WEATHER_1,
                                                            StrId::STR_VQ_WEATHER_2, StrId::STR_VQ_WEATHER_3,
                                                            StrId::STR_VQ_WEATHER_4};
  return I18N.get(WEATHER[elementIndex(plant)]);
}

const char* pillName(const vanquyen::Pill pill) {
  const auto p = static_cast<uint8_t>(pill);
  return I18N.get(PILLS[p < vanquyen::PILL_COUNT ? p : 0]);
}

const char* loDanName(const uint8_t lo) {
  static constexpr StrId LO_DAN[vanquyen::LO_DAN_COUNT] = {StrId::STR_VQ_LO_0, StrId::STR_VQ_LO_1, StrId::STR_VQ_LO_2};
  return I18N.get(LO_DAN[lo < vanquyen::LO_DAN_COUNT ? lo : 0]);
}

void phapBaoName(const uint8_t item, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  const auto kind = static_cast<uint8_t>(vanquyen::phapBaoKind(item)) % vanquyen::PHAP_BAO_KINDS;
  std::snprintf(out, outSize, "%s %s", I18N.get(ART_PREFIXES[elementIndex(vanquyen::phapBaoElement(item))]),
                I18N.get(PB_KINDS[kind]));
}

const char* phapBaoGradeName(const uint8_t grade) { return I18N.get(PB_GRADES[grade % vanquyen::PHAP_BAO_GRADES]); }

constexpr StrId BI_TICH_NAMES[] = {StrId::STR_VQ_BT_0, StrId::STR_VQ_BT_1, StrId::STR_VQ_BT_2, StrId::STR_VQ_BT_3, StrId::STR_VQ_BT_4, StrId::STR_VQ_BT_5, StrId::STR_VQ_BT_6, StrId::STR_VQ_BT_7, StrId::STR_VQ_BT_8, StrId::STR_VQ_BT_9, StrId::STR_VQ_BT_10, StrId::STR_VQ_BT_11, StrId::STR_VQ_BT_12, StrId::STR_VQ_BT_13, StrId::STR_VQ_BT_14};
constexpr StrId BI_TICH_EFFECTS[] = {StrId::STR_VQ_BT_FX_0, StrId::STR_VQ_BT_FX_1, StrId::STR_VQ_BT_FX_2, StrId::STR_VQ_BT_FX_3, StrId::STR_VQ_BT_FX_4, StrId::STR_VQ_BT_FX_5, StrId::STR_VQ_BT_FX_6, StrId::STR_VQ_BT_FX_7, StrId::STR_VQ_BT_FX_8, StrId::STR_VQ_BT_FX_9, StrId::STR_VQ_BT_FX_10, StrId::STR_VQ_BT_FX_11, StrId::STR_VQ_BT_FX_12, StrId::STR_VQ_BT_FX_13, StrId::STR_VQ_BT_FX_14};
constexpr uint8_t BI_TICH_KNOWN = sizeof(BI_TICH_NAMES) / sizeof(BI_TICH_NAMES[0]);

const char* biTichName(const uint8_t index) { return I18N.get(BI_TICH_NAMES[index < BI_TICH_KNOWN ? index : 0]); }

const char* biTichEffect(const uint8_t index) { return I18N.get(BI_TICH_EFFECTS[index < BI_TICH_KNOWN ? index : 0]); }

constexpr StrId TERM_NAMES[] = {StrId::STR_VQ_TERM_0, StrId::STR_VQ_TERM_1, StrId::STR_VQ_TERM_2, StrId::STR_VQ_TERM_3, StrId::STR_VQ_TERM_4, StrId::STR_VQ_TERM_5, StrId::STR_VQ_TERM_6, StrId::STR_VQ_TERM_7, StrId::STR_VQ_TERM_8, StrId::STR_VQ_TERM_9, StrId::STR_VQ_TERM_10, StrId::STR_VQ_TERM_11, StrId::STR_VQ_TERM_12, StrId::STR_VQ_TERM_13, StrId::STR_VQ_TERM_14, StrId::STR_VQ_TERM_15, StrId::STR_VQ_TERM_16, StrId::STR_VQ_TERM_17, StrId::STR_VQ_TERM_18, StrId::STR_VQ_TERM_19, StrId::STR_VQ_TERM_20, StrId::STR_VQ_TERM_21, StrId::STR_VQ_TERM_22, StrId::STR_VQ_TERM_23};
constexpr StrId FESTIVAL_NAMES[] = {StrId::STR_VQ_FEST_1, StrId::STR_VQ_FEST_2, StrId::STR_VQ_FEST_3, StrId::STR_VQ_FEST_4, StrId::STR_VQ_FEST_5, StrId::STR_VQ_FEST_6, StrId::STR_VQ_FEST_7};
constexpr StrId FESTIVAL_EFFECTS[] = {StrId::STR_VQ_FEST_FX_1, StrId::STR_VQ_FEST_FX_2, StrId::STR_VQ_FEST_FX_3, StrId::STR_VQ_FEST_FX_4, StrId::STR_VQ_FEST_FX_5, StrId::STR_VQ_FEST_FX_6, StrId::STR_VQ_FEST_FX_7};

const char* termName(const uint8_t term) { return I18N.get(TERM_NAMES[term < 24 ? term : 0]); }

const char* festivalName(const vanquyen::Festival festival) {
  const auto i = static_cast<uint8_t>(festival);
  return i == 0 || i >= vanquyen::FESTIVAL_COUNT ? "" : I18N.get(FESTIVAL_NAMES[i - 1]);
}

const char* festivalEffect(const vanquyen::Festival festival) {
  const auto i = static_cast<uint8_t>(festival);
  return i == 0 || i >= vanquyen::FESTIVAL_COUNT ? "" : I18N.get(FESTIVAL_EFFECTS[i - 1]);
}

// Same rule as vanquyen::moveName: the kind comes from the book's hash.
void moveName(const vanquyen::Move& move, char* out, const size_t outSize) {
  if (out == nullptr || outSize == 0) return;
  if (move.biTich != 0) {
    std::snprintf(out, outSize, "%s", biTichName(static_cast<uint8_t>(move.biTich - 1)));
    return;
  }
  if (move.bookHash == 0) {
    std::snprintf(out, outSize, "%s", I18N.get(StrId::STR_VQ_BARE_HANDS));
    return;
  }
  std::snprintf(out, outSize, "%s %s", I18N.get(ART_PREFIXES[elementIndex(move.element)]),
                I18N.get(MOVE_KINDS[(move.bookHash / 5U) % 4U]));
}

const char* biCanhName(const Element element) { return I18N.get(BI_CANH[elementIndex(element)]); }

const char* yeuVuongName(const Element element) { return I18N.get(KINGS[elementIndex(element)]); }

}  // namespace vqtext
