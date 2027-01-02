#if defined(CROSSINK_ENABLE_POKEMON)

#include "PokemonActivity.h"

#include <I18n.h>
#include <Logging.h>
#include <Memory.h>
#include <PokemonSpecies.h>
#include <PokemonUiLayout.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "activities/ActivityManager.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "components/icons/touchHeaderIcons.h"
#include "components/pokemon/PokemonArt.h"
#include <InkUi.h>

#include "components/InkArt.h"
#include "components/InkTheme.h"
#include "components/pokemon/PokemonArtPath.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_ROW = 1;
constexpr uint16_t STARTERS[] = {1, 4, 7, 25};
// The Starter screen's extra, full-width button after the four partners: a new
// device can take over an existing save from a nearby one instead of starting.
constexpr int STARTER_RECEIVE_SAVE_INDEX = 4;
// Screen::Battle's own FIGHT/BALL/BAG/SWITCH/RUN command grid (2 columns to
// save vertical space - see renderBattleMenu()); shared with loop()'s
// grid-aware Up/Down/Left/Right navigation for that screen.
constexpr int BATTLE_MENU_COLUMNS = 2;
constexpr int BATTLE_MENU_ROW_HEIGHT_PX = 64;
// Screen::Menu's own 2-column button grid (Party/Pokedex/PC Box/PC Sort/Bag/
// Gym Battle/Badges/Settings) - see renderMenuGrid(). Top-anchored (unlike
// the battle grid's bottom-anchored one, which sits below the battle HUD)
// since Menu has no HUD above it - just the normal header.
constexpr int MENU_GRID_COLUMNS = 2;
constexpr int MENU_GRID_ROW_HEIGHT_PX = 64;
constexpr int STARTER_BUTTON_ROW_HEIGHT_PX = 120;

// The game's layout sizes are pixels for the 219 PPI X4; they follow the panel's density, so a row or a button keeps
// its size in millimetres. R() and B() take the UI's corner radius and outline width (the argument is the old size).
int S(const int px) { return px * inkUiTheme().ppi / 219; }
// List artwork (icons, their column, the text after them): the X3/X4 keep their tuned pixel sizes, the Plus's 297 PPI
// rows scale them with S so the art is the same size on paper.
int A(const int px) { return inkUiTheme().ppi >= 280 ? S(px) : px; }
int sideMargin() { return inkUiTheme().margin; }
int R(const int) { return inkUiTheme().radius; }  // corner radius
int B(const int) { return inkUiTheme().border; }  // outline width
#define MENU_GRID_ROW_HEIGHT gridRowHeight(renderer)
#define STARTER_BUTTON_ROW_HEIGHT S(STARTER_BUTTON_ROW_HEIGHT_PX)
#define BATTLE_MENU_ROW_HEIGHT gridRowHeight(renderer)
// An artwork list row reads left to right as: selection triangle (drawn by
// fui::list at markerInset=4, see pokemonListPresentation()), then the icon,
// then any text. This is the icon's left edge, offset far enough from the
// row's own left edge to clear that marker instead of the ~1px gap it used
// to leave (the marker used to sit *after* the icon, at markerInset=86,
// almost touching it).
constexpr int ROW_ICON_X = 24;
// Space between a bold name and its gender sign (4 px left them touching at the Plus's font size).
int nameSignGap() { return inkUiTheme().ppi >= 280 ? 10 : 4; }
// A battle or menu grid row (both 64 px at 219 PPI; the move grids hold name + PP over type/power). On the Plus
// the fonts are taller than S() scales, so the row grows to fit both lines.
int gridRowHeight(const GfxRenderer& renderer) {
  static_assert(BATTLE_MENU_ROW_HEIGHT_PX == MENU_GRID_ROW_HEIGHT_PX, "one row height serves both grids");
  const int scaled = S(BATTLE_MENU_ROW_HEIGHT_PX);
  if (inkUiTheme().ppi < 280) return scaled;
  const int content = renderer.getLineHeight(UI_10_FONT_ID) + 2 + renderer.getLineHeight(SMALL_FONT_ID);
  return std::max(scaled, content + S(8) + 16);
}
// A Pokemon's 120x90 hero art on a screen of its own: x2 on the Plus (PokemonArt scales it up pixel for pixel).
int heroW() { return inkUiTheme().ppi >= 280 ? 240 : 120; }
int heroH() { return inkUiTheme().ppi >= 280 ? 180 : 90; }
// Where the row art starts: on the Plus clear of the 12 px selection triangle at the row's left edge.
int iconX() { return inkUiTheme().ppi >= 280 ? A(ROW_ICON_X) + 24 : ROW_ICON_X; }
// Where the text beside the art starts (party health rows), past the art's column.
int artTextX() { return inkUiTheme().ppi >= 280 ? A(112) + 20 : 112; }

// Screen::Settings rows: the on/off toggles first, then the actions.
constexpr int SETTINGS_TOGGLE_COUNT = 2;

// A Screen::Settings toggle row's setting (index 0 Home Screen, 1 Battle animations).
uint8_t& settingsToggleValue(const int index) {
  return index == 0 ? SETTINGS.pokemonHomeScreen : SETTINGS.pokemonBattleAnimations;
}

const char* settingsToggleLabel(const int index) {
  return index == 0 ? tr(STR_POKEMON_HOME_SCREEN) : tr(STR_POKEMON_BATTLE_ANIMATIONS);
}

// Screen::Settings rows after the toggles.
const char* settingsActionLabel(const int index) {
  return index == SETTINGS_TOGGLE_COUNT       ? tr(STR_POKEMON_SEND_SAVE)
         : index == SETTINGS_TOGGLE_COUNT + 1 ? tr(STR_POKEMON_RECEIVE_SAVE)
                                              : tr(STR_POKEMON_RESET);
}

// A trainer class's name (trainers met while reading), translated.
const char* trainerClassName(const uint8_t classId) {
  switch (static_cast<pokemon::TrainerClass>(classId)) {
    case pokemon::TrainerClass::Youngster:
      return tr(STR_POKEMON_TRAINER_YOUNGSTER);
    case pokemon::TrainerClass::BugCatcher:
      return tr(STR_POKEMON_TRAINER_BUG_CATCHER);
    case pokemon::TrainerClass::Lass:
      return tr(STR_POKEMON_TRAINER_LASS);
    case pokemon::TrainerClass::Hiker:
      return tr(STR_POKEMON_TRAINER_HIKER);
    case pokemon::TrainerClass::Swimmer:
      return tr(STR_POKEMON_TRAINER_SWIMMER);
    case pokemon::TrainerClass::SuperNerd:
      return tr(STR_POKEMON_TRAINER_SUPER_NERD);
    case pokemon::TrainerClass::BirdKeeper:
      return tr(STR_POKEMON_TRAINER_BIRD_KEEPER);
    case pokemon::TrainerClass::Psychic:
      return tr(STR_POKEMON_TRAINER_PSYCHIC);
    case pokemon::TrainerClass::Channeler:
      return tr(STR_POKEMON_TRAINER_CHANNELER);
    case pokemon::TrainerClass::Blackbelt:
      return tr(STR_POKEMON_TRAINER_BLACKBELT);
    case pokemon::TrainerClass::Fisherman:
      return tr(STR_POKEMON_TRAINER_FISHERMAN);
    case pokemon::TrainerClass::Beauty:
      return tr(STR_POKEMON_TRAINER_BEAUTY);
  }
  return "?";
}

const char* speciesName(const uint16_t id) {
  const pokemon::SpeciesData* species = pokemon::speciesData(id);
  return species == nullptr ? "???" : species->name;
}

const char* genderText(const pokemon::Gender gender) {
  if (gender == pokemon::Gender::Male) return tr(STR_POKEMON_MALE);
  if (gender == pokemon::Gender::Female) return tr(STR_POKEMON_FEMALE);
  if (gender == pokemon::Gender::Genderless) return tr(STR_POKEMON_GENDERLESS);
  return "";
}

// Compact glyph for the Party/ItemTarget row's name/level/gender line
// (renderPartyRowHealth()) - the traditional ♂/♀ symbols weren't in this
// device's font (a fixed Latin/Hebrew/Arabic subset baked in at build time),
// so this used to fall back to "M"/"F". Both glyphs were added to the small
// shared ui_symbols_10 fallback font (already used for the power icon) from
// the existing NotoSansSymbols source, so the real symbols render now at
// UI_10/UI_12 alike - see lib/EpdFont/builtinFonts/ui_symbols_10.h's
// generation comment. Genderless/Unknown has nothing meaningful to show,
// matching genderText()'s own "" for Unknown.
const char* genderAbbrev(const pokemon::Gender gender) {
  if (gender == pokemon::Gender::Male) return "♂";
  if (gender == pokemon::Gender::Female) return "♀";
  return "";
}

// Compact "♂★"/"★"/"♂"/"" suffix combining genderAbbrev() with a shiny star
// (U+2605, added to ui_symbols_10 alongside the gender glyphs), for the
// list-row idiom that measures one suffix string's width and draws it right
// after the name (renderPartyRowHealth(), renderPartyRowMachineCapability(),
// the Pc/BattleSwitch row labels).
// `name` (the shown name, optional): Nidoran♀/Nidoran♂ already end in their sign, so it is not repeated.
void genderShinySuffix(char* buffer, const size_t size, const pokemon::Gender gender, const bool isShiny,
                       const char* name = nullptr) {
  const char* gender_str = genderAbbrev(gender);
  if (name != nullptr && gender_str[0] != '\0') {
    const size_t nameLen = strlen(name);
    const size_t signLen = strlen(gender_str);
    if (nameLen >= signLen && strcmp(name + nameLen - signLen, gender_str) == 0) gender_str = "";
  }
  if (!isShiny) {
    snprintf(buffer, size, "%s", gender_str);
  } else if (gender_str[0] == '\0') {
    snprintf(buffer, size, "★");
  } else {
    snprintf(buffer, size, "%s ★", gender_str);
  }
}

// One short line saying what an item does, built from its catalog data
// (category, effect value, cured ailment) so each template is translated once
// instead of every item separately. TMs/HMs keep their taught-move subtitle.
void itemDescription(const uint8_t itemId, char* buffer, const size_t size) {
  buffer[0] = '\0';
  const pokemon::ItemData* item = pokemon::itemData(itemId);
  if (item == nullptr) return;
  // Vitamins (HP Up..Carbos) follow StatIndex order; X items are Attack,
  // Defense, Speed, Special (ids 85-88).
  const char* const VITAMIN_STATS[] = {tr(STR_POKEMON_STAT_HP), tr(STR_POKEMON_STAT_ATTACK),
                                       tr(STR_POKEMON_STAT_DEFENSE), tr(STR_POKEMON_STAT_SPECIAL),
                                       tr(STR_POKEMON_STAT_SPEED)};
  const char* const X_ITEM_STATS[] = {tr(STR_POKEMON_STAT_ATTACK), tr(STR_POKEMON_STAT_DEFENSE),
                                      tr(STR_POKEMON_STAT_SPEED), tr(STR_POKEMON_STAT_SPECIAL)};
  constexpr uint8_t LINK_CABLE_ID = 6;
  constexpr uint8_t GREAT_BALL_ID = 8;
  constexpr uint8_t ULTRA_BALL_ID = 9;
  constexpr uint8_t MASTER_BALL_ID = 10;
  constexpr uint8_t REVIVE_ID = 15;
  constexpr uint8_t MAX_REVIVE_ID = 16;
  constexpr uint8_t GUARD_SPEC_ID = 89;
  constexpr uint8_t DIRE_HIT_ID = 90;
  const bool full = item->effectValue == UINT8_MAX;
  switch (item->category) {
    case pokemon::ItemCategory::Stone:
      snprintf(buffer, size, "%s", itemId == LINK_CABLE_ID ? tr(STR_POKEMON_ITEM_DESC_LINK_CABLE) : tr(STR_POKEMON_ITEM_DESC_STONE));
      return;
    case pokemon::ItemCategory::Ball:
      snprintf(buffer, size, "%s",
               itemId == MASTER_BALL_ID  ? tr(STR_POKEMON_ITEM_DESC_MASTER_BALL)
               : itemId == ULTRA_BALL_ID ? tr(STR_POKEMON_ITEM_DESC_ULTRA_BALL)
               : itemId == GREAT_BALL_ID ? tr(STR_POKEMON_ITEM_DESC_GREAT_BALL)
                                         : tr(STR_POKEMON_ITEM_DESC_POKE_BALL));
      return;
    case pokemon::ItemCategory::Medicine:
      if (itemId == REVIVE_ID || itemId == MAX_REVIVE_ID) {
        snprintf(buffer, size, "%s", itemId == REVIVE_ID ? tr(STR_POKEMON_ITEM_DESC_REVIVE) : tr(STR_POKEMON_ITEM_DESC_MAX_REVIVE));
      } else if (item->curesAilment == pokemon::Ailment::All) {
        snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_FULL_RESTORE));
      } else if (full) {
        snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_HEAL_FULL));
      } else {
        snprintf(buffer, size, tr(STR_POKEMON_ITEM_DESC_HEAL_HP), item->effectValue);
      }
      return;
    case pokemon::ItemCategory::StatusCure: {
      const char* text = tr(STR_POKEMON_ITEM_DESC_CURE_ALL);
      switch (item->curesAilment) {
        case pokemon::Ailment::Poison:
          text = tr(STR_POKEMON_ITEM_DESC_CURE_POISON);
          break;
        case pokemon::Ailment::Burn:
          text = tr(STR_POKEMON_ITEM_DESC_CURE_BURN);
          break;
        case pokemon::Ailment::Freeze:
          text = tr(STR_POKEMON_ITEM_DESC_CURE_FREEZE);
          break;
        case pokemon::Ailment::Sleep:
          text = tr(STR_POKEMON_ITEM_DESC_CURE_SLEEP);
          break;
        case pokemon::Ailment::Paralysis:
          text = tr(STR_POKEMON_ITEM_DESC_CURE_PARALYSIS);
          break;
        default:
          break;
      }
      snprintf(buffer, size, "%s", text);
      return;
    }
    case pokemon::ItemCategory::PPRestore:
      if (pokemon::restoresSingleMovePp(itemId)) {
        if (full) {
          snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_PP_ONE_FULL));
        } else {
          snprintf(buffer, size, tr(STR_POKEMON_ITEM_DESC_PP_ONE), item->effectValue);
        }
      } else if (full) {
        snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_PP_ALL_FULL));
      } else {
        snprintf(buffer, size, tr(STR_POKEMON_ITEM_DESC_PP_ALL), item->effectValue);
      }
      return;
    case pokemon::ItemCategory::Candy:
      snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_RARE_CANDY));
      return;
    case pokemon::ItemCategory::PpUp:
      snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_PP_UP));
      return;
    case pokemon::ItemCategory::Vitamin:
      if (itemId >= pokemon::VITAMIN_ITEM_ID_FIRST && itemId <= pokemon::VITAMIN_ITEM_ID_LAST) {
        snprintf(buffer, size, tr(STR_POKEMON_ITEM_DESC_VITAMIN), VITAMIN_STATS[itemId - pokemon::VITAMIN_ITEM_ID_FIRST]);
      }
      return;
    case pokemon::ItemCategory::BattleBoost:
      if (itemId == GUARD_SPEC_ID) {
        snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_GUARD_SPEC));
      } else if (itemId == DIRE_HIT_ID) {
        snprintf(buffer, size, "%s", tr(STR_POKEMON_ITEM_DESC_DIRE_HIT));
      } else if (itemId >= pokemon::BATTLE_BOOST_ITEM_ID_FIRST && itemId < GUARD_SPEC_ID) {
        snprintf(buffer, size, tr(STR_POKEMON_ITEM_DESC_X_ITEM), X_ITEM_STATS[itemId - pokemon::BATTLE_BOOST_ITEM_ID_FIRST]);
      }
      return;
    case pokemon::ItemCategory::Machine:
      return;
  }
}

const char* collectionActionLabel(const pokemon::CollectionAction action) {
  const char* label = nullptr;
  switch (action) {
    case pokemon::CollectionAction::Summary:
      label = tr(STR_POKEMON_SUMMARY);
      break;
    case pokemon::CollectionAction::Moveset:
      label = tr(STR_POKEMON_MOVES);
      break;
    case pokemon::CollectionAction::Evolve:
      label = tr(STR_POKEMON_EVOLVE_NOW);
      break;
    case pokemon::CollectionAction::Move:
      label = tr(STR_POKEMON_MOVE);
      break;
    case pokemon::CollectionAction::Deposit:
      label = tr(STR_POKEMON_DEPOSIT);
      break;
    case pokemon::CollectionAction::Withdraw:
      label = tr(STR_POKEMON_WITHDRAW);
      break;
    case pokemon::CollectionAction::Release:
      label = tr(STR_POKEMON_RELEASE);
      break;
    case pokemon::CollectionAction::Rename:
      label = tr(STR_POKEMON_RENAME);
      break;
    case pokemon::CollectionAction::EvolutionPrompts:
      label = tr(STR_POKEMON_EVOLUTIONS);
      break;
  }
  return label;
}

const char* typeName(const pokemon::PokemonType type) {
  switch (type) {
    case pokemon::PokemonType::Normal:
      return tr(STR_POKEMON_TYPE_NORMAL);
    case pokemon::PokemonType::Fire:
      return tr(STR_POKEMON_TYPE_FIRE);
    case pokemon::PokemonType::Water:
      return tr(STR_POKEMON_TYPE_WATER);
    case pokemon::PokemonType::Electric:
      return tr(STR_POKEMON_TYPE_ELECTRIC);
    case pokemon::PokemonType::Grass:
      return tr(STR_POKEMON_TYPE_GRASS);
    case pokemon::PokemonType::Ice:
      return tr(STR_POKEMON_TYPE_ICE);
    case pokemon::PokemonType::Fighting:
      return tr(STR_POKEMON_TYPE_FIGHTING);
    case pokemon::PokemonType::Poison:
      return tr(STR_POKEMON_TYPE_POISON);
    case pokemon::PokemonType::Ground:
      return tr(STR_POKEMON_TYPE_GROUND);
    case pokemon::PokemonType::Flying:
      return tr(STR_POKEMON_TYPE_FLYING);
    case pokemon::PokemonType::Psychic:
      return tr(STR_POKEMON_TYPE_PSYCHIC);
    case pokemon::PokemonType::Bug:
      return tr(STR_POKEMON_TYPE_BUG);
    case pokemon::PokemonType::Rock:
      return tr(STR_POKEMON_TYPE_ROCK);
    case pokemon::PokemonType::Ghost:
      return tr(STR_POKEMON_TYPE_GHOST);
    case pokemon::PokemonType::Dragon:
      return tr(STR_POKEMON_TYPE_DRAGON);
    case pokemon::PokemonType::Dark:
      return tr(STR_POKEMON_TYPE_DARK);
    case pokemon::PokemonType::Steel:
      return tr(STR_POKEMON_TYPE_STEEL);
    case pokemon::PokemonType::Fairy:
      return tr(STR_POKEMON_TYPE_FAIRY);
    case pokemon::PokemonType::None:
      return "";
  }
  return "";
}

const char* itemName(const pokemon::EvolutionItem item) {
  switch (item) {
    case pokemon::EvolutionItem::MoonStone:
      return tr(STR_POKEMON_MOON_STONE);
    case pokemon::EvolutionItem::FireStone:
      return tr(STR_POKEMON_FIRE_STONE);
    case pokemon::EvolutionItem::ThunderStone:
      return tr(STR_POKEMON_THUNDER_STONE);
    case pokemon::EvolutionItem::WaterStone:
      return tr(STR_POKEMON_WATER_STONE);
    case pokemon::EvolutionItem::LeafStone:
      return tr(STR_POKEMON_LEAF_STONE);
    case pokemon::EvolutionItem::LinkCable:
      return tr(STR_POKEMON_LINK_CABLE);
    default: {
      // Stage 4 widened PendingEventKind::Item to hold any of the 83 items, not
      // just the original 6 evolution stones - those extra ids have no
      // i18n string (move/item names are intentionally not localized, see
      // the roadmap) and instead come straight from the generated data.
      const pokemon::ItemData* data = pokemon::itemData(static_cast<uint8_t>(item));
      return data == nullptr ? "" : data->name;
    }
  }
}

// The Bag is split into 3 categories, each its own screen: Evolution (the
// 6 stones + Link Cable, fixed positions unchanged since Stage 1), Medicine
// (heal/status-cure/PP-restore/candy items - Stage 9), and Machine (TM/HM,
// Stage 7). Ball items have no Bag row at all - they are only ever consumed
// via BattleBalls. Ids are not contiguous by category in the data file, so
// these walk the table by predicate rather than assuming a fixed range.
bool isMachineCategory(const pokemon::ItemCategory category) { return category == pokemon::ItemCategory::Machine; }

bool isMedicineCategory(const pokemon::ItemCategory category) {
  return category == pokemon::ItemCategory::Medicine || category == pokemon::ItemCategory::StatusCure ||
         category == pokemon::ItemCategory::PPRestore || category == pokemon::ItemCategory::Candy;
}

// Same as isMedicineCategory but without Candy (Stage 18): Candy raises totalXp
// on the main PokemonState, which can change the active battler's max HP -
// syncing that into the live in-RAM battlePlayer_ mid-fight is out of scope,
// so Candy stays an out-of-battle-only item.
bool isBattleUsableCategory(const pokemon::ItemCategory category) {
  return category == pokemon::ItemCategory::Medicine || category == pokemon::ItemCategory::StatusCure ||
         category == pokemon::ItemCategory::PPRestore || category == pokemon::ItemCategory::BattleBoost;
}

// PP Up, the 6 battle-boost items (X Attack/X Defense/X Speed/X Special/
// Guard Spec./Dire Hit) and the 5 EV vitamins all live outside bagCounts (see
// PokemonState::ppUpCount/battleBoostCounts/vitaminCounts) - none of the generic bagItemIdAt()/
// bagItemCount() machinery above can see them. extraItemIdAt()/
// extraItemCount() below are their equivalent, walking this small fixed id
// list instead of bagCounts; `matches` narrows which screen's extras show
// (Bag > Medicine shows all of them per this project's own choice to group
// PP Up and every battle-boost item under Medicine; BattleBag - mid-battle -
// only ever shows the BattleBoost ones, via isBattleUsableCategory above,
// since PP Up can't be used in battle at all).
constexpr uint8_t EXTRA_ITEM_IDS[] = {pokemon::PP_UP_ITEM_ID,   pokemon::ITEM_X_ATTACK,  pokemon::ITEM_X_DEFENSE,
                                      pokemon::ITEM_X_SPEED,    pokemon::ITEM_X_SPECIAL, pokemon::ITEM_GUARD_SPEC,
                                      pokemon::ITEM_DIRE_HIT,   pokemon::ITEM_HP_UP,     pokemon::ITEM_PROTEIN,
                                      pokemon::ITEM_IRON,       pokemon::ITEM_CALCIUM,   pokemon::ITEM_CARBOS};

bool isMedicineExtraCategory(const pokemon::ItemCategory category) {
  return category == pokemon::ItemCategory::PpUp || category == pokemon::ItemCategory::BattleBoost ||
         category == pokemon::ItemCategory::Vitamin;
}

uint8_t extraItemCountFor(const pokemon::PokemonState& state, const uint8_t itemId) {
  if (itemId == pokemon::PP_UP_ITEM_ID) return state.ppUpCount;
  if (itemId >= pokemon::BATTLE_BOOST_ITEM_ID_FIRST && itemId <= pokemon::BATTLE_BOOST_ITEM_ID_LAST) {
    return state.battleBoostCounts[itemId - pokemon::BATTLE_BOOST_ITEM_ID_FIRST];
  }
  if (itemId >= pokemon::VITAMIN_ITEM_ID_FIRST && itemId <= pokemon::VITAMIN_ITEM_ID_LAST) {
    return state.vitaminCounts[itemId - pokemon::VITAMIN_ITEM_ID_FIRST];
  }
  return 0;
}

size_t extraItemCount(const pokemon::PokemonState& state, bool (*matches)(pokemon::ItemCategory)) {
  size_t count = 0;
  for (const uint8_t id : EXTRA_ITEM_IDS) {
    const pokemon::ItemData* data = pokemon::itemData(id);
    if (data == nullptr || !matches(data->category) || extraItemCountFor(state, id) == 0) continue;
    ++count;
  }
  return count;
}

uint8_t extraItemIdAt(const pokemon::PokemonState& state, size_t index, bool (*matches)(pokemon::ItemCategory)) {
  for (const uint8_t id : EXTRA_ITEM_IDS) {
    const pokemon::ItemData* data = pokemon::itemData(id);
    if (data == nullptr || !matches(data->category) || extraItemCountFor(state, id) == 0) continue;
    if (index == 0) return id;
    --index;
  }
  return 0;
}

// Stage 19 follow-up: every item menu now skips ids the player owns none of
// ("only show items actually owned") - decluttering was requested after
// Stage 19 added Bag > Balls right next to the other, often-empty categories.
// bagItemIdAt/bagItemCount take the live bagCounts so they can check
// ownership alongside category; ownedSlotAt/ownedSlotCount below do the
// same for the two screens that index a small fixed-size range directly
// (BagEvolution's 6 stones, Balls' 4 kinds) instead of walking the full
// item table by predicate.
uint8_t bagItemIdAt(const size_t index, const std::span<const uint8_t> bagCounts,
                    bool (*matches)(pokemon::ItemCategory)) {
  size_t count = 0;
  for (uint8_t id = pokemon::EVOLUTION_ITEM_COUNT + 1U; id <= pokemon::POKEMON_ITEM_ID_MAX; ++id) {
    const pokemon::ItemData* data = pokemon::itemData(id);
    if (data == nullptr || !matches(data->category)) continue;
    const auto bagIndex = static_cast<size_t>(id - pokemon::EVOLUTION_ITEM_COUNT - 1U);
    if (bagIndex >= bagCounts.size() || bagCounts[bagIndex] == 0) continue;
    if (count == index) return id;
    ++count;
  }
  return 0;
}

size_t bagItemCount(const std::span<const uint8_t> bagCounts, bool (*matches)(pokemon::ItemCategory)) {
  size_t count = 0;
  for (uint8_t id = pokemon::EVOLUTION_ITEM_COUNT + 1U; id <= pokemon::POKEMON_ITEM_ID_MAX; ++id) {
    const pokemon::ItemData* data = pokemon::itemData(id);
    if (data == nullptr || !matches(data->category)) continue;
    const auto bagIndex = static_cast<size_t>(id - pokemon::EVOLUTION_ITEM_COUNT - 1U);
    if (bagIndex >= bagCounts.size() || bagCounts[bagIndex] == 0) continue;
    ++count;
  }
  return count;
}

// Maps "the Nth item currently owned" back to its absolute index in a
// fixed-size count array (BagEvolution's 6-entry itemCounts, or the first 4
// entries of bagCounts for the 4 ball kinds) - returns -1 past the end.
int ownedSlotAt(const size_t index, const std::span<const uint8_t> counts) {
  size_t seen = 0;
  for (size_t i = 0; i < counts.size(); ++i) {
    if (counts[i] == 0) continue;
    if (seen == index) return static_cast<int>(i);
    ++seen;
  }
  return -1;
}

size_t ownedSlotCount(const std::span<const uint8_t> counts) {
  size_t total = 0;
  for (const uint8_t count : counts) {
    if (count != 0) ++total;
  }
  return total;
}

// BagEvolution's itemCounts is uint16_t (not uint8_t like bagCounts) - same
// logic, just a second overload since span deduction won't implicitly widen
// std::array<uint16_t, N> to std::span<const uint8_t>.
int ownedSlotAt(const size_t index, const std::span<const uint16_t> counts) {
  size_t seen = 0;
  for (size_t i = 0; i < counts.size(); ++i) {
    if (counts[i] == 0) continue;
    if (seen == index) return static_cast<int>(i);
    ++seen;
  }
  return -1;
}

size_t ownedSlotCount(const std::span<const uint16_t> counts) {
  size_t total = 0;
  for (const uint16_t count : counts) {
    if (count != 0) ++total;
  }
  return total;
}

bool moveIsKnown(const pokemon::BattleRecordEntry& entry, const uint8_t moveId) {
  for (size_t slot = 0; slot < pokemon::BATTLE_MOVE_SLOTS; ++slot) {
    if (entry.moves[slot] == moveId) return true;
  }
  return false;
}

// The Moveset screen (Party > Actions > Moves) lets the player freely swap
// in any move their Pokemon's own learnset has already unlocked at its
// current level but isn't currently using - not just the one move offered
// automatically at the moment of leveling up (PendingEventKind::MoveLearn).
uint8_t learnableMoveIdAt(const uint16_t speciesId, const uint8_t level, const pokemon::BattleRecordEntry& known,
                          const size_t index) {
  size_t count = 0;
  for (const pokemon::LearnsetEntry& entry : pokemon::learnsetFor(speciesId)) {
    if (entry.level > level || moveIsKnown(known, entry.moveId)) continue;
    if (count == index) return entry.moveId;
    ++count;
  }
  return 0;
}

size_t learnableMoveCount(const uint16_t speciesId, const uint8_t level, const pokemon::BattleRecordEntry& known) {
  size_t count = 0;
  for (const pokemon::LearnsetEntry& entry : pokemon::learnsetFor(speciesId)) {
    if (entry.level <= level && !moveIsKnown(known, entry.moveId)) ++count;
  }
  return count;
}

// Short status-abbreviation tags (PSN/PAR/...), intentionally not
// localized - like move and item names (Stage 1 decision), these read the same
// in every official Pokémon localization, so translating them would spend
// i18n budget without actually helping a non-English player.
const char* statusAbbrev(const pokemon::Ailment status) {
  switch (status) {
    case pokemon::Ailment::Paralysis:
      return "PAR";
    case pokemon::Ailment::Sleep:
      return "SLP";
    case pokemon::Ailment::Freeze:
      return "FRZ";
    case pokemon::Ailment::Burn:
      return "BRN";
    case pokemon::Ailment::Poison:
      return "PSN";
    case pokemon::Ailment::Confusion:
      return "CNF";
    case pokemon::Ailment::None:
    case pokemon::Ailment::All:
      return "";
  }
  return "";
}

// Gen 1's six stat-stage names, in StatKind order (translated - unlike move and
// item names, which stay plain C strings).
const char* statKindName(const pokemon::StatKind kind) {
  switch (kind) {
    case pokemon::StatKind::Attack: return tr(STR_POKEMON_STAT_ATTACK);
    case pokemon::StatKind::Defense: return tr(STR_POKEMON_STAT_DEFENSE);
    case pokemon::StatKind::Special: return tr(STR_POKEMON_STAT_SPECIAL);
    case pokemon::StatKind::Speed: return tr(STR_POKEMON_STAT_SPEED);
    case pokemon::StatKind::Accuracy: return tr(STR_POKEMON_STAT_ACCURACY);
    case pokemon::StatKind::Evasion: return tr(STR_POKEMON_STAT_EVASION);
  }
  return "?";
}

// A move's type, power, accuracy and PP (`maxPp`, so PP Up boosts show), then
// its side effect if it has one: the ailment it inflicts (with the chance, for
// a damaging move), the stat stage it changes, or Haze's reset. Shared by the
// TM/HM and moveset info panels.
void moveInfoText(const pokemon::MoveData& move, const unsigned maxPp, char* buffer, const size_t size) {
  char power[8] = "-";
  char accuracy[8] = "-";
  if (move.power != 0) snprintf(power, sizeof(power), "%u", move.power);
  if (move.accuracy != 0) snprintf(accuracy, sizeof(accuracy), "%u%%", move.accuracy);
  const int written =
      snprintf(buffer, size, tr(STR_POKEMON_MACHINE_DESC), typeName(move.type), power, accuracy, maxPp);
  if (written < 0 || static_cast<size_t>(written) >= size) return;

  char effect[128] = "";
  const char* ailment = nullptr;
  switch (move.ailment) {
    case pokemon::Ailment::Paralysis: ailment = tr(STR_POKEMON_MOVE_EFFECT_PARALYZE); break;
    case pokemon::Ailment::Sleep: ailment = tr(STR_POKEMON_MOVE_EFFECT_SLEEP); break;
    case pokemon::Ailment::Freeze: ailment = tr(STR_POKEMON_MOVE_EFFECT_FREEZE); break;
    case pokemon::Ailment::Burn: ailment = tr(STR_POKEMON_MOVE_EFFECT_BURN); break;
    case pokemon::Ailment::Poison: ailment = tr(STR_POKEMON_MOVE_EFFECT_POISON); break;
    case pokemon::Ailment::Confusion: ailment = tr(STR_POKEMON_MOVE_EFFECT_CONFUSE); break;
    default: break;
  }
  if (ailment != nullptr) {
    // A chance of 0 means a status move that always inflicts it (if it hits).
    if (move.ailmentChance > 0 && move.ailmentChance < 100)
      snprintf(effect, sizeof(effect), "%s (%u%%)", ailment, move.ailmentChance);
    else
      snprintf(effect, sizeof(effect), "%s", ailment);
  } else if (move.moveId == 114) {  // Haze - see resetBattleStages()
    snprintf(effect, sizeof(effect), "%s", tr(STR_POKEMON_MOVE_EFFECT_HAZE));
  } else if (const pokemon::StatChangeEffect* change = pokemon::statChangeForMove(move.moveId)) {
    snprintf(effect, sizeof(effect),
             change->stages > 0 ? tr(STR_POKEMON_MOVE_EFFECT_RAISE_SELF) : tr(STR_POKEMON_MOVE_EFFECT_LOWER_TARGET),
             statKindName(change->stat), std::abs(static_cast<int>(change->stages)));
  }
  if (effect[0] != '\0') snprintf(buffer + written, size - static_cast<size_t>(written), " · %s", effect);
}

// A forced Struggle turn (moveSlot >= pokemon::BATTLE_MOVE_SLOTS - see
// pokemon::STRUGGLE_MOVE_ID's doc comment) never touched a real slot in
// `actor.moves`, so indexing that array directly would read out of bounds;
// resolve to the real Struggle move id instead in that case.
// How long each move-animation frame stays on screen, and how many frames the
// target blinks for after a hit (out, then back).
constexpr unsigned long MOVE_ANIMATION_FRAME_MS = 250;
constexpr uint8_t MOVE_ANIMATION_BLINK_FRAMES = 2;

uint8_t resolvedMoveId(const pokemon::BattleCombatant& actor, const pokemon::BattleActionResult& action) {
  if (action.moveSlot >= pokemon::BATTLE_MOVE_SLOTS) return pokemon::STRUGGLE_MOVE_ID;
  return actor.moves[action.moveSlot].moveId;
}

// Builds one side's battle-log line for the turn just resolved. Status-only
// events (couldn't move, confusion self-hit, cured, status damage, fainted)
// skip the "used MOVE!" framing since no move was actually executed.
// `other` is whichever combatant didn't act this turn - needed to name the
// right Pokemon on a stat-changing move that targets the opponent (Growl,
// Leer, ...) rather than the user (Swords Dance, Agility, ...).
void formatBattleActionLine(char* buffer, const size_t size, const pokemon::BattleCombatant& actor,
                            const pokemon::BattleCombatant& other, const pokemon::BattleActionResult& action) {
  const char* name = speciesName(actor.speciesId);
  switch (action.event) {
    case pokemon::BattleLogEvent::None:
    case pokemon::BattleLogEvent::MoveHadNoPp:
      buffer[0] = '\0';
      return;
    case pokemon::BattleLogEvent::Fainted:
      snprintf(buffer, size, tr(STR_POKEMON_FAINTED), name);
      return;
    case pokemon::BattleLogEvent::StatusPreventedMove:
    case pokemon::BattleLogEvent::ConfusionSelfHit:
    case pokemon::BattleLogEvent::StatusCured:
    case pokemon::BattleLogEvent::StatusDamage:
    case pokemon::BattleLogEvent::Flinched:
    case pokemon::BattleLogEvent::MustRecharge:
    case pokemon::BattleLogEvent::Trapped: {
      const char* suffix =
          action.event == pokemon::BattleLogEvent::StatusPreventedMove ? tr(STR_POKEMON_STATUS_PREVENTED)
          : action.event == pokemon::BattleLogEvent::ConfusionSelfHit  ? tr(STR_POKEMON_CONFUSION_HURT_SELF)
          : action.event == pokemon::BattleLogEvent::StatusCured       ? tr(STR_POKEMON_STATUS_CURED)
          : action.event == pokemon::BattleLogEvent::Flinched          ? tr(STR_POKEMON_FLINCHED)
          : action.event == pokemon::BattleLogEvent::MustRecharge      ? tr(STR_POKEMON_MUST_RECHARGE)
          : action.event == pokemon::BattleLogEvent::Trapped           ? tr(STR_POKEMON_TRAPPED)
                                                                       : tr(STR_POKEMON_STATUS_DAMAGE);
      snprintf(buffer, size, "%s %s", name, suffix);
      return;
    }
    default:
      break;
  }
  const uint8_t moveId = resolvedMoveId(actor, action);
  const pokemon::MoveData* move = pokemon::moveData(moveId);
  char used[64];
  snprintf(used, sizeof(used), tr(STR_POKEMON_USED_MOVE), name, move == nullptr ? "?" : move->name);
  char statSuffix[64] = "";
  if (action.event == pokemon::BattleLogEvent::StatRaised || action.event == pokemon::BattleLogEvent::StatLowered ||
      action.event == pokemon::BattleLogEvent::StatChangeFailed) {
    // Metronome/Mirror Move have no stat-change entry of their own; the effect
    // that actually fired belongs to the move they redirected to.
    const pokemon::StatChangeEffect* effect =
        pokemon::statChangeForMove(action.redirectedMoveId != 0 ? action.redirectedMoveId : moveId);
    const char* targetName = effect != nullptr && effect->targetsSelf ? name : speciesName(other.speciesId);
    const char* statName = statKindName(effect != nullptr ? effect->stat : pokemon::StatKind::Attack);
    const char* templateStr = action.event == pokemon::BattleLogEvent::StatRaised    ? tr(STR_POKEMON_STAT_ROSE)
                              : action.event == pokemon::BattleLogEvent::StatLowered ? tr(STR_POKEMON_STAT_FELL)
                              : effect != nullptr && effect->stages > 0             ? tr(STR_POKEMON_STAT_WONT_RISE)
                                                                                     : tr(STR_POKEMON_STAT_WONT_FALL);
    snprintf(statSuffix, sizeof(statSuffix), templateStr, targetName, statName);
  } else if (action.event == pokemon::BattleLogEvent::StatsReset) {
    snprintf(statSuffix, sizeof(statSuffix), "%s", tr(STR_POKEMON_STATS_RESET));
  }
  const char* suffix = statSuffix[0] != '\0'                                        ? statSuffix
                       : action.event == pokemon::BattleLogEvent::MoveMissed        ? tr(STR_POKEMON_MOVE_MISSED)
                       : action.event == pokemon::BattleLogEvent::MoveNoEffect      ? tr(STR_POKEMON_NO_EFFECT)
                       : action.event == pokemon::BattleLogEvent::MoveSuperEffective ? tr(STR_POKEMON_SUPER_EFFECTIVE)
                       : action.event == pokemon::BattleLogEvent::MoveNotVeryEffective
                           ? tr(STR_POKEMON_NOT_VERY_EFFECTIVE)
                       : action.event == pokemon::BattleLogEvent::InflictedStatus ? tr(STR_POKEMON_INFLICTED_STATUS)
                       : action.event == pokemon::BattleLogEvent::OneHitKo        ? tr(STR_POKEMON_ONE_HIT_KO)
                       : action.event == pokemon::BattleLogEvent::MoveFailed      ? tr(STR_POKEMON_MOVE_FAILED)
                       : action.event == pokemon::BattleLogEvent::ChargingMove    ? tr(STR_POKEMON_CHARGING_MOVE)
                       : action.event == pokemon::BattleLogEvent::Seeded         ? tr(STR_POKEMON_SEEDED)
                       : action.event == pokemon::BattleLogEvent::BuffApplied    ? tr(STR_POKEMON_BUFF_APPLIED)
                       : action.event == pokemon::BattleLogEvent::ForcedSwitch  ? tr(STR_POKEMON_FORCED_SWITCH)
                       : action.event == pokemon::BattleLogEvent::MoveDisabled ? tr(STR_POKEMON_MOVE_DISABLED)
                       : action.event == pokemon::BattleLogEvent::SubstituteUp ? tr(STR_POKEMON_SUBSTITUTE_UP)
                       : action.event == pokemon::BattleLogEvent::Transformed ? tr(STR_POKEMON_TRANSFORMED)
                       : action.event == pokemon::BattleLogEvent::MimicCopied ? tr(STR_POKEMON_MIMIC_COPIED)
                       : action.event == pokemon::BattleLogEvent::ConversionApplied
                           ? tr(STR_POKEMON_CONVERSION_APPLIED)
                       : action.event == pokemon::BattleLogEvent::NothingHappened
                           ? tr(STR_POKEMON_NOTHING_HAPPENED)
                                                                                  : "";
  // Metronome/Mirror Move report what they actually turned into via
  // redirectedMoveId - surfaced as its own clause rather than folded into
  // `used`, since `name`/the "used MOVE!" framing above still refers to
  // Metronome/Mirror Move itself (the real slot that was chosen).
  char redirectedClause[64] = "";
  if (action.redirectedMoveId != 0 && action.redirectedMoveId != moveId) {
    const pokemon::MoveData* redirectedMove = pokemon::moveData(action.redirectedMoveId);
    snprintf(redirectedClause, sizeof(redirectedClause), tr(STR_POKEMON_MOVE_BECAME),
              redirectedMove == nullptr ? "?" : redirectedMove->name);
  }
  // Hit count, crit, the effectiveness suffix, and recoil are all
  // independent of one another (a multi-hit move can also crit and also
  // recoil, on top of its own effectiveness suffix), so they're joined in a
  // fixed order rather than folded into one ternary chain.
  char hitCountClause[32] = "";
  if (action.hitCount > 0) {
    snprintf(hitCountClause, sizeof(hitCountClause), tr(STR_POKEMON_HIT_TIMES), action.hitCount);
  }
  // Acid/Bubble Beam/Aurora Beam/Psychic/Constrict/Bubble's secondary stat
  // drop (round 3-4 audit item 1.3) - independent of the effectiveness
  // suffix above (both can fire on the same hit), so it's its own clause
  // rather than replacing `suffix`.
  char statDropClause[64] = "";
  if (action.statDropApplied) {
    snprintf(statDropClause, sizeof(statDropClause), tr(STR_POKEMON_STAT_FELL), speciesName(other.speciesId),
              statKindName(action.statDropStat));
  }
  const char* clauses[7] = {redirectedClause[0] != '\0' ? redirectedClause : nullptr,
                            hitCountClause[0] != '\0' ? hitCountClause : nullptr,
                            action.critical ? tr(STR_POKEMON_CRITICAL_HIT) : nullptr,
                            suffix[0] != '\0' ? suffix : nullptr,
                            action.recoilApplied ? tr(STR_POKEMON_RECOIL) : nullptr,
                            action.drainApplied ? tr(STR_POKEMON_DRAINED) : nullptr,
                            statDropClause[0] != '\0' ? statDropClause : nullptr};
  snprintf(buffer, size, "%s", used);
  for (const char* clause : clauses) {
    if (clause == nullptr) continue;
    const size_t usedLen = strlen(buffer);
    if (usedLen >= size) break;
    snprintf(buffer + usedLen, size - usedLen, " %s", clause);
  }
}

void centered(const GfxRenderer& renderer, const int font, const int y, const char* text,
              const EpdFontFamily::Style style = EpdFontFamily::REGULAR) {
  if (const char* newline = strchr(text, '\n')) {
    char first[64];
    snprintf(first, sizeof(first), "%.*s", static_cast<int>(newline - text), text);
    centered(renderer, font, y, first, style);
    // 28 px on the X3/X4; the Plus's bold line is taller and the two lines ran into each other.
    centered(renderer, font, y + std::max(28, renderer.getLineHeight(font)), newline + 1, style);
    return;
  }
  // Word-wrap instead of running off both edges of the screen: prompts like
  // "Release <nickname>? This cannot be undone." or "Evolve X into Y?" are
  // built from a Pokemon's (up to 32-character) name.
  const int maxWidth = renderer.getScreenWidth() - 32;
  if (renderer.getTextWidth(font, text, style) > maxWidth) {
    const char* split = nullptr;  // last space at which the head still fits
    for (const char* space = strchr(text, ' '); space != nullptr; space = strchr(space + 1, ' ')) {
      char head[128];
      snprintf(head, sizeof(head), "%.*s", static_cast<int>(space - text), text);
      if (renderer.getTextWidth(font, head, style) > maxWidth) break;
      split = space;
    }
    if (split != nullptr && split != text) {
      char head[128];
      snprintf(head, sizeof(head), "%.*s", static_cast<int>(split - text), text);
      renderer.drawText(font, (renderer.getScreenWidth() - renderer.getTextWidth(font, head, style)) / 2, y, head,
                        true, style);
      centered(renderer, font, y + renderer.getLineHeight(font) + 4, split + 1, style);
      return;
    }
    // A single unbreakable word wider than the screen (a long nickname): ellipsize it.
    const std::string clipped = renderer.truncatedText(font, text, maxWidth, style);
    renderer.drawText(font, (renderer.getScreenWidth() - renderer.getTextWidth(font, clipped.c_str(), style)) / 2, y,
                      clipped.c_str(), true, style);
    return;
  }
  renderer.drawText(font, (renderer.getScreenWidth() - renderer.getTextWidth(font, text, style)) / 2, y, text, true,
                    style);
}
}  // namespace

PokemonActivity::PokemonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const Section section)
    : Activity("Pokemon", renderer, mappedInput),
      section_(section),
      service_(pokemon::devicePokemonService()),
      uiTarget_(makeUiTarget(renderer)),
      app_(uiTarget_, uiTarget_.deviceContext()) {}

void PokemonActivity::onEnter() {
  Activity::onEnter();
  // Pokemon is portrait-only by design - force it on entry the same way
  // NearbyBookTransferActivity/SettingsActivity/SleepActivity do, so a
  // device left in landscape by the reader (or, in the simulator, by
  // CROSSINK_SIMULATOR_POKEMON_LANDSCAPE) never shows the unsupported
  // landscape layout.
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  app_.setTheme(uiThemeTokens(uiTarget_));
  app_.on(ACTION_ROW, &PokemonActivity::onRow, this);
  loadInitialScreen();
}

void PokemonActivity::loadInitialScreen() {
  const pokemon::ServiceStatus status = service_.loadSnapshot(snapshot_);
  if (status == pokemon::ServiceStatus::Empty) {
    setScreen(Screen::Starter);
  } else if (status != pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Menu);
  } else if (!showReceivedItems()) {
    const bool pending = pokemon::pendingEventFront(snapshot_.state) != nullptr;
    sectionScreen_ = section_ == Section::Party         ? Screen::Party
                     : section_ == Section::Bag         ? Screen::Bag
                     : section_ == Section::Pokedex     ? Screen::Pokedex
                     : section_ == Section::Gyms        ? Screen::GymList
                     : section_ == Section::Pc          ? Screen::Pc
                     : section_ == Section::PcOrder     ? Screen::PcOrder
                     : section_ == Section::TrainerCard ? Screen::Badges
                     : section_ == Section::Settings    ? Screen::Settings
                                                        : Screen::Event;
    switch (section_) {
      case Section::Party:
        setScreen(Screen::Party);
        break;
      case Section::Bag:
        setScreen(Screen::Bag);
        break;
      case Section::Pokedex:
        setScreen(Screen::Pokedex);
        break;
      case Section::Gyms:
        setScreen(Screen::GymList);
        break;
      case Section::Pc:
        setScreen(Screen::Pc);
        break;
      case Section::PcOrder:
        setScreen(Screen::PcOrder, static_cast<int>(pcOrder_));
        break;
      case Section::TrainerCard:
        setScreen(Screen::Badges);
        break;
      case Section::Settings:
        setScreen(Screen::Settings);
        break;
      default:
        setScreen(pending ? Screen::Event : Screen::Menu);
        break;
    }
  }
}

bool PokemonActivity::showReceivedItems() {
  bool any = false;
  for (const uint8_t count : snapshot_.state.receivedItems) any = any || count != 0;
  if (!any) return false;
  const auto received = snapshot_.state.receivedItems;
  // Cleared as it is shown: the list lives on in receivedSummary_ until the
  // player dismisses the screen.
  if (service_.clearReceivedItems() != pokemon::ServiceStatus::Ok || !refreshSnapshot()) return false;
  showMessage("", pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
  receivedSummary_ = received;
  showingReceived_ = true;
  return true;
}

bool PokemonActivity::refreshSnapshot() {
  if (service_.loadSnapshot(snapshot_) != pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Menu);
    return false;
  }
  // Keep focusedRecord_ (cached at its 3 assignment sites purely to avoid
  // re-reading the same Pokemon's record on every row/frame - see its doc
  // comment in the header) from ever going stale across a mutation. Without
  // this, e.g. toggling Evolution prompts off then back on while staying on
  // Screen::Actions read the pre-toggle cached flags both times, so the
  // second toggle silently no-opped instead of turning prompts back on.
  //
  // service_.loadSnapshot(snapshot_) just above already read every party
  // member's full record into snapshot_.party[] - the focused Pokemon is a
  // party member in the dominant case (Moveset/TM-teach/PP-Up/Evolution-
  // toggle/Rename are all reached via Party -> select -> Actions), so check
  // there first (a handful of in-memory struct comparisons, no I/O) before
  // falling back to a real SD read for a Box-focused Pokemon. This is round
  // 4 audit item 3.8 - without it, this fix for bug 2.2 added one redundant
  // full linear SD scan to ~30 mutation call sites across this file, each of
  // which already just paid for loadSnapshot()'s own scan a few lines above.
  // Ignoring the SD-fallback failure here is on purpose (unchanged from
  // before this comment): if it fails, the cache just keeps its previous
  // (already slightly stale, no worse than before this fix existed)
  // contents rather than failing the whole refresh over it.
  if (focusedRecordId_ != 0) {
    bool foundInParty = false;
    for (uint8_t slot = 0; slot < snapshot_.partyCount; ++slot) {
      if (snapshot_.party[slot].recordId == focusedRecordId_) {
        focusedRecord_ = snapshot_.party[slot];
        foundInParty = true;
        break;
      }
    }
    if (!foundInParty) service_.readRecord(focusedRecordId_, focusedRecord_);
  }
  return true;
}

void PokemonActivity::setScreen(const Screen screen, const int selected) {
  // Opened for one section: going back to the game's menu means going back to the caller (the Pokémon tab).
  if (section_ != Section::Menu && screen == Screen::Menu) {
    if (mappedInput.isPressed(MappedInputManager::Button::Back)) {
      finishAfterBackPress();
    } else {
      finish();
    }
    return;
  }
  cleanRefreshNeeded_ =
      cleanRefreshNeeded_ ||
      pokemon::pokemonNeedsCleanRefresh(screen_ == Screen::PokedexDetail, screen == Screen::PokedexDetail, false);
  screen_ = screen;
  selected_ = std::max(0, selected);
  itemPanelOpen_ = false;
  itemPanelChoice_ = 0;
  uiReady_ = false;
  app_.setScreen(&PokemonActivity::screenBuilder, this);
  requestUpdate();
}

bool PokemonActivity::isListScreen() const {
  // Screen::Battle/BattleMoves/Menu/Bag draw their own 2-column button grids
  // (renderBattleMenu()/renderBattleMoveMenu()/renderMenuGrid()/
  // renderBagGrid()) instead of the generic single-column list, and
  // Screen::PcOrder draws a single-column button variant (renderPcOrderButtons())
  // - see the comments there. Screen::Pc itself deliberately stays a
  // single-column list (with a species icon per row, see artRows below) - a
  // grid there left the screen looking too empty per user feedback, so only
  // Bag/Menu/PcOrder kept the button treatment.
  return screen_ != Screen::Summary && screen_ != Screen::PokedexDetail && screen_ != Screen::Message &&
         screen_ != Screen::Battle && screen_ != Screen::BattleMoves && screen_ != Screen::Menu &&
         screen_ != Screen::Bag && screen_ != Screen::PcOrder && screen_ != Screen::Badges &&
         screen_ != Screen::HallOfFame && !isChoiceButtonScreen();
}

bool PokemonActivity::isChoiceButtonScreen() const {
  switch (screen_) {
    case Screen::Starter:
    case Screen::Gender:
    case Screen::NicknameQuestion:
    case Screen::ResetFirst:
    case Screen::ResetFinal:
    case Screen::PcReleaseConfirm:
    case Screen::EvolveConfirm:
    case Screen::Event:
    case Screen::Settings:
    case Screen::Actions:
    case Screen::Moveset:
    case Screen::MovesetPick:
    case Screen::TmReplaceSlot:
    case Screen::PpUpSlot:
    case Screen::EtherSlot:
      return true;
    case Screen::Message:
      // The "items received" list ends with its own OK button, so on the X4
      // Pro nobody reaches for the physical Back or Home key to leave it.
      return showingReceived_;
    default:
      return false;
  }
}

// Settings and the single "OK" of a found item are one wide column; every
// other choice screen is a 2-column grid like the main menu.
int PokemonActivity::choiceColumns() const {
  if (screen_ == Screen::Settings || screen_ == Screen::Message) return 1;
  if (screen_ == Screen::Event) {
    const pokemon::PendingEvent* pending = pokemon::pendingEventFront(snapshot_.state);
    if (pending == nullptr || pending->kind == pokemon::PendingEventKind::Item) return 1;
  }
  return 2;
}

// Same 8px margin/gap and 64px rows as buttonGridCellRect(). An odd last
// button (Move Learn's Cancel, a 7th action) spans the whole row. Event keeps
// its buttons at the bottom, under the encounter/evolution art; every other
// screen starts where its list used to (listTop() already leaves room for the
// prompt and art drawn above).
Rect PokemonActivity::choiceCellRect(const int index) const {
  const int margin = sideMargin();
  const int gap = S(8);
  const int count = logicalCount();
  const int columns = choiceColumns();
  const int rows = (count + columns - 1) / columns;
  int top = listTop();
  if (screen_ == Screen::Event || screen_ == Screen::Message) {
    const auto& metrics = UITheme::getInstance().getMetrics();
    top = renderer.getScreenHeight() - metrics.buttonHintsHeight - rows * MENU_GRID_ROW_HEIGHT - S(8);
  }
  const int width = renderer.getScreenWidth() - 2 * margin;
  const int local = index - choicePageStart();
  const int row = local / columns;
  const bool spansRow = columns > 1 && index == count - 1 && count % columns != 0;
  const int buttonWidth = spansRow ? width : (width - gap * (columns - 1)) / columns;
  const int x = margin + (spansRow ? 0 : (local % columns) * (buttonWidth + gap));
  // Starter buttons are taller: each carries the Pokemon's picture.
  const int rowHeight = screen_ == Screen::Starter ? STARTER_BUTTON_ROW_HEIGHT : MENU_GRID_ROW_HEIGHT;
  if (screen_ == Screen::Starter && index == STARTER_RECEIVE_SAVE_INDEX)
    return Rect{x, top + row * rowHeight, buttonWidth, MENU_GRID_ROW_HEIGHT - S(8)};
  return Rect{x, top + row * rowHeight, buttonWidth, rowHeight - S(8)};
}

// Screen::MovesetPick entry `index`: a learnable move's name and description,
// or for the trailing "Forget" entry, the move it would forget. A newly
// learned move keeps the slot's PP Up count (see learnMoveIntoSlot()), so the
// PP shown is what it would actually get.
void PokemonActivity::movesetPickInfo(const int index, const pokemon::BattleRecordEntry& entry, char* title,
                                      const size_t titleSize, char* text, const size_t textSize) const {
  if (titleSize > 0) title[0] = '\0';
  if (textSize > 0) text[0] = '\0';
  if (movesetSlot_ >= pokemon::BATTLE_MOVE_SLOTS) return;
  const uint8_t level = pokemon::levelForXp(focusedRecord_.totalXp);
  const size_t learnable = learnableMoveCount(focusedRecord_.speciesId, level, entry);
  if (static_cast<size_t>(index) >= learnable) {
    snprintf(title, titleSize, "%s", tr(STR_POKEMON_FORGET));
    const pokemon::MoveData* current = pokemon::moveData(entry.moves[movesetSlot_]);
    if (current != nullptr) {
      char info[176];
      moveInfoText(*current, pokemon::maxPpFor(current->pp, entry.ppUp[movesetSlot_]), info, sizeof(info));
      snprintf(text, textSize, "%s: %s", current->name, info);
    }
    return;
  }
  const pokemon::MoveData* move =
      pokemon::moveData(learnableMoveIdAt(focusedRecord_.speciesId, level, entry, static_cast<size_t>(index)));
  if (move == nullptr) return;
  snprintf(title, titleSize, "%s", move->name);
  moveInfoText(*move, pokemon::maxPpFor(move->pp, entry.ppUp[movesetSlot_]), text, textSize);
}

// Choice screens show every button at once, except Screen::MovesetPick: a
// high-level Pokemon can have more learnable moves than fit above the info
// panel, so it pages (by whole rows) like a list.
int PokemonActivity::choicePageSize() const {
  const int count = logicalCount();
  if (screen_ != Screen::MovesetPick) return count;
  const int available = itemPanelRect().y - 8 - listTop();
  const int rows = std::max(1, available / MENU_GRID_ROW_HEIGHT);
  return rows * choiceColumns();
}

int PokemonActivity::choicePageStart() const {
  const int size = choicePageSize();
  return size <= 0 ? 0 : (selected_ / size) * size;
}

// Left/Right step through the buttons in reading order; Up/Down move by a
// row. With a single row (Yes/No, Catch/Pass...) Up/Down step like Left/Right,
// so pressing Down to reach "No" still works as it did on the old list.
void PokemonActivity::moveChoiceSelection(const MappedInputManager::Button direction) {
  const int count = logicalCount();
  if (count <= 0) return;
  const int columns = choiceColumns();
  const bool singleRow = count <= columns;
  int next = selected_;
  if (direction == MappedInputManager::Button::Right ||
      (singleRow && direction == MappedInputManager::Button::Down)) {
    next = (selected_ + 1) % count;
  } else if (direction == MappedInputManager::Button::Left ||
             (singleRow && direction == MappedInputManager::Button::Up)) {
    next = (selected_ - 1 + count) % count;
  } else if (direction == MappedInputManager::Button::Down) {
    const int lastRowStart = ((count - 1) / columns) * columns;
    next = selected_ + columns;
    if (selected_ >= lastRowStart) {
      next = selected_ % columns;  // wrap to the top of this column
      if (selected_ == count - 1 && count % columns != 0) next = 0;
    } else if (next >= count) {
      next = count - 1;  // the wide last button
    }
  } else if (direction == MappedInputManager::Button::Up) {
    next = selected_ - columns;
    if (selected_ == count - 1 && count % columns != 0) next = count - 1 - columns;  // wide button -> row above
    if (next < 0) {
      const int lastRowStart = ((count - 1) / columns) * columns;
      next = std::min(count - 1, lastRowStart + selected_ % columns);
    }
  }
  selected_ = std::clamp(next, 0, count - 1);
  requestUpdate();
}

int PokemonActivity::logicalCount() const {
  switch (screen_) {
    case Screen::Starter:
      return STARTER_RECEIVE_SAVE_INDEX + 1;
    case Screen::Gender:
    case Screen::NicknameQuestion:
    case Screen::Move:
    case Screen::ResetFirst:
    case Screen::ResetFinal:
    case Screen::PcReleaseConfirm:
    case Screen::EvolveConfirm:
      return screen_ == Screen::Move ? snapshot_.partyCount : 2;
    case Screen::Menu:
      return 8;
    case Screen::Settings:
      return SETTINGS_TOGGLE_COUNT + 3;
    case Screen::Party:
      return pokemon::PARTY_SIZE;
    case Screen::Actions: {
      const auto actions = pokemon::collectionActions(actionSource_ == Screen::Party, snapshot_.partyCount, canEvolveFocused());
      return actions.count;
    }
    case Screen::Moveset:
      return pokemon::BATTLE_MOVE_SLOTS;
    case Screen::MovesetPick: {
      if (focusedRecord_.recordId == 0) return 0;
      const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(focusedRecord_);
      // +1 for the trailing "Forget" row - always offered regardless of
      // whether there's anything new to learn (Stage 12).
      return static_cast<int>(
                 learnableMoveCount(focusedRecord_.speciesId, pokemon::levelForXp(focusedRecord_.totalXp), entry)) +
             1;
    }
    case Screen::TmReplaceSlot:
    case Screen::PpUpSlot:
    case Screen::EtherSlot:
      return pokemon::BATTLE_MOVE_SLOTS + 1;
    case Screen::Pc:
      return static_cast<int>(snapshot_.ownedCount - snapshot_.partyCount);
    case Screen::PcOrder:
      return 3;
    case Screen::Bag:
      return 4;
    case Screen::BagEvolution:
      return static_cast<int>(ownedSlotCount(snapshot_.state.itemCounts));
    case Screen::BagMedicine:
      // Trailing synthetic rows for PP Up and every battle-boost item - their
      // counts live outside bagCounts (which is already a full, already-
      // shipped array that can't be resized without breaking existing
      // saves), so they can't join the generic bagItemCount() walk.
      return static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isMedicineCategory)) +
             static_cast<int>(extraItemCount(snapshot_.state, isMedicineExtraCategory));
    case Screen::BagBalls:
      return static_cast<int>(ownedSlotCount(std::span<const uint8_t>(snapshot_.state.bagCounts).first(4)));
    case Screen::BagMachine:
      return static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isMachineCategory));
    case Screen::ItemTarget:
      return snapshot_.partyCount;
    case Screen::Pokedex:
      return pokemon::KANTO_SPECIES_COUNT;
    case Screen::Event: {
      const pokemon::PendingEvent* pending = pokemon::pendingEventFront(snapshot_.state);
      if (pending == nullptr) return 2;
      if (pending->kind == pokemon::PendingEventKind::Item) return 1;
      if (pending->kind == pokemon::PendingEventKind::MoveLearn) return pokemon::BATTLE_MOVE_SLOTS + 1;
      return 2;
    }
    case Screen::Battle:
      // FIGHT+BAG+SWITCH+RUN for a trainer battle (no BALL option);
      // FIGHT+BALL+BAG+SWITCH+RUN for a wild encounter.
      return gymChallengeIndex_ != 0 ? 4 : 5;
    case Screen::BattleMoves:
      return battlePlayerMoveCount();
    case Screen::BattleBalls:
      return static_cast<int>(ownedSlotCount(std::span<const uint8_t>(snapshot_.state.bagCounts).first(4)));
    case Screen::BattleBag:
      // Same trailing-synthetic-rows idea as Screen::BagMedicine above, but
      // only for the battle-boost items (isBattleUsableCategory excludes PP
      // Up - it can't be used in battle at all).
      return static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isBattleUsableCategory)) +
             static_cast<int>(extraItemCount(snapshot_.state, isBattleUsableCategory));
    case Screen::BattleSwitch:
      return static_cast<int>(usablePartySlotCount());
    case Screen::GymList:
      return pokemon::GYM_COUNT;
    case Screen::Badges:      // display-only Trainer Card, no selectable rows
    case Screen::HallOfFame:  // display-only, no selectable rows
    case Screen::Summary:
    case Screen::PokedexDetail:
      return 0;
    case Screen::Message:
      return showingReceived_ ? 1 : 0;  // the items-received list's OK
  }
  return 0;
}

int PokemonActivity::listTop() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  int top = metrics.topPadding + TouchHeaderBackButton::height(metrics, mappedInput) + metrics.verticalSpacing;
  if (screen_ == Screen::Starter || screen_ == Screen::ResetFirst || screen_ == Screen::ResetFinal ||
      screen_ == Screen::PcReleaseConfirm || screen_ == Screen::EvolveConfirm)
    top += 72;
  // The hero art is 90 px high except on the Plus (x2): the buttons move down by the difference.
  if (screen_ == Screen::Gender) top += 180 + heroH() - 90;
  if (screen_ == Screen::NicknameQuestion) top += 210 + heroH() - 90;
  return top;
}

// Rows get extra height to fit an HP bar/text/status strip below the usual
// icon+name+level line (see renderPartyRowHealth()) - every other list rides
// the standard row height. True for Screen::Party; for Screen::ItemTarget
// only while picking who receives a Medicine/BattleMedicine item
// (Evolution/Machine targets have no HP to show); and for
// Screen::BattleSwitch, where seeing HP/status is exactly what decides
// which Pokemon to send out.
bool PokemonActivity::canEvolveFocused() const {
  return focusedRecord_.recordId != 0 && pokemon::levelEvolutionAvailable(focusedRecord_) != nullptr;
}

bool PokemonActivity::showsPartyHealthRows() const {
  if (screen_ == Screen::Party || screen_ == Screen::BattleSwitch) return true;
  return screen_ == Screen::ItemTarget &&
         (bagCategory_ == BagCategory::Medicine || bagCategory_ == BagCategory::BattleMedicine);
}

// Screen::ItemTarget while picking who to teach a TM/HM to, or who to use an
// evolution stone/Link Cable on - a taller row so the party member's full name
// (not squeezed onto a shared label/value line) and whether this item works on
// it both fit, matching the two-line shape showsPartyHealthRows() already uses
// for Medicine/BattleMedicine targets.
bool PokemonActivity::showsMachineCapabilityRows() const {
  return screen_ == Screen::ItemTarget &&
         (bagCategory_ == BagCategory::Machine || bagCategory_ == BagCategory::Evolution);
}

int PokemonActivity::rowHeightForScreen() const {
  return (showsPartyHealthRows() || showsMachineCapabilityRows()) ? S(96) : S(64);
}

int PokemonActivity::rowsPerPage() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  int bottomReserve = metrics.buttonHintsHeight + 8;
  if (showsItemPanel()) bottomReserve += itemPanelHeight() + 8;
  return pokemon::pokemonRowsPerPage(renderer.getScreenHeight(), listTop(), bottomReserve, rowHeightForScreen(),
                                     ROW_CAPACITY);
}

int PokemonActivity::pageStart() const { return pokemon::pokemonPageStart(selected_, rowsPerPage()); }

uint32_t PokemonActivity::selectedRecordId() const {
  if (screen_ == Screen::Party || screen_ == Screen::Move || screen_ == Screen::ItemTarget) {
    return selected_ < snapshot_.partyCount ? snapshot_.party[selected_].recordId : 0;
  }
  if (screen_ == Screen::Pc) {
    // pcPage_/pcCount_ are only refilled while rows are being built, which an
    // empty Box never does - so after the last Pokemon is released/withdrawn
    // the cache still names it. Trust the cache only if the list is non-empty.
    if (selected_ >= logicalCount()) return 0;
    const int local = selected_ - pageStart();
    return local >= 0 && local < static_cast<int>(pcCount_) ? pcPage_[local].recordId : 0;
  }
  return focusedRecordId_;
}

// The full-record counterpart to selectedRecordId() - every case already
// has the complete PokemonRecord sitting in RAM (snapshot_.party/pcPage_),
// so this is free to call anywhere selectedRecordId() already is, no extra
// SD read. Used to populate focusedRecord_ at the moment a Pokemon becomes
// "focused" for the Moveset/TM/PP-Up screens.
pokemon::PokemonRecord PokemonActivity::selectedRecord() const {
  if (screen_ == Screen::Party || screen_ == Screen::Move || screen_ == Screen::ItemTarget) {
    return selected_ < snapshot_.partyCount ? snapshot_.party[selected_] : pokemon::PokemonRecord{};
  }
  if (screen_ == Screen::Pc) {
    if (selected_ >= logicalCount()) return pokemon::PokemonRecord{};  // see selectedRecordId()
    const int local = selected_ - pageStart();
    return local >= 0 && local < static_cast<int>(pcCount_) ? pcPage_[local] : pokemon::PokemonRecord{};
  }
  return focusedRecord_;
}

void PokemonActivity::showMessage(const char* message, const Screen returnScreen) {
  showingReceived_ = false;
  snprintf(message_, sizeof(message_), "%s", message == nullptr ? "" : message);
  returnScreen_ = returnScreen;
  setScreen(Screen::Message);
}

// Out of activate(), whose code grew by 1.6 KB with the record in its frame.
[[gnu::noinline]] void PokemonActivity::finishEvolution(const pokemon::PendingEvent pending, const bool evolve) {
  pokemon::PokemonRecord before{};
  const bool told = evolve && service_.readRecord(pending.recordId, before) == pokemon::ServiceStatus::Ok;
  if (service_.resolveEvolution(evolve ? pokemon::EvolutionChoice::Evolve : pokemon::EvolutionChoice::Cancel) !=
      pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
    return;
  }
  if (!refreshSnapshot()) return;
  const Screen next = pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event;
  if (!told) {
    setScreen(next);
    return;
  }
  char line[sizeof(message_)];
  snprintf(line, sizeof(line), tr(STR_POKEMON_EVOLVED),
           before.nickname[0] == '\0' ? speciesName(before.speciesId) : before.nickname.data(),
           speciesName(pending.speciesId));
  showMessage(line, next);
}

void PokemonActivity::finishStarter(const char* nickname) {
  const auto status = service_.createStarter(starterSpecies_, starterGender_, nickname == nullptr ? "" : nickname);
  if (status != pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Starter);
    return;
  }
  if (!refreshSnapshot()) return;
  setScreen(Screen::Menu);
}

void PokemonActivity::openNickname(const uint32_t recordId, const bool starter, const Screen cancelScreen,
                                    const bool routeSuccessThroughPendingEvent) {
  auto keyboard = makeUniqueNoThrow<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_POKEMON_NICKNAME), "", 32,
                                                           InputType::Text);
  if (!keyboard) {
    LOG_ERR("PokemonActivity", "Could not allocate nickname keyboard");
    showMessage(tr(STR_POKEMON_SAVE_ERROR), cancelScreen);
    return;
  }
  startActivityForResult(
      std::move(keyboard),
      [this, recordId, starter, cancelScreen, routeSuccessThroughPendingEvent](const ActivityResult& result) {
        if (result.isCancelled) {
          setScreen(cancelScreen);
          return;
        }
        const auto* keyboardResult = std::get_if<KeyboardResult>(&result.data);
        if (keyboardResult == nullptr) return;
        if (starter) {
          finishStarter(keyboardResult->text.c_str());
        } else if (service_.renamePokemon(recordId, keyboardResult->text) == pokemon::ServiceStatus::Ok) {
          if (!refreshSnapshot()) return;
          nicknamePrompt_ = {};
          setScreen(routeSuccessThroughPendingEvent
                        ? (pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event)
                        : cancelScreen);
        } else {
          showMessage(tr(STR_POKEMON_SAVE_ERROR), routeSuccessThroughPendingEvent ? Screen::Menu : cancelScreen);
        }
      });
}

int PokemonActivity::battlePlayerMoveCount() const {
  int count = 0;
  while (count < static_cast<int>(pokemon::BATTLE_MOVE_SLOTS) && battlePlayer_.moves[count].moveId != 0) ++count;
  return count;
}

bool PokemonActivity::battlePlayerHasAnyUsablePp() const {
  const int count = battlePlayerMoveCount();
  for (int i = 0; i < count; ++i) {
    if (battlePlayer_.moves[i].currentPp == 0) continue;
    if (battlePlayer_.disableTurnsRemaining > 0 && battlePlayer_.disabledMoveSlot == i) continue;
    return true;
  }
  return false;
}

// Shared by both a normal move pick (Screen::BattleMoves) and a forced
// Struggle turn (Screen::Battle, when every learned move is out of PP) -
// `moveSlot` is pokemon::BATTLE_MOVE_SLOTS itself in the Struggle case,
// the same sentinel chooseOpponentMoveSlot() already used for "opponent has
// no usable move either" before Struggle existed as a real move.
namespace {
// Trainer-AI matchup heuristic: the highest type-effectiveness `attackerType`
// could deal against a defender with the given types - a proxy for "how
// dangerous is the attacker to this defender," reused both to judge the
// opponent's own current peril and to screen candidate reserves.
uint16_t worstCaseEffectivenessAgainst(const pokemon::PokemonType attackerType, const pokemon::SpeciesData& defender) {
  return pokemon::typeEffectivenessPercent(attackerType, defender.primaryType, defender.secondaryType);
}

// The player's own species type(s) stand in for "what the player can hit
// with" - this project's AI already peeks at the opponent's real type this
// same way in chooseOpponentMoveSlot(), so re-using that same simplifying
// omniscience here isn't a new kind of shortcut.
uint16_t worstCasePlayerEffectivenessAgainst(const pokemon::SpeciesData& playerSpecies,
                                             const pokemon::SpeciesData& defender) {
  uint16_t worst = worstCaseEffectivenessAgainst(playerSpecies.primaryType, defender);
  if (playerSpecies.secondaryType != pokemon::PokemonType::None) {
    worst = std::max(worst, worstCaseEffectivenessAgainst(playerSpecies.secondaryType, defender));
  }
  return worst;
}

// How hard the player's actual attacks hit `defender`: the best type
// multiplier among the player's usable damaging moves. Falls back to the
// player's own types when it has no damaging move left to judge by.
uint16_t playerMoveThreatAgainst(const pokemon::BattleCombatant& player, const pokemon::SpeciesData& playerSpecies,
                                 const pokemon::SpeciesData& defender) {
  uint16_t worst = 0;
  bool anyDamaging = false;
  for (uint8_t slot = 0; slot < pokemon::BATTLE_MOVE_SLOTS; ++slot) {
    const pokemon::BattleMoveSlot& move = player.moves[slot];
    if (move.moveId == 0 || move.currentPp == 0) continue;
    const pokemon::MoveData* data = pokemon::moveData(move.moveId);
    if (data == nullptr || data->power == 0) continue;
    anyDamaging = true;
    worst = std::max(worst, worstCaseEffectivenessAgainst(data->type, defender));
  }
  return anyDamaging ? worst : worstCasePlayerEffectivenessAgainst(playerSpecies, defender);
}
}  // namespace

bool PokemonActivity::trainerAiShouldActInsteadOfMoveThisTurn(char* const buffer, const size_t size) {
  buffer[0] = '\0';
  // Wild encounters have no trainer, no team to switch into, and no items -
  // and the Champion's team order must stay untouched for
  // advanceGymOpponentOrFinish()'s final-slot special case (see
  // gymTeamOrder_'s doc comment), so this only ever runs for a gym/Elite
  // Four challenge.
  if (gymChallengeIndex_ == 0 || battleOpponent_.currentHp == 0) return false;
  // A trainer's Pokemon that's trapped by the player (Wrap/Bind/Fire Spin/
  // Clamp), or itself mid-charge/mid-trap/bracing for Bide, must not heal
  // or switch out - the exact same reasoning as the player-side guard in
  // the Screen::Battle activate() case (see lockedIntoContinuation there):
  // doing so would let it escape a lock that's supposed to cost a real
  // turn, making the player's own trapping moves a no-op against any
  // switch-capable trainer.
  // A Hyper Beam recharge turn is likewise no choice at all: healing here left
  // the recharge pending, so the trainer lost the following turn too.
  if (battleOpponent_.trappedTurnsRemaining > 0 || battleOpponent_.forcedMoveId != 0 ||
      battleOpponent_.bideTurnsRemaining > 0 || battleOpponent_.mustRecharge) {
    return false;
  }
  const char* leaderName = challengeTrainerName();

  // Heal: fully restore (HP and status) a Pokemon that is low, or that the
  // player's best attack would knock out next turn - a simplified stand-in
  // for a real Full Restore, see opponentHealChargesRemaining_'s doc comment.
  // Not when that attack would knock it out even from full HP: the charge
  // would just be wasted.
  const uint32_t hpPercent =
      battleOpponent_.maxHp == 0 ? 100U : static_cast<uint32_t>(battleOpponent_.currentHp) * 100U / battleOpponent_.maxHp;
  const uint16_t playerThreat = pokemon::bestExpectedDamage(battlePlayer_, battleOpponent_);
  const bool inKnockoutRange = hpPercent <= 50U && playerThreat >= battleOpponent_.currentHp;
  const bool healWouldBeWasted = playerThreat >= battleOpponent_.maxHp;
  if (opponentHealChargesRemaining_ > 0 && battleOpponent_.maxHp > 0 && (hpPercent <= 25U || inKnockoutRange) &&
      !healWouldBeWasted) {
    battleOpponent_.currentHp = battleOpponent_.maxHp;
    battleOpponent_.status = pokemon::Ailment::None;
    battleOpponent_.statusTurns = 0;
    battleOpponent_.toxicCounter = 0;  // only ever valid alongside Poison
    --opponentHealChargesRemaining_;
    snprintf(buffer, size, tr(STR_POKEMON_TRAINER_HEALED), leaderName);
    return true;
  }

  // Switch: only while the Champion isn't involved and there's still a
  // not-yet-fought reserve to switch into. The Pokemon being switched OUT is
  // reslotted into the not-yet-fought suffix of gymTeamOrder_, and its HP, PP
  // and major status are kept in gymBench_ for when it comes back (Gen 1
  // rules: stat stages and confusion reset on a switch, bad poison becomes
  // regular poison).
  if (gymChallengeIndex_ == pokemon::CHAMPION_GYM_INDEX) return false;
  const auto team = challengeTeam();
  if (gymChallengeTeamProgress_ + 1U >= team.size()) return false;
  const pokemon::SpeciesData* playerSpecies = pokemon::speciesData(battlePlayer_.speciesId);
  const pokemon::SpeciesData* currentSpecies = pokemon::speciesData(battleOpponent_.speciesId);
  if (playerSpecies == nullptr || currentSpecies == nullptr) return false;
  const uint16_t currentDanger = playerMoveThreatAgainst(battlePlayer_, *playerSpecies, *currentSpecies);
  // Only worth retreating from a clearly bad matchup, and only once it's
  // actually hurting - a fresh Pokemon that merely resists poorly isn't
  // worth burning a switch over.
  if (currentDanger < 200 || battleOpponent_.maxHp == 0 ||
      static_cast<uint32_t>(battleOpponent_.currentHp) * 100U / battleOpponent_.maxHp > 50U) {
    return false;
  }
  for (uint8_t candidate = static_cast<uint8_t>(gymChallengeTeamProgress_ + 1U); candidate < team.size();
       ++candidate) {
    const pokemon::SpeciesData* candidateSpecies = pokemon::speciesData(team[gymTeamOrder_[candidate]].speciesId);
    if (candidateSpecies == nullptr) continue;
    if (playerMoveThreatAgainst(battlePlayer_, *playerSpecies, *candidateSpecies) <= 100U) {
      GymBenchState& bench = gymBench_[gymTeamOrder_[gymChallengeTeamProgress_]];
      bench.saved = true;
      bench.currentHp = battleOpponent_.currentHp;
      const bool confused = battleOpponent_.status == pokemon::Ailment::Confusion;
      bench.status = confused ? pokemon::Ailment::None : battleOpponent_.status;
      bench.statusTurns = confused ? 0 : battleOpponent_.statusTurns;
      for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) bench.pp[i] = battleOpponent_.moves[i].currentPp;
      std::swap(gymTeamOrder_[gymChallengeTeamProgress_], gymTeamOrder_[candidate]);
      const pokemon::GymTeamMember& next = team[gymTeamOrder_[gymChallengeTeamProgress_]];
      // Same ongoing gym battle, opponent voluntarily switching - the
      // trainer's own side-wide Reflect/Light Screen/Mist survive this (see
      // setupBattleOpponent()'s preserveSideEffects doc comment).
      setupGymOpponent(gymTeamOrder_[gymChallengeTeamProgress_], next, /*preserveSideEffects=*/true);
      snprintf(buffer, size, tr(STR_POKEMON_SENT_OUT), leaderName, speciesName(battleOpponent_.speciesId));
      return true;
    }
  }
  return false;
}

void PokemonActivity::resolveBattlePlayerMoveTurn(const uint8_t moveSlot) {
  char trainerActionLine[80] = "";
  pokemon::BattleTurnResult result{};
  if (trainerAiShouldActInsteadOfMoveThisTurn(trainerActionLine, sizeof(trainerActionLine))) {
    rememberHpBeforeTurn();
    result = service_.resolvePlayerOnlyTurn(battlePlayer_, battleOpponent_, moveSlot);
    // Teleport (round 3-4 audit item 1.7): the engine can't tell a wild
    // battle from a trainer one, so a gym/Elite Four/Champion battle
    // rewrites the event to a plain failure here, before it's ever
    // formatted/displayed - see BattleLogEvent::Teleported's doc comment.
    if (gymChallengeIndex_ != 0 && result.player.event == pokemon::BattleLogEvent::Teleported) {
      result.player.event = pokemon::BattleLogEvent::MoveFailed;
    }
    savePlayerBattleEntry();
    char playerLine[80] = "";
    if (result.player.acted) formatBattleActionLine(playerLine, sizeof(playerLine), battlePlayer_, battleOpponent_, result.player);
    if (playerLine[0] != '\0') {
      snprintf(battleLog_, sizeof(battleLog_), "%s\n%s", trainerActionLine, playerLine);
    } else {
      snprintf(battleLog_, sizeof(battleLog_), "%s", trainerActionLine);
    }
  } else {
    rememberHpBeforeTurn();
    result = service_.resolveBattleTurn(battlePlayer_, battleOpponent_, moveSlot, /*wildEncounter=*/gymChallengeIndex_ == 0);
    if (gymChallengeIndex_ != 0 && result.player.event == pokemon::BattleLogEvent::Teleported) {
      result.player.event = pokemon::BattleLogEvent::MoveFailed;
    }
    savePlayerBattleEntry();
    buildBattleLog(result);
  }
  if (startMoveAnimation(result)) return;
  finishBattlePlayerMoveTurn(result);
}

bool PokemonActivity::startMoveAnimation(const pokemon::BattleTurnResult& result) {
  animationStepCount_ = 0;
  if (SETTINGS.pokemonBattleAnimations == 0) return false;
  // An effect is only played when its frames are on the SD card - an older
  // art pack keeps battles as they were, without animations.
  const auto playable = [](const pokemon::MoveEffectStep& step) {
    return step.effect != pokemon::MoveEffect::None && pokemon::pokemonMoveEffectArtInstalled(step.effect);
  };
  const pokemon::MoveEffectStep playerStep = pokemon::moveEffectFor(battlePlayer_, result.player);
  const pokemon::MoveEffectStep opponentStep = pokemon::moveEffectFor(battleOpponent_, result.opponent);
  // In the order the two sides acted, so each hit lands on the HP it really took.
  for (const bool byPlayer : {result.playerFirst, !result.playerFirst}) {
    const pokemon::MoveEffectStep& step = byPlayer ? playerStep : opponentStep;
    if (playable(step)) animationSteps_[animationStepCount_++] = {step, byPlayer};
  }
  if (animationStepCount_ == 0) return false;
  animationResult_ = result;
  snprintf(animationFinalLog_, sizeof(animationFinalLog_), "%s", battleLog_);
  animationStep_ = 0;
  animationFrame_ = 0;
  animating_ = true;
  setMoveAnimationLog();
  setScreen(Screen::Battle);
  animationNextFrameMs_ = millis() + MOVE_ANIMATION_FRAME_MS;
  requestUpdate();
  return true;
}

uint8_t PokemonActivity::moveAnimationStepFrames(const uint8_t step) const {
  const pokemon::MoveEffectStep& effect = animationSteps_[step].effect;
  // A move that lands on the other side ends with the target blinking out and back.
  return pokemon::moveEffectFrameCount(effect.effect) + (effect.onSelf ? 0 : MOVE_ANIMATION_BLINK_FRAMES);
}

// "<Pokemon> used <move>!" for the step being shown, so the full turn log
// does not give away what happens before it is animated.
void PokemonActivity::setMoveAnimationLog() {
  const MoveAnimationStep& step = animationSteps_[animationStep_];
  const pokemon::BattleCombatant& actor = step.byPlayer ? battlePlayer_ : battleOpponent_;
  const pokemon::BattleActionResult& action = step.byPlayer ? animationResult_.player : animationResult_.opponent;
  const pokemon::MoveData* move = pokemon::moveData(resolvedMoveId(actor, action));
  snprintf(battleLog_, sizeof(battleLog_), tr(STR_POKEMON_USED_MOVE), speciesName(actor.speciesId),
           move == nullptr ? "?" : move->name);
}

void PokemonActivity::advanceMoveAnimation() {
  if (static_cast<long>(millis() - animationNextFrameMs_) < 0) return;
  ++animationFrame_;
  if (animationFrame_ >= moveAnimationStepFrames(animationStep_)) {
    animationFrame_ = 0;
    ++animationStep_;
    if (animationStep_ < animationStepCount_) setMoveAnimationLog();
  }
  if (animationStep_ < animationStepCount_) {
    animationNextFrameMs_ = millis() + MOVE_ANIMATION_FRAME_MS;
    requestUpdate();
    return;
  }
  animating_ = false;
  snprintf(battleLog_, sizeof(battleLog_), "%s", animationFinalLog_);
  // Fast refreshes leave ghosting behind; clean it with the next frame.
  cleanRefreshNeeded_ = true;
  finishBattlePlayerMoveTurn(animationResult_);
  requestUpdate();
}

void PokemonActivity::rememberHpBeforeTurn() {
  animationPlayerHpBefore_ = battlePlayer_.currentHp;
  animationOpponentHpBefore_ = battleOpponent_.currentHp;
  animationPlayerStatusBefore_ = battlePlayer_.status;
  animationOpponentStatusBefore_ = battleOpponent_.status;
}

pokemon::BattleCombatant PokemonActivity::shownBattleCombatant(const bool player) const {
  pokemon::BattleCombatant shown = player ? battlePlayer_ : battleOpponent_;
  if (!animating_) return shown;
  shown.currentHp = player ? animationPlayerHpBefore_ : animationOpponentHpBefore_;
  shown.status = player ? animationPlayerStatusBefore_ : animationOpponentStatusBefore_;
  // A step's HP lands once its effect frames are done (as the target starts
  // to blink), and stays for the steps after it.
  for (uint8_t step = 0; step < animationStepCount_ && step <= animationStep_; ++step) {
    if (step == animationStep_ &&
        animationFrame_ < pokemon::moveEffectFrameCount(animationSteps_[step].effect.effect)) {
      break;
    }
    const pokemon::BattleActionResult& action =
        animationSteps_[step].byPlayer ? animationResult_.player : animationResult_.opponent;
    shown.currentHp = player ? action.playerHpAfter : action.opponentHpAfter;
  }
  return shown;
}

void PokemonActivity::finishBattlePlayerMoveTurn(const pokemon::BattleTurnResult& result) {
  if (result.outcome == pokemon::BattleOutcome::PlayerWon) {
    finishBattleAfterWildFainted();
  } else if (result.outcome == pokemon::BattleOutcome::OpponentWon) {
    // Only truly a loss once nothing left in the party can fight - otherwise
    // force a switch instead of ending the battle (Stage 13).
    if (usablePartySlotCount() > 0) {
      forcedBattleSwitch_ = true;
      setScreen(Screen::BattleSwitch);
    } else {
      finishBattleAfterPlayerFainted();
    }
  } else if (result.opponent.event == pokemon::BattleLogEvent::ForcedSwitch && usablePartySlotCount() > 0) {
    // The opponent's Whirlwind/Roar connected - force the player to swap to
    // a different party member, the same flow as a faint-forced switch but
    // without the active Pokemon actually fainting.
    forcedBattleSwitch_ = true;
    setScreen(Screen::BattleSwitch);
  } else if (result.player.event == pokemon::BattleLogEvent::ForcedSwitch) {
    // The player's own Whirlwind/Roar connected.
    if (gymChallengeIndex_ != 0) {
      const auto team = challengeTeam();
      if (gymChallengeTeamProgress_ + 1 < team.size()) {
        advanceGymOpponentOrFinish();
      } else {
        // Nothing left to switch the trainer's last Pokemon into - matches
        // the real games, where Whirlwind/Roar simply has no effect there.
        setScreen(Screen::Battle);
      }
    } else {
      // Against a wild Pokemon, forcing it out just ends the encounter -
      // the same outcome (and screen) as running away.
      resolveBattleAsPass();
    }
  } else if (result.player.event == pokemon::BattleLogEvent::Teleported) {
    // Real Gen 1: Teleport in a wild battle is a guaranteed escape, the same
    // outcome as a successful Run - reaching here (rather than being
    // rewritten to MoveFailed above) means this is a wild encounter.
    resolveBattleAsPass();
  } else {
    setScreen(Screen::Battle);
  }
}

int PokemonActivity::firstUsablePartySlot() const {
  for (int slot = 0; slot < snapshot_.partyCount; ++slot) {
    if (service_.peekBattleMoves(snapshot_.party[slot]).currentHp > 0) return slot;
  }
  return -1;
}

size_t PokemonActivity::usablePartySlotCount() const {
  size_t count = 0;
  for (int slot = 0; slot < snapshot_.partyCount; ++slot) {
    if (slot == battlePartySlot_) continue;
    if (service_.peekBattleMoves(snapshot_.party[slot]).currentHp > 0) ++count;
  }
  return count;
}

int PokemonActivity::usablePartySlotAt(const size_t index) const {
  size_t count = 0;
  for (int slot = 0; slot < snapshot_.partyCount; ++slot) {
    if (slot == battlePartySlot_) continue;
    if (service_.peekBattleMoves(snapshot_.party[slot]).currentHp == 0) continue;
    if (count == index) return slot;
    ++count;
  }
  return -1;
}

bool PokemonActivity::setupBattlePlayer(const int slot, const bool preserveSideEffects) {
  if (slot < 0 || slot >= snapshot_.partyCount) return false;
  const pokemon::PokemonRecord& fighter = snapshot_.party[slot];
  pokemon::BattleRecordEntry entry{};
  if (service_.loadBattleEntry(fighter.recordId, entry) != pokemon::ServiceStatus::Ok) return false;

  // Real Gen 1: if the outgoing player Pokemon was holding the opponent in a
  // partial trap (Wrap/Bind/Fire Spin/Clamp), switching it out releases that
  // trap immediately rather than leaving the opponent immobilized against
  // whatever comes in next - see docs/development/pokemon-gen1-audit-
  // round6.md item 2.4. This function runs at both battle start (no trap
  // possible yet) and every voluntary/forced Switch, so this is a no-op at
  // battle start.
  if (battlePlayer_.forcedMoveId != 0 && pokemon::isPartialTrapMove(battlePlayer_.forcedMoveId)) {
    battleOpponent_.trappedTurnsRemaining = 0;
  }

  // Reflect/Light Screen/Mist protect the whole player SIDE in real Gen 1
  // and persist through a switch, ending only on their own timer or when the
  // side is defeated - unlike Guard Spec./Dire Hit/Focus Energy, which really
  // are per-Pokemon and correctly do end here (docs/development/pokemon-
  // gen1-audit-round6.md item 2.5). Snapshotted before the reset below and
  // restored after it, but only when `preserveSideEffects` says this is the
  // SAME ongoing battle continuing (a switch), not a fresh battle starting -
  // otherwise this would leak stale state from a previous, already-concluded
  // battle into a brand new one.
  const bool carryReflect = preserveSideEffects && battlePlayer_.reflectActive;
  const bool carryLightScreen = preserveSideEffects && battlePlayer_.lightScreenActive;
  const bool carryMist = preserveSideEffects && battlePlayer_.mistActive;

  battlePartySlot_ = slot;
  battlePlayer_ = pokemon::BattleCombatant{};
  battlePlayer_.reflectActive = carryReflect;
  battlePlayer_.lightScreenActive = carryLightScreen;
  battlePlayer_.mistActive = carryMist;
  battlePlayer_.speciesId = fighter.speciesId;
  battlePlayer_.gender = fighter.gender;
  battlePlayer_.isShiny = pokemon::isRecordShiny(fighter);
  battlePlayer_.level = pokemon::levelForXp(fighter.totalXp);
  const pokemon::IvEvEntry ivEv = service_.ensureIvEv(fighter.recordId, battlePlayer_.isShiny);
  battlePlayer_.iv = ivEv.iv;
  battlePlayer_.ev = ivEv.ev;
  const pokemon::BaseStats* playerStats = pokemon::baseStatsFor(fighter.speciesId);
  constexpr size_t hpIndex = static_cast<size_t>(pokemon::StatIndex::Hp);
  battlePlayer_.maxHp = playerStats == nullptr
                           ? 1
                           : pokemon::battleMaxHp(playerStats->hp, battlePlayer_.level, battlePlayer_.iv[hpIndex],
                                                  battlePlayer_.ev[hpIndex]);
  battlePlayer_.currentHp = std::min<uint16_t>(entry.currentHp, battlePlayer_.maxHp);
  // Confusion is volatile - it ends when a Pokemon is withdrawn or the battle
  // ends, so a persisted one never carries into the next time it fights.
  battlePlayer_.status = entry.status == pokemon::Ailment::Confusion ? pokemon::Ailment::None : entry.status;
  battlePlayer_.statusTurns = entry.status == pokemon::Ailment::Confusion ? 0 : entry.statusTurns;
  // Restore the in-progress Toxic escalation too (round 5 audit bug 3.1) -
  // without this, every switch (this function runs at battle start AND on
  // every voluntary/forced Switch) silently reset it to 0, downgrading an
  // escalating Toxic to flat 1/8 Poison the instant the player switched.
  battlePlayer_.toxicCounter = entry.toxicCounter;
  for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) {
    battlePlayer_.moves[i] = pokemon::BattleMoveSlot{entry.moves[i], entry.pp[i]};
  }
  battlePlayer_.ppUp = entry.ppUp;
  // Badge boost (Gen 1's real +12.5% per stat-boosting badge, see
  // BADGE_BOOST_ATTACK's doc comment in PokemonBattle.h) - only ever set on
  // the player's own side, recomputed every time battlePlayer_ is (re)built
  // (battle start and every switch) from whichever of the 4 badges are
  // currently owned. battleProgress bit N (0-7) = gym N+1 defeated - gym 1
  // (Brock/Boulder) boosts Attack, gym 3 (Lt. Surge/Thunder) boosts
  // Defense, gym 5 (Koga/Soul) boosts Speed, gym 7 (Blaine/Volcano) boosts
  // Special (see scripts/data/pokemon-gyms.csv for the badge-to-leader
  // mapping this relies on staying in that same order).
  battlePlayer_.badgeBoostMask = 0;
  if ((snapshot_.state.battleProgress & (1U << 0)) != 0) battlePlayer_.badgeBoostMask |= pokemon::BADGE_BOOST_ATTACK;
  if ((snapshot_.state.battleProgress & (1U << 2)) != 0) battlePlayer_.badgeBoostMask |= pokemon::BADGE_BOOST_DEFENSE;
  if ((snapshot_.state.battleProgress & (1U << 4)) != 0) battlePlayer_.badgeBoostMask |= pokemon::BADGE_BOOST_SPEED;
  if ((snapshot_.state.battleProgress & (1U << 6)) != 0) battlePlayer_.badgeBoostMask |= pokemon::BADGE_BOOST_SPECIAL;
  return true;
}

void PokemonActivity::setupBattleOpponent(const uint16_t speciesId, const uint8_t level,
                                          const std::span<const uint8_t> fixedMoves, const pokemon::Gender gender,
                                          const bool isShiny, const bool preserveSideEffects) {
  // Mirrors setupBattlePlayer()'s own trap-release check, roles reversed: if
  // the outgoing opponent Pokemon (fainted, or an AI voluntarily switching
  // mid-battle - a real mechanic since v0.17.0) was holding the player in a
  // partial trap, switching it out releases that trap immediately - see
  // round 6 audit item 2.4. A no-op the
  // first time this runs for a fresh battle (nothing has trapped anyone yet).
  if (battleOpponent_.forcedMoveId != 0 && pokemon::isPartialTrapMove(battleOpponent_.forcedMoveId)) {
    battlePlayer_.trappedTurnsRemaining = 0;
  }

  // Mirrors setupBattlePlayer()'s own Reflect/Light Screen/Mist carry-over -
  // these protect the opponent's whole SIDE and must survive the opponent
  // trainer sending out its next team member mid-battle, but must not leak
  // in from a previous, already-concluded battle when a fresh one starts -
  // see round 6 audit item 2.5.
  const bool carryReflect = preserveSideEffects && battleOpponent_.reflectActive;
  const bool carryLightScreen = preserveSideEffects && battleOpponent_.lightScreenActive;
  const bool carryMist = preserveSideEffects && battleOpponent_.mistActive;

  battleOpponent_ = pokemon::BattleCombatant{};
  battleOpponent_.reflectActive = carryReflect;
  battleOpponent_.lightScreenActive = carryLightScreen;
  battleOpponent_.mistActive = carryMist;
  battleOpponent_.speciesId = speciesId;
  battleOpponent_.level = level;
  battleOpponent_.gender = gender;
  battleOpponent_.isShiny = isShiny;
  if (fixedMoves.empty()) {
    // Wild encounter: a fresh IV roll for this fight. A successful catch
    // keeps this exact roll (passed to resolveEncounter()).
    battleOpponent_.iv = service_.rollWildIv(isShiny);
  } else {
    // Gym/Elite Four/Champion trainer: fixed "perfect" IVs, no EVs - matches
    // the real games' own "trainer Pokemon have high, fixed DVs" convention,
    // and there is no PokemonRecord for them to persist against anyway.
    battleOpponent_.iv.fill(15);
  }
  const pokemon::BaseStats* stats = pokemon::baseStatsFor(speciesId);
  constexpr size_t hpIndex = static_cast<size_t>(pokemon::StatIndex::Hp);
  battleOpponent_.maxHp =
      stats == nullptr ? 1 : pokemon::battleMaxHp(stats->hp, level, battleOpponent_.iv[hpIndex], 0);
  battleOpponent_.currentHp = battleOpponent_.maxHp;
  if (!fixedMoves.empty()) {
    // Gym/Elite Four trainer - real Pokemon Red teams never derive their
    // moves from the learnset-by-level table, so this comes straight from
    // GymTeamMember::moves (Stage 12) instead of defaultMovesetForLevel().
    for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) {
      const uint8_t moveId = i < fixedMoves.size() ? fixedMoves[i] : 0;
      const pokemon::MoveData* move = pokemon::moveData(moveId);
      battleOpponent_.moves[i] = pokemon::BattleMoveSlot{moveId, move == nullptr ? 0 : move->pp};
    }
    // Wild encounters already get marked "seen" the moment the encounter
    // itself is generated (finalizeEncounter(), well before battle starts) -
    // a trainer's fixed roster has no equivalent earlier step, so mark it
    // here instead. Best-effort: purely a Pokedex-completeness nicety, not
    // worth failing the battle setup over a rare SD write error.
    service_.markSpeciesSeen(speciesId);
    return;
  }
  std::array<uint8_t, pokemon::BATTLE_MOVE_SLOTS> moveIds{};
  std::array<uint8_t, pokemon::BATTLE_MOVE_SLOTS> pp{};
  pokemon::defaultMovesetForLevel(speciesId, level, moveIds, pp);
  for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) {
    battleOpponent_.moves[i] = pokemon::BattleMoveSlot{moveIds[i], pp[i]};
  }
}

bool PokemonActivity::enterBattle(const pokemon::PendingEvent& pending) {
  const int slot = firstUsablePartySlot();
  if (slot < 0 || !setupBattlePlayer(slot)) return false;
  setupBattleOpponent(pending.speciesId, pending.level, {}, pending.gender, pending.isShiny);
  gymChallengeIndex_ = 0;
  forcedBattleSwitch_ = false;
  battleRunAttempts_ = 0;
  snprintf(battleLog_, sizeof(battleLog_), tr(STR_POKEMON_GO), speciesName(battlePlayer_.speciesId));
  setScreen(Screen::Battle);
  return true;
}

void PokemonActivity::setupGymOpponent(const uint8_t teamIndex, const pokemon::GymTeamMember& member,
                                       const bool preserveSideEffects) {
  setupBattleOpponent(member.speciesId, member.level, member.moves, service_.rollGenderFor(member.speciesId),
                      /*isShiny=*/false, preserveSideEffects);
  // Gyms 1-3 make the most mistakes, gyms 4-8 fewer, the Elite Four and the
  // Champion almost none - see BattleCombatant::aiSkill.
  // Trainers met while reading make as many mistakes as the first gyms.
  battleOpponent_.aiSkill = gymChallengeIndex_ == ROAD_TRAINER_INDEX ? 1
                            : gymChallengeIndex_ <= 3                ? 1
                            : gymChallengeIndex_ <= 8                ? 2
                                                                     : 3;
  if (teamIndex >= gymBench_.size() || !gymBench_[teamIndex].saved) return;
  const GymBenchState& bench = gymBench_[teamIndex];
  battleOpponent_.currentHp = std::min(bench.currentHp, battleOpponent_.maxHp);
  battleOpponent_.status = bench.status;
  battleOpponent_.statusTurns = bench.statusTurns;
  for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) battleOpponent_.moves[i].currentPp = bench.pp[i];
  gymBench_[teamIndex] = {};
}

std::span<const pokemon::GymTeamMember> PokemonActivity::challengeTeam() const {
  if (gymChallengeIndex_ == ROAD_TRAINER_INDEX) return {roadTeam_.members.data(), roadTeam_.count};
  return pokemon::gymTeamFor(gymChallengeIndex_);
}

const char* PokemonActivity::challengeTrainerName() const {
  if (gymChallengeIndex_ == ROAD_TRAINER_INDEX) return trainerClassName(roadTrainerClass_);
  const pokemon::GymData* gym = pokemon::gymData(gymChallengeIndex_);
  return gym == nullptr ? "?" : gym->leaderName;
}

bool PokemonActivity::enterTrainerBattle(const pokemon::PendingEvent& pending) {
  pokemon::TrainerTeam team;
  if (!pokemon::buildTrainerTeam(pending.speciesId, pending.level, pending.recordId, team)) return false;
  const int slot = firstUsablePartySlot();
  if (slot < 0 || !setupBattlePlayer(slot)) return false;
  roadTeam_ = team;
  roadTrainerClass_ = static_cast<uint8_t>(pending.speciesId);
  gymChallengeIndex_ = ROAD_TRAINER_INDEX;
  gymChallengeTeamProgress_ = 0;
  for (size_t i = 0; i < pokemon::MAX_GYM_TEAM_SIZE; ++i) gymTeamOrder_[i] = static_cast<uint8_t>(i);
  gymBench_ = {};
  setupGymOpponent(0, roadTeam_.members[0], /*preserveSideEffects=*/false);
  // Road trainers carry no healing items.
  opponentHealChargesRemaining_ = 0;
  forcedBattleSwitch_ = false;
  battleRunAttempts_ = 0;
  char sentOut[96];
  snprintf(sentOut, sizeof(sentOut), tr(STR_POKEMON_SENT_OUT), challengeTrainerName(),
           speciesName(battleOpponent_.speciesId));
  char go[64];
  snprintf(go, sizeof(go), tr(STR_POKEMON_GO), speciesName(battlePlayer_.speciesId));
  snprintf(battleLog_, sizeof(battleLog_), "%s\n%s", sentOut, go);
  setScreen(Screen::Battle);
  return true;
}

void PokemonActivity::finishTrainerBattle(const bool won, const bool playerAlsoFainted) {
  const char* trainerName = trainerClassName(roadTrainerClass_);
  gymChallengeIndex_ = 0;
  gymChallengeTeamProgress_ = 0;
  // A road trainer's XP comes once per battle, to the Pokemon that finished
  // it (its Pokemon only gave EVs - see finishBattleAfterWildFainted()).
  if (won && battlePartySlot_ >= 0 && battlePartySlot_ < snapshot_.partyCount) {
    service_.awardFixedXp(snapshot_.party[battlePartySlot_].recordId, pokemon::ROAD_TRAINER_VICTORY_XP);
  }
  uint8_t reward = 0;
  if (service_.resolveTrainer(won, reward) != pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Menu);
    return;
  }
  if (!refreshSnapshot()) return;
  char line[192];
  int length = won ? snprintf(line, sizeof(line), tr(STR_POKEMON_TRAINER_DEFEATED), trainerName)
                   : snprintf(line, sizeof(line), "%s", tr(STR_POKEMON_GYM_CHALLENGE_LOST));
  if (won && playerAlsoFainted && length > 0 && static_cast<size_t>(length) < sizeof(line)) {
    length += snprintf(line + length, sizeof(line) - length, "\n");
    length += snprintf(line + length, sizeof(line) - length, tr(STR_POKEMON_YOUR_POKEMON_FAINTED),
                       speciesName(battlePlayer_.speciesId));
  }
  if (reward != 0 && length > 0 && static_cast<size_t>(length) < sizeof(line)) {
    length += snprintf(line + length, sizeof(line) - length, "\n");
    snprintf(line + length, sizeof(line) - length, tr(STR_POKEMON_TRAINER_LEFT_ITEM), trainerName,
             itemName(static_cast<pokemon::EvolutionItem>(reward)));
  }
  showMessage(line, pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
}

bool PokemonActivity::enterGymBattle(const uint8_t gymIndex) {
  const auto team = pokemon::gymTeamFor(gymIndex);
  if (team.empty()) return false;
  const int slot = firstUsablePartySlot();
  if (slot < 0 || !setupBattlePlayer(slot)) return false;
  gymChallengeIndex_ = gymIndex;
  gymChallengeTeamProgress_ = 0;
  for (size_t i = 0; i < pokemon::MAX_GYM_TEAM_SIZE; ++i) gymTeamOrder_[i] = static_cast<uint8_t>(i);
  gymBench_ = {};
  setupGymOpponent(0, team[0], /*preserveSideEffects=*/false);
  // A small, fixed stand-in for the real games' actual per-trainer item
  // stock (which this project tracks no data for at all) - see
  // opponentHealChargesRemaining_'s doc comment.
  opponentHealChargesRemaining_ = 2;
  forcedBattleSwitch_ = false;
  const pokemon::GymData* gym = pokemon::gymData(gymIndex);
  char sentOut[96];
  snprintf(sentOut, sizeof(sentOut), tr(STR_POKEMON_SENT_OUT), gym == nullptr ? "?" : gym->leaderName,
           speciesName(battleOpponent_.speciesId));
  char go[64];
  snprintf(go, sizeof(go), tr(STR_POKEMON_GO), speciesName(battlePlayer_.speciesId));
  snprintf(battleLog_, sizeof(battleLog_), "%s\n%s", sentOut, go);
  setScreen(Screen::Battle);
  return true;
}

// awardBattleXp() writes straight to the save (new level/EVs) and to the
// persisted battle entry (a learnset move dropped into an empty slot); none of
// it reaches the live in-RAM battlePlayer_ or the cached party snapshot. Pull
// the parts that matter for the rest of the fight back in. Not needed for a
// wild fight - it ends right after the award.
bool PokemonActivity::syncBattlePlayerAfterXpAward() {
  if (battlePartySlot_ < 0 || battlePartySlot_ >= snapshot_.partyCount) return true;
  if (!refreshSnapshot()) return false;
  if (battlePartySlot_ >= snapshot_.partyCount) return true;
  const pokemon::PokemonRecord& fighter = snapshot_.party[battlePartySlot_];

  const pokemon::IvEvEntry ivEv = service_.ensureIvEv(fighter.recordId, battlePlayer_.isShiny);
  battlePlayer_.ev = ivEv.ev;
  const uint8_t newLevel = pokemon::levelForXp(fighter.totalXp);
  const pokemon::BaseStats* stats = pokemon::baseStatsFor(fighter.speciesId);
  constexpr size_t hpIndex = static_cast<size_t>(pokemon::StatIndex::Hp);
  if (stats != nullptr) {
    const uint16_t newMaxHp = pokemon::battleMaxHp(stats->hp, newLevel, battlePlayer_.iv[hpIndex], battlePlayer_.ev[hpIndex]);
    // Real Gen 1: the max-HP gain from a level-up is added to current HP too
    // (a fainted Pokemon stays fainted).
    if (battlePlayer_.currentHp > 0 && newMaxHp > battlePlayer_.maxHp) {
      battlePlayer_.currentHp = std::min<uint16_t>(newMaxHp, battlePlayer_.currentHp + (newMaxHp - battlePlayer_.maxHp));
    }
    battlePlayer_.maxHp = newMaxHp;
  }
  battlePlayer_.level = newLevel;

  // A move learned into a previously EMPTY slot. A transformed combatant's live
  // slots are borrowed, so the persisted (real) moveset is left to itself.
  if (!battlePlayer_.transformed) {
    const pokemon::BattleRecordEntry stored = service_.peekBattleMoves(fighter);
    for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) {
      if (battlePlayer_.moves[i].moveId == 0 && stored.moves[i] != 0) {
        battlePlayer_.moves[i] = pokemon::BattleMoveSlot{stored.moves[i], stored.pp[i]};
        battlePlayer_.ppUp[i] = stored.ppUp[i];
      }
    }
  }
  return true;
}

void PokemonActivity::savePlayerBattleEntry() {
  if (battlePartySlot_ < 0 || battlePartySlot_ >= snapshot_.partyCount) return;
  pokemon::BattleRecordEntry entry{};
  entry.recordId = snapshot_.party[battlePartySlot_].recordId;
  if (battlePlayer_.transformed) {
    // Transform temporarily overwrites the live moveset (and species) for
    // this battle only (see pokemon::BattleCombatant::transformed's doc
    // comment) - the real Pokemon never actually forgets its own moves, so
    // persist whatever's already on record instead of the borrowed one.
    const pokemon::BattleRecordEntry existing = service_.peekBattleMoves(snapshot_.party[battlePartySlot_]);
    entry.moves = existing.moves;
    entry.pp = existing.pp;
    entry.ppUp = existing.ppUp;
  } else {
    for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) {
      if (battlePlayer_.mimicActive && battlePlayer_.mimicSlot == i) {
        // Mimic only ever temporarily overwrites one slot's live moveId/PP -
        // restore its real identity (Mimic itself) and the PP it had left
        // right before this use, rather than persisting the borrowed move
        // (see pokemon::BattleCombatant::mimicActive's doc comment).
        entry.moves[i] = pokemon::MIMIC_MOVE_ID;
        entry.pp[i] = battlePlayer_.mimicOriginalPp;
      } else {
        entry.moves[i] = battlePlayer_.moves[i].moveId;
        entry.pp[i] = battlePlayer_.moves[i].currentPp;
      }
      entry.ppUp[i] = battlePlayer_.ppUp[i];
    }
  }
  entry.currentHp = battlePlayer_.currentHp;
  entry.status = battlePlayer_.status;
  entry.statusTurns = battlePlayer_.statusTurns;
  // Persist the in-progress Toxic escalation counter too, or it silently
  // resets to flat-1/8 Poison the next time this entry is loaded (round 5
  // audit bug 3.1) - see BattleRecordEntry::toxicCounter's doc comment.
  entry.toxicCounter = battlePlayer_.status == pokemon::Ailment::Poison ? battlePlayer_.toxicCounter : 0;
  // Best-effort: the in-memory battle state already reflects reality either
  // way, and a rare SD write failure here shouldn't block the player from
  // continuing the fight or leaving it.
  service_.saveBattleEntry(entry);
}

void PokemonActivity::resolveBattleAsPass() {
  savePlayerBattleEntry();
  if (gymChallengeIndex_ == ROAD_TRAINER_INDEX) {
    // Walking away from a trainer met while reading counts as a loss: the
    // trainer leaves, with nothing gained or lost.
    finishTrainerBattle(/*won=*/false, /*playerAlsoFainted=*/false);
    return;
  }
  if (gymChallengeIndex_ != 0) {
    // Forfeiting a gym challenge (RUN, or hardware Back) costs nothing and
    // records nothing - unlike a wild encounter there is no PendingEvent to
    // clear, so this just drops the in-progress challenge silently.
    gymChallengeIndex_ = 0;
    gymChallengeTeamProgress_ = 0;
    setScreen(Screen::GymList);
    return;
  }
  uint32_t caught = 0;
  if (service_.resolveEncounter(pokemon::EncounterChoice::Pass, caught) != pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Menu);
    return;
  }
  if (!refreshSnapshot()) return;
  setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
}

// Shared tail for every mid-battle item use, regardless of whether it was a
// Medicine-category item (BagCategory::BattleMedicine, applied through
// ItemTarget to a possibly-benched party member) or a battle-boost item
// (applied directly to the active battlePlayer_, no target picker needed -
// see Screen::BattleBag's activate() case). `usedLine` is the "X used Y!"
// line the caller already built; this appends the opponent's own free turn.
void PokemonActivity::finishItemUseMidBattle(const char* usedLine) {
  // Using an item mid-battle costs the whole turn in Gen 1 - the opponent
  // attacks the active Pokemon right away regardless of what the item did,
  // with no Speed comparison (see stepOpponentOnlyTurn()).
  const pokemon::BattleTurnResult result = service_.resolveOpponentOnlyTurn(battlePlayer_, battleOpponent_);
  savePlayerBattleEntry();
  char opponentLine[80] = "";
  if (result.opponent.acted) {
    formatBattleActionLine(opponentLine, sizeof(opponentLine), battleOpponent_, battlePlayer_, result.opponent);
  }
  if (opponentLine[0] != '\0') {
    snprintf(battleLog_, sizeof(battleLog_), "%s\n%s", usedLine, opponentLine);
  } else {
    snprintf(battleLog_, sizeof(battleLog_), "%s", usedLine);
  }
  if (routeAfterOpponentOnlyTurn(result)) return;
  setScreen(Screen::Battle);
}

bool PokemonActivity::isActiveBattler(const uint32_t recordId) const {
  return (screen_ == Screen::ItemTarget || screen_ == Screen::EtherSlot) &&
         bagCategory_ == BagCategory::BattleMedicine && battlePartySlot_ >= 0 &&
         battlePartySlot_ < snapshot_.partyCount && recordId == snapshot_.party[battlePartySlot_].recordId;
}

void PokemonActivity::applyMedicine(const uint32_t recordId, const int moveSlot) {
  const bool inBattle = bagCategory_ == BagCategory::BattleMedicine;
  const Screen bagScreen = inBattle ? Screen::BattleBag : Screen::BagMedicine;
  const Screen retryScreen = moveSlot >= 0 ? Screen::EtherSlot : bagScreen;
  const pokemon::UseConsumableOutcome outcome = service_.useConsumableAndConsumeItem(
      recordId, selectedMedicineItemId_, pokemon::ConsumableUse{moveSlot, isActiveBattler(recordId)});
  if (outcome == pokemon::UseConsumableOutcome::NotApplicable) {
    showMessage(tr(STR_POKEMON_NOT_APPLICABLE), retryScreen);
    return;
  }
  if (outcome != pokemon::UseConsumableOutcome::Applied) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), bagScreen);
    return;
  }
  if (inBattle) {
    finishBattleMedicine(recordId);
    return;
  }
  if (refreshSnapshot()) setScreen(Screen::Party);
}

void PokemonActivity::finishBattleMedicine(const uint32_t recordId) {
  // useConsumable() persists straight to the on-disk BattleRecordEntry via
  // recordId - it never touches the live in-RAM battlePlayer_ that
  // stepBattle()/renderBattleHud() actually read. If the target was the
  // active combatant, pull the entry back and copy it in, the same fields
  // setupBattlePlayer() seeds at the start of a fight.
  pokemon::PokemonRecord targetRecord{};
  const bool isActiveCombatant = battlePartySlot_ >= 0 && battlePartySlot_ < snapshot_.partyCount &&
                                 recordId == snapshot_.party[battlePartySlot_].recordId;
  if (isActiveCombatant && service_.readRecord(recordId, targetRecord) == pokemon::ServiceStatus::Ok) {
    const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(targetRecord);
    battlePlayer_.currentHp = entry.currentHp;
    battlePlayer_.status = entry.status;
    battlePlayer_.statusTurns = entry.statusTurns;
    // Same reasoning as setupBattlePlayer() - keep toxicCounter in lockstep
    // with the persisted entry (round 5 audit bug 3.1), including going back
    // to 0 here if the item just cured the Poison outright.
    battlePlayer_.toxicCounter = entry.toxicCounter;
    // Only slots still holding their real move: after Mimic or Transform a
    // live slot carries a borrowed move whose PP has nothing to do with the
    // persisted entry's (Mimic's own PP, or the real moveset's), and copying
    // it over silently refilled or drained it.
    for (size_t i = 0; i < pokemon::BATTLE_MOVE_SLOTS; ++i) {
      if (battlePlayer_.moves[i].moveId == entry.moves[i]) battlePlayer_.moves[i].currentPp = entry.pp[i];
    }
  }
  if (!refreshSnapshot()) return;
  const pokemon::ItemData* item = pokemon::itemData(selectedMedicineItemId_);
  char usedLine[80];
  snprintf(usedLine, sizeof(usedLine), tr(STR_POKEMON_USED_ITEM), speciesName(battlePlayer_.speciesId),
           item == nullptr ? "?" : item->name);
  finishItemUseMidBattle(usedLine);
}

// The opponent acted alone this turn (the player used an item, threw a ball,
// failed to run, or switched in) - see stepOpponentOnlyTurn(). Every way that
// can end or redirect the fight is handled here, exactly as after a normal
// move turn. Returns true if it changed the screen. The parts that used to be
// missing: the OPPONENT can lose too (its own recoil/Struggle/confusion, or a
// poison/burn/Leech Seed tick, finishes it) - dropping that left the battle
// menu up against a 0-HP opponent, with the next ball wasted and a successful
// Run forfeiting the XP/EV - and its Whirlwind/Roar must still force a switch.
bool PokemonActivity::routeAfterOpponentOnlyTurn(const pokemon::BattleTurnResult& result) {
  if (result.outcome == pokemon::BattleOutcome::OpponentWon) {
    if (usablePartySlotCount() > 0) {
      forcedBattleSwitch_ = true;
      setScreen(Screen::BattleSwitch);
    } else {
      finishBattleAfterPlayerFainted();
    }
    return true;
  }
  if (result.outcome == pokemon::BattleOutcome::PlayerWon) {
    finishBattleAfterWildFainted();
    return true;
  }
  if (result.opponent.event == pokemon::BattleLogEvent::ForcedSwitch && usablePartySlotCount() > 0) {
    forcedBattleSwitch_ = true;
    setScreen(Screen::BattleSwitch);
    return true;
  }
  return false;
}

void PokemonActivity::finishBattleAfterWildFainted() {
  // Award XP to whichever Pokemon is actively fighting before anything below
  // switches battleOpponent_ to the gym's next team member or clears
  // battlePartySlot_ - both branches (wild faint and one gym opponent down)
  // reach here with the just-defeated opponent's level still valid.
  if (battlePartySlot_ >= 0 && battlePartySlot_ < snapshot_.partyCount) {
    // A road trainer's Pokemon gives EVs only: its XP comes once, at the end
    // of the battle (finishTrainerBattle()).
    service_.awardBattleXp(snapshot_.party[battlePartySlot_].recordId, battleOpponent_.level,
                           /*evOnly=*/gymChallengeIndex_ == ROAD_TRAINER_INDEX, battleOpponent_.realSpeciesId());
    // A gym fight goes on with the same live combatant; without this it keeps
    // its pre-XP level/max HP/EVs, and the next savePlayerBattleEntry() rebuilds
    // the persisted entry from its stale moveset, silently undoing a move it
    // just learned on the level-up.
    if (gymChallengeIndex_ != 0 && !syncBattlePlayerAfterXpAward()) return;  // refreshSnapshot() already showed the error
  }
  // The winning move can also have fainted the player's own active Pokemon
  // at the same time (Self-Destruct/Explosion, or a KO+recoil hit - see
  // stepBattle()'s mutual-KO handling). Capture this now, before a gym
  // switch or refreshSnapshot() below can change what's in scope, so both
  // tails can tell the player their own Pokemon is down too instead of
  // silently moving on (round 4 audit bug 2.9).
  const bool playerAlsoFainted = battlePlayer_.currentHp == 0;
  if (gymChallengeIndex_ != 0) {
    advanceGymOpponentOrFinish(playerAlsoFainted);
    return;
  }
  const uint16_t opponentSpecies = battleOpponent_.speciesId;
  uint32_t caught = 0;
  // The wild Pokemon fainted from the fight - nothing left to catch. Pass
  // clears the pending encounter without creating a record, same as always.
  service_.resolveEncounter(pokemon::EncounterChoice::Pass, caught);
  if (!refreshSnapshot()) return;
  char line[96];
  if (playerAlsoFainted) {
    char opponentLine[64];
    snprintf(opponentLine, sizeof(opponentLine), tr(STR_POKEMON_FAINTED), speciesName(opponentSpecies));
    char playerLine[64];
    snprintf(playerLine, sizeof(playerLine), tr(STR_POKEMON_YOUR_POKEMON_FAINTED),
             speciesName(battlePlayer_.speciesId));
    snprintf(line, sizeof(line), "%s\n%s", opponentLine, playerLine);
  } else {
    snprintf(line, sizeof(line), tr(STR_POKEMON_FAINTED), speciesName(opponentSpecies));
  }
  showMessage(line, pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
}

void PokemonActivity::finishBattleAfterPlayerFainted() {
  if (gymChallengeIndex_ != 0) {
    finishGymChallenge(false);
    return;
  }
  const uint16_t playerSpecies = battlePlayer_.speciesId;
  uint32_t caught = 0;
  service_.resolveEncounter(pokemon::EncounterChoice::Pass, caught);
  if (!refreshSnapshot()) return;
  char line[96];
  snprintf(line, sizeof(line), tr(STR_POKEMON_YOUR_POKEMON_FAINTED), speciesName(playerSpecies));
  showMessage(line, pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
}

void PokemonActivity::advanceGymOpponentOrFinish(const bool playerAlsoFainted) {
  const auto team = challengeTeam();
  ++gymChallengeTeamProgress_;
  if (gymChallengeTeamProgress_ < team.size()) {
    // gymTeamOrder_ is identity for every trainer except when the AI has
    // voluntarily switched (never the Champion - see gymTeamOrder_'s doc
    // comment), so this indirection is always safe even where it's a no-op.
    pokemon::GymTeamMember next = team[gymTeamOrder_[gymChallengeTeamProgress_]];
    if (gymChallengeIndex_ == pokemon::CHAMPION_GYM_INDEX && gymChallengeTeamProgress_ == team.size() - 1) {
      // The Champion's final slot sends out the evolution that counters
      // the player's own starter in the real games - see
      // championFinalSlotFor(). The starter's species is recorded once at
      // creation (PokemonState::starterSpeciesId), so this holds however the
      // starter has since evolved or even been released. Only a save from
      // before that field existed reads 0 and still has its starter record
      // around (recordId 1 - createStarter() hardcodes it) to look up.
      uint16_t starterSpecies = snapshot_.state.starterSpeciesId;
      if (starterSpecies == 0) {
        pokemon::PokemonRecord starterRecord{};
        if (service_.readRecord(1, starterRecord) == pokemon::ServiceStatus::Ok) {
          starterSpecies = starterRecord.speciesId;
        }
      }
      if (starterSpecies != 0) next = pokemon::championFinalSlotFor(starterSpecies);
    }
    // Same ongoing gym battle, the trainer's next team member sent out after
    // the previous one fainted - the trainer's own side-wide Reflect/Light
    // Screen/Mist must survive this (see setupBattleOpponent()'s
    // preserveSideEffects doc comment).
    setupGymOpponent(gymTeamOrder_[gymChallengeTeamProgress_], next, /*preserveSideEffects=*/true);
    snprintf(battleLog_, sizeof(battleLog_), tr(STR_POKEMON_SENT_OUT), challengeTrainerName(),
             speciesName(battleOpponent_.speciesId));
    if (playerAlsoFainted) {
      // The player's own Pokemon can't face the next opponent as-is - force
      // a switch first, exactly like an ordinary mid-battle faint, or end
      // the challenge as a loss if nothing else is left to send out (round
      // 4 audit bug 2.9).
      if (usablePartySlotCount() > 0) {
        forcedBattleSwitch_ = true;
        setScreen(Screen::BattleSwitch);
      } else {
        finishBattleAfterPlayerFainted();
      }
      return;
    }
    setScreen(Screen::Battle);
    return;
  }
  finishGymChallenge(true, playerAlsoFainted);
}

void PokemonActivity::finishGymChallenge(const bool won, const bool playerAlsoFainted) {
  if (gymChallengeIndex_ == ROAD_TRAINER_INDEX) {
    finishTrainerBattle(won, playerAlsoFainted);
    return;
  }
  const uint8_t gymIndex = gymChallengeIndex_;
  gymChallengeIndex_ = 0;
  gymChallengeTeamProgress_ = 0;
  if (!won) {
    if (!refreshSnapshot()) return;
    showMessage(tr(STR_POKEMON_GYM_CHALLENGE_LOST), Screen::GymList);
    return;
  }
  if (service_.markGymDefeated(gymIndex) != pokemon::ServiceStatus::Ok) {
    showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::GymList);
    return;
  }
  const pokemon::GymData* gym = pokemon::gymData(gymIndex);
  const char* leaderName = gym == nullptr ? "?" : gym->leaderName;
  char winLine[80];
  if (gym != nullptr && gym->badgeName[0] != '\0') {
    snprintf(winLine, sizeof(winLine), tr(STR_POKEMON_BADGE_EARNED), leaderName, gym->badgeName);
  } else {
    snprintf(winLine, sizeof(winLine), tr(STR_POKEMON_TRAINER_DEFEATED), leaderName);
  }
  char line[96];
  if (playerAlsoFainted) {
    // The exchange that won the whole challenge also fainted the player's
    // own Pokemon - no continuation is needed (the challenge is already
    // over), but the player should still hear about it (round 4 audit bug
    // 2.9) instead of only seeing the badge/victory line.
    char playerLine[64];
    snprintf(playerLine, sizeof(playerLine), tr(STR_POKEMON_YOUR_POKEMON_FAINTED),
             speciesName(battlePlayer_.speciesId));
    snprintf(line, sizeof(line), "%s\n%s", winLine, playerLine);
  } else {
    snprintf(line, sizeof(line), "%s", winLine);
  }
  if (!refreshSnapshot()) return;
  // The Champion can never be re-fought (gymProgressFor() blocks re-entry
  // the moment markGymDefeated() above lands), so captureHallOfFame()
  // returning Ok here means this is genuinely the first time - go straight
  // to the Hall of Fame reveal instead of the Gym list. A stray re-trigger
  // (or the capture itself failing) just falls back to the Gym list, same
  // as every other gym win; the player can still open Hall of Fame later
  // from the Trainer Card if the capture did succeed.
  const bool showHallOfFame =
      gymIndex == pokemon::CHAMPION_GYM_INDEX && service_.captureHallOfFame() == pokemon::ServiceStatus::Ok;
  showMessage(line, showHallOfFame ? Screen::HallOfFame : Screen::GymList);
}

void PokemonActivity::buildBattleLog(const pokemon::BattleTurnResult& result) {
  char playerLine[80] = "";
  char opponentLine[80] = "";
  if (result.player.acted)
    formatBattleActionLine(playerLine, sizeof(playerLine), battlePlayer_, battleOpponent_, result.player);
  if (result.opponent.acted)
    formatBattleActionLine(opponentLine, sizeof(opponentLine), battleOpponent_, battlePlayer_, result.opponent);
  if (playerLine[0] != '\0' && opponentLine[0] != '\0') {
    snprintf(battleLog_, sizeof(battleLog_), "%s\n%s", playerLine, opponentLine);
  } else if (playerLine[0] != '\0') {
    snprintf(battleLog_, sizeof(battleLog_), "%s", playerLine);
  } else {
    snprintf(battleLog_, sizeof(battleLog_), "%s", opponentLine);
  }
}

void PokemonActivity::activate() {
  if (showsItemPanel()) {
    if (!itemPanelOpen_) {
      openItemPanel();
      return;
    }
    const bool use = itemPanelChoice_ == 0 && itemPanelCanUse();
    closeItemPanel();
    if (!use) return;
  }
  switch (screen_) {
    case Screen::Starter:
      if (selected_ == STARTER_RECEIVE_SAVE_INDEX) {
        activityManager.goToPokemonSaveTransfer(false);
        return;
      }
      starterSpecies_ = STARTERS[selected_];
      setScreen(Screen::Gender);
      return;
    case Screen::Gender:
      starterGender_ = selected_ == 0 ? pokemon::Gender::Male : pokemon::Gender::Female;
      nicknamePrompt_ = pokemon::PokemonPromptContext::forStarter(starterSpecies_);
      snprintf(message_, sizeof(message_), tr(STR_POKEMON_NICKNAME_QUESTION), speciesName(starterSpecies_));
      setScreen(Screen::NicknameQuestion);
      return;
    case Screen::NicknameQuestion:
      if (selected_ == 0) {
        openNickname(nicknamePrompt_.recordId, nicknamePrompt_.isStarter(), Screen::NicknameQuestion);
      } else if (nicknamePrompt_.isStarter())
        finishStarter("");
      else {
        nicknamePrompt_ = {};
        setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
      }
      return;
    case Screen::Menu:
      if (selected_ == 0)
        setScreen(Screen::Party);
      else if (selected_ == 1)
        setScreen(Screen::Pokedex);
      else if (selected_ == 2)
        setScreen(Screen::Pc);
      else if (selected_ == 3)
        setScreen(Screen::PcOrder, static_cast<int>(pcOrder_));
      else if (selected_ == 4)
        setScreen(Screen::Bag);
      else if (selected_ == 5)
        setScreen(Screen::GymList);
      else if (selected_ == 6)
        setScreen(Screen::Badges);
      else
        setScreen(Screen::Settings);
      return;
    case Screen::Settings:
      if (selected_ < SETTINGS_TOGGLE_COUNT) {
        uint8_t& value = settingsToggleValue(selected_);
        const uint8_t previous = value;
        value = previous == 0 ? 1 : 0;
        if (!SETTINGS.saveToFile()) {
          value = previous;
          showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Settings);
        } else {
          setScreen(Screen::Settings, selected_);
        }
      } else if (selected_ == SETTINGS_TOGGLE_COUNT || selected_ == SETTINGS_TOGGLE_COUNT + 1) {
        activityManager.goToPokemonSaveTransfer(selected_ == SETTINGS_TOGGLE_COUNT);
      } else {
        setScreen(Screen::ResetFirst);
      }
      return;
    case Screen::Party:
    case Screen::Pc: {
      const uint32_t recordId = selectedRecordId();
      if (recordId == 0) return;
      focusedRecordId_ = recordId;
      focusedRecord_ = selectedRecord();
      actionSource_ = screen_;
      setScreen(Screen::Actions);
      return;
    }
    case Screen::Summary:
      setScreen(Screen::Actions);
      return;
    case Screen::Actions: {
      const bool party = actionSource_ == Screen::Party;
      const auto actions = pokemon::collectionActions(party, snapshot_.partyCount, canEvolveFocused());
      if (selected_ < 0 || selected_ >= actions.count) return;
      switch (actions.items[selected_]) {
        case pokemon::CollectionAction::Summary:
          setScreen(Screen::Summary);
          return;
        case pokemon::CollectionAction::Moveset:
          setScreen(Screen::Moveset);
          return;
        case pokemon::CollectionAction::Evolve: {
          const pokemon::EvolutionRule* rule = pokemon::levelEvolutionAvailable(focusedRecord_);
          if (focusedRecord_.recordId == 0 || rule == nullptr) return;
          snprintf(message_, sizeof(message_), tr(STR_POKEMON_EVOLVE_QUESTION),
                   focusedRecord_.nickname[0] == '\0' ? speciesName(focusedRecord_.speciesId)
                                                       : focusedRecord_.nickname.data(),
                   speciesName(rule->targetSpeciesId));
          setScreen(Screen::EvolveConfirm);
          return;
        }
        case pokemon::CollectionAction::Move: {
          int slot = 0;
          while (slot < snapshot_.partyCount && snapshot_.party[slot].recordId != focusedRecordId_) ++slot;
          setScreen(Screen::Move, slot);
          return;
        }
        case pokemon::CollectionAction::Deposit:
        case pokemon::CollectionAction::Withdraw: {
          const auto status =
              party ? service_.depositPokemon(focusedRecordId_) : service_.withdrawPokemon(focusedRecordId_);
          if (status == pokemon::ServiceStatus::LastPokemon)
            showMessage(tr(STR_POKEMON_LAST_PARTY), actionSource_);
          else if (status == pokemon::ServiceStatus::PartyFull)
            showMessage(tr(STR_POKEMON_PARTY_FULL), actionSource_);
          else if (status == pokemon::ServiceStatus::BoxFull)
            showMessage(tr(STR_POKEMON_BOX_FULL), actionSource_);
          else if (status != pokemon::ServiceStatus::Ok)
            showMessage(tr(STR_POKEMON_SAVE_ERROR), actionSource_);
          else {
            if (!refreshSnapshot()) return;
            setScreen(actionSource_);
          }
          return;
        }
        case pokemon::CollectionAction::Release:
          if (focusedRecord_.recordId == 0) return;
          snprintf(message_, sizeof(message_), tr(STR_POKEMON_RELEASE_QUESTION),
                   focusedRecord_.nickname[0] == '\0' ? speciesName(focusedRecord_.speciesId)
                                                       : focusedRecord_.nickname.data());
          setScreen(Screen::PcReleaseConfirm);
          return;
        case pokemon::CollectionAction::Rename:
          // Renaming an already-owned Pokemon from Party/PC Box: return to
          // Actions on both success AND a Cancel/SD-write-failure, matching
          // every sibling CollectionAction, instead of always kicking the
          // player out to the top-level Menu (docs/development/pokemon-
          // gen1-audit-round6.md item 2.6).
          openNickname(focusedRecordId_, false, Screen::Actions, /*routeSuccessThroughPendingEvent=*/false);
          return;
        case pokemon::CollectionAction::EvolutionPrompts: {
          if (focusedRecord_.recordId == 0) return;
          const bool enabled =
              (focusedRecord_.flags & pokemon::recordFlag(pokemon::RecordFlag::EvolutionPromptsDisabled)) == 0;
          if (service_.setEvolutionPrompts(focusedRecordId_, !enabled) != pokemon::ServiceStatus::Ok) {
            showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Actions);
          } else {
            if (!refreshSnapshot()) return;
            setScreen(Screen::Summary);
          }
          return;
        }
      }
      break;
    }
    case Screen::Move: {
      int from = 0;
      while (from < snapshot_.partyCount && snapshot_.party[from].recordId != focusedRecordId_) ++from;
      const auto status = service_.movePartyMember(static_cast<uint8_t>(from), static_cast<uint8_t>(selected_));
      if (status != pokemon::ServiceStatus::Ok)
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Party);
      else {
        if (!refreshSnapshot()) return;
        setScreen(Screen::Party);
      }
      return;
    }
    case Screen::Moveset:
      movesetSlot_ = static_cast<uint8_t>(selected_);
      setScreen(Screen::MovesetPick);
      return;
    case Screen::MovesetPick: {
      if (focusedRecord_.recordId == 0) return;
      const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(focusedRecord_);
      const size_t learnable =
          learnableMoveCount(focusedRecord_.speciesId, pokemon::levelForXp(focusedRecord_.totalXp), entry);
      if (static_cast<size_t>(selected_) >= learnable) {
        // Trailing "Forget" row - clears the slot instead of learning
        // anything (Stage 12; refuses to clear a Pokemon's last move).
        if (service_.forgetMove(focusedRecordId_, movesetSlot_) != pokemon::ServiceStatus::Ok) {
          showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::Moveset);
          return;
        }
        setScreen(Screen::Moveset);
        return;
      }
      const uint8_t moveId = learnableMoveIdAt(focusedRecord_.speciesId, pokemon::levelForXp(focusedRecord_.totalXp),
                                               entry, static_cast<size_t>(selected_));
      if (moveId == 0) return;
      if (service_.learnMoveIntoSlot(focusedRecordId_, movesetSlot_, moveId) != pokemon::ServiceStatus::Ok) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Moveset);
        return;
      }
      setScreen(Screen::Moveset);
      return;
    }
    case Screen::PcOrder:
      pcOrder_ = static_cast<pokemon::PcOrder>(selected_);
      setScreen(Screen::Pc);
      return;
    case Screen::Bag:
      setScreen(selected_ == 0   ? Screen::BagEvolution
                : selected_ == 1 ? Screen::BagMedicine
                : selected_ == 2 ? Screen::BagBalls
                                 : Screen::BagMachine);
      return;
    case Screen::BagBalls:
      // View-only: balls only do anything mid-battle against a wild
      // Pokemon (Screen::BattleBalls), which is a completely different
      // screen/context - there's nothing meaningful to "activate" here.
      showMessage(tr(STR_POKEMON_BAG_BALLS_INFO), Screen::BagBalls);
      return;
    case Screen::BagEvolution: {
      // Zero-count stones are already filtered out of the list (Stage 19
      // follow-up), so selected_ is a row index among owned stones only -
      // map it back to the real stone slot.
      const int slot = ownedSlotAt(static_cast<size_t>(selected_), snapshot_.state.itemCounts);
      if (slot < 0) return;
      bagCategory_ = BagCategory::Evolution;
      selectedItem_ = static_cast<pokemon::EvolutionItem>(slot + 1);
      setScreen(Screen::ItemTarget);
      return;
    }
    case Screen::BagMedicine: {
      const auto realItemCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isMedicineCategory));
      if (selected_ >= realItemCount) {
        // Trailing synthetic row for PP Up or a battle-boost item - its
        // count lives outside bagCounts, so it can't be resolved through
        // bagItemIdAt().
        const uint8_t itemId =
            extraItemIdAt(snapshot_.state, static_cast<size_t>(selected_ - realItemCount), isMedicineExtraCategory);
        if (itemId == pokemon::PP_UP_ITEM_ID) {
          bagCategory_ = BagCategory::PpUp;
          setScreen(Screen::ItemTarget);
          return;
        }
        if (itemId >= pokemon::VITAMIN_ITEM_ID_FIRST && itemId <= pokemon::VITAMIN_ITEM_ID_LAST) {
          bagCategory_ = BagCategory::Vitamin;
          selectedMedicineItemId_ = itemId;
          setScreen(Screen::ItemTarget);
          return;
        }
        // Battle-boost items (X Attack, Guard Spec., ...) only ever do
        // anything mid-battle - there's nothing to use outside an active
        // fight, even though they're viewable/counted here.
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BagMedicine);
        return;
      }
      bagCategory_ = BagCategory::Medicine;
      const uint8_t itemId = bagItemIdAt(static_cast<size_t>(selected_), snapshot_.state.bagCounts, isMedicineCategory);
      const auto bagIndex = static_cast<size_t>(itemId - pokemon::EVOLUTION_ITEM_COUNT - 1U);
      if (itemId == 0 || bagIndex >= snapshot_.state.bagCounts.size() || snapshot_.state.bagCounts[bagIndex] == 0) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BagMedicine);
        return;
      }
      selectedMedicineItemId_ = itemId;
      setScreen(Screen::ItemTarget);
      return;
    }
    case Screen::BagMachine: {
      bagCategory_ = BagCategory::Machine;
      const uint8_t itemId = bagItemIdAt(static_cast<size_t>(selected_), snapshot_.state.bagCounts, isMachineCategory);
      const auto bagIndex = static_cast<size_t>(itemId - pokemon::EVOLUTION_ITEM_COUNT - 1U);
      if (itemId == 0 || bagIndex >= snapshot_.state.bagCounts.size() || snapshot_.state.bagCounts[bagIndex] == 0) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BagMachine);
        return;
      }
      const pokemon::ItemData* data = pokemon::itemData(itemId);
      selectedMachineItemId_ = itemId;
      selectedMachineMoveId_ = data == nullptr ? 0 : data->teachesMoveId;
      setScreen(Screen::ItemTarget);
      return;
    }
    case Screen::ItemTarget: {
      const uint32_t recordId = selectedRecordId();
      const Screen bagScreen = bagCategory_ == BagCategory::Evolution        ? Screen::BagEvolution
                               : bagCategory_ == BagCategory::Medicine       ? Screen::BagMedicine
                               : bagCategory_ == BagCategory::BattleMedicine ? Screen::BattleBag
                               : bagCategory_ == BagCategory::PpUp           ? Screen::BagMedicine
                               : bagCategory_ == BagCategory::Vitamin        ? Screen::BagMedicine
                                                                             : Screen::BagMachine;
      if (bagCategory_ == BagCategory::Vitamin) {
        const pokemon::ServiceStatus outcome = service_.useVitamin(recordId, selectedMedicineItemId_);
        if (outcome == pokemon::ServiceStatus::NotApplicable) {
          // Stat already at the vitamin cap (or none left) - nothing was spent.
          showMessage(tr(STR_POKEMON_NOT_APPLICABLE), bagScreen);
          return;
        }
        if (outcome != pokemon::ServiceStatus::Ok) {
          showMessage(tr(STR_POKEMON_SAVE_ERROR), bagScreen);
          return;
        }
        const char* const VITAMIN_STAT_NAMES[] = {tr(STR_POKEMON_STAT_HP), tr(STR_POKEMON_STAT_ATTACK),
                                                  tr(STR_POKEMON_STAT_DEFENSE), tr(STR_POKEMON_STAT_SPECIAL),
                                                  tr(STR_POKEMON_STAT_SPEED)};
        const pokemon::PokemonRecord target = selectedRecord();
        char line[96];
        snprintf(line, sizeof(line), tr(STR_POKEMON_VITAMIN_RAISED),
                 target.nickname[0] == '\0' ? speciesName(target.speciesId) : target.nickname.data(),
                 VITAMIN_STAT_NAMES[selectedMedicineItemId_ - pokemon::VITAMIN_ITEM_ID_FIRST]);
        if (!refreshSnapshot()) return;
        showMessage(line, Screen::Party);
        return;
      }
      if (bagCategory_ == BagCategory::PpUp) {
        // No MovesetFull-style branching - every occupied slot is always a
        // valid PP Up target, so this always goes straight to the picker.
        focusedRecordId_ = recordId;
        focusedRecord_ = selectedRecord();
        setScreen(Screen::PpUpSlot);
        return;
      }
      if (bagCategory_ == BagCategory::BattleMedicine || bagCategory_ == BagCategory::Medicine) {
        if (pokemon::restoresSingleMovePp(selectedMedicineItemId_)) {
          focusedRecordId_ = recordId;
          focusedRecord_ = selectedRecord();
          setScreen(Screen::EtherSlot);
          return;
        }
        applyMedicine(recordId, -1);
        return;
      }
      if (bagCategory_ == BagCategory::Machine) {
        // teachMoveAndConsumeItem() resolves whether the move can be learned,
        // then spends the TM/HM, then writes the moveset - in that order, so
        // a failed write can never leave a learned move behind uncharged.
        const pokemon::TeachMoveOutcome outcome =
            service_.teachMoveAndConsumeItem(recordId, selectedMachineMoveId_, selectedMachineItemId_);
        if (outcome == pokemon::TeachMoveOutcome::AlreadyKnown) {
          showMessage(tr(STR_POKEMON_ALREADY_KNOWS_MOVE), bagScreen);
        } else if (outcome == pokemon::TeachMoveOutcome::Incompatible) {
          showMessage(tr(STR_POKEMON_CANNOT_LEARN_MACHINE), bagScreen);
        } else if (outcome == pokemon::TeachMoveOutcome::MovesetFull) {
          // Full moveset no longer just blocks the TM - let the player
          // choose which of the 4 current moves to overwrite (Stage 12).
          // Nothing was spent yet - teachMoveAndConsumeItem() only consumes
          // the item once a target slot is actually known.
          focusedRecordId_ = recordId;
          focusedRecord_ = selectedRecord();
          setScreen(Screen::TmReplaceSlot);
        } else if (outcome != pokemon::TeachMoveOutcome::Learned) {
          showMessage(tr(STR_POKEMON_SAVE_ERROR), bagScreen);
        } else if (refreshSnapshot()) {
          setScreen(Screen::Party);
        }
        return;
      }
      const auto status = service_.useEvolutionItem(recordId, selectedItem_);
      if (status == pokemon::ServiceStatus::NotApplicable)
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), bagScreen);
      else if (status != pokemon::ServiceStatus::Ok)
        showMessage(tr(STR_POKEMON_SAVE_ERROR), bagScreen);
      else {
        if (!refreshSnapshot()) return;
        setScreen(Screen::Party);
      }
      return;
    }
    case Screen::TmReplaceSlot: {
      if (selected_ >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
        setScreen(Screen::BagMachine);
        return;
      }
      // Same check-then-consume-then-apply order as the direct-teach path above.
      const pokemon::TeachMoveOutcome outcome =
          service_.teachMoveAndConsumeItem(focusedRecordId_, selectedMachineMoveId_, selectedMachineItemId_, selected_);
      if (outcome != pokemon::TeachMoveOutcome::Learned) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::BagMachine);
        return;
      }
      if (!refreshSnapshot()) return;
      setScreen(Screen::Party);
      return;
    }
    case Screen::EtherSlot:
      if (selected_ >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
        setScreen(bagCategory_ == BagCategory::BattleMedicine ? Screen::BattleBag : Screen::BagMedicine);
        return;
      }
      applyMedicine(focusedRecordId_, selected_);
      return;
    case Screen::PpUpSlot: {
      if (selected_ >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
        setScreen(Screen::BagMedicine);
        return;
      }
      // usePpUp() checks the slot, spends the item, then applies - in that
      // order, so a failed write can never leave a free boost behind.
      const pokemon::ServiceStatus outcome = service_.usePpUp(focusedRecordId_, static_cast<uint8_t>(selected_));
      if (outcome == pokemon::ServiceStatus::NotApplicable) {
        // Empty slot or already at 3 uses - stay here so the player can pick
        // a different slot instead of losing the item back to the bag.
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::PpUpSlot);
        return;
      }
      if (outcome != pokemon::ServiceStatus::Ok) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::BagMedicine);
        return;
      }
      if (!refreshSnapshot()) return;
      setScreen(Screen::Party);
      return;
    }
    case Screen::Pokedex:
      pokedexSpecies_ = static_cast<uint16_t>(selected_ + 1);
      if (pokemon::isSpeciesMarked(snapshot_.state.seenSpecies, pokedexSpecies_)) {
        setScreen(Screen::PokedexDetail);
      }
      return;
    case Screen::PokedexDetail:
      return;
    case Screen::Event: {
      const pokemon::PendingEvent* active = pokemon::pendingEventFront(snapshot_.state);
      if (active == nullptr) {
        setScreen(Screen::Menu);
        return;
      }
      const pokemon::PendingEvent pending = *active;
      if (pending.kind == pokemon::PendingEventKind::Encounter) {
        if (selected_ == 0) {
          // "Catch" now opens a battle instead of resolving instantly - the
          // wild Pokemon must be fought and/or thrown a ball at.
          if (firstUsablePartySlot() < 0) {
            showMessage(tr(STR_POKEMON_NO_USABLE_POKEMON), Screen::Event);
          } else if (!enterBattle(pending)) {
            showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
          }
          return;
        }
        uint32_t caught = 0;
        if (service_.resolveEncounter(pokemon::EncounterChoice::Pass, caught) != pokemon::ServiceStatus::Ok) {
          showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
          return;
        }
        if (!refreshSnapshot()) return;
        setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
      } else if (pending.kind == pokemon::PendingEventKind::Item) {
        if (service_.acknowledgeItem() != pokemon::ServiceStatus::Ok)
          showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
        else {
          if (!refreshSnapshot()) return;
          setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
        }
      } else if (pending.kind == pokemon::PendingEventKind::Evolution) {
        finishEvolution(pending, selected_ == 0);
      } else if (pending.kind == pokemon::PendingEventKind::Trainer) {
        if (selected_ == 0) {
          if (firstUsablePartySlot() < 0) {
            showMessage(tr(STR_POKEMON_NO_USABLE_POKEMON), Screen::Event);
          } else if (!enterTrainerBattle(pending)) {
            showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
          }
          return;
        }
        // Declined: the trainer walks away, no reward.
        uint8_t reward = 0;
        if (service_.resolveTrainer(/*won=*/false, reward) != pokemon::ServiceStatus::Ok) {
          showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
          return;
        }
        if (!refreshSnapshot()) return;
        setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
      } else if (pending.kind == pokemon::PendingEventKind::MoveLearn) {
        // selected_ < BATTLE_MOVE_SLOTS picks which existing move to
        // overwrite; the last row (index BATTLE_MOVE_SLOTS) skips learning
        // it. Either way the pending event is dequeued.
        const int replaceSlot = selected_ < static_cast<int>(pokemon::BATTLE_MOVE_SLOTS) ? selected_ : -1;
        if (service_.resolveMoveLearn(replaceSlot) != pokemon::ServiceStatus::Ok)
          showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Event);
        else {
          if (!refreshSnapshot()) return;
          setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
        }
      }
      return;
    }
    case Screen::Battle: {
      const bool isGym = gymChallengeIndex_ != 0;
      // Mid-charge (Fly/Dig/...), mid-trap (Wrap/Bind/...), bracing for
      // Bide, or immobilized by an opponent's own Wrap/Bind/... - real
      // Gen 1 doesn't offer a menu at all on a turn like this, so BAG/
      // BALL/SWITCH/RUN are all blocked the same way FIGHT already forces
      // straight into repeating the same move below. Without this, a
      // player could freely Switch out (for free - setupBattlePlayer()
      // just resets the combatant) or Run to escape a lock that's
      // supposed to cost a real turn.
      // A Hyper Beam recharge turn too: using an item only postponed the
      // recharge to the next FIGHT, and switching dropped it for free.
      const bool lockedIntoContinuation =
          battlePlayer_.forcedMoveId != 0 || battlePlayer_.bideTurnsRemaining > 0 ||
          battlePlayer_.trappedTurnsRemaining > 0 || battlePlayer_.mustRecharge;
      if (lockedIntoContinuation && selected_ != 0) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::Battle);
        return;
      }
      if (selected_ == 0) {
        if (battlePlayerMoveCount() == 0) {
          showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::Battle);
          return;
        }
        // Recharging: no move choice to make, the turn is spent regardless.
        if (battlePlayer_.mustRecharge) {
          resolveBattlePlayerMoveTurn(pokemon::BATTLE_MOVE_SLOTS);
          return;
        }
        // Mid-charge (Fly/Dig/...), mid-trap (Wrap/Bind/...), or bracing for
        // Bide - there's no real choice this turn, FIGHT goes straight into
        // repeating the same move, same idea as the forced-Struggle case
        // below. PokemonBattle.cpp's chooseOpponentMoveSlot() does the
        // equivalent for the AI's own side.
        const uint8_t forcedContinuationMoveId =
            battlePlayer_.bideTurnsRemaining > 0 ? pokemon::BIDE_MOVE_ID : battlePlayer_.forcedMoveId;
        if (forcedContinuationMoveId != 0) {
          bool resolvedContinuation = false;
          for (int slot = 0; slot < static_cast<int>(pokemon::BATTLE_MOVE_SLOTS); ++slot) {
            if (battlePlayer_.moves[slot].moveId == forcedContinuationMoveId) {
              resolveBattlePlayerMoveTurn(static_cast<uint8_t>(slot));
              resolvedContinuation = true;
              break;
            }
          }
          if (resolvedContinuation) return;
          // Defense in depth: forcedContinuationMoveId doesn't match any
          // current move slot (should not happen - a mid-battle moveset
          // change while a continuation is pending is not a normal path -
          // but this is the exact family of state that once hard-locked the
          // battle for good, see PokemonBattle.cpp's resolveAction() PP-gate
          // fix). Clear the forced state instead of leaving the player stuck
          // in a menu-less battle with no way to ever act again.
          battlePlayer_.forcedMoveId = 0;
          battlePlayer_.forcedTurnsRemaining = 0;
          battlePlayer_.invulnerable = false;
          battlePlayer_.bideTurnsRemaining = 0;
        }
        // Real Gen 1 behavior: once every learned move is out of PP, FIGHT
        // doesn't even offer a menu - it's forced straight into Struggle.
        if (!battlePlayerHasAnyUsablePp()) {
          resolveBattlePlayerMoveTurn(pokemon::BATTLE_MOVE_SLOTS);
          return;
        }
        setScreen(Screen::BattleMoves);
        return;
      }
      if (!isGym && selected_ == 1) {
        // Trainer battles (gym/Elite Four) have no BALL option - their
        // logicalCount() is 4 (FIGHT/BAG/SWITCH/RUN), so selected_ == 1
        // there is already BAG, handled by the shared branch below.
        if (ownedSlotCount(std::span<const uint8_t>(snapshot_.state.bagCounts).first(4)) == 0) {
          showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::Battle);
          return;
        }
        // Same gate resolveEncounter() itself enforces on a successful catch
        // (party full AND Box at its cap) - checked here too so a throw
        // never spends a ball/awards XP only to find out afterward that
        // there was nowhere to put the catch (round 3 audit bug 2.6).
        if (pokemon::catchBlockedByFullBox(snapshot_.partyCount, snapshot_.ownedCount)) {
          showMessage(tr(STR_POKEMON_BOX_FULL), Screen::Battle);
          return;
        }
        setScreen(Screen::BattleBalls);
        return;
      }
      if (selected_ == (isGym ? 1 : 2)) {
        // Same formula as logicalCount()'s Screen::BattleBag row count: the
        // X-items live outside bagCounts, so gating on bagCounts alone locked
        // players out of items they still owned.
        if (bagItemCount(snapshot_.state.bagCounts, isBattleUsableCategory) == 0 &&
            extraItemCount(snapshot_.state, isBattleUsableCategory) == 0) {
          showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::Battle);
          return;
        }
        setScreen(Screen::BattleBag);
        return;
      }
      if (selected_ == (isGym ? 2 : 3)) {
        if (usablePartySlotCount() == 0) {
          showMessage(tr(STR_POKEMON_NO_OTHER_USABLE), Screen::Battle);
          return;
        }
        forcedBattleSwitch_ = false;
        setScreen(Screen::BattleSwitch);
        return;
      }
      // RUN - always the last option either way. A gym/Elite Four/Champion
      // challenge stays an unconditional forfeit (it's a menu-level "abandon
      // the challenge," not an in-world escape - round 2-4 audit item 0.3/
      // 1.3); only a wild battle rolls real Gen 1 escape odds.
      if (isGym) {
        resolveBattleAsPass();
        return;
      }
      if (service_.attemptRunFromBattle(battlePlayer_, battleOpponent_, battleRunAttempts_)) {
        resolveBattleAsPass();
        return;
      }
      ++battleRunAttempts_;
      finishItemUseMidBattle(tr(STR_POKEMON_COULDNT_ESCAPE));
      return;
    }
    case Screen::BattleMoves: {
      if (selected_ < 0 || selected_ >= battlePlayerMoveCount()) return;
      if (battlePlayer_.moves[selected_].currentPp == 0) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BattleMoves);
        return;
      }
      if (battlePlayer_.disableTurnsRemaining > 0 && battlePlayer_.disabledMoveSlot == selected_) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BattleMoves);
        return;
      }
      resolveBattlePlayerMoveTurn(static_cast<uint8_t>(selected_));
      return;
    }
    case Screen::BattleSwitch: {
      const int slot = usablePartySlotAt(static_cast<size_t>(selected_));
      if (slot < 0) return;
      // A forced switch (the previous Pokemon just fainted from the
      // opponent's attack THIS turn) doesn't cost another one - only a
      // voluntary switch does. Capture this before setupBattlePlayer()
      // resets the flag below.
      const bool wasForced = forcedBattleSwitch_;
      savePlayerBattleEntry();
      // A mid-battle switch (forced or voluntary) continues the SAME
      // ongoing battle - Reflect/Light Screen/Mist must survive it (see
      // setupBattlePlayer()'s preserveSideEffects doc comment).
      if (!setupBattlePlayer(slot, /*preserveSideEffects=*/true)) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Battle);
        return;
      }
      forcedBattleSwitch_ = false;
      char goLine[64];
      snprintf(goLine, sizeof(goLine), tr(STR_POKEMON_GO), speciesName(battlePlayer_.speciesId));
      if (wasForced) {
        snprintf(battleLog_, sizeof(battleLog_), "%s", goLine);
        setScreen(Screen::Battle);
        return;
      }
      // Voluntary switch: Gen 1 spends the whole turn on it, so the
      // opponent gets to attack the newly-sent-out Pokemon right away, with
      // no Speed comparison (see stepOpponentOnlyTurn()).
      const pokemon::BattleTurnResult result = service_.resolveOpponentOnlyTurn(battlePlayer_, battleOpponent_);
      savePlayerBattleEntry();
      char opponentLine[80] = "";
      if (result.opponent.acted) {
        formatBattleActionLine(opponentLine, sizeof(opponentLine), battleOpponent_, battlePlayer_, result.opponent);
      }
      if (opponentLine[0] != '\0') {
        snprintf(battleLog_, sizeof(battleLog_), "%s\n%s", goLine, opponentLine);
      } else {
        snprintf(battleLog_, sizeof(battleLog_), "%s", goLine);
      }
      if (routeAfterOpponentOnlyTurn(result)) return;
      setScreen(Screen::Battle);
      return;
    }
    case Screen::BattleBag: {
      const auto realItemCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isBattleUsableCategory));
      if (selected_ >= realItemCount) {
        // A battle-boost item (X Attack, Guard Spec., ...) - unlike a
        // Medicine-category item, this always affects the active combatant
        // directly, right now, with no ItemTarget party-member picker (you
        // can't buff a benched Pokemon).
        const uint8_t itemId =
            extraItemIdAt(snapshot_.state, static_cast<size_t>(selected_ - realItemCount), isBattleUsableCategory);
        // Confirm applicability AND consume the item before mutating
        // battlePlayer_ - applying the buff first and only checking
        // consumeBagItem() afterward let a failed SD write leave the effect
        // applied with the item still in the bag, stackable for free on
        // every retry (round 3 audit bug 2.5).
        if (itemId == 0 || !pokemon::battleBoostItemWouldApply(battlePlayer_, itemId)) {
          showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BattleBag);
          return;
        }
        if (service_.consumeBagItem(itemId) != pokemon::ServiceStatus::Ok) {
          showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::BattleBag);
          return;
        }
        pokemon::applyBattleBoostItem(battlePlayer_, itemId);
        if (!refreshSnapshot()) return;
        const pokemon::ItemData* item = pokemon::itemData(itemId);
        char usedLine[80];
        snprintf(usedLine, sizeof(usedLine), tr(STR_POKEMON_USED_ITEM), speciesName(battlePlayer_.speciesId),
                 item == nullptr ? "?" : item->name);
        finishItemUseMidBattle(usedLine);
        return;
      }
      const uint8_t itemId =
          bagItemIdAt(static_cast<size_t>(selected_), snapshot_.state.bagCounts, isBattleUsableCategory);
      const auto bagIndex = static_cast<size_t>(itemId - pokemon::EVOLUTION_ITEM_COUNT - 1U);
      if (itemId == 0 || bagIndex >= snapshot_.state.bagCounts.size() || snapshot_.state.bagCounts[bagIndex] == 0) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::BattleBag);
        return;
      }
      // Like the out-of-battle Bag, picking an item doesn't use it on the
      // active combatant right away - it goes to Screen::ItemTarget to pick
      // which of the up-to-6 party members receives it (a benched Pokemon
      // can be healed mid-fight too, not just the one currently battling).
      bagCategory_ = BagCategory::BattleMedicine;
      selectedMedicineItemId_ = itemId;
      setScreen(Screen::ItemTarget);
      return;
    }
    case Screen::BattleBalls: {
      // Defense-in-depth (Stage 19): the only path into this screen already
      // gates on !isGym (see Screen::Battle's selection handler above), so
      // this should never be true - but a ball thrown at a trainer's
      // Pokemon would be a real gameplay bug, not just a cosmetic one, so
      // this is worth guarding directly rather than trusting the one call
      // site to always stay correct as the menu keeps changing (Stage 18 added
      // BAG in between BALL and SWITCH, for example).
      if (gymChallengeIndex_ != 0) {
        setScreen(Screen::Battle);
        return;
      }
      if (selected_ < 0) return;
      // Zero-count ball kinds are already filtered out of the list (Stage 19
      // follow-up), so selected_ is a row index among owned kinds only -
      // map it back to the real ball kind/bagCounts slot.
      const int ballSlot =
          ownedSlotAt(static_cast<size_t>(selected_), std::span<const uint8_t>(snapshot_.state.bagCounts).first(4));
      if (ballSlot < 0) return;
      const auto ballItemIndex = static_cast<size_t>(ballSlot);
      const auto ball = static_cast<pokemon::BallKind>(ballSlot);
      const bool caught = service_.attemptBattleCatch(battleOpponent_, ball);
      const auto itemId = static_cast<uint8_t>(pokemon::EVOLUTION_ITEM_COUNT + 1U + ballItemIndex);
      if (service_.consumeBagItem(itemId) != pokemon::ServiceStatus::Ok) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Battle);
        return;
      }
      savePlayerBattleEntry();
      if (!refreshSnapshot()) return;
      if (!caught) {
        char line[96];
        snprintf(line, sizeof(line), tr(STR_POKEMON_BROKE_FREE), speciesName(battleOpponent_.speciesId));
        // Throwing a Ball is a non-attacking action, exactly like using an
        // item or switching - a failed catch still costs the whole turn, so
        // the opponent gets to act right away (docs/development/pokemon-
        // gen1-audit-round6.md item 2.7). finishItemUseMidBattle() already
        // implements this (resolveOpponentOnlyTurn(), the same forced-
        // switch/battle-loss handling, and the shared battleLog_ formatting)
        // - reused here rather than duplicated. A successful catch (below)
        // ends the encounter outright, so it needs no opponent turn.
        finishItemUseMidBattle(line);
        return;
      }
      // A successful catch counts as a win too - award the same battle XP a
      // faint would have (always the wild multiplier; BattleBalls is gym-gated
      // out above, so this path is never a trainer battle).
      if (battlePartySlot_ >= 0 && battlePartySlot_ < snapshot_.partyCount) {
        service_.awardBattleXp(snapshot_.party[battlePartySlot_].recordId, battleOpponent_.level, false,
                               battleOpponent_.realSpeciesId());
      }
      const uint16_t caughtSpecies = battleOpponent_.realSpeciesId();
      uint32_t caughtRecordId = 0;
      const pokemon::ServiceStatus caughtStatus =
          service_.resolveEncounter(pokemon::EncounterChoice::Catch, caughtRecordId, &battleOpponent_.iv);
      if (caughtStatus == pokemon::ServiceStatus::BoxFull) {
        showMessage(tr(STR_POKEMON_BOX_FULL), Screen::Menu);
        return;
      }
      if (caughtStatus != pokemon::ServiceStatus::Ok || caughtRecordId == 0) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Menu);
        return;
      }
      if (!refreshSnapshot()) return;
      nicknamePrompt_ = pokemon::PokemonPromptContext::forCaught(caughtSpecies, caughtRecordId);
      snprintf(message_, sizeof(message_), tr(STR_POKEMON_NICKNAME_QUESTION), speciesName(caughtSpecies));
      setScreen(Screen::NicknameQuestion);
      return;
    }
    case Screen::GymList: {
      const auto gymIndex = static_cast<uint8_t>(selected_ + 1);
      if (pokemon::gymProgressFor(snapshot_.state.battleProgress, gymIndex) != pokemon::GymProgress::Available) {
        showMessage(tr(STR_POKEMON_NOT_APPLICABLE), Screen::GymList);
        return;
      }
      if (firstUsablePartySlot() < 0) {
        showMessage(tr(STR_POKEMON_NO_USABLE_POKEMON), Screen::GymList);
      } else if (!enterGymBattle(gymIndex)) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::GymList);
      }
      return;
    }
    case Screen::Badges:
      // Confirm on a button device has nothing else to do on this
      // display-only screen (no per-cell selection to move onto), so it
      // doubles as "open the Champion's tile" once there's something to
      // open - see renderTrainerCard()'s matching frame-drawn hint and
      // loop()'s touch-tap handling for the same gate on touch devices.
      if (service_.peekHallOfFame().cleared) setScreen(Screen::HallOfFame);
      return;
    case Screen::HallOfFame:
      return;  // display-only, nothing to activate
    case Screen::ResetFirst:
      if (selected_ == 0)
        setScreen(Screen::ResetFinal);
      else
        setScreen(Screen::Settings);
      return;
    case Screen::ResetFinal:
      if (selected_ == 0 && service_.reset() == pokemon::ServiceStatus::Ok) {
        snapshot_ = {};
        setScreen(Screen::Starter);
      } else if (selected_ == 0)
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Settings);
      else
        setScreen(Screen::Settings);
      return;
    case Screen::EvolveConfirm:
      if (selected_ != 0) {
        setScreen(Screen::Actions);
        return;
      }
      if (service_.evolveNow(focusedRecordId_) != pokemon::ServiceStatus::Ok) {
        showMessage(tr(STR_POKEMON_SAVE_ERROR), Screen::Actions);
        return;
      }
      if (!refreshSnapshot()) return;
      setScreen(Screen::Summary);
      return;
    case Screen::PcReleaseConfirm:
      if (selected_ != 0) {
        setScreen(Screen::Actions);
        return;
      }
      if (const auto released = service_.releasePokemon(focusedRecordId_); released != pokemon::ServiceStatus::Ok) {
        // NotApplicable = a rule refused it (e.g. it's back in the party),
        // not a storage failure.
        showMessage(released == pokemon::ServiceStatus::NotApplicable ? tr(STR_POKEMON_NOT_APPLICABLE)
                                                                       : tr(STR_POKEMON_SAVE_ERROR),
                    Screen::Pc);
        return;
      }
      if (!refreshSnapshot()) return;
      setScreen(Screen::Pc);
      return;
    case Screen::Message:
      setScreen(returnScreen_);
      return;
  }
}

void PokemonActivity::goBack() {
  if (showsItemPanel() && itemPanelOpen_) {
    closeItemPanel();
    return;
  }
  if (section_ != Section::Menu && screen_ == sectionScreen_) {
    finishAfterBackPress();
    return;
  }
  switch (screen_) {
    case Screen::Starter:
    case Screen::Menu:
      finishAfterBackPress();
      return;
    case Screen::Gender:
      setScreen(Screen::Starter);
      return;
    case Screen::NicknameQuestion:
      if (nicknamePrompt_.isStarter())
        setScreen(Screen::Gender);
      else {
        nicknamePrompt_ = {};
        setScreen(pokemon::pendingEventFront(snapshot_.state) == nullptr ? Screen::Menu : Screen::Event);
      }
      return;
    case Screen::Summary:
      setScreen(Screen::Actions);
      return;
    case Screen::Actions:
      setScreen(actionSource_);
      return;
    case Screen::Move:
      setScreen(Screen::Party);
      return;
    case Screen::Moveset:
      setScreen(Screen::Actions);
      return;
    case Screen::MovesetPick:
      setScreen(Screen::Moveset);
      return;
    case Screen::TmReplaceSlot:
      setScreen(Screen::BagMachine);
      return;
    case Screen::PpUpSlot:
      setScreen(Screen::BagMedicine);
      return;
    case Screen::EtherSlot:
      setScreen(bagCategory_ == BagCategory::BattleMedicine ? Screen::BattleBag : Screen::BagMedicine);
      return;
    case Screen::PcOrder:
      setScreen(Screen::Pc);
      return;
    case Screen::ItemTarget:
      setScreen(bagCategory_ == BagCategory::Evolution        ? Screen::BagEvolution
                : bagCategory_ == BagCategory::Medicine       ? Screen::BagMedicine
                : bagCategory_ == BagCategory::BattleMedicine ? Screen::BattleBag
                : bagCategory_ == BagCategory::PpUp           ? Screen::BagMedicine
                : bagCategory_ == BagCategory::Vitamin        ? Screen::BagMedicine
                                                              : Screen::BagMachine);
      return;
    case Screen::BagEvolution:
    case Screen::BagMedicine:
    case Screen::BagBalls:
    case Screen::BagMachine:
      setScreen(Screen::Bag);
      return;
    case Screen::Battle:
      // Back out of a battle the same way RUN does - never leaves the
      // player stuck mid-fight with no way to exit via hardware Back.
      // Blocked while locked into a forced continuation (mid-charge,
      // mid-trap, bracing for Bide, or immobilized by the opponent's own
      // trap) for the same reason the on-screen RUN option is - see the
      // matching check in the Screen::Battle activate() case.
      if (battlePlayer_.forcedMoveId != 0 || battlePlayer_.bideTurnsRemaining > 0 ||
          battlePlayer_.trappedTurnsRemaining > 0 || battlePlayer_.mustRecharge) {
        return;
      }
      // Same real Gen 1 run-away odds as the on-screen RUN option - see its
      // handling in the activate() case above.
      if (gymChallengeIndex_ != 0) {
        resolveBattleAsPass();
        return;
      }
      if (service_.attemptRunFromBattle(battlePlayer_, battleOpponent_, battleRunAttempts_)) {
        resolveBattleAsPass();
        return;
      }
      ++battleRunAttempts_;
      finishItemUseMidBattle(tr(STR_POKEMON_COULDNT_ESCAPE));
      return;
    case Screen::BattleMoves:
    case Screen::BattleBalls:
    case Screen::BattleBag:
      setScreen(Screen::Battle);
      return;
    case Screen::BattleSwitch:
      // A forced switch (the active Pokemon just fainted) can't be
      // cancelled - Back is simply ignored until a replacement is chosen.
      if (!forcedBattleSwitch_) setScreen(Screen::Battle);
      return;
    case Screen::PokedexDetail:
      setScreen(Screen::Pokedex, static_cast<int>(pokedexSpecies_ - 1U));
      return;
    case Screen::Message:
      setScreen(returnScreen_);
      return;
    case Screen::ResetFirst:
    case Screen::ResetFinal:
      setScreen(Screen::Settings);
      return;
    case Screen::PcReleaseConfirm:
    case Screen::EvolveConfirm:
      setScreen(Screen::Actions);
      return;
    case Screen::HallOfFame:
      setScreen(Screen::Badges);
      return;
    default:
      setScreen(Screen::Menu);
      return;
  }
}

void PokemonActivity::loop() {
  if (animating_) {
    // Input waits until the animation has played (a couple of seconds).
    advanceMoveAnimation();
    return;
  }
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    goBack();
    return;
  }
  if (showsItemPanel() && itemPanelOpen_) {
    // The panel's buttons sit outside the list, so the list's own touch
    // routing never sees them; a tap on another row still goes through it
    // (onRow() re-points the open panel at that item).
    const int buttons = itemPanelButtonCount();
    if (mappedInput.hasTouchHardware()) {
      for (int index = 0; index < buttons; ++index) {
        const Rect cell = itemPanelButtonRect(index);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          itemPanelChoice_ = index;
          activate();
          return;
        }
      }
    }
  }
  if (uiReady_) {
    const auto snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      const auto event = app_.route(snap);
      if (app_.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate();
    return;
  }
  // Screen::Message has no list/grid to route a tap into (logicalCount() is
  // 0), so without this it could only be dismissed by the physical Confirm
  // button or by leaving via the header's Back tap - not by tapping the
  // message itself, unlike every other screen. wasScreenTapped() is a no-op
  // stub on CAP_TOUCH=0 builds (X3), so this compiles to nothing there.
  // The items-received list closes from its OK button only (the choice-button
  // dispatch below), so a stray tap on the list does not skip it.
  if (screen_ == Screen::Message && !showingReceived_) {
    int x = 0, y = 0;
    if (mappedInput.wasScreenTapped(x, y)) {
      activate();
      return;
    }
  }
  // The Trainer Card is otherwise display-only (logicalCount() == 0, no
  // fui::list()/grid dispatch reaches it at all), but its Champion tile
  // becomes a real tap target once Hall of Fame has something to show -
  // hit-test it directly against the exact same rect renderTrainerCard()
  // draws into (trainerCardCells()), so a tap can never land somewhere the
  // drawing doesn't agree with. wasTapInRect() is a no-op stub on
  // CAP_TOUCH=0 builds (X3), so this compiles to nothing there.
  if (screen_ == Screen::Badges && mappedInput.hasTouchHardware() && service_.peekHallOfFame().cleared) {
    pokemon::PokemonUiRect cells[pokemon::GYM_COUNT]{};
    if (trainerCardCells(cells, pokemon::GYM_COUNT, /*hallOfFame=*/false) == pokemon::GYM_COUNT) {
      const pokemon::PokemonUiRect& championCell = cells[pokemon::GYM_COUNT - 1];
      if (mappedInput.wasTapInRect(championCell.x, championCell.y, championCell.width, championCell.height)) {
        setScreen(Screen::HallOfFame);
        return;
      }
    }
  }
  const int count = logicalCount();
  if (count <= 0) return;
  if (showsItemPanel() && itemPanelOpen_) {
    // A tap on another move button re-points the open panel at it.
    if (isChoiceButtonScreen() && mappedInput.hasTouchHardware()) {
      const int pageEnd = std::min(count, choicePageStart() + choicePageSize());
      for (int index = choicePageStart(); index < pageEnd; ++index) {
        const Rect cell = choiceCellRect(index);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          selected_ = index;
          openItemPanel();
          return;
        }
      }
    }
    const int buttons = itemPanelButtonCount();
    for (const auto button : {MappedInputManager::Button::Right, MappedInputManager::Button::Left,
                              MappedInputManager::Button::Down, MappedInputManager::Button::Up}) {
      navigator_.onPressAndContinuous({button}, [this, buttons] {
        itemPanelChoice_ = (itemPanelChoice_ + 1) % buttons;
        requestUpdate();
      });
    }
    return;
  }
  if (isChoiceButtonScreen()) {
    const int pageSize = choicePageSize();
    if (pageSize < count) {
      // Paged (MovesetPick): swipe up/down turns the page, as on a list.
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
        selected_ = swipe == MappedInputManager::SwipeDir::Up
                        ? ButtonNavigator::nextPageIndex(selected_, count, pageSize)
                        : ButtonNavigator::previousPageIndex(selected_, count, pageSize);
        requestUpdate();
        return;
      }
    }
    if (mappedInput.hasTouchHardware()) {
      const int pageEnd = std::min(count, choicePageStart() + pageSize);
      for (int index = choicePageStart(); index < pageEnd; ++index) {
        const Rect cell = choiceCellRect(index);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          selected_ = index;
          activate();
          return;
        }
      }
    }
    for (const auto button : {MappedInputManager::Button::Right, MappedInputManager::Button::Left,
                              MappedInputManager::Button::Down, MappedInputManager::Button::Up}) {
      navigator_.onPressAndContinuous({button}, [this, button] { moveChoiceSelection(button); });
    }
    return;
  }
  if (screen_ == Screen::Battle || screen_ == Screen::BattleMoves) {
    // These two screens bypass buildList()/fui::list() entirely (they draw
    // their own 2-column grid - see renderBattleMenu()/renderBattleMoveMenu()),
    // so the generic app_.route() touch dispatch above never sees them. Hit-
    // test each cell using the exact same rect the render functions draw
    // into (battleGridCellRect()), so a tap can never land on a cell the
    // drawing doesn't agree with. wasTapInRect() is a no-op stub on
    // CAP_TOUCH=0 builds (X3), so this compiles to nothing there.
    if (mappedInput.hasTouchHardware()) {
      for (int index = 0; index < count; ++index) {
        const Rect cell = battleGridCellRect(index);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          selected_ = index;
          activate();
          return;
        }
      }
    }
    // 2-column grid (renderBattleMenu()/renderBattleMoveMenu()) instead of a
    // single-column list: Left/Right step through in reading order same as
    // everywhere else; Up/Down jump by BATTLE_MENU_COLUMNS to move within
    // the same column, wrapping to the column's other end - a plain
    // page-jump (what every other screen uses) doesn't make sense for a
    // 2-column grid.
    const auto moveBattle = [this](const int next) {
      selected_ = next;
      requestUpdate();
    };
    navigator_.onPressAndContinuous({MappedInputManager::Button::Right},
                                    [this, count, &moveBattle] { moveBattle((selected_ + 1) % count); });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Left},
                                    [this, count, &moveBattle] { moveBattle((selected_ - 1 + count) % count); });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Down}, [this, count, &moveBattle] {
      int next = selected_ + BATTLE_MENU_COLUMNS;
      if (next >= count) next = selected_ % BATTLE_MENU_COLUMNS;  // wrap to this column's top row
      moveBattle(next);
    });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Up}, [this, count, &moveBattle] {
      int prev = selected_ - BATTLE_MENU_COLUMNS;
      if (prev < 0) {
        const int column = selected_ % BATTLE_MENU_COLUMNS;
        const int lastRowStart = ((count - 1) / BATTLE_MENU_COLUMNS) * BATTLE_MENU_COLUMNS;
        prev = lastRowStart + column;
        if (prev >= count) prev -= BATTLE_MENU_COLUMNS;  // last row is short a column
      }
      moveBattle(prev);
    });
    return;
  }
  if (screen_ == Screen::Menu) {
    // Same reasoning as the Battle grid above: bypasses buildList()/
    // fui::list() entirely (see isListScreen()), so it needs its own touch
    // hit-test and grid-aware Up/Down/Left/Right navigation instead of the
    // generic list dispatch/page-jump. wasTapInRect() is a no-op stub on
    // CAP_TOUCH=0 builds (X3), so this compiles to nothing there.
    if (mappedInput.hasTouchHardware()) {
      for (int index = 0; index < count; ++index) {
        const Rect cell = buttonGridCellRect(index);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          selected_ = index;
          activate();
          return;
        }
      }
    }
    const auto moveMenu = [this](const int next) {
      selected_ = next;
      requestUpdate();
    };
    navigator_.onPressAndContinuous({MappedInputManager::Button::Right},
                                    [this, count, &moveMenu] { moveMenu((selected_ + 1) % count); });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Left},
                                    [this, count, &moveMenu] { moveMenu((selected_ - 1 + count) % count); });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Down}, [this, count, &moveMenu] {
      int next = selected_ + MENU_GRID_COLUMNS;
      if (next >= count) next = selected_ % MENU_GRID_COLUMNS;  // wrap to this column's top row
      moveMenu(next);
    });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Up}, [this, count, &moveMenu] {
      int prev = selected_ - MENU_GRID_COLUMNS;
      if (prev < 0) {
        const int column = selected_ % MENU_GRID_COLUMNS;
        const int lastRowStart = ((count - 1) / MENU_GRID_COLUMNS) * MENU_GRID_COLUMNS;
        prev = lastRowStart + column;
        if (prev >= count) prev -= MENU_GRID_COLUMNS;  // last row is short a column
      }
      moveMenu(prev);
    });
    return;
  }
  if (screen_ == Screen::Bag) {
    // Same reasoning as the Menu grid above - bypasses buildList()/
    // fui::list() (see isListScreen()). Always exactly 4 entries (one page,
    // a clean 2x2 grid), so the same column-wrap Up/Down as Menu handles it
    // fine, no pagination needed (unlike Pc below).
    if (mappedInput.hasTouchHardware()) {
      for (int index = 0; index < count; ++index) {
        const Rect cell = buttonGridCellRect(index);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          selected_ = index;
          activate();
          return;
        }
      }
    }
    const auto moveBag = [this](const int next) {
      selected_ = next;
      requestUpdate();
    };
    navigator_.onPressAndContinuous({MappedInputManager::Button::Right},
                                    [this, count, &moveBag] { moveBag((selected_ + 1) % count); });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Left},
                                    [this, count, &moveBag] { moveBag((selected_ - 1 + count) % count); });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Down}, [this, count, &moveBag] {
      int next = selected_ + MENU_GRID_COLUMNS;
      if (next >= count) next = selected_ % MENU_GRID_COLUMNS;  // wrap to this column's top row
      moveBag(next);
    });
    navigator_.onPressAndContinuous({MappedInputManager::Button::Up}, [this, count, &moveBag] {
      int prev = selected_ - MENU_GRID_COLUMNS;
      if (prev < 0) {
        const int column = selected_ % MENU_GRID_COLUMNS;
        const int lastRowStart = ((count - 1) / MENU_GRID_COLUMNS) * MENU_GRID_COLUMNS;
        prev = lastRowStart + column;
        if (prev >= count) prev -= MENU_GRID_COLUMNS;  // last row is short a column
      }
      moveBag(prev);
    });
    return;
  }
  if (screen_ == Screen::PcOrder) {
    // Same reasoning as Menu/Bag above - bypasses buildList()/fui::list()
    // (see isListScreen()). A single column, so Up/Down/Left/Right all just
    // step by 1 through the 3 entries (no column math needed).
    if (mappedInput.hasTouchHardware()) {
      for (int index = 0; index < count; ++index) {
        const Rect cell = buttonGridCellRect(index, 1);
        if (mappedInput.wasTapInRect(cell.x, cell.y, cell.width, cell.height)) {
          selected_ = index;
          activate();
          return;
        }
      }
    }
    const auto movePcOrder = [this](const int next) {
      selected_ = next;
      requestUpdate();
    };
    navigator_.onPressAndContinuous(ButtonNavigator::getNextButtons(),
                                    [this, count, &movePcOrder] { movePcOrder((selected_ + 1) % count); });
    navigator_.onPressAndContinuous(ButtonNavigator::getPreviousButtons(),
                                    [this, count, &movePcOrder] { movePcOrder((selected_ - 1 + count) % count); });
    return;
  }
  const int perPage = rowsPerPage();
  // Swipe up/down pages through long lists (Bag, Pokedex, PC box...) the same
  // way the physical Up/Down buttons already do below - the touch-only X4
  // Pro otherwise has no way to page through a list longer than one screen.
  // Swipe up moves forward (same direction as the physical Down button),
  // swipe down moves backward, matching the scroll convention used
  // elsewhere (e.g. NetworkModeSelectionActivity's list). wasSwipe() is a
  // constexpr no-op returning SwipeDir::None on CAP_TOUCH=0 builds (X3), so
  // this compiles to nothing there.
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    selected_ = swipe == MappedInputManager::SwipeDir::Up
                    ? ButtonNavigator::nextPageIndex(selected_, count, perPage)
                    : ButtonNavigator::previousPageIndex(selected_, count, perPage);
    requestUpdate();
    return;
  }
  const auto move = [this, count](const int next) {
    selected_ = next;
    requestUpdate();
  };
  // The side buttons (Up/Down) jump a full page at a time; the front
  // buttons (Left/Right) step one row - fewer presses to get through long
  // lists (Bag, Pokedex, PC box...), easier on the buttons. nextPageIndex/
  // previousPageIndex already fall back to a single step when everything
  // fits on one page, so this is safe on short lists too.
  navigator_.onPressAndContinuous({MappedInputManager::Button::Right},
                                  [this, count, &move] { move(ButtonNavigator::nextIndex(selected_, count)); });
  navigator_.onPressAndContinuous({MappedInputManager::Button::Left},
                                  [this, count, &move] { move(ButtonNavigator::previousIndex(selected_, count)); });
  navigator_.onPressAndContinuous({MappedInputManager::Button::Down}, [this, count, perPage, &move] {
    move(ButtonNavigator::nextPageIndex(selected_, count, perPage));
  });
  navigator_.onPressAndContinuous({MappedInputManager::Button::Up}, [this, count, perPage, &move] {
    move(ButtonNavigator::previousPageIndex(selected_, count, perPage));
  });
}

void PokemonActivity::screenBuilder(UiApp::ScreenType& screen, void* user) {
  static_cast<PokemonActivity*>(user)->buildUi(screen);
}

void PokemonActivity::onRow(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<PokemonActivity*>(user);
  if (event.value < 0 || event.value >= self->logicalCount()) return;
  self->selected_ = event.value;
  self->app_.clearTapFlash();
  if (self->showsItemPanel()) {
    self->openItemPanel();
    return;
  }
  self->activate();
}

void PokemonActivity::buildRows() {
  for (size_t i = 0; i < rows_.size(); ++i) {
    rows_[i] = {};
    labels_[i].fill('\0');
    values_[i].fill('\0');
    subtitles_[i].fill('\0');
  }
  const int start = pageStart();
  const int total = logicalCount();
  rowCount_ = std::min(rowsPerPage(), std::max(0, total - start));
  const auto row = [this, start](const int local, const char* label, const char* value = nullptr) {
    snprintf(labels_[local].data(), labels_[local].size(), "%s", label == nullptr ? "" : label);
    if (value != nullptr) snprintf(values_[local].data(), values_[local].size(), "%s", value);
    rows_[local].label = labels_[local].data();
    rows_[local].value = value == nullptr ? nullptr : values_[local].data();
    rows_[local].actionValue = static_cast<int16_t>(start + local);
  };
  // Bag rows: the name is the list's label; the count is kept out of the
  // list's value slot (which sits inside the symmetric artwork padding, right
  // up against the name) and drawn at the row's right edge by renderRowArt().
  // The item's description is kept for the panel under the list - see
  // renderItemPanel().
  const auto rowWithDescription = [this, &row](const int local, const uint8_t itemId, const char* name,
                                               const char* count) {
    row(local, name);
    snprintf(values_[local].data(), values_[local].size(), "%s", count);
    itemDescription(itemId, subtitles_[local].data(), subtitles_[local].size());
  };

  // focusedRecord_ is constant across the whole pass, so peek its moveset once
  // here instead of once per visible row in each of the four moveset screens.
  const bool focusedMovesetScreen = screen_ == Screen::Moveset || screen_ == Screen::MovesetPick ||
                                    screen_ == Screen::TmReplaceSlot || screen_ == Screen::PpUpSlot ||
                                    screen_ == Screen::EtherSlot;
  const pokemon::BattleRecordEntry focusedEntry = focusedMovesetScreen && focusedRecord_.recordId != 0
                                                      ? service_.peekBattleMoves(focusedRecord_)
                                                      : pokemon::BattleRecordEntry{};
  for (int local = 0; local < rowCount_; ++local) {
    const int index = start + local;
    switch (screen_) {
      case Screen::Starter:
        row(local, index < STARTER_RECEIVE_SAVE_INDEX ? speciesName(STARTERS[index]) : tr(STR_POKEMON_RECEIVE_SAVE));
        break;
      case Screen::Gender:
        row(local, index == 0 ? tr(STR_POKEMON_MALE) : tr(STR_POKEMON_FEMALE));
        break;
      case Screen::NicknameQuestion:
      case Screen::ResetFirst:
      case Screen::ResetFinal:
      case Screen::PcReleaseConfirm:
      case Screen::EvolveConfirm:
        row(local, index == 0 ? tr(STR_YES) : tr(STR_NO));
        break;
      // Unreachable in practice: isListScreen() excludes Screen::Menu (it
      // draws its own 2-column grid via renderMenuGrid(), which has its own
      // copy of these same 8 labels - see the comment there).
      case Screen::Menu:
        row(local, index == 0   ? tr(STR_POKEMON_PARTY)
                   : index == 1 ? tr(STR_POKEDEX)
                   : index == 2 ? tr(STR_POKEMON_PC_BOX)
                   : index == 3 ? tr(STR_POKEMON_PC_SORT)
                   : index == 4 ? tr(STR_POKEMON_BAG)
                   : index == 5 ? tr(STR_POKEMON_GYM_BATTLE)
                   : index == 6 ? tr(STR_POKEMON_TRAINER_CARD)
                                : tr(STR_POKEMON_SETTINGS));
        break;
      case Screen::Settings:
        if (index < SETTINGS_TOGGLE_COUNT) {
          row(local, settingsToggleLabel(index),
              settingsToggleValue(index) != 0 ? tr(STR_POKEMON_ON) : tr(STR_POKEMON_OFF));
        } else {
          row(local, settingsActionLabel(index));
        }
        break;
      case Screen::Party:
      case Screen::Move:
      case Screen::ItemTarget: {
        if (index >= snapshot_.partyCount) {
          row(local, tr(STR_POKEMON_EMPTY));
          break;
        }
        if ((showsPartyHealthRows() || showsMachineCapabilityRows()) &&
            (screen_ == Screen::Party || screen_ == Screen::ItemTarget)) {
          // Name/level/gender is drawn entirely by renderPartyRowHealth()/
          // renderPartyRowMachineCapability() instead - that keeps every line
          // sharing one left edge instead of this generic label/value text
          // (anchored to the list's sidePadding) and the custom-drawn content
          // (anchored to the icon) starting at two different x's. Still
          // register the row (empty label) so touch/selection keep working.
          row(local, "");
          break;
        }
        // Screen::Move: the name (with gender right after it) is the label and
        // "Lv N" its own subtitle line - a same-line value cut longer names
        // ("Charmander", "Kangaskhan") once the icon column took its share of
        // the row.
        const auto& record = snapshot_.party[index];
        const char* shownName = record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data();
        char genderSuffix[8];
        genderShinySuffix(genderSuffix, sizeof(genderSuffix), record.gender, pokemon::isRecordShiny(record), shownName);
        char label[48];
        snprintf(label, sizeof(label), "%s %s", shownName, genderSuffix);
        row(local, label);
        snprintf(subtitles_[local].data(), subtitles_[local].size(), "%s %u", tr(STR_POKEMON_LEVEL),
                 pokemon::levelForXp(record.totalXp));
        rows_[local].subtitle = subtitles_[local].data();
        break;
      }
      case Screen::Actions: {
        const auto actions = pokemon::collectionActions(actionSource_ == Screen::Party, snapshot_.partyCount, canEvolveFocused());
        if (index >= actions.count) break;
        const char* label = collectionActionLabel(actions.items[index]);
        row(local, label);
        break;
      }
      case Screen::Moveset: {
        const pokemon::BattleRecordEntry& entry = focusedEntry;
        const pokemon::MoveData* move = pokemon::moveData(entry.moves[index]);
        char value[16];
        snprintf(value, sizeof(value), "PP %u/%u", entry.pp[index],
                 move == nullptr ? 0 : pokemon::maxPpFor(move->pp, entry.ppUp[index]));
        row(local, move == nullptr ? "-" : move->name, value);
        break;
      }
      case Screen::MovesetPick:
        if (focusedRecord_.recordId == 0) break;
        row(local, "");
        movesetPickInfo(index, focusedEntry, labels_[local].data(), labels_[local].size(), subtitles_[local].data(),
                        subtitles_[local].size());
        break;
      case Screen::TmReplaceSlot: {
        if (index >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
          row(local, tr(STR_POKEMON_CANCEL));
          break;
        }
        const pokemon::BattleRecordEntry& entry = focusedEntry;
        const pokemon::MoveData* move = pokemon::moveData(entry.moves[index]);
        char value[16];
        snprintf(value, sizeof(value), "PP %u/%u", entry.pp[index],
                 move == nullptr ? 0 : pokemon::maxPpFor(move->pp, entry.ppUp[index]));
        row(local, move == nullptr ? "-" : move->name, value);
        break;
      }
      case Screen::EtherSlot: {
        if (index >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
          row(local, tr(STR_POKEMON_CANCEL));
          break;
        }
        const pokemon::BattleRecordEntry& entry = focusedEntry;
        const pokemon::MoveData* move = pokemon::moveData(entry.moves[index]);
        char value[16];
        snprintf(value, sizeof(value), "PP %u/%u", entry.pp[index],
                 move == nullptr ? 0 : pokemon::maxPpFor(move->pp, entry.ppUp[index]));
        row(local, move == nullptr ? "-" : move->name, move == nullptr ? "" : value);
        break;
      }
      case Screen::PpUpSlot: {
        if (index >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
          row(local, tr(STR_POKEMON_CANCEL));
          break;
        }
        const pokemon::BattleRecordEntry& entry = focusedEntry;
        const pokemon::MoveData* move = pokemon::moveData(entry.moves[index]);
        char value[24];
        if (move == nullptr) {
          snprintf(value, sizeof(value), "-");
        } else {
          snprintf(value, sizeof(value), "PP %u/%u (x%u)", entry.pp[index],
                   pokemon::maxPpFor(move->pp, entry.ppUp[index]), entry.ppUp[index]);
        }
        row(local, move == nullptr ? "-" : move->name, value);
        break;
      }
      case Screen::Pc: {
        if (local == 0) {
          pcCount_ = 0;
          // Bound the fetch to what actually fits on screen: rowsPerPage() is
          // often below ROW_CAPACITY, and overfetching let rowCount_ grow past
          // the laid-out list (rows spilling under the footer, and a tap on an
          // overflow row resolving against a stale page).
          const std::span<pokemon::PokemonRecord> pageOut(pcPage_.data(),
                                                          static_cast<size_t>(std::max(1, rowsPerPage())));
          if (service_.readPcPage(pcOrder_, start, pageOut, pcCount_) != pokemon::ServiceStatus::Ok) {
            rowCount_ = 1;
            row(local, tr(STR_POKEMON_LOAD_ERROR));
            break;
          }
          rowCount_ = static_cast<int>(pcCount_);
          if (rowCount_ == 0) break;
        }
        if (local >= static_cast<int>(pcCount_)) break;
        const auto& record = pcPage_[local];
        // "Lv N" goes in the subtitle slot (its own line under the name,
        // spanning the full row width) rather than the value slot (which
        // sits to the name's right, competing with it for horizontal space)
        // - a value slot there was cutting off longer Pokemon names. Gender
        // is appended straight onto the label instead, right after the
        // name, matching Party/Battle's placement.
        const char* shownName = record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data();
        char genderSuffix[8];
        genderShinySuffix(genderSuffix, sizeof(genderSuffix), record.gender, pokemon::isRecordShiny(record), shownName);
        char label[48];
        snprintf(label, sizeof(label), "%s %s", shownName, genderSuffix);
        row(local, label);
        snprintf(values_[local].data(), values_[local].size(), "%s %u", tr(STR_POKEMON_LEVEL),
                 pokemon::levelForXp(record.totalXp));
        rows_[local].subtitle = values_[local].data();
        break;
      }
      // Unreachable in practice: isListScreen() excludes Screen::PcOrder (it
      // draws its own single-column button list via renderPcOrderButtons(),
      // which has its own copy of these same 3 labels - see the comment
      // there).
      case Screen::PcOrder:
        row(local, index == 0   ? tr(STR_POKEMON_CATCH_DATE)
                   : index == 1 ? tr(STR_POKEMON_NUMBER)
                                : tr(STR_POKEMON_ALPHABETICAL));
        break;
      // Unreachable in practice: isListScreen() excludes Screen::Bag (it
      // draws its own 2-column grid via renderBagGrid(), which has its own
      // copy of these same 4 labels - see the comment there).
      case Screen::Bag:
        row(local, index == 0   ? tr(STR_POKEMON_BAG_EVOLUTION)
                   : index == 1 ? tr(STR_POKEMON_BAG_MEDICINE)
                   : index == 2 ? tr(STR_POKEMON_BAG_BALLS)
                                : tr(STR_POKEMON_BAG_MACHINES));
        break;
      case Screen::BagEvolution: {
        const int slot = ownedSlotAt(static_cast<size_t>(index), snapshot_.state.itemCounts);
        if (slot < 0) break;
        const auto item = static_cast<pokemon::EvolutionItem>(slot + 1);
        char count[16];
        snprintf(count, sizeof(count), "× %u", snapshot_.state.itemCounts[slot]);
        rowWithDescription(local, static_cast<uint8_t>(slot + 1), itemName(item), count);
        break;
      }
      case Screen::BagBalls: {
        // Same fixed id/bagCounts indexing Screen::BattleBalls already uses
        // (ids 7-10 right after the 6 evolution stones) - this screen is
        // purely a read-only view of the same counts, no separate storage.
        const int slot =
            ownedSlotAt(static_cast<size_t>(index), std::span<const uint8_t>(snapshot_.state.bagCounts).first(4));
        if (slot < 0) break;
        const pokemon::ItemData* item =
            pokemon::itemData(static_cast<uint8_t>(pokemon::EVOLUTION_ITEM_COUNT + 1 + slot));
        char count[16];
        snprintf(count, sizeof(count), "× %u", snapshot_.state.bagCounts[slot]);
        rowWithDescription(local, static_cast<uint8_t>(pokemon::EVOLUTION_ITEM_COUNT + 1 + slot),
                           item == nullptr ? "?" : item->name, count);
        break;
      }
      case Screen::BagMedicine: {
        const auto realItemCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isMedicineCategory));
        if (index >= realItemCount) {
          // Trailing synthetic rows for PP Up and every battle-boost item -
          // their counts live outside bagCounts, so they're appended here
          // rather than through the generic bagItemIdAt()/bagItemCount()
          // walk below.
          const uint8_t itemId =
              extraItemIdAt(snapshot_.state, static_cast<size_t>(index - realItemCount), isMedicineExtraCategory);
          const pokemon::ItemData* data = pokemon::itemData(itemId);
          char count[16];
          snprintf(count, sizeof(count), "× %u", extraItemCountFor(snapshot_.state, itemId));
          rowWithDescription(local, itemId, data == nullptr ? "?" : data->name, count);
          break;
        }
        const uint8_t itemId = bagItemIdAt(static_cast<size_t>(index), snapshot_.state.bagCounts, isMedicineCategory);
        const auto bagIndex = static_cast<size_t>(itemId - pokemon::EVOLUTION_ITEM_COUNT - 1U);
        const pokemon::ItemData* data = pokemon::itemData(itemId);
        char count[16];
        snprintf(count, sizeof(count), "× %u",
                 bagIndex < snapshot_.state.bagCounts.size() ? snapshot_.state.bagCounts[bagIndex] : 0);
        rowWithDescription(local, itemId, data == nullptr ? "?" : data->name, count);
        break;
      }
      case Screen::BagMachine: {
        const uint8_t itemId = bagItemIdAt(static_cast<size_t>(index), snapshot_.state.bagCounts, isMachineCategory);
        const auto bagIndex = static_cast<size_t>(itemId - pokemon::EVOLUTION_ITEM_COUNT - 1U);
        const pokemon::ItemData* data = pokemon::itemData(itemId);
        char count[16];
        snprintf(count, sizeof(count), "× %u",
                 bagIndex < snapshot_.state.bagCounts.size() ? snapshot_.state.bagCounts[bagIndex] : 0);
        // "TM01 Mega Punch" - the id alone doesn't say what it teaches. The
        // count goes to the row's right edge (see rowWithDescription) and the
        // move's type/power/accuracy/PP to the panel under the list.
        const pokemon::MoveData* move = data == nullptr ? nullptr : pokemon::moveData(data->teachesMoveId);
        char label[48];
        snprintf(label, sizeof(label), "%s %s", data == nullptr ? "?" : data->name, move == nullptr ? "?" : move->name);
        row(local, label);
        snprintf(values_[local].data(), values_[local].size(), "%s", count);
        if (move != nullptr) moveInfoText(*move, move->pp, subtitles_[local].data(), subtitles_[local].size());
        break;
      }
      case Screen::Pokedex: {
        const uint16_t speciesId = static_cast<uint16_t>(index + 1);
        const bool caught = pokemon::isSpeciesMarked(snapshot_.state.caughtSpecies, speciesId);
        const bool seen = pokemon::isSpeciesMarked(snapshot_.state.seenSpecies, speciesId);
        // The dex number used to be folded into the same line as the name
        // ("No. 004  Charmander"), which combined with a long species name
        // and the "Caught"/"Seen" value overflowed and got
        // ellipsis-truncated for real species (e.g. Charmander, Tentacruel,
        // Farfetch'd - measured against the real UI_12 font metrics and
        // this list's actual available width). Moving the number to a
        // subtitle line beneath the name (mirroring GymList's
        // leaderName/"Elite Four" split) fixes it without needing extra
        // width: the name-only label comfortably fits next to the value,
        // and the subtitle gets the full row content width.
        row(local, seen ? speciesName(speciesId) : "???");
        // Caught/Seen used to be the same-line value, which cut names like
        // "Charmander" on the narrower X4 Pro panel (240px of content width),
        // so it now shares the subtitle line with the number.
        const char* dexStatus = caught ? tr(STR_POKEMON_CAUGHT) : seen ? tr(STR_POKEMON_SEEN) : nullptr;
        if (dexStatus != nullptr) {
          snprintf(subtitles_[local].data(), subtitles_[local].size(), "%s %03u  -  %s", tr(STR_POKEMON_NUMBER_SHORT), speciesId, dexStatus);
        } else {
          snprintf(subtitles_[local].data(), subtitles_[local].size(), "%s %03u", tr(STR_POKEMON_NUMBER_SHORT), speciesId);
        }
        rows_[local].subtitle = subtitles_[local].data();
        break;
      }
      case Screen::Event:
        if (const pokemon::PendingEvent* pending = pokemon::pendingEventFront(snapshot_.state);
            pending != nullptr && pending->kind == pokemon::PendingEventKind::Encounter) {
          row(local, index == 0 ? tr(STR_POKEMON_CATCH) : tr(STR_POKEMON_PASS));
        } else if (pending != nullptr && pending->kind == pokemon::PendingEventKind::Trainer) {
          row(local, index == 0 ? tr(STR_POKEMON_FIGHT) : tr(STR_POKEMON_PASS));
        } else if (pending != nullptr && pending->kind == pokemon::PendingEventKind::Evolution) {
          row(local, index == 0 ? tr(STR_POKEMON_EVOLVE) : tr(STR_POKEMON_CANCEL));
        } else if (pending != nullptr && pending->kind == pokemon::PendingEventKind::MoveLearn) {
          if (index >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
            row(local, tr(STR_POKEMON_CANCEL));
            break;
          }
          pokemon::PokemonRecord record{};
          const pokemon::BattleRecordEntry entry =
              service_.readRecord(pending->recordId, record) == pokemon::ServiceStatus::Ok
                  ? service_.peekBattleMoves(record)
                  : pokemon::BattleRecordEntry{};
          const pokemon::MoveData* move = pokemon::moveData(entry.moves[index]);
          char value[16];
          snprintf(value, sizeof(value), "PP %u/%u", entry.pp[index],
                   move == nullptr ? 0 : pokemon::maxPpFor(move->pp, entry.ppUp[index]));
          row(local, move == nullptr ? "-" : move->name, value);
        } else
          row(local, tr(STR_OK));
        break;
      // Unreachable in practice: isListScreen() excludes Screen::Battle
      // (it draws its own 2-column grid via renderBattleMenu(), which has
      // its own copy of this same label logic), so buildRows() is never
      // called with screen_ == Battle. Kept only so this switch stays
      // exhaustive over Screen's enumerators.
      case Screen::Battle: {
        const bool isGym = gymChallengeIndex_ != 0;
        const char* label;
        if (index == 0) {
          label = tr(STR_POKEMON_FIGHT);
        } else if (!isGym && index == 1) {
          label = tr(STR_POKEMON_BALL);
        } else if (index == (isGym ? 1 : 2)) {
          label = tr(STR_POKEMON_BAG);
        } else if (index == (isGym ? 2 : 3)) {
          label = tr(STR_POKEMON_SWITCH);
        } else {
          label = tr(STR_POKEMON_RUN);
        }
        row(local, label);
        break;
      }
      // Unreachable in practice: isListScreen() excludes Screen::BattleMoves
      // (it draws its own 2-column grid via renderBattleMoveMenu(), which
      // has its own copy of this same move/PP text). Kept only so this
      // switch stays exhaustive over Screen's enumerators.
      case Screen::BattleMoves: {
        const uint8_t moveId = battlePlayer_.moves[index].moveId;
        const pokemon::MoveData* move = pokemon::moveData(moveId);
        char value[16];
        snprintf(value, sizeof(value), "PP %u/%u", battlePlayer_.moves[index].currentPp,
                 move == nullptr ? 0 : pokemon::maxPpFor(move->pp, battlePlayer_.ppUp[index]));
        row(local, move == nullptr ? "?" : move->name, value);
        break;
      }
      case Screen::BattleSwitch: {
        const int slot = usablePartySlotAt(static_cast<size_t>(index));
        if (slot < 0) break;
        // Name/level/gender and the HP strip are all drawn by
        // renderPartyRowHealth() (same as Party), so every line shares one left
        // edge and the name gets the row's full width instead of competing
        // with a same-line "Lv N" value. Register the row (empty label) so
        // touch/selection keep working.
        row(local, "");
        break;
      }
      case Screen::BattleBag: {
        const auto realItemCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isBattleUsableCategory));
        if (index >= realItemCount) {
          // Trailing synthetic rows for battle-boost items (X Attack, Guard
          // Spec., ...) - their counts live outside bagCounts, same as PP Up
          // in Screen::BagMedicine below.
          const uint8_t itemId =
              extraItemIdAt(snapshot_.state, static_cast<size_t>(index - realItemCount), isBattleUsableCategory);
          const pokemon::ItemData* item = pokemon::itemData(itemId);
          char value[16];
          snprintf(value, sizeof(value), "× %u", extraItemCountFor(snapshot_.state, itemId));
          rowWithDescription(local, itemId, item == nullptr ? "?" : item->name, value);
          break;
        }
        const uint8_t itemId =
            bagItemIdAt(static_cast<size_t>(index), snapshot_.state.bagCounts, isBattleUsableCategory);
        const pokemon::ItemData* item = pokemon::itemData(itemId);
        const auto bagIndex = static_cast<size_t>(itemId - pokemon::EVOLUTION_ITEM_COUNT - 1U);
        char value[16];
        snprintf(value, sizeof(value), "× %u",
                 bagIndex < snapshot_.state.bagCounts.size() ? snapshot_.state.bagCounts[bagIndex] : 0);
        rowWithDescription(local, itemId, item == nullptr ? "?" : item->name, value);
        break;
      }
      case Screen::BattleBalls: {
        const int slot =
            ownedSlotAt(static_cast<size_t>(index), std::span<const uint8_t>(snapshot_.state.bagCounts).first(4));
        if (slot < 0) break;
        const pokemon::ItemData* item =
            pokemon::itemData(static_cast<uint8_t>(pokemon::EVOLUTION_ITEM_COUNT + 1 + slot));
        char value[16];
        snprintf(value, sizeof(value), "× %u", snapshot_.state.bagCounts[slot]);
        rowWithDescription(local, static_cast<uint8_t>(pokemon::EVOLUTION_ITEM_COUNT + 1 + slot),
                           item == nullptr ? "?" : item->name, value);
        break;
      }
      case Screen::GymList: {
        const auto gymIndex = static_cast<uint8_t>(index + 1);
        const pokemon::GymData* gym = pokemon::gymData(gymIndex);
        // The trainer's name is the label on its own; "Elite Four"/"Champion"
        // goes in the subtitle slot (its own line under the name, spanning
        // the full row width) rather than being concatenated onto the label
        // - a single "Elite Four - Lorelei"-style string was long enough to
        // get clipped by the value slot ("Defeated"/"Locked") competing for
        // the same line. Matches the same subtitle pattern the PC Box list
        // already uses for its own "Lv N" line.
        row(local, gym == nullptr ? "?" : gym->leaderName);
        if (gymIndex > 8U) {
          snprintf(values_[local].data(), values_[local].size(), "%s",
                   gymIndex == pokemon::CHAMPION_GYM_INDEX ? tr(STR_POKEMON_CHAMPION) : tr(STR_POKEMON_ELITE_FOUR));
          rows_[local].subtitle = values_[local].data();
        }
        const pokemon::GymProgress progress = pokemon::gymProgressFor(snapshot_.state.battleProgress, gymIndex);
        if (progress == pokemon::GymProgress::Defeated) {
          rows_[local].value = tr(STR_POKEMON_GYM_DEFEATED);
        } else if (progress == pokemon::GymProgress::Locked) {
          rows_[local].value = tr(STR_POKEMON_GYM_LOCKED);
        }
        break;
      }
      case Screen::Badges:
      case Screen::HallOfFame:
      case Screen::Summary:
      case Screen::PokedexDetail:
      case Screen::Message:
        break;
    }
  }
}

void PokemonActivity::buildList(UiApp::ScreenType& screen) {
  buildRows();
  const auto& metrics = UITheme::getInstance().getMetrics();
  const bool artRows = screen_ == Screen::Party || screen_ == Screen::Move ||
                       screen_ == Screen::Pc || screen_ == Screen::BagEvolution || screen_ == Screen::ItemTarget ||
                       screen_ == Screen::Pokedex || screen_ == Screen::BattleSwitch || screen_ == Screen::BagBalls ||
                       screen_ == Screen::BagMedicine || screen_ == Screen::BagMachine ||
                       screen_ == Screen::BattleBag || screen_ == Screen::BattleBalls || screen_ == Screen::GymList;
  int top = listTop();
  rowHeight_ = rowHeightForScreen();
  // BattleBag and BattleBalls both use the regular full-height top-anchored
  // list, like the Bag outside battle, rather than overlaying the battle HUD
  // (renderFocused() correspondingly does not draw the HUD behind either).
  // Screen::Battle/BattleMoves never reach here - isListScreen() excludes
  // both (they draw their own 2-column button grids, see
  // renderBattleMenu()/renderBattleMoveMenu()) - a single-column list of up
  // to 4 moves used to need 4 stacked rows tall enough to push into the
  // battle log box above it; the 2-column grid halves that to 2 rows.
  const bool bottomAnchored = screen_ == Screen::Event;
  if (bottomAnchored) top = renderer.getScreenHeight() - metrics.buttonHintsHeight - rowCount_ * rowHeight_ - 8;
  listBounds_ = Rect{sideMargin(), top, renderer.getScreenWidth() - 2 * sideMargin(), rowCount_ * rowHeight_};
  // setContentMargin() insets from frame_.safeRect() (the screen already
  // shrunk by the device's top/bottom viewable margin), not from the raw
  // screen - see Screen::setContentMargin()/insetClamped() in FreeInkApp.h.
  // listBounds_ above is computed in raw-screen coordinates, so passing it
  // straight through double-applies the viewable margin (once here, once
  // inside safeRect()) and silently clips the last row. Subtract the same
  // margin back out here so the resulting content rect matches listBounds_
  // exactly.
  int viewableTop = 0, viewableRight = 0, viewableBottom = 0, viewableLeft = 0;
  renderer.getOrientedViewableTRBL(&viewableTop, &viewableRight, &viewableBottom, &viewableLeft);
  screen.setContentMargin(fui::Insets{
      static_cast<int16_t>(listBounds_.y - viewableTop), static_cast<int16_t>(sideMargin()),
      static_cast<int16_t>(renderer.getScreenHeight() - listBounds_.y - listBounds_.height - viewableBottom),
      static_cast<int16_t>(sideMargin())});
  fui::ListProps props;
  props.items = rows_.data();
  props.count = static_cast<uint16_t>(std::max(0, rowCount_));
  props.selectedIndex = static_cast<int16_t>(selected_ - pageStart());
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  props.rowHeight = static_cast<int16_t>(rowHeight_);
  props.rowGap = 0;
  // A Game Boy-style cursor keeps every choice on white paper. Grey dither
  // ghosts under FAST e-ink refreshes, while an inverted row hides SD-backed
  // black artwork. Only the spacing differs between text and artwork rows.
  const pokemon::PokemonListPresentation presentation = pokemon::pokemonListPresentation(artRows);
  // The item screens only draw a 32px icon (x 24-80 of the row), not the 80px
  // species art the shared artwork padding is sized for, and the list pads both
  // sides equally. At 112 the label got only ~240px on a 480px panel, which cut
  // names like "TM45 Thunder-Wave" (~252px); 88 clears the icon and gives ~288px.
  const bool itemIconRows = screen_ == Screen::BagEvolution || screen_ == Screen::BagBalls ||
                            screen_ == Screen::BagMedicine || screen_ == Screen::BagMachine ||
                            screen_ == Screen::BattleBag || screen_ == Screen::BattleBalls;
  // Scaled with the panel's density like the rows (A, the Plus only): the icons are too, so its 297 PPI rows hold art
  // of the same size on paper as the X4's.
  props.sidePadding = static_cast<int16_t>(itemIconRows ? A(std::min(presentation.sidePadding, 88))
                                                        : A(presentation.sidePadding));
  // The art (or icon) is on the leading side only: the trailing side keeps a text row's padding, so subtitles
  // ("No. 004 - Caught") and names get the width the art does not use.
  props.endPadding = static_cast<int16_t>(std::min(presentation.sidePadding, 16));
  // The list's rules are inset by the side padding (short on art rows); renderInkRowRules() draws full ones.
  props.separatorPaint = fui::Paint::solid(fui::Color::White);
  props.rowStyles = presentation.rowStyles;
  props.selectionMarker = fui::SelectionMarker::Triangle;
  props.markerInset = static_cast<int16_t>(presentation.markerInset);
  props.valueInset = 8;
  screen.list(props);
}

void PokemonActivity::buildUi(UiApp::ScreenType& screen) {
  if (isListScreen()) buildList(screen);
}

void PokemonActivity::renderFocused() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  if (screen_ == Screen::PokedexDetail) {
    int marginTop = 0, marginRight = 0, marginBottom = 0, marginLeft = 0;
    renderer.getOrientedViewableTRBL(&marginTop, &marginRight, &marginBottom, &marginLeft);
    const bool landscape = renderer.getScreenWidth() > renderer.getScreenHeight();
    // The card art fills the screen.
    char path[64]{};
    const int bottom =
        renderer.getScreenHeight() - marginBottom - (mappedInput.hasTouchHardware() ? 0 : metrics.buttonHintsHeight);
    // In portrait on touch readers the card starts below the back button drawn further down (it covered the card's
    // top edge on the Plus). A portrait card is limited by the width, so this moves it rather than shrinking it.
    int cardTop = marginTop;
    if (mappedInput.hasTouchHardware() && !landscape) {
      const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
      const Rect backIcon = TouchHeaderBackButton::layout(header).iconRect;
      cardTop = std::max(marginTop, backIcon.y + backIcon.height + 12);  // the backdrop's 6 px pad and border, a gap
    }
    const bool rendered =
        inkDrawBitmapFit(renderer, pokemon::pokemonPokedexArtPath(pokedexSpecies_, landscape, path, sizeof(path)),
                         marginLeft, cardTop, renderer.getScreenWidth() - marginLeft - marginRight, bottom - cardTop);
    if (!rendered) {
      pokemon::drawPokemonSpeciesArt(renderer, pokedexSpecies_, true,
                                     Rect{(renderer.getScreenWidth() - 120) / 2, marginTop + 80, 120, 90});
      centered(renderer, UI_12_FONT_ID, marginTop + 190, tr(STR_POKEMON_LOAD_ERROR), EpdFontFamily::BOLD);
    }
#if defined(SIMULATOR)
    else {
      LOG_INF("SMOKE", "Pokemon Pokedex detail card rendered");
    }
#endif
    // Touch-only devices (X4 Pro) have no physical Back button, so the
    // full-bleed card needs its own visible way out. loop() already checks
    // TouchHeaderBackButton::wasTapped() unconditionally every frame (its
    // hit-region doesn't depend on what's actually drawn), so this only
    // needs to draw *something* tappable there - reusing the exact same
    // header/icon rect keeps the drawn spot and the tappable spot from ever
    // drifting apart. A filled rounded backdrop keeps the chevron legible
    // over busy artwork instead of relying on the icon's own contrast.
    if (mappedInput.hasTouchHardware()) {
      const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
      const auto backLayout = TouchHeaderBackButton::layout(header);
      constexpr int pad = 6;
      const int backdropX = backLayout.iconRect.x - pad;
      const int backdropY = backLayout.iconRect.y - pad;
      const int backdropW = backLayout.iconRect.width + 2 * pad;
      const int backdropH = backLayout.iconRect.height + 2 * pad;
      renderer.fillRoundedRect(backdropX, backdropY, backdropW, backdropH, backdropH / 2, Color::White);
      renderer.drawRoundedRect(backdropX, backdropY, backdropW, backdropH, 2, backdropH / 2, true);
      const int iconX = backLayout.iconRect.x + (backLayout.iconRect.width - TouchHeaderBackButton::ICON_SIZE) / 2;
      const int iconY = backLayout.iconRect.y + (backLayout.iconRect.height - TouchHeaderBackButton::ICON_SIZE) / 2;
      // Draw via the same fui target/bitmap path TouchHeaderBackButton::draw()
      // uses (not the lower-level GfxRenderer::drawIcon(), which renders this
      // particular icon rotated 90 degrees for reasons not worth chasing here).
      auto target = makeUiTarget(renderer);
      target.bitmap(
          fui::Rect{static_cast<int16_t>(iconX), static_cast<int16_t>(iconY),
                    static_cast<int16_t>(TouchHeaderBackButton::ICON_SIZE),
                    static_cast<int16_t>(TouchHeaderBackButton::ICON_SIZE)},
          fui::bitmapFromIcon(icon_back_32), fui::BitmapMode::Center);
    }
    return;
  }
  const int contentTop = metrics.topPadding + TouchHeaderBackButton::height(metrics, mappedInput) + 14;
  if (screen_ == Screen::Message && showingReceived_) {
    renderReceivedItems(contentTop);
    return;
  }
  if (screen_ == Screen::Message) {
    // message_ is an arbitrary sentence (up to 96 chars, e.g. "None of your
    // Pokémon can battle right now!") - centered() alone only understands a
    // single already-embedded '\n', so a long line with none would just run
    // past the screen edge in portrait. Word-wrap it first.
    // Each '\n'-separated sentence (a win plus a fainted Pokemon, an item
    // left behind, ...) is wrapped on its own: wrappedText() does not break
    // at '\n', so two sentences used to be drawn over each other.
    const int maxWidth = renderer.getScreenWidth() - 48;
    int messageLineY = contentTop + 100;
    const char* paragraph = message_;
    while (paragraph != nullptr && *paragraph != '\0') {
      const char* end = std::strchr(paragraph, '\n');
      const std::string text = end == nullptr ? std::string(paragraph) : std::string(paragraph, end);
      for (const auto& line : renderer.wrappedText(UI_12_FONT_ID, text.c_str(), maxWidth, 6, EpdFontFamily::BOLD)) {
        centered(renderer, UI_12_FONT_ID, messageLineY, line.c_str(), EpdFontFamily::BOLD);
        messageLineY += std::max(28, renderer.getLineHeight(UI_12_FONT_ID));
      }
      paragraph = end == nullptr ? nullptr : end + 1;
    }
    return;
  }
  if (screen_ == Screen::Starter) {
    centered(renderer, UI_12_FONT_ID, contentTop + 18, tr(STR_POKEMON_CHOOSE_PARTNER), EpdFontFamily::BOLD);
    return;
  }
  if (screen_ == Screen::Gender) {
    centered(renderer, UI_12_FONT_ID, contentTop + 18, tr(STR_POKEMON_CHOOSE_GENDER), EpdFontFamily::BOLD);
    pokemon::drawPokemonSpeciesArt(renderer, starterSpecies_, true,
                                   Rect{(renderer.getScreenWidth() - heroW()) / 2, contentTop + 54, heroW(), heroH()});
    return;
  }
  if (screen_ == Screen::Pc && logicalCount() == 0) {
    centered(renderer, UI_12_FONT_ID, contentTop + 100, tr(STR_POKEMON_NO_STORED), EpdFontFamily::BOLD);
    return;
  }
  // Bag category screens: item rows now hide anything owned in count 0
  // (Stage 19 follow-up "declutter"), so a category can legitimately end up
  // empty (e.g. a fresh save with no Medicine yet) - same empty-state
  // pattern as Screen::Pc above, rather than rendering a blank list.
  if ((screen_ == Screen::BagEvolution || screen_ == Screen::BagMedicine || screen_ == Screen::BagBalls ||
       screen_ == Screen::BagMachine) &&
      logicalCount() == 0) {
    centered(renderer, UI_12_FONT_ID, contentTop + 100, tr(STR_POKEMON_BAG_EMPTY), EpdFontFamily::BOLD);
    return;
  }
  if (screen_ == Screen::NicknameQuestion || screen_ == Screen::ResetFirst || screen_ == Screen::ResetFinal ||
      screen_ == Screen::PcReleaseConfirm || screen_ == Screen::EvolveConfirm) {
    const char* prompt = screen_ == Screen::NicknameQuestion || screen_ == Screen::PcReleaseConfirm ||
                                 screen_ == Screen::EvolveConfirm
                             ? message_
                         : screen_ == Screen::ResetFirst                                            ? tr(STR_POKEMON_RESET_QUESTION)
                                                             : tr(STR_POKEMON_RESET_CONFIRM);
    centered(renderer, UI_12_FONT_ID, contentTop + 18, prompt, EpdFontFamily::BOLD);
    if (screen_ == Screen::NicknameQuestion) {
      // Under the prompt's two lines (taller than the 82 px on the Plus).
      const int artY = contentTop + std::max(82, 18 + 2 * renderer.getLineHeight(UI_12_FONT_ID) + 4);
      pokemon::drawPokemonSpeciesArt(renderer, nicknamePrompt_.speciesId, true,
                                     Rect{(renderer.getScreenWidth() - heroW()) / 2, artY, heroW(), heroH()});
    }
    return;
  }
  if (screen_ == Screen::Summary) {
    // focusedRecord_ is kept fresh by refreshSnapshot() after every mutation
    // (see its own doc comment, round 3 audit bug 2.2) - re-reading it from
    // SD again here on every single frame redraw was pure waste once that
    // fix landed (round 4 audit item 3.7).
    const pokemon::PokemonRecord& record = focusedRecord_;
    if (record.recordId == 0) {
      LOG_ERR("PokemonActivity", "Failed to load summary record %lu", static_cast<unsigned long>(focusedRecordId_));
      centered(renderer, UI_12_FONT_ID, contentTop + 100, tr(STR_POKEMON_LOAD_ERROR), EpdFontFamily::BOLD);
      return;
    }
    const pokemon::SpeciesData* species = pokemon::speciesData(record.speciesId);
    if (species == nullptr) {
      LOG_ERR("PokemonActivity", "Summary record %lu has invalid species %u",
              static_cast<unsigned long>(focusedRecordId_), record.speciesId);
      centered(renderer, UI_12_FONT_ID, contentTop + 100, tr(STR_POKEMON_LOAD_ERROR), EpdFontFamily::BOLD);
      return;
    }
    const bool landscape = renderer.getScreenWidth() > renderer.getScreenHeight();
    const int artX = landscape ? 28 : (renderer.getScreenWidth() - heroW()) / 2;
    const int artY = contentTop + 8;
    pokemon::drawPokemonSpeciesArt(renderer, record.speciesId, true, Rect{artX, artY, heroW(), heroH()});
    const int textX = landscape ? 58 + heroW() : 28;
    int y = landscape ? contentTop + 8 : artY + heroH() + 16;
    // Rows step 26 px on the X3/X4; on the Plus the fonts are taller than that, so a row is a line plus a gap.
    const bool plus = inkUiTheme().ppi >= 280;
    const int step = plus ? renderer.getLineHeight(UI_10_FONT_ID) + 4 : 26;
    const bool shiny = pokemon::isRecordShiny(record);
    char nameLine[48];
    snprintf(nameLine, sizeof(nameLine), "%s%s", speciesName(record.speciesId), shiny ? " ★" : "");
    renderer.drawText(UI_12_FONT_ID, textX, y, nameLine, true, EpdFontFamily::BOLD);
    y += plus ? renderer.getLineHeight(UI_12_FONT_ID) : 25;
    renderer.drawText(UI_10_FONT_ID, textX, y, record.nickname[0] == '\0' ? "" : record.nickname.data());
    y += plus ? step : 27;
    char line[96];
    snprintf(line, sizeof(line), "%s %03u    %s %u    %s", tr(STR_POKEMON_NUMBER_SHORT), record.speciesId,
             tr(STR_POKEMON_LEVEL), pokemon::levelForXp(record.totalXp), genderText(record.gender));
    renderer.drawText(UI_10_FONT_ID, textX, y, line);
    y += step;
    const int valueRight = renderer.getScreenWidth() - 28;
    const auto drawField = [this, textX, valueRight](const int fieldY, const char* label, const char* value) {
      renderer.drawText(UI_10_FONT_ID, textX, fieldY, label, true, EpdFontFamily::BOLD);
      const int width = renderer.getTextWidth(UI_10_FONT_ID, value);
      renderer.drawText(UI_10_FONT_ID, pokemon::pokemonRightAlignedX(valueRight, width), fieldY, value);
    };
    // ensureIvEv(), not peekIvEv() - a Pokemon's IV should be visible the
    // first time its own Summary is ever opened, not stay stuck at a
    // never-been-battled-yet 0 until its first real fight rolls one.
    const pokemon::IvEvEntry ivEv = service_.ensureIvEv(record.recordId, pokemon::isRecordShiny(record));
    {
      const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(record);
      const pokemon::BaseStats* baseStats = pokemon::baseStatsFor(record.speciesId);
      constexpr size_t hpIndex = static_cast<size_t>(pokemon::StatIndex::Hp);
      const uint16_t maxHp = baseStats == nullptr
                                ? 1
                                : pokemon::battleMaxHp(baseStats->hp, pokemon::levelForXp(record.totalXp),
                                                       ivEv.iv[hpIndex], ivEv.ev[hpIndex]);
      renderer.drawText(UI_10_FONT_ID, textX, y, tr(STR_POKEMON_STAT_HP), true, EpdFontFamily::BOLD);
      char hpText[16];
      snprintf(hpText, sizeof(hpText), "%u/%u", entry.currentHp, maxHp);
      const int hpTextW = renderer.getTextWidth(UI_10_FONT_ID, hpText);
      renderer.drawText(UI_10_FONT_ID, valueRight - hpTextW, y, hpText);
      const int barX = textX + renderer.getTextWidth(UI_10_FONT_ID, tr(STR_POKEMON_STAT_HP), EpdFontFamily::BOLD) + 8;
      const int barRight = valueRight - hpTextW - 10;
      const int barH = A(10);
      const int barY = y + (renderer.getLineHeight(UI_10_FONT_ID) - barH) / 2;  // on the text's centre
      if (barRight > barX) {
        renderer.drawRect(barX, barY, barRight - barX, barH, true);
        const int filled = maxHp == 0 ? 0 : (barRight - barX - 2) * std::min<uint16_t>(entry.currentHp, maxHp) / maxHp;
        if (filled > 0) renderer.fillRect(barX + 1, barY + 1, filled, barH - 2, true);
      }
    }
    y += step;
    char types[48]{};
    if (species->secondaryType == pokemon::PokemonType::None) {
      snprintf(types, sizeof(types), "%s", typeName(species->primaryType));
    } else {
      snprintf(types, sizeof(types), "%s / %s", typeName(species->primaryType), typeName(species->secondaryType));
    }
    drawField(y, tr(STR_POKEMON_TYPE), types);
    y += step;
    // One row per non-HP stat (HP already has its own bar above): the real
    // computed value this Pokemon is currently fighting with, plus the
    // IV/EV that produced it - answers "what are this Pokemon's stats
    // right now" directly rather than making the player do the math from
    // raw IV/EV numbers themselves.
    {
      const pokemon::BaseStats* baseStats = pokemon::baseStatsFor(record.speciesId);
      const uint8_t level = pokemon::levelForXp(record.totalXp);
      constexpr pokemon::StatKind kinds[] = {pokemon::StatKind::Attack, pokemon::StatKind::Defense,
                                             pokemon::StatKind::Special, pokemon::StatKind::Speed};
      constexpr size_t statIndices[] = {static_cast<size_t>(pokemon::StatIndex::Attack),
                                        static_cast<size_t>(pokemon::StatIndex::Defense),
                                        static_cast<size_t>(pokemon::StatIndex::Special),
                                        static_cast<size_t>(pokemon::StatIndex::Speed)};
      for (size_t row = 0; row < 4; ++row) {
        const size_t index = statIndices[row];
        const uint8_t base = baseStats == nullptr             ? 0
                             : kinds[row] == pokemon::StatKind::Attack  ? baseStats->attack
                             : kinds[row] == pokemon::StatKind::Defense ? baseStats->defense
                             : kinds[row] == pokemon::StatKind::Special ? baseStats->special
                                                                        : baseStats->speed;
        const uint16_t value = pokemon::battleWorkingStat(base, level, ivEv.iv[index], ivEv.ev[index]);
        char statValueText[32];
        snprintf(statValueText, sizeof(statValueText), "%u (IV%u EV%u)", value, ivEv.iv[index], ivEv.ev[index]);
        drawField(y, statKindName(kinds[row]), statValueText);
        y += step;
      }
    }
    const pokemon::LevelXpProgress progress = pokemon::levelXpProgress(record.totalXp);
    if (progress.required == 0) {
      snprintf(line, sizeof(line), "%s", tr(STR_POKEMON_MAX));
    } else {
      snprintf(line, sizeof(line), "%lu / %lu", static_cast<unsigned long>(progress.earned),
               static_cast<unsigned long>(progress.required));
    }
    drawField(y, tr(STR_POKEMON_EXP_POINTS), line);
    y += step;
    snprintf(line, sizeof(line), "%s %u", tr(STR_POKEMON_LEVEL), record.caughtLevel);
    drawField(y, tr(STR_POKEMON_MET), line);
    y += step;
    const auto evolutions = pokemon::evolutionsFor(record.speciesId);
    if (evolutions.empty()) {
      drawField(y, tr(STR_POKEMON_EVOLUTION), tr(STR_POKEMON_NO_EVOLUTION));
      y += step;
    } else {
      bool first = true;
      for (const pokemon::EvolutionRule& rule : evolutions) {
        if (rule.trigger == pokemon::EvolutionTrigger::Level) {
          snprintf(line, sizeof(line), tr(STR_POKEMON_EVOLVES_LEVEL), rule.minimumLevel,
                   speciesName(rule.targetSpeciesId));
        } else {
          snprintf(line, sizeof(line), tr(STR_POKEMON_EVOLVES_ITEM), itemName(rule.item),
                   speciesName(rule.targetSpeciesId));
        }
        if (first) {
          renderer.drawText(UI_10_FONT_ID, textX, y, tr(STR_POKEMON_EVOLUTION), true, EpdFontFamily::BOLD);
          first = false;
        }
        renderer.drawText(UI_10_FONT_ID,
                          pokemon::pokemonRightAlignedX(valueRight, renderer.getTextWidth(UI_10_FONT_ID, line)), y,
                          line);
        y += step;
      }
    }
    const bool prompts = (record.flags & pokemon::recordFlag(pokemon::RecordFlag::EvolutionPromptsDisabled)) == 0;
    drawField(y, tr(STR_POKEMON_EVOLUTION_PROMPTS_FIELD), prompts ? tr(STR_POKEMON_ON) : tr(STR_POKEMON_OFF));
    y += step;
    // 2 moves per line (not 1) - landscape's vertical budget is tight
    // enough already (see the roadmap's Stage 7 note) that a 4-line block
    // here would run past the button hints.
    const pokemon::BattleRecordEntry moves = service_.peekBattleMoves(record);
    const int moveColumnX = textX + (valueRight - textX) / 2 + 10;
    for (size_t slot = 0; slot < pokemon::BATTLE_MOVE_SLOTS; slot += 2) {
      char left[40] = "-";
      char right[40] = "-";
      if (moves.moves[slot] != 0) {
        const pokemon::MoveData* move = pokemon::moveData(moves.moves[slot]);
        snprintf(left, sizeof(left), "%s %u/%u", move == nullptr ? "?" : move->name, moves.pp[slot],
                 move == nullptr ? 0 : pokemon::maxPpFor(move->pp, moves.ppUp[slot]));
      }
      renderer.drawText(UI_10_FONT_ID, textX, y, left);
      if (moves.moves[slot + 1] != 0) {
        const pokemon::MoveData* move = pokemon::moveData(moves.moves[slot + 1]);
        snprintf(right, sizeof(right), "%s %u/%u", move == nullptr ? "?" : move->name, moves.pp[slot + 1],
                 move == nullptr ? 0 : pokemon::maxPpFor(move->pp, moves.ppUp[slot + 1]));
        renderer.drawText(UI_10_FONT_ID, moveColumnX, y, right);
      }
      y += step;
    }
    return;
  }
  if (screen_ == Screen::Menu) {
    renderMenuGrid();
    renderMenuPityBars();
    return;
  }
  if (screen_ == Screen::Bag) {
    renderBagGrid();
    return;
  }
  if (screen_ == Screen::Badges) {
    renderTrainerCard(contentTop);
    return;
  }
  if (screen_ == Screen::HallOfFame) {
    renderHallOfFame(contentTop);
    return;
  }
  if (screen_ == Screen::PcOrder) {
    renderPcOrderButtons();
    return;
  }
  if (screen_ == Screen::Battle || screen_ == Screen::BattleMoves) {
    renderBattleHud();
    if (screen_ == Screen::Battle) renderBattleMenu();
    if (screen_ == Screen::BattleMoves) renderBattleMoveMenu();
    return;
  }
  if (screen_ != Screen::Event) return;
  const pokemon::PendingEvent* active = pokemon::pendingEventFront(snapshot_.state);
  if (active == nullptr) return;
  const pokemon::PendingEvent& pending = *active;
  char line[96];
  // Laid out for ~220 PPI; the Plus (297 PPI) scales the art and gaps and uses its theme's larger fonts.
  const auto& inkT = inkTheme(renderer);
  const auto S = [&inkT](const int v) { return v * std::max(219, inkT.ppi) / 219; };
  const bool highPpi = inkT.ppi > 250;
  const int titleFont = highPpi ? inkT.cardTitle.id : UI_12_FONT_ID;
  const int bodyFont = highPpi ? inkT.body.id : UI_10_FONT_ID;
  // The art is pixel art at 120x90: on the Plus a box twice that, so it is drawn at x2, and the text moves down by
  // what the box grew.
  const int artW = highPpi ? 240 : S(120);
  const int artH = highPpi ? 180 : S(90);
  const int below = artH - S(90);
  if (pending.kind == pokemon::PendingEventKind::Encounter) {
    pokemon::drawPokemonSpeciesArt(renderer, pending.speciesId, true,
                                   Rect{(renderer.getScreenWidth() - artW) / 2, contentTop + S(8), artW, artH});
    snprintf(line, sizeof(line), tr(STR_POKEMON_WILD_APPEARED), speciesName(pending.speciesId));
    centered(renderer, titleFont, contentTop + S(112) + below, line, EpdFontFamily::BOLD);
    snprintf(line, sizeof(line), "%s %u    %s%s", tr(STR_POKEMON_LEVEL), pending.level, genderText(pending.gender),
             pending.isShiny ? " ★" : "");
    centered(renderer, bodyFont, contentTop + S(148) + below, line);
    // "Caught before" indicator - the real Poké Ball item icon (item id 7,
    // same sprite the Bag screen already shows for it) below the name/
    // level/gender text, shown only if this species is already in
    // caughtSpecies (Pokedex-owned), so the player can tell at a glance
    // whether this encounter would be a new catch or a duplicate.
    if (pokemon::isSpeciesMarked(snapshot_.state.caughtSpecies, pending.speciesId)) {
      const int ballSize = S(24);
      constexpr uint8_t pokeBallItemId = 7;
      pokemon::drawPokemonBagItemArt(renderer, pokeBallItemId,
                                     Rect{(renderer.getScreenWidth() - ballSize) / 2, contentTop + S(184) + below, ballSize,
                                          ballSize},
                                     false);
    }
  } else if (pending.kind == pokemon::PendingEventKind::Item) {
    pokemon::drawPokemonItemArt(renderer, pending.item, true,
                                Rect{(renderer.getScreenWidth() - artW) / 2, contentTop + S(8), artW, artH}, false);
    snprintf(line, sizeof(line), tr(STR_POKEMON_FOUND_ITEM), itemName(pending.item));
    centered(renderer, titleFont, contentTop + S(112) + below, line, EpdFontFamily::BOLD);
  } else if (pending.kind == pokemon::PendingEventKind::Trainer) {
    // The trainer's portrait (the Pokemon it sends out first when the art
    // pack predates the class portraits), then who wants to battle.
    pokemon::TrainerTeam team;
    if (!pokemon::buildTrainerTeam(pending.speciesId, pending.level, pending.recordId, team)) return;
    const int portraitSize = highPpi ? 2 * S(112) - S(24) : S(112);
    const uint8_t classId = static_cast<uint8_t>(pending.speciesId);
    if (!pokemon::drawPokemonTrainerClassArt(
            renderer, classId,
            Rect{(renderer.getScreenWidth() - portraitSize) / 2, contentTop + S(4), portraitSize, portraitSize}, false)) {
      pokemon::drawPokemonSpeciesArt(renderer, team.members[0].speciesId, true,
                                     Rect{(renderer.getScreenWidth() - artW) / 2, contentTop + S(15), artW, artH});
    }
    snprintf(line, sizeof(line), tr(STR_POKEMON_TRAINER_WANTS_TO_BATTLE), trainerClassName(classId));
    centered(renderer, titleFont, contentTop + S(132) + (portraitSize - S(112)), line, EpdFontFamily::BOLD);
    snprintf(line, sizeof(line), tr(STR_POKEMON_TRAINER_TEAM_INFO), pending.level, static_cast<unsigned>(team.count));
    centered(renderer, bodyFont, contentTop + S(168) + (portraitSize - S(112)), line);
  } else if (pending.kind == pokemon::PendingEventKind::Evolution) {
    pokemon::PokemonRecord record{};
    if (service_.readRecord(pending.recordId, record) != pokemon::ServiceStatus::Ok) return;
    pokemon::drawPokemonSpeciesArt(renderer, record.speciesId, true,
                                   Rect{(renderer.getScreenWidth() - artW) / 2, contentTop + S(8), artW, artH});
    snprintf(line, sizeof(line), tr(STR_POKEMON_EVOLVING), speciesName(record.speciesId));
    centered(renderer, titleFont, contentTop + S(112) + below, line, EpdFontFamily::BOLD);
  } else if (pending.kind == pokemon::PendingEventKind::MoveLearn) {
    pokemon::PokemonRecord record{};
    if (service_.readRecord(pending.recordId, record) != pokemon::ServiceStatus::Ok) return;
    pokemon::drawPokemonSpeciesArt(renderer, record.speciesId, true,
                                   Rect{(renderer.getScreenWidth() - artW) / 2, contentTop + S(8), artW, artH});
    const pokemon::MoveData* newMove = pokemon::moveData(pending.speciesId);
    snprintf(line, sizeof(line), tr(STR_POKEMON_WANTS_TO_LEARN),
             record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data(),
             newMove == nullptr ? "?" : newMove->name);
    centered(renderer, titleFont, contentTop + S(112) + below, line, EpdFontFamily::BOLD);
  }
}

// Top Y of the 2-column command/move grid, anchored to the bottom of the
// screen exactly like the generic list's own bottomAnchored math
// (buildList()) - just with ceil(count/2) rows instead of `count` rows,
// since two commands/moves share each physical row.
//
// Screen::BattleMoves always reserves the full 2 rows (BATTLE_MOVE_SLOTS)
// here rather than however many moves this particular Pokemon actually
// knows: the rest of the battle HUD (opponent/player boxes, the log box)
// sizes itself off this same top, so a Pokemon with only 1-2 moves would
// otherwise reflow - and visually shift - the whole HUD every time FIGHT is
// opened, instead of just showing fewer buttons in an otherwise fixed-size
// grid.
int PokemonActivity::battleMenuTop() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int count = screen_ == Screen::BattleMoves ? static_cast<int>(pokemon::BATTLE_MOVE_SLOTS) : logicalCount();
  const int rows = (count + BATTLE_MENU_COLUMNS - 1) / BATTLE_MENU_COLUMNS;
  return renderer.getScreenHeight() - metrics.buttonHintsHeight - rows * BATTLE_MENU_ROW_HEIGHT - 8;
}

// Shared by renderBattleMenu()/renderBattleMoveMenu() (what gets drawn) and
// loop()'s touch hit-test (what gets tapped) - computed once here so the two
// can never drift apart.
Rect PokemonActivity::battleGridCellRect(int index) const {
  const int width = renderer.getScreenWidth();
  const int margin = sideMargin();
  const int gap = S(8);
  const int buttonHeight = BATTLE_MENU_ROW_HEIGHT - S(8);
  const int buttonWidth = (width - 2 * margin - gap * (BATTLE_MENU_COLUMNS - 1)) / BATTLE_MENU_COLUMNS;
  const int menuTop = battleMenuTop();
  const int row = index / BATTLE_MENU_COLUMNS;
  const int column = index % BATTLE_MENU_COLUMNS;
  const int x = margin + column * (buttonWidth + gap);
  const int y = menuTop + row * BATTLE_MENU_ROW_HEIGHT;
  return Rect{x, y, buttonWidth, buttonHeight};
}

// Shared top anchor for every top-anchored 2-column button grid on this
// activity (Menu/Bag/Pc) - unlike the Battle grid (battleMenuTop()), which
// anchors to the bottom to leave room for the HUD above it, these screens
// have nothing above the grid, so it just starts at the normal list top.
int PokemonActivity::buttonGridTop() const { return listTop(); }

// Shared by every renderXxxGrid() (what gets drawn) and loop()'s touch
// hit-test (what gets tapped) - computed once here so the two can never
// drift apart, same reasoning as battleGridCellRect(). `index` is always
// relative to the current page (0-based within whatever is on screen right
// now) - Menu/Bag never paginate, so this is just the global index for
// them.
Rect PokemonActivity::buttonGridCellRect(int index, int columns) const {
  const int width = renderer.getScreenWidth();
  const int margin = sideMargin();
  const int gap = S(8);
  const int buttonHeight = MENU_GRID_ROW_HEIGHT - S(8);
  const int buttonWidth = (width - 2 * margin - gap * (columns - 1)) / columns;
  const int top = buttonGridTop();
  const int row = index / columns;
  const int column = index % columns;
  const int x = margin + column * (buttonWidth + gap);
  const int y = top + row * MENU_GRID_ROW_HEIGHT;
  return Rect{x, y, buttonWidth, buttonHeight};
}

// One button cell's chrome (filled when selected, outlined otherwise) plus a
// single centered bold label.
void PokemonActivity::drawGridButton(const Rect& cell, bool selected, const char* label) {
  // White, ink outline, corners of 1 mm; the selection is solid black (a cursor on button readers; on touch it is
  // the choice in force).
  const auto& t = inkUiTheme();
  if (selected) {
    renderer.fillRoundedRect(cell.x, cell.y, cell.width, cell.height, t.radius, Color::Black);
  } else {
    renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, t.border, t.radius, true);
  }
  // A long label ("Thẻ huấn luyện viên") takes the smaller face, in both states so it does not change size with the
  // cursor.
  const bool fits =
      ink::textWidth(renderer, ink::Font{t.body.id, EpdFontFamily::BOLD}, label) <= cell.width - t.pad;
  const ink::Font f{fits ? t.body.id : t.secondary.id, selected ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR};
  ink::textCentred(renderer, f, cell.x + t.pad / 2, cell.width - t.pad, cell.y + cell.height / 2, label, !selected);
}

// The top-level Pokemon menu (Party/Pokedex/PC Box/PC Sort/Bag/Gym Battle/
// Badges/Settings) as a 2-column button grid instead of the generic
// single-column list - same shape/style as renderBattleMenu(), just
// top-anchored (buttonGridTop() == listTop()) since there's no HUD above it
// to leave room for. Bypasses buildList() entirely (see isListScreen());
// loop() has a matching grid-aware navigation branch.
void PokemonActivity::renderMenuGrid() {
  const int count = logicalCount();
  if (count <= 0) return;
  for (int index = 0; index < count; ++index) {
    const char* label = index == 0   ? tr(STR_POKEMON_PARTY)
                        : index == 1 ? tr(STR_POKEDEX)
                        : index == 2 ? tr(STR_POKEMON_PC_BOX)
                        : index == 3 ? tr(STR_POKEMON_PC_SORT)
                        : index == 4 ? tr(STR_POKEMON_BAG)
                        : index == 5 ? tr(STR_POKEMON_GYM_BATTLE)
                        : index == 6 ? tr(STR_POKEMON_TRAINER_CARD)
                                     : tr(STR_POKEMON_SETTINGS);
    drawGridButton(buttonGridCellRect(index), index == selected_, label);
  }
}

// Compact "how close to a guaranteed drop" readout, drawn directly below the
// Menu grid as a small block CENTERED horizontally on the screen (not
// stretched edge to edge - a full-width bar read as sprawling/cluttered in
// practice). Reuses PokemonState's own pity counters - encounterMisses/
// ballMisses/medicineMisses/machineMisses/itemMisses - and their public
// thresholds (PokemonGame.h), so a player can see how close they are to a
// guaranteed wild encounter/Ball/Medicine/TM-HM/evolution-stone drop instead
// of that progress being invisible engine-only state. The Fight row is the
// road-trainer roll's own pity counter (trainerMisses, see rollRoadTrainer()).
// The "items received" summary (showReceivedItems()): one "Name x count" line
// per item, in item-id order, as many as fit, then "+N more".
void PokemonActivity::renderReceivedItems(const int contentTop) {
  // The Plus's theme fonts (fixed UI_10/UI_12 were tiny at 297 PPI); the other readers keep UI_12/UI_10.
  const auto& t = inkTheme(renderer);
  const bool highPpi = t.ppi > 250;
  const int titleFont = highPpi ? t.cardTitle.id : UI_12_FONT_ID;
  const int bodyFont = highPpi ? t.body.id : UI_10_FONT_ID;
  centered(renderer, titleFont, contentTop + 8, tr(STR_POKEMON_ITEMS_RECEIVED), EpdFontFamily::BOLD);
  const int lineHeight = renderer.getLineHeight(bodyFont) + t.gap / 2;
  int y = contentTop + 8 + renderer.getLineHeight(titleFont) + t.gap;
  const int bottom = choiceCellRect(0).y - 8;  // above the OK button
  size_t remaining = 0;
  for (const uint8_t count : receivedSummary_) remaining += count != 0 ? 1 : 0;
  char line[96];
  for (size_t index = 0; index < receivedSummary_.size(); ++index) {
    if (receivedSummary_[index] == 0) continue;
    if (y + lineHeight > bottom && remaining > 1) {
      snprintf(line, sizeof(line), tr(STR_POKEMON_ITEMS_MORE), static_cast<unsigned>(remaining));
      centered(renderer, bodyFont, y, line);
      break;
    }
    const auto itemId = static_cast<pokemon::EvolutionItem>(index + 1U);
    snprintf(line, sizeof(line), "%s ×%u", itemName(itemId), static_cast<unsigned>(receivedSummary_[index]));
    centered(renderer, bodyFont, y, line);
    y += lineHeight;
    --remaining;
  }
}

void PokemonActivity::renderMenuPityBars() {
  if (snapshot_.partyCount == 0) return;

  struct PityRow {
    const char* label;
    uint8_t misses;
    uint8_t threshold;
  };
  const std::array<PityRow, 6> rows{{
      {tr(STR_POKEMON_ENCOUNTER), snapshot_.state.encounterMisses, pokemon::ENCOUNTER_MISSES_BEFORE_GUARANTEE},
      {tr(STR_POKEMON_FIGHT), snapshot_.state.trainerMisses, pokemon::TRAINER_MISSES_BEFORE_GUARANTEE},
      {tr(STR_POKEMON_BAG_BALLS), snapshot_.state.ballMisses, pokemon::BALL_MISSES_BEFORE_GUARANTEE},
      {tr(STR_POKEMON_BAG_MEDICINE), snapshot_.state.medicineMisses, pokemon::ITEM_TRACK_MISSES_BEFORE_GUARANTEE},
      {tr(STR_POKEMON_BAG_MACHINES), snapshot_.state.machineMisses, pokemon::ITEM_TRACK_MISSES_BEFORE_GUARANTEE},
      // A save from before the 2026-10 pace changes may hold up to 19 misses.
      {tr(STR_POKEMON_BAG_EVOLUTION),
       std::min<uint8_t>(snapshot_.state.itemMisses, pokemon::HOURLY_ITEM_MISSES_BEFORE_GUARANTEE),
       pokemon::HOURLY_ITEM_MISSES_BEFORE_GUARANTEE},
  }};
  const int rowCount = static_cast<int>(rows.size());

  const int gridRows = (logicalCount() + MENU_GRID_COLUMNS - 1) / MENU_GRID_COLUMNS;
  // buttonGridCellRect() only ever fills MENU_GRID_ROW_HEIGHT - 8 of each
  // row's height (see drawGridButton()) - the true bottom of the last drawn
  // button is 8px higher than a naive rows*MENU_GRID_ROW_HEIGHT would say.
  const int gridBottom = buttonGridTop() + gridRows * MENU_GRID_ROW_HEIGHT - 8;

  constexpr int rowHeight = 18;
  constexpr int barHeight = 8;
  constexpr int colGap = 8;  // label-to-bar and bar-to-fraction gap
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const int titleGap = lineHeight;  // one blank line between the title and the first row
  const int rowGap = lineHeight;    // one blank line between every pair of rows

  // Every column is sized to its own content (not a guessed width), and the
  // whole block - label column + bar + fraction column - is then centered
  // on the screen as one unit, so labels/bars/fractions all line up with
  // each other AND the block itself sits centered, not pinned to the left
  // margin or stretched to the right edge.
  int labelWidth = 0;
  for (const PityRow& row : rows) {
    labelWidth = std::max(labelWidth, renderer.getTextWidth(UI_10_FONT_ID, row.label));
  }
  const int fracWidth = renderer.getTextWidth(UI_10_FONT_ID, "00/00");
  constexpr int barWidth = 180;  // fixed, not screen-width-dependent - see round7 feedback

  const int blockWidth = labelWidth + colGap + barWidth + colGap + fracWidth;
  const int blockLeft = std::max(8, (renderer.getScreenWidth() - blockWidth) / 2);
  const int labelX = blockLeft;
  const int trackX = labelX + labelWidth + colGap;
  const int fracX = trackX + barWidth + colGap;

  const auto& metrics = UITheme::getInstance().getMetrics();
  int viewableTop = 0;
  int viewableRight = 0;
  int viewableBottom = 0;
  int viewableLeft = 0;
  renderer.getOrientedViewableTRBL(&viewableTop, &viewableRight, &viewableBottom, &viewableLeft);
  const int screenBottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - viewableBottom - 8;

  // Center the whole block (title + rows) vertically within whatever space
  // is actually left below the grid, instead of pinning it to the grid's
  // bottom edge - leaves an even gap above and below on a typical screen,
  // rather than everything huddled right under the last button row.
  const int blockHeight = lineHeight + titleGap + rowCount * rowHeight + (rowCount - 1) * rowGap;
  const int leftoverSpace = screenBottom - gridBottom;
  // Not enough room (a very short/rotated viewport) - skip entirely rather
  // than overlapping the grid or drawing off the bottom edge.
  if (blockHeight > leftoverSpace) return;
  const int titleY = gridBottom + (leftoverSpace - blockHeight) / 2;

  centered(renderer, UI_10_FONT_ID, titleY, tr(STR_POKEMON_COMING_UP), EpdFontFamily::BOLD);
  const int barsTop = titleY + lineHeight + titleGap;

  for (int index = 0; index < rowCount; ++index) {
    const PityRow& row = rows[static_cast<size_t>(index)];
    const int y = barsTop + index * (rowHeight + rowGap);
    const int textY = y + std::max(0, (rowHeight - lineHeight) / 2);
    renderer.drawText(UI_10_FONT_ID, labelX, textY, row.label);

    const int barY = textY + (lineHeight - barHeight) / 2;  // on the text's centre
    renderer.drawRect(trackX, barY, barWidth, barHeight, true);
    const uint8_t misses = std::min(row.misses, row.threshold);
    const int filled = row.threshold == 0 ? 0 : (barWidth - 2) * misses / row.threshold;
    if (filled > 0) renderer.fillRect(trackX + 1, barY + 1, filled, barHeight - 2, true);

    char frac[16];
    snprintf(frac, sizeof(frac), "%u/%u", misses, row.threshold);
    renderer.drawText(UI_10_FONT_ID, fracX, textY, frac);
  }
}

// Shared by renderTrainerCard()/renderHallOfFame() (what gets drawn) and
// loop()'s touch hit-test for the Champion cell (what gets tapped), same
// reasoning as battleGridCellRect()/buttonGridCellRect() - the two never
// drift apart. Both screens share the same header shape (a bold title line,
// then a 10pt line, then the grid), so the grid's top anchor is computed
// identically; they differ only in tile count/columns/height cap (the
// Trainer Card's 13 icon-only badge/trainer tiles vs. Hall of Fame's 6
// sprite+text party tiles, comfortably taller).
int PokemonActivity::trainerCardCells(pokemon::PokemonUiRect* cells, const int capacity,
                                      const bool hallOfFame) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int contentTop = metrics.topPadding + TouchHeaderBackButton::height(metrics, mappedInput) + 14;
  const int subtitleY = contentTop + renderer.getLineHeight(UI_12_FONT_ID) + 8;
  int viewableTop = 0;
  int viewableRight = 0;
  int viewableBottom = 0;
  int viewableLeft = 0;
  renderer.getOrientedViewableTRBL(&viewableTop, &viewableRight, &viewableBottom, &viewableLeft);
  const int gridTop = subtitleY + renderer.getLineHeight(UI_10_FONT_ID) + 20;
  const int gridBottom = renderer.getScreenHeight() - metrics.buttonHintsHeight - viewableBottom - 8;
  constexpr int HALL_OF_FAME_TILE_HEIGHT = 150;  // room for a 90px sprite plus two lines of text, unlike a bare icon
  // The screen's margin on each side, as the header and the lists use (a fixed 16 px left the grid ~10 px wider).
  const int side = std::max(inkUiTheme().margin, std::max(viewableLeft, viewableRight));
  return hallOfFame ? pokemon::pokemonTrainerCardGrid(cells, capacity, renderer.getScreenWidth(), gridTop, gridBottom,
                                                      static_cast<int>(pokemon::PARTY_SIZE), 2,
                                                      HALL_OF_FAME_TILE_HEIGHT, side)
                    : pokemon::pokemonTrainerCardGrid(cells, capacity, renderer.getScreenWidth(), gridTop, gridBottom,
                                                      pokemon::GYM_COUNT, 2, A(72), side);
}

// Trainer Card (replaces the old Badges list): total reading time, one Pokedex
// stats line, then a 2-column icon-only grid of the 8 gym badges followed by the
// Elite Four and the Champion (13 tiles, GYM_COUNT). Earned tiles show their
// art (badge icon for gyms, trainer sprite for Elite Four/Champion - those have
// no badge art); locked ones show "?". If the art file is missing from the SD
// card the tile falls back to the badge/leader name instead. Display-only, so
// it bypasses buildList() (see isListScreen()) and needs no input handling
// beyond the generic Back.
void PokemonActivity::renderTrainerCard(const int contentTop) {
  constexpr uint8_t GYM_BADGE_COUNT = 8;  // gyms 1-8 have badge art; 9-13 use trainer sprites
  constexpr uint16_t POKEDEX_STAR_CAUGHT = 150;  // Mew becomes available here

  const uint32_t minutes = snapshot_.state.lifetimeMinutes;
  char line[96];
  snprintf(line, sizeof(line), tr(STR_POKEMON_TRAINER_READING), static_cast<unsigned long>(minutes / 60U),
           static_cast<unsigned long>(minutes % 60U));
  centered(renderer, UI_12_FONT_ID, contentTop, line, EpdFontFamily::BOLD);

  const unsigned seen = pokemon::countMarkedSpecies(snapshot_.state.seenSpecies);
  const unsigned caught = pokemon::countMarkedSpecies(snapshot_.state.caughtSpecies);
  const unsigned percent = caught * 100U / pokemon::KANTO_SPECIES_COUNT;
  const int pokedexLen = snprintf(line, sizeof(line), tr(STR_POKEMON_TRAINER_POKEDEX), seen, caught, percent);
  if (caught >= POKEDEX_STAR_CAUGHT && pokedexLen > 0 && static_cast<size_t>(pokedexLen) + 4 < sizeof(line)) {
    snprintf(line + pokedexLen, sizeof(line) - static_cast<size_t>(pokedexLen), " ★");
  }
  const int pokedexY = contentTop + renderer.getLineHeight(UI_12_FONT_ID) + 8;
  centered(renderer, UI_10_FONT_ID, pokedexY, line);

  pokemon::PokemonUiRect cells[pokemon::GYM_COUNT]{};
  const int cellCount = trainerCardCells(cells, pokemon::GYM_COUNT, /*hallOfFame=*/false);
  const bool hallOfFameReady = service_.peekHallOfFame().cleared;
  for (int i = 0; i < cellCount; ++i) {
    const auto gymIndex = static_cast<uint8_t>(i + 1);
    const pokemon::PokemonUiRect& cell = cells[i];
    renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, B(1), R(0), true);

    const bool earned =
        pokemon::gymProgressFor(snapshot_.state.battleProgress, gymIndex) == pokemon::GymProgress::Defeated;
    if (!earned) {
      const int markWidth = renderer.getTextWidth(UI_12_FONT_ID, "?", EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, cell.x + pokemon::pokemonCenteredOffset(cell.width, markWidth),
                        cell.y + pokemon::pokemonCenteredOffset(cell.height, renderer.getLineHeight(UI_12_FONT_ID)),
                        "?", true, EpdFontFamily::BOLD);
      continue;
    }
    // The badge or leader fills its tile (whole-factor scale, crisp).
    char path[64]{};
    const char* artPath = gymIndex <= GYM_BADGE_COUNT ? pokemon::pokemonBadgeArtPath(gymIndex, path, sizeof(path))
                                                      : pokemon::pokemonTrainerArtPath(gymIndex, path, sizeof(path));
    const int box = std::min(cell.width, cell.height) - 2 * inkUiTheme().pad;
    const bool drawn =
        inkDrawPixelArt(renderer, artPath, cell.x + (cell.width - box) / 2, cell.y + (cell.height - box) / 2, box, box);
    // The Champion tile doubles as the Hall of Fame entry point once it's
    // been captured - a thin frame around its art/fallback is the only extra
    // affordance a touch-only device gets (there is no per-cell selection
    // state on this display-only screen for a highlight to move onto -
    // Confirm on a button device just opens it directly, see activate()).
    if (gymIndex == pokemon::CHAMPION_GYM_INDEX && hallOfFameReady) {
      renderer.drawRoundedRect(cell.x + 3, cell.y + 3, cell.width - 6, cell.height - 6, B(1), R(0), true);
    }
    if (drawn) continue;
    const pokemon::GymData* gym = pokemon::gymData(gymIndex);
    const char* name = gym == nullptr ? "?" : (gymIndex <= GYM_BADGE_COUNT ? gym->badgeName : gym->leaderName);
    const std::string fitted = renderer.truncatedText(UI_10_FONT_ID, name, cell.width - 12);
    const int nameWidth = renderer.getTextWidth(UI_10_FONT_ID, fitted.c_str());
    renderer.drawText(UI_10_FONT_ID, cell.x + pokemon::pokemonCenteredOffset(cell.width, nameWidth),
                      cell.y + pokemon::pokemonCenteredOffset(cell.height, renderer.getLineHeight(UI_10_FONT_ID)),
                      fitted.c_str());
  }
}

// Hall of Fame: the one-time snapshot of the party that beat the Champion
// (PokemonService::captureHallOfFame()), reachable from the Trainer Card's
// Champion tile once it exists. A 2x3 grid (trainerCardCells(), sized for a
// hero sprite plus two lines of text unlike the Trainer Card's bare icons) -
// one cell per party slot at the moment of that win; a party of fewer than
// PARTY_SIZE simply leaves the remaining cells blank (speciesId 0). Display-
// only, so it bypasses buildList() (see isListScreen()) and needs no input
// handling beyond the generic Back (see goBack()'s Screen::HallOfFame case).
void PokemonActivity::renderHallOfFame(const int contentTop) {
  const pokemon::HallOfFameState hallOfFame = service_.peekHallOfFame();
  const uint32_t minutes = hallOfFame.lifetimeMinutesAtClear;
  char line[96];
  snprintf(line, sizeof(line), tr(STR_POKEMON_HOF_CLEARED_AFTER), static_cast<unsigned long>(minutes / 60U),
           static_cast<unsigned long>(minutes % 60U));
  centered(renderer, UI_12_FONT_ID, contentTop, line, EpdFontFamily::BOLD);

  pokemon::PokemonUiRect cells[pokemon::PARTY_SIZE]{};
  const int cellCount = trainerCardCells(cells, pokemon::PARTY_SIZE, /*hallOfFame=*/true);
  constexpr int spriteWidth = 120;
  constexpr int spriteHeight = 90;
  for (int i = 0; i < cellCount; ++i) {
    const pokemon::PokemonUiRect& cell = cells[i];
    const pokemon::HallOfFameMember& member = hallOfFame.members[i];
    renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, B(1), R(0), true);
    if (member.speciesId == 0) continue;  // party had fewer than PARTY_SIZE members at the time

    const Rect sprite{cell.x + pokemon::pokemonCenteredOffset(cell.width, spriteWidth), cell.y + 4, spriteWidth,
                      spriteHeight};
    const bool drawn = pokemon::drawPokemonSpeciesArt(renderer, member.speciesId, true, sprite, false);
    const char* name = member.nickname[0] != '\0' ? member.nickname.data() : speciesName(member.speciesId);
    // No sprite drawn (art missing on the SD card) - just the name, centered
    // in the whole cell like the Trainer Card's own name fallback; a level/
    // gender/shiny second line would have nothing to visually anchor to.
    const int textTop = drawn ? sprite.y + sprite.height + 4
                              : cell.y + pokemon::pokemonCenteredOffset(cell.height, renderer.getLineHeight(UI_10_FONT_ID));

    const std::string fittedName = renderer.truncatedText(UI_10_FONT_ID, name, cell.width - 12);
    const int nameWidth = renderer.getTextWidth(UI_10_FONT_ID, fittedName.c_str());
    renderer.drawText(UI_10_FONT_ID, cell.x + pokemon::pokemonCenteredOffset(cell.width, nameWidth), textTop,
                      fittedName.c_str(), true, EpdFontFamily::BOLD);
    if (!drawn) continue;  // no room/reason for a second line under a name-only fallback

    char suffix[8];
    genderShinySuffix(suffix, sizeof(suffix), member.gender, member.shiny);
    char levelLine[32];
    snprintf(levelLine, sizeof(levelLine), suffix[0] != '\0' ? "%s %u  %s" : "%s %u", tr(STR_POKEMON_LEVEL),
             member.level, suffix);
    const int levelWidth = renderer.getTextWidth(UI_10_FONT_ID, levelLine);
    renderer.drawText(UI_10_FONT_ID, cell.x + pokemon::pokemonCenteredOffset(cell.width, levelWidth),
                      textTop + renderer.getLineHeight(UI_10_FONT_ID) + 2, levelLine);
  }
}

// Bag's category picker (Evolution/Medicine/Balls/Machine) as the same
// 2-column button grid style, matching the user's follow-up request after
// the Menu grid landed. Always exactly 4 entries, one page - no pagination
// needed. Bypasses buildList() entirely (see isListScreen()); loop() has a
// matching grid-aware navigation branch.
void PokemonActivity::renderBagGrid() {
  const int count = logicalCount();
  if (count <= 0) return;
  for (int index = 0; index < count; ++index) {
    const char* label = index == 0   ? tr(STR_POKEMON_BAG_EVOLUTION)
                        : index == 1 ? tr(STR_POKEMON_BAG_MEDICINE)
                        : index == 2 ? tr(STR_POKEMON_BAG_BALLS)
                                     : tr(STR_POKEMON_BAG_MACHINES);
    drawGridButton(buttonGridCellRect(index), index == selected_, label);
  }
}

// PC Box's sort picker (Catch Date/Number/Alphabetical) as the same button
// style, but a single column - only 3 entries, and full-width buttons read
// better than a 2-column grid for this short a list. Bypasses buildList()
// entirely (see isListScreen()); loop() has a matching navigation branch.
void PokemonActivity::renderPcOrderButtons() {
  const int count = logicalCount();
  if (count <= 0) return;
  for (int index = 0; index < count; ++index) {
    const char* label = index == 0   ? tr(STR_POKEMON_CATCH_DATE)
                        : index == 1 ? tr(STR_POKEMON_NUMBER)
                                     : tr(STR_POKEMON_ALPHABETICAL);
    drawGridButton(buttonGridCellRect(index, 1), index == selected_, label);
  }
}

// Screen::Battle's FIGHT/BALL/BAG/SWITCH/RUN menu as a 2-column button grid
// instead of the generic single-column list - halves the vertical space the
// menu needs (5 commands for a wild encounter used to mean 5 stacked rows,
// which pushed into the battle HUD above it). Bypasses buildList() entirely
// (see isListScreen()); loop() has a matching grid-aware navigation branch.
void PokemonActivity::renderBattleMenu() {
  const int count = logicalCount();
  if (count <= 0) return;
  const bool isGym = gymChallengeIndex_ != 0;

  for (int index = 0; index < count; ++index) {
    const Rect cell = battleGridCellRect(index);
    const int x = cell.x;
    const int y = cell.y;
    const int buttonWidth = cell.width;
    const int buttonHeight = cell.height;

    const char* label;
    if (index == 0) {
      label = tr(STR_POKEMON_FIGHT);
    } else if (!isGym && index == 1) {
      label = tr(STR_POKEMON_BALL);
    } else if (index == (isGym ? 1 : 2)) {
      label = tr(STR_POKEMON_BAG);
    } else if (index == (isGym ? 2 : 3)) {
      label = tr(STR_POKEMON_SWITCH);
    } else {
      label = tr(STR_POKEMON_RUN);
    }

    const bool selected = index == selected_;
    if (selected) {
      renderer.fillRoundedRect(x, y, buttonWidth, buttonHeight, 6, Color::Black);
    } else {
      renderer.drawRoundedRect(x, y, buttonWidth, buttonHeight, 2, 6, true);
    }
    const int textWidth = renderer.getTextWidth(UI_12_FONT_ID, label, EpdFontFamily::BOLD);
    const int textX = x + std::max(0, (buttonWidth - textWidth) / 2);
    const int textY = y + std::max(0, (buttonHeight - renderer.getLineHeight(UI_12_FONT_ID)) / 2);
    renderer.drawText(UI_12_FONT_ID, textX, textY, label, !selected, EpdFontFamily::BOLD);
  }
}

// Screen::BattleMoves' up-to-4 moves as the same 2-column button grid shape
// as renderBattleMenu() (reuses battleMenuTop() - logicalCount() already
// returns battlePlayerMoveCount() when this screen is active, so the "N
// items, 2-column grid" math is identical). A single-column list of 4 moves
// used to need 4 stacked rows tall enough to push up into the still-visible
// battle log box; 2 columns halves that to 2 rows. Name and PP share one
// row, vertically centered in the button (a stacked two-line layout pushed
// PP past the button's bottom edge) - name in bold on the left (truncated to
// leave room for PP, so long names like Solar Beam/Sky Attack never collide
// with it), PP in the plain (non-bold) weight on the right so it reads as
// secondary - there's no smaller font available on this device to shrink it
// further (only UI_10_FONT_ID/UI_12_FONT_ID exist).
namespace {
// Damage multiplier label against the current opponent, e.g. "×2", "×½", "×0" -
// nullptr when neutral (nothing worth a glance). Fixed-damage moves (Seismic
// Toss, Dragon Rage...) ignore the multiplier except for immunity, and status
// moves show nothing.
const char* effectivenessLabel(const pokemon::MoveData& move, const pokemon::BattleCombatant& target) {
  if (move.category == pokemon::MoveCategory::Status) return nullptr;
  pokemon::PokemonType primary = target.conversionType1;
  pokemon::PokemonType secondary = target.conversionType2;
  if (primary == pokemon::PokemonType::None) {
    const pokemon::SpeciesData* species = pokemon::speciesData(target.speciesId);
    if (species == nullptr) return nullptr;
    primary = species->primaryType;
    secondary = species->secondaryType;
  }
  const uint16_t percent = pokemon::typeEffectivenessPercent(move.type, primary, secondary);
  if (percent == 0) return "×0";
  if (move.power == 0) return nullptr;
  switch (percent) {
    case 400:
      return "×4";
    case 200:
      return "×2";
    case 50:
      return "×½";
    case 25:
      return "×¼";
    default:
      return nullptr;
  }
}
}  // namespace

namespace {
// One move as a two-line button body: name + PP, then type · power (or just
// the type for a status move) with `effectiveness` (may be null) on the right.
// The caller has already drawn the button chrome; `black` is the text colour.
void drawMoveButtonContent(GfxRenderer& renderer, const Rect& cell, const bool black, const pokemon::MoveData* move,
                           const char* ppText, const char* effectiveness) {
  constexpr int textPad = 10;
  constexpr int nameToPpGap = 8;
  constexpr int lineGap = 2;
  const int ppWidth = renderer.getTextWidth(UI_10_FONT_ID, ppText);
  const int nameMaxWidth = std::max(0, cell.width - 2 * textPad - nameToPpGap - ppWidth);
  const char* fullName = move == nullptr ? "-" : move->name;
  // A long move name ("Thunder-Shock" in a half-width tile) drops to the small font before it is cut.
  const int nameFont = renderer.getTextWidth(UI_10_FONT_ID, fullName, EpdFontFamily::BOLD) > nameMaxWidth
                           ? SMALL_FONT_ID
                           : UI_10_FONT_ID;
  const std::string name = renderer.truncatedText(nameFont, fullName, nameMaxWidth, EpdFontFamily::BOLD);
  const int line1Height = renderer.getLineHeight(UI_10_FONT_ID);
  const int line2Height = renderer.getLineHeight(SMALL_FONT_ID);
  const int line1Y = cell.y + std::max(0, (cell.height - line1Height - lineGap - line2Height) / 2);
  const int line2Y = line1Y + line1Height + lineGap;
  const int nameY = line1Y + (line1Height - renderer.getLineHeight(nameFont)) / 2;
  renderer.drawText(nameFont, cell.x + textPad, nameY, name.c_str(), black, EpdFontFamily::BOLD);
  renderer.drawText(UI_10_FONT_ID, cell.x + cell.width - textPad - ppWidth, line1Y, ppText, black);
  if (move == nullptr) return;

  const int effectivenessWidth =
      effectiveness == nullptr ? 0 : renderer.getTextWidth(SMALL_FONT_ID, effectiveness, EpdFontFamily::BOLD);
  char detail[48];
  if (move->category == pokemon::MoveCategory::Status || move->power == 0) {
    snprintf(detail, sizeof(detail), "%s", typeName(move->type));
  } else {
    snprintf(detail, sizeof(detail), "%s · %u", typeName(move->type), move->power);
  }
  const int detailMaxWidth =
      std::max(0, cell.width - 2 * textPad - (effectivenessWidth > 0 ? effectivenessWidth + nameToPpGap : 0));
  const std::string detailText = renderer.truncatedText(SMALL_FONT_ID, detail, detailMaxWidth);
  renderer.drawText(SMALL_FONT_ID, cell.x + textPad, line2Y, detailText.c_str(), black);
  if (effectiveness != nullptr) {
    renderer.drawText(SMALL_FONT_ID, cell.x + cell.width - textPad - effectivenessWidth, line2Y, effectiveness, black,
                      EpdFontFamily::BOLD);
  }
}

// A plain one-label button body: UI_12 bold, dropping to UI_10 and then
// truncating when a translated label is too long for the cell.
void drawButtonLabel(GfxRenderer& renderer, const Rect& cell, const bool black, const char* label) {
  constexpr int textPad = 10;
  const int maxWidth = std::max(0, cell.width - 2 * textPad);
  int font = UI_12_FONT_ID;
  std::string text = label == nullptr ? "" : label;
  if (renderer.getTextWidth(font, text.c_str(), EpdFontFamily::BOLD) > maxWidth) {
    font = UI_10_FONT_ID;
    text = renderer.truncatedText(font, text.c_str(), maxWidth, EpdFontFamily::BOLD);
  }
  const int textWidth = renderer.getTextWidth(font, text.c_str(), EpdFontFamily::BOLD);
  const int textX = cell.x + std::max(0, (cell.width - textWidth) / 2);
  const int textY = cell.y + std::max(0, (cell.height - renderer.getLineHeight(font)) / 2);
  renderer.drawText(font, textX, textY, text.c_str(), black, EpdFontFamily::BOLD);
}
}  // namespace

void PokemonActivity::renderBattleMoveMenu() {
  const int count = battlePlayerMoveCount();
  if (count <= 0) return;
  for (int index = 0; index < count; ++index) {
    const Rect cell = battleGridCellRect(index);
    const pokemon::MoveData* move = pokemon::moveData(battlePlayer_.moves[index].moveId);
    char pp[16];
    snprintf(pp, sizeof(pp), "%u/%u", battlePlayer_.moves[index].currentPp,
             move == nullptr ? 0 : pokemon::maxPpFor(move->pp, battlePlayer_.ppUp[index]));
    const bool selected = index == selected_;
    if (selected) {
      renderer.fillRoundedRect(cell.x, cell.y, cell.width, cell.height, R(6), Color::Black);
    } else {
      renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, B(2), R(6), true);
    }
    drawMoveButtonContent(renderer, cell, !selected, move, pp,
                          move == nullptr ? nullptr : effectivenessLabel(*move, battleOpponent_));
  }
}

void PokemonActivity::renderChoiceButtons() {
  const int count = logicalCount();
  if (count <= 0) return;
  const pokemon::PendingEvent* pending =
      screen_ == Screen::Event ? pokemon::pendingEventFront(snapshot_.state) : nullptr;
  const bool moveLearn = pending != nullptr && pending->kind == pokemon::PendingEventKind::MoveLearn;
  pokemon::BattleRecordEntry learnerMoves{};
  if (moveLearn) {
    pokemon::PokemonRecord record{};
    if (service_.readRecord(pending->recordId, record) == pokemon::ServiceStatus::Ok) {
      learnerMoves = service_.peekBattleMoves(record);
    }
  }
  // The four move-slot screens: the focused Pokemon's moves as move buttons
  // (plus Cancel on the slot pickers, see the label switch below).
  const bool slotScreen = screen_ == Screen::Moveset || screen_ == Screen::TmReplaceSlot ||
                          screen_ == Screen::PpUpSlot || screen_ == Screen::EtherSlot;
  const bool movesetPick = screen_ == Screen::MovesetPick;
  const pokemon::BattleRecordEntry slotMoves = (slotScreen || movesetPick) && focusedRecord_.recordId != 0
                                                   ? service_.peekBattleMoves(focusedRecord_)
                                                   : pokemon::BattleRecordEntry{};
  const auto actions = screen_ == Screen::Actions ? pokemon::collectionActions(actionSource_ == Screen::Party,
                                                                               snapshot_.partyCount, canEvolveFocused())
                                                  : pokemon::CollectionActionSet{};

  const size_t learnable =
      movesetPick ? learnableMoveCount(focusedRecord_.speciesId, pokemon::levelForXp(focusedRecord_.totalXp), slotMoves)
                  : 0;
  const int pageEnd = std::min(count, choicePageStart() + choicePageSize());
  for (int index = choicePageStart(); index < pageEnd; ++index) {
    const Rect cell = choiceCellRect(index);
    const bool selected = index == selected_;
    if (screen_ == Screen::Starter && index < STARTER_RECEIVE_SAVE_INDEX) {
      // Black-on-black art would vanish inside a filled button, so a starter
      // shows selection as a thick border instead.
      renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, selected ? 4 : 1, 6, true);
      constexpr int artW = 80;
      constexpr int artH = 60;
      pokemon::drawPokemonSpeciesArt(renderer, STARTERS[index], true,
                                     Rect{cell.x + (cell.width - artW) / 2, cell.y + 8, artW, artH});
      const char* name = speciesName(STARTERS[index]);
      const int nameWidth = renderer.getTextWidth(UI_12_FONT_ID, name, EpdFontFamily::BOLD);
      renderer.drawText(UI_12_FONT_ID, cell.x + std::max(0, (cell.width - nameWidth) / 2), cell.y + 8 + artH + 6,
                        name, true, EpdFontFamily::BOLD);
      continue;
    }
    if (selected) {
      renderer.fillRoundedRect(cell.x, cell.y, cell.width, cell.height, R(6), Color::Black);
    } else {
      renderer.drawRoundedRect(cell.x, cell.y, cell.width, cell.height, B(2), R(6), true);
    }
    const bool black = !selected;

    if (slotScreen && index < static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
      const pokemon::MoveData* move = pokemon::moveData(slotMoves.moves[index]);
      char pp[24] = "";
      if (move != nullptr) {
        const unsigned maxPp = pokemon::maxPpFor(move->pp, slotMoves.ppUp[index]);
        // PP Up can be used at most 3 times per slot, so show how many so far.
        if (screen_ == Screen::PpUpSlot && slotMoves.ppUp[index] > 0)
          snprintf(pp, sizeof(pp), "%u/%u +%u", slotMoves.pp[index], maxPp, slotMoves.ppUp[index]);
        else
          snprintf(pp, sizeof(pp), "%u/%u", slotMoves.pp[index], maxPp);
      }
      drawMoveButtonContent(renderer, cell, black, move, pp, nullptr);
      continue;
    }

    if (movesetPick && static_cast<size_t>(index) < learnable && movesetSlot_ < pokemon::BATTLE_MOVE_SLOTS) {
      const pokemon::MoveData* move = pokemon::moveData(learnableMoveIdAt(
          focusedRecord_.speciesId, pokemon::levelForXp(focusedRecord_.totalXp), slotMoves, static_cast<size_t>(index)));
      char pp[16] = "";
      if (move != nullptr) snprintf(pp, sizeof(pp), "PP %u", pokemon::maxPpFor(move->pp, slotMoves.ppUp[movesetSlot_]));
      drawMoveButtonContent(renderer, cell, black, move, pp, nullptr);
      continue;
    }

    if (moveLearn && index < static_cast<int>(pokemon::BATTLE_MOVE_SLOTS)) {
      const pokemon::MoveData* move = pokemon::moveData(learnerMoves.moves[index]);
      char pp[16];
      snprintf(pp, sizeof(pp), "%u/%u", learnerMoves.pp[index],
               move == nullptr ? 0 : pokemon::maxPpFor(move->pp, learnerMoves.ppUp[index]));
      drawMoveButtonContent(renderer, cell, black, move, move == nullptr ? "" : pp, nullptr);
      continue;
    }

    const char* label = "";
    char combined[64];
    switch (screen_) {
      case Screen::Starter:
        label = tr(STR_POKEMON_RECEIVE_SAVE);
        break;
      case Screen::Gender:
        label = index == 0 ? tr(STR_POKEMON_MALE) : tr(STR_POKEMON_FEMALE);
        break;
      case Screen::NicknameQuestion:
      case Screen::ResetFirst:
      case Screen::ResetFinal:
      case Screen::PcReleaseConfirm:
      case Screen::EvolveConfirm:
        label = index == 0 ? tr(STR_YES) : tr(STR_NO);
        break;
      case Screen::Settings:
        if (index < SETTINGS_TOGGLE_COUNT) {
          snprintf(combined, sizeof(combined), "%s: %s", settingsToggleLabel(index),
                   settingsToggleValue(index) != 0 ? tr(STR_POKEMON_ON) : tr(STR_POKEMON_OFF));
          label = combined;
        } else {
          label = settingsActionLabel(index);
        }
        break;
      case Screen::Actions:
        label = index < actions.count ? collectionActionLabel(actions.items[index]) : "";
        break;
      case Screen::TmReplaceSlot:
      case Screen::PpUpSlot:
      case Screen::EtherSlot:
        label = tr(STR_POKEMON_CANCEL);
        break;
      case Screen::MovesetPick:
        label = tr(STR_POKEMON_FORGET);
        break;
      case Screen::Message:
        label = tr(STR_OK);
        break;
      case Screen::Event:
        if (pending == nullptr) {
          label = tr(STR_OK);
        } else if (pending->kind == pokemon::PendingEventKind::Encounter) {
          label = index == 0 ? tr(STR_POKEMON_CATCH) : tr(STR_POKEMON_PASS);
        } else if (pending->kind == pokemon::PendingEventKind::Trainer) {
          label = index == 0 ? tr(STR_POKEMON_FIGHT) : tr(STR_POKEMON_PASS);
        } else if (pending->kind == pokemon::PendingEventKind::Evolution) {
          label = index == 0 ? tr(STR_POKEMON_EVOLVE) : tr(STR_POKEMON_CANCEL);
        } else if (pending->kind == pokemon::PendingEventKind::MoveLearn) {
          label = tr(STR_POKEMON_CANCEL);
        } else {
          label = tr(STR_OK);
        }
        break;
      default:
        break;
    }
    drawButtonLabel(renderer, cell, black, label);
  }
}

// Pokemon Red's battlefield reads as a diagonal: the opponent's compact HP
// box sits top-left with its sprite floating top-right, the player's sprite
// sits bottom-left with its own compact HP box bottom-right, and a bordered
// message box holds the turn-by-turn log above the FIGHT/BALL/BAG/SWITCH/RUN
// grid (renderBattleMenu()). A row of dots above each box (filled = still
// able to battle, crossed-out circle = fainted) shows how many Pokemon
// remain on each side, mirroring Red's row of Poke Balls above a trainer's
// HP box.
void PokemonActivity::renderBattleHud() {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int contentTop = metrics.topPadding + TouchHeaderBackButton::height(metrics, mappedInput) + 14;
  const int width = renderer.getScreenWidth();

  const int hudTop = contentTop;
  // Screen::Battle/BattleMoves compute their own menu top (battleMenuTop(),
  // see there) - neither is a list screen anymore, so listBounds_ is never
  // set for them; logicalCount() already returns the right count for
  // whichever of the two is active (command count vs. move count), so
  // battleMenuTop()'s generic "N items, 2-column grid" math applies to both.
  const int hudBottom = battleMenuTop() - 12;
  const int available = hudBottom - hudTop;

  // The classic two-row diagonal layout below (opponent zone stacked above
  // player zone, each a fixed-size sprite + HP panel) needs roughly
  // 2*112px for the two zones plus a legible message box - comfortable in
  // portrait, where `available` is 400+px. Neither X3 nor X4 Pro comes
  // anywhere close to that in LANDSCAPE: screen height drops to 528/480
  // respectively, and after the header and the FIGHT/BAG/SWITCH/RUN menu
  // eat into it, both land around ~170px available (measured directly:
  // X4 Pro simulator gives hudTop=96 hudBottom=268, i.e. available=172) -
  // not enough room for even ONE stacked pair of full-size zones, let alone
  // two. Below this threshold, use a compact side-by-side layout instead:
  // opponent's HP panel in the left half, player's in the right half,
  // sharing a single row with smaller sprites/panels/message box, rather
  // than silently overlapping (confirmed via an actual landscape
  // screenshot before this fix - the two panels and the message box all
  // drew on top of each other).
  // The Plus (297 PPI) draws the classic layout at its density (A) and the sprites at x2 (PokemonArt scales small
  // art up by a whole factor there).
  const bool big = inkUiTheme().ppi >= 280;
  const int classicZoneContentHeight = big ? 240 : 112;  // spriteH(90) vs dotRowHeight(20)+panelHeight(92)
  const int classicMinRequired = 2 * classicZoneContentHeight + 12 /* messageGap */ + 70 /* min message */ + 16;
  const bool compact = available < classicMinRequired;

  const int spriteW = compact ? 64 : (big ? 240 : 120);  // fixed-AR hero-art asset (4:3); GfxRenderer downscales to fit, never upscales
  const int spriteH = compact ? 48 : (big ? 180 : 90);
  const int sideMargin = compact ? 12 : A(24);
  const int dotSize = compact ? 8 : A(12);
  const int dotGap = compact ? 4 : A(6);
  const int dotRowHeight = dotSize + (compact ? 4 : A(8));
  // Compact panels sit between their side's sprite (touching the outer
  // screen edge) and the screen's horizontal center, so both panels/sprites
  // fit side by side within their own half - see the position math below.
  constexpr int compactSpriteGap = 8;
  constexpr int compactCenterGap = 8;
  const int halfWidth = width / 2;
  const int panelWidth = compact ? (halfWidth - sideMargin - spriteW - compactSpriteGap - compactCenterGap) : A(220);
  // Compact mode allocates its own row height directly from `available`
  // (clamped to a legible range) instead of the classic fixed 92px, then
  // gives whatever's left over to the message box - avoids the circular
  // "panel needs message's leftover, message needs panel's leftover" trap.
  const int compactRowHeight = std::clamp(static_cast<int>(available * 0.6), 60, 110);
  const int panelHeight = compact ? std::max(40, compactRowHeight - dotRowHeight) : A(92);
  constexpr int spriteGapMin = 16;
  constexpr int messageGap = 12;
  // The classic message box gives way to the two zones: on the X3 (header, key hints and a five-command menu) its full
  // height ran over the player's HP box. Never under the 70 px classicMinRequired counts on.
  const int classicMessageRoom =
      available - 2 * std::max(spriteH, dotRowHeight + panelHeight) - spriteGapMin - messageGap;
  const int messageHeight = compact ? std::max(36, available - compactRowHeight - messageGap)
                                    : std::clamp(classicMessageRoom, 70, A(160));
  const int barHeight = compact ? 10 : A(12);
  const int pad = compact ? 8 : A(8);  // text inset inside an HP panel

  // Compact box: name/nickname + level on top; below that, the HP bar with
  // its "cur/max" text right after it (and status past that) vertically
  // centered in the remaining box height.
  const auto drawPanel = [&](const pokemon::BattleCombatant& combatant, const char* nameText, const int panelX,
                             const int panelY) {
    renderer.drawRoundedRect(panelX, panelY, panelWidth, panelHeight, 2, 6, true);
    char levelLine[32];  // the Arabic label alone is 14 bytes; 16 cut the digits off
    snprintf(levelLine, sizeof(levelLine), "%s%u", tr(STR_POKEMON_LEVEL), combatant.level);
    const int levelW = renderer.getTextWidth(UI_10_FONT_ID, levelLine, EpdFontFamily::REGULAR);

    const int nameY = panelY + pad;
    char genderSuffix[8];
    genderShinySuffix(genderSuffix, sizeof(genderSuffix), combatant.gender, combatant.isShiny, nameText);
    char nameWithGender[48];
    snprintf(nameWithGender, sizeof(nameWithGender), "%s %s", nameText, genderSuffix);
    renderer.drawText(UI_10_FONT_ID, panelX + pad, nameY, nameWithGender, true, EpdFontFamily::BOLD);
    renderer.drawText(UI_10_FONT_ID, panelX + panelWidth - pad - levelW, nameY, levelLine);

    char hpText[16];
    snprintf(hpText, sizeof(hpText), "%u/%u", combatant.currentHp, combatant.maxHp);
    const int hpTextW = renderer.getTextWidth(UI_10_FONT_ID, hpText);
    const char* status = combatant.status == pokemon::Ailment::None ? nullptr : statusAbbrev(combatant.status);
    const int statusW = status == nullptr ? 0 : renderer.getTextWidth(UI_10_FONT_ID, status, EpdFontFamily::BOLD);

    // Vertically center the HP row in the space below the name line.
    const int nameRowBottom = nameY + (big ? renderer.getLineHeight(UI_10_FONT_ID) : 20);
    // The HP row's text is centred on the bar (the label and numbers are taller than the bar).
    const int textH = renderer.getLineHeight(UI_10_FONT_ID);
    const int rowY = nameRowBottom + std::max(0, (panelY + panelHeight - pad - nameRowBottom - barHeight) / 2);
    const int hpTextY = compact ? rowY - 1 : rowY + (barHeight - textH) / 2;
    const char* hpLabel = tr(STR_POKEMON_STAT_HP);
    renderer.drawText(UI_10_FONT_ID, panelX + pad, hpTextY, hpLabel, true, EpdFontFamily::BOLD);
    const int barX = panelX + pad + renderer.getTextWidth(UI_10_FONT_ID, hpLabel, EpdFontFamily::BOLD) + 6;
    const int barRight = panelX + panelWidth - pad - (status == nullptr ? 0 : statusW + 8) - hpTextW - 6;
    renderer.drawRect(barX, rowY, barRight - barX, barHeight, true);
    const uint16_t maxHp = std::max<uint16_t>(1, combatant.maxHp);
    const int filled = combatant.maxHp == 0 ? 0 : (barRight - barX - 2) * combatant.currentHp / maxHp;
    if (filled > 0) renderer.fillRect(barX + 1, rowY + 1, filled, barHeight - 2, true);
    renderer.drawText(UI_10_FONT_ID, barRight + 6, hpTextY, hpText);
    if (status != nullptr) {
      renderer.drawText(UI_10_FONT_ID, panelX + panelWidth - pad - statusW, hpTextY, status, true, EpdFontFamily::BOLD);
    }
  };

  // aliveMask bit i = 1 when party/team member i can still battle. rightEdge
  // is the row's right edge (dots grow leftward) since both dot rows sit
  // above their side's box, and both boxes are right-of-center in this
  // layout (opponent panel is the exception - see the call site below).
  const auto drawDots = [&](const int count, const uint32_t aliveMask, const int rowY, const int rightEdge) {
    if (count <= 0) return;
    const int totalW = count * dotSize + (count - 1) * dotGap;
    int x = rightEdge - totalW;
    for (int i = 0; i < count; ++i) {
      const bool alive = ((aliveMask >> i) & 1U) != 0;
      if (alive) {
        renderer.fillRoundedRect(x, rowY, dotSize, dotSize, dotSize / 2, Color::Black);
      } else {
        renderer.drawRoundedRect(x, rowY, dotSize, dotSize, 1, dotSize / 2, true);
        renderer.drawLine(x + 2, rowY + 2, x + dotSize - 2, rowY + dotSize - 2, 1, true);
        renderer.drawLine(x + 2, rowY + dotSize - 2, x + dotSize - 2, rowY + 2, 1, true);
      }
      x += dotSize + dotGap;
    }
  };

  const pokemon::BattleCombatant shownPlayer = shownBattleCombatant(true);
  const pokemon::BattleCombatant shownOpponent = shownBattleCombatant(false);
  int opponentCount = 1;
  uint32_t opponentAliveMask = shownOpponent.currentHp > 0 ? 1U : 0U;
  if (gymChallengeIndex_ != 0) {
    const auto team = challengeTeam();
    opponentCount = static_cast<int>(team.size());
    opponentAliveMask = 0;
    for (int i = 0; i < opponentCount; ++i) {
      bool alive;
      if (i < static_cast<int>(gymChallengeTeamProgress_)) {
        alive = false;  // already defeated
      } else if (i == static_cast<int>(gymChallengeTeamProgress_)) {
        alive = shownOpponent.currentHp > 0;  // currently on the field
      } else {
        alive = true;  // not sent out yet
      }
      if (alive) opponentAliveMask |= (1U << i);
    }
  }
  uint32_t playerAliveMask = 0;
  for (int i = 0; i < snapshot_.partyCount; ++i) {
    bool alive;
    if (i == battlePartySlot_) {
      alive = shownPlayer.currentHp > 0;  // the live combatant, not the (possibly stale) stored entry
    } else {
      alive = service_.peekBattleMoves(snapshot_.party[i]).currentHp > 0;
    }
    if (alive) playerAliveMask |= (1U << i);
  }

  const bool playerHasRecord = battlePartySlot_ >= 0 && battlePartySlot_ < snapshot_.partyCount;
  const char* playerNickname = playerHasRecord ? snapshot_.party[battlePartySlot_].nickname.data() : "";
  const char* playerName = playerNickname[0] == '\0' ? speciesName(battlePlayer_.speciesId) : playerNickname;

  // A side's sprite, as the move animation wants it this frame: the effect's
  // frames are drawn over the Pokemon they land on, then a hit target blinks
  // (hidden for one frame, back for the next).
  const auto drawBattleSprite = [&](const bool player, const Rect bounds) {
    const auto drawSprite = [&]() {
      if (player) {
        pokemon::drawPokemonSpeciesBackArt(renderer, battlePlayer_.speciesId, bounds);
      } else {
        pokemon::drawPokemonSpeciesArt(renderer, battleOpponent_.speciesId, true, bounds);
      }
    };
    if (!animating_ || animationStep_ >= animationStepCount_) {
      drawSprite();
      return;
    }
    const MoveAnimationStep& step = animationSteps_[animationStep_];
    const bool targetIsPlayer = step.effect.onSelf ? step.byPlayer : !step.byPlayer;
    if (targetIsPlayer != player) {
      drawSprite();
      return;
    }
    const uint8_t effectFrames = pokemon::moveEffectFrameCount(step.effect.effect);
    if (animationFrame_ < effectFrames) {
      drawSprite();
      pokemon::drawPokemonMoveEffectArt(renderer, step.effect.effect, animationFrame_, bounds);
      return;
    }
    if ((animationFrame_ - effectFrames) % 2 == 1) drawSprite();
  };

  int messageY;
  if (compact) {
    // Single row, opponent's panel+sprite in the left half and player's in
    // the right half - each sprite touches its half's outer screen edge, its
    // panel fills the rest of that half toward the center gap (see
    // panelWidth's formula above).
    const int rowTop = hudTop;
    const int oppSpriteX = sideMargin;
    const int oppPanelX = sideMargin + spriteW + compactSpriteGap;
    const int spriteY = rowTop + dotRowHeight + std::max(0, (panelHeight - spriteH) / 2);
    drawDots(opponentCount, opponentAliveMask, rowTop, oppPanelX + panelWidth);
    drawPanel(shownOpponent, speciesName(battleOpponent_.speciesId), oppPanelX, rowTop + dotRowHeight);
    drawBattleSprite(false, Rect{oppSpriteX, spriteY, spriteW, spriteH});

    const int playerPanelX = halfWidth + compactCenterGap;
    const int playerSpriteX = width - sideMargin - spriteW;
    drawDots(snapshot_.partyCount, playerAliveMask, rowTop, playerPanelX + panelWidth);
    drawPanel(shownPlayer, playerName, playerPanelX, rowTop + dotRowHeight);
    drawBattleSprite(true, Rect{playerSpriteX, spriteY, spriteW, spriteH});
    messageY = hudBottom - messageHeight;
  } else {
    // Each zone's height is whichever is taller: the fixed-size sprite, or
    // the dot row + HP panel stacked above it - the panel can outgrow the
    // sprite once it carries a name line again, so this can't assume the
    // sprite wins.
    const int zoneContentHeight = std::max(spriteH, dotRowHeight + panelHeight);

    // The message box is a fixed height pinned to the bottom instead of
    // soaking up whatever was left over, so the gap between the two zones
    // absorbs the freed space instead - keeping the battlefield (sprites +
    // HP boxes) the biggest thing on screen rather than a mostly-empty text
    // box.
    messageY = hudBottom - messageHeight;
    const int zoneGap = std::max(spriteGapMin, messageY - messageGap - hudTop - 2 * zoneContentHeight);

    const int opponentSpriteX = width - sideMargin - spriteW;
    const int opponentSpriteY = hudTop;
    const int opponentPanelX = sideMargin;
    drawDots(opponentCount, opponentAliveMask, hudTop, opponentPanelX + panelWidth);
    drawPanel(shownOpponent, speciesName(battleOpponent_.speciesId), opponentPanelX, hudTop + dotRowHeight);
    drawBattleSprite(false, Rect{opponentSpriteX, opponentSpriteY, spriteW, spriteH});

    const int playerSpriteX = sideMargin;
    const int playerZoneTop = hudTop + zoneContentHeight + zoneGap;
    const int playerSpriteY = playerZoneTop;
    const int playerPanelX = width - sideMargin - panelWidth;
    drawDots(snapshot_.partyCount, playerAliveMask, playerZoneTop, playerPanelX + panelWidth);
    drawPanel(shownPlayer, playerName, playerPanelX, playerZoneTop + dotRowHeight);
    drawBattleSprite(true, Rect{playerSpriteX, playerSpriteY, spriteW, spriteH});
  }

  if (messageY < hudTop) return;  // shouldn't happen at any supported screen size, but never draw a negative-size box
  const int messageX = sideMargin;
  const int messageW = width - 2 * sideMargin;
  renderer.drawRoundedRect(messageX, messageY, messageW, messageHeight, 2, 8, true);
  if (battleLog_[0] == '\0') return;
  const int textX = messageX + 16;
  const int textMaxWidth = messageW - 32;
  // battleLog_ is at most 2 logical lines (player action + opponent action,
  // joined by a single '\n' - see buildBattleLog() and every other
  // snprintf(battleLog_, ...) site). Each one word-wraps independently
  // instead of being truncated with an ellipsis, so a line that's merely
  // too WIDE reflows onto a second line rather than losing its tail; the
  // combined line budget is still capped to what messageHeight can hold, so
  // the box itself never overflows.
  const int textTopPad = compact ? 6 : A(18);
  const int textBottomPad = compact ? 4 : A(12);
  const int lineSpacing = compact ? 20 : (big ? renderer.getLineHeight(UI_10_FONT_ID) + 4 : 26);
  const int maxLines = std::max(1, (messageHeight - textTopPad - textBottomPad) / lineSpacing);
  std::vector<std::string> lines;
  const char* segmentStart = battleLog_;
  while (*segmentStart != '\0' && static_cast<int>(lines.size()) < maxLines) {
    const char* segmentEnd = strchr(segmentStart, '\n');
    const size_t segmentLen =
        segmentEnd != nullptr ? static_cast<size_t>(segmentEnd - segmentStart) : strlen(segmentStart);
    char segment[96];
    snprintf(segment, sizeof(segment), "%.*s", static_cast<int>(segmentLen), segmentStart);
    const int remainingLines = maxLines - static_cast<int>(lines.size());
    for (auto& wrapped : renderer.wrappedText(UI_10_FONT_ID, segment, textMaxWidth, remainingLines)) {
      if (static_cast<int>(lines.size()) >= maxLines) break;
      lines.push_back(std::move(wrapped));
    }
    if (segmentEnd == nullptr) break;
    segmentStart = segmentEnd + 1;
  }
  int lineY = messageY + textTopPad;
  for (const auto& line : lines) {
    renderer.drawText(UI_10_FONT_ID, textX, lineY, line.c_str());
    lineY += lineSpacing;
  }
}

void PokemonActivity::renderRowArt() {
  const bool artRows = screen_ == Screen::Party || screen_ == Screen::Move ||
                       screen_ == Screen::Pc || screen_ == Screen::BagEvolution || screen_ == Screen::ItemTarget ||
                       screen_ == Screen::Pokedex || screen_ == Screen::BattleSwitch || screen_ == Screen::BagBalls ||
                       screen_ == Screen::BagMedicine || screen_ == Screen::BagMachine ||
                       screen_ == Screen::BattleBag || screen_ == Screen::BattleBalls || screen_ == Screen::GymList;
  if (!artRows) return;
  const int start = pageStart();
  for (int local = 0; local < rowCount_; ++local) {
    const int rowY = listBounds_.y + local * rowHeight_;
    uint16_t speciesId = 0;
    // BattleSwitch skips the active combatant and any fainted party member,
    // so its row index doesn't line up with a plain party slot the way
    // Party/Move/ItemTarget's does - usablePartySlotAt() maps it.
    const int battleSwitchSlot =
        screen_ == Screen::BattleSwitch ? usablePartySlotAt(static_cast<size_t>(start + local)) : -1;
    if (screen_ == Screen::Starter)
      speciesId = start + local < STARTER_RECEIVE_SAVE_INDEX ? STARTERS[start + local] : 0;
    else if ((screen_ == Screen::Party || screen_ == Screen::Move || screen_ == Screen::ItemTarget) &&
             start + local < snapshot_.partyCount)
      speciesId = snapshot_.party[start + local].speciesId;
    else if (screen_ == Screen::BattleSwitch && battleSwitchSlot >= 0)
      speciesId = snapshot_.party[battleSwitchSlot].speciesId;
    else if (screen_ == Screen::Pc && local < static_cast<int>(pcCount_))
      speciesId = pcPage_[local].speciesId;
    else if (screen_ == Screen::Pokedex &&
             pokemon::isSpeciesMarked(snapshot_.state.seenSpecies, static_cast<uint16_t>(start + local + 1))) {
      speciesId = static_cast<uint16_t>(start + local + 1);
    }
    const int evolutionSlot = screen_ == Screen::BagEvolution
                                  ? ownedSlotAt(static_cast<size_t>(start + local), snapshot_.state.itemCounts)
                                  : -1;
    // Same row->item-id mapping buildRows() uses for these screens - see the
    // matching cases there (BagBalls/BattleBalls share the fixed 4-slot ball
    // range; BagMachine walks the full item table by category via
    // bagItemIdAt(); BagMedicine/BattleBag also fall back to extraItemIdAt()
    // for their trailing synthetic rows - PP Up/battle-boost items - since
    // bagItemIdAt() alone would just return 0 for those, same as it does for
    // any TM/HM/potion: no icon asset exists to draw either way, except
    // these DO have one now, so the fallback actually matters here).
    uint8_t bagItemId = 0;
    if (screen_ == Screen::BagBalls || screen_ == Screen::BattleBalls) {
      const int slot = ownedSlotAt(static_cast<size_t>(start + local),
                                   std::span<const uint8_t>(snapshot_.state.bagCounts).first(4));
      if (slot >= 0) bagItemId = static_cast<uint8_t>(pokemon::EVOLUTION_ITEM_COUNT + 1 + slot);
    } else if (screen_ == Screen::BagMedicine) {
      const auto realCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isMedicineCategory));
      const int index = start + local;
      bagItemId = index < realCount
                      ? bagItemIdAt(static_cast<size_t>(index), snapshot_.state.bagCounts, isMedicineCategory)
                      : extraItemIdAt(snapshot_.state, static_cast<size_t>(index - realCount), isMedicineExtraCategory);
    } else if (screen_ == Screen::BagMachine) {
      bagItemId = bagItemIdAt(static_cast<size_t>(start + local), snapshot_.state.bagCounts, isMachineCategory);
    } else if (screen_ == Screen::BattleBag) {
      const auto realCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isBattleUsableCategory));
      const int index = start + local;
      bagItemId = index < realCount
                      ? bagItemIdAt(static_cast<size_t>(index), snapshot_.state.bagCounts, isBattleUsableCategory)
                      : extraItemIdAt(snapshot_.state, static_cast<size_t>(index - realCount), isBattleUsableCategory);
    }
    if (screen_ == Screen::BagEvolution && evolutionSlot >= 0) {
      // No icon assets exist for TM/HM/potions/etc - only the 6 evolution
      // stones (BagEvolution's rows) have art to draw here. Zero-count
      // stones are filtered from the list (Stage 19 follow-up), so the row
      // index isn't the stone slot directly - map it back first.
      // Item files are small: on the Plus a box twice their size, so PokemonArt draws them at x2.
      const int itemSize = inkUiTheme().ppi >= 280 ? std::min(A(64), rowHeight_ - 4) : 32;
      pokemon::drawPokemonItemArt(renderer, static_cast<pokemon::EvolutionItem>(evolutionSlot + 1), false,
                                  Rect{listBounds_.x + iconX() + pokemon::pokemonCenteredOffset(A(80), itemSize),
                                       rowY + pokemon::pokemonCenteredOffset(rowHeight_, itemSize), itemSize, itemSize},
                                  false);
    } else if (bagItemId != 0) {
      // Item files are small: on the Plus a box twice their size, so PokemonArt draws them at x2.
      const int itemSize = inkUiTheme().ppi >= 280 ? std::min(A(64), rowHeight_ - 4) : 32;
      pokemon::drawPokemonBagItemArt(
          renderer, bagItemId,
          Rect{listBounds_.x + iconX() + pokemon::pokemonCenteredOffset(A(80), itemSize),
               rowY + pokemon::pokemonCenteredOffset(rowHeight_, itemSize), itemSize, itemSize});
    } else if (screen_ == Screen::GymList) {
      const auto gymIndex = static_cast<uint8_t>(start + local + 1);
      // The trainer files are small: on the Plus the box is twice their size, so PokemonArt draws them at x2.
      const int trainerSize = inkUiTheme().ppi >= 280 ? std::min(A(80), rowHeight_ - 4) : 32;
      pokemon::drawPokemonTrainerArt(
          renderer, gymIndex,
          Rect{listBounds_.x + iconX() + pokemon::pokemonCenteredOffset(A(80), trainerSize),
               rowY + pokemon::pokemonCenteredOffset(rowHeight_, trainerSize), trainerSize, trainerSize});
    } else if (speciesId != 0) {
      // The 40x30 menu files are intentionally native-sized and GfxRenderer
      // does not upscale. Use the same approved icon's 120x90 presentation
      // copy so it can be reduced cleanly into the row instead of appearing
      // as a tiny 40x30 mark on the X3 panel. Vertically centered in the row
      // (equals the old hardcoded +2 for a plain 64px row; keeps the icon
      // centered against the two-line text block on the taller 96px health
      // rows too instead of hugging the top).
      const int speciesIconH = A(60);
      pokemon::drawPokemonSpeciesArt(
          renderer, speciesId, true,
          Rect{listBounds_.x + iconX(), rowY + pokemon::pokemonCenteredOffset(rowHeight_, speciesIconH), A(80),
               speciesIconH});
    }
    if (showsPartyHealthRows()) {
      if ((screen_ == Screen::Party) && start + local < snapshot_.partyCount) {
        renderPartyRowHealth(rowY, snapshot_.party[start + local]);
      } else if (screen_ == Screen::BattleSwitch && battleSwitchSlot >= 0) {
        renderPartyRowHealth(rowY, snapshot_.party[battleSwitchSlot]);
      } else if (screen_ == Screen::ItemTarget && start + local < snapshot_.partyCount) {
        renderPartyRowHealth(rowY, snapshot_.party[start + local]);
      }
    } else if (showsMachineCapabilityRows() && start + local < snapshot_.partyCount) {
      renderPartyRowMachineCapability(rowY, snapshot_.party[start + local]);
    }
    if (showsItemPanel() && values_[local][0] != '\0') {
      const char* count = values_[local].data();
      const int countX = listBounds_.x + listBounds_.width - 16 - renderer.getTextWidth(UI_10_FONT_ID, count);
      renderer.drawText(UI_10_FONT_ID, countX, rowY + (rowHeight_ - renderer.getLineHeight(UI_10_FONT_ID)) / 2,
                        count);
    }
  }
}

// Drawn in the taller row (see rowHeightForScreen()) for Screen::Party and,
// since Stage 18, Screen::ItemTarget when picking who receives a Medicine item
// (showsPartyHealthRows()) - a self-contained two-line block to the right of
// the row's icon: name/level/gender on top (`drawNameLine`), HP bar/text/
// status underneath, both starting at the same left edge (textX). Name/
// level/gender used to be the generic list widget's own text (anchored to
// its own sidePadding) while the HP bar was anchored to the icon instead - two
// different x's, which is what actually read as messy, not the two-line idea
// itself. BattleSwitch passes drawNameLine=false and keeps its name/level/
// gender text from the generic list widget (a different buildRows() case,
// its own value string), so only the bar/status strip in the row's bottom
// area is drawn here for it, exactly as before. peekBattleMoves() is
// read-only (never creates or writes a battle-store entry), matching every
// other read-only HP peek in this file (Summary, usablePartySlotAt()).
bool PokemonActivity::showsItemPanel() const {
  return screen_ == Screen::BagEvolution || screen_ == Screen::BagMedicine || screen_ == Screen::BagBalls ||
         screen_ == Screen::BagMachine || screen_ == Screen::BattleBag || screen_ == Screen::BattleBalls ||
         screen_ == Screen::MovesetPick;
}

// Moveset (a button grid, not a list) shows the same panel as a read-only
// description of the highlighted move - no Use/Cancel step, selecting a move
// goes straight to picking its replacement.
bool PokemonActivity::showsInfoPanel() const { return showsItemPanel() || screen_ == Screen::Moveset; }

// Move descriptions carry a side effect and can run a line longer than an
// item's.
int PokemonActivity::infoPanelTextLines() const {
  return screen_ == Screen::Moveset || screen_ == Screen::MovesetPick || screen_ == Screen::BagMachine ? 3 : 2;
}

// Whether the highlighted item does anything from this screen: balls only
// work mid-battle (BattleBalls), and battle-boost items (X Attack, Guard
// Spec., ...) are listed in the Medicine pocket but only work in BattleBag.
bool PokemonActivity::itemPanelCanUse() const {
  if (screen_ == Screen::BagBalls) return false;
  if (screen_ == Screen::BagMedicine) {
    const auto realItemCount = static_cast<int>(bagItemCount(snapshot_.state.bagCounts, isMedicineCategory));
    if (selected_ < realItemCount) return true;
    const uint8_t itemId =
        extraItemIdAt(snapshot_.state, static_cast<size_t>(selected_ - realItemCount), isMedicineExtraCategory);
    const pokemon::ItemData* data = pokemon::itemData(itemId);
    return data == nullptr || data->category != pokemon::ItemCategory::BattleBoost;
  }
  return true;
}

// Use + Cancel, or a single OK when the item can't be used from here.
int PokemonActivity::itemPanelButtonCount() const { return itemPanelCanUse() ? 2 : 1; }

int PokemonActivity::itemPanelHeight() const {
  constexpr int pad = 10;
  constexpr int buttonHeight = 48;
  // Moveset never opens buttons, so it doesn't reserve room for them.
  const int buttons = screen_ == Screen::Moveset ? 0 : buttonHeight + pad;
  return pad + renderer.getLineHeight(UI_12_FONT_ID) + 4 + infoPanelTextLines() * renderer.getLineHeight(UI_10_FONT_ID) +
         pad + buttons;
}

// Pinned just above the button hints; rowsPerPage() keeps the list clear of it.
Rect PokemonActivity::itemPanelRect() const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int height = itemPanelHeight();
  // Same side margins as the list above it (it sat 8 px from the screen edges).
  return Rect{sideMargin(), renderer.getScreenHeight() - metrics.buttonHintsHeight - 8 - height,
              renderer.getScreenWidth() - 2 * sideMargin(), height};
}

// Shared by renderItemPanel() (what gets drawn) and loop()'s touch hit-test.
Rect PokemonActivity::itemPanelButtonRect(const int index) const {
  constexpr int pad = 10;
  constexpr int gap = 10;
  constexpr int buttonHeight = 48;
  const Rect panel = itemPanelRect();
  const int count = itemPanelButtonCount();
  const int buttonWidth = (panel.width - 2 * pad - gap * (count - 1)) / count;
  return Rect{panel.x + pad + index * (buttonWidth + gap), panel.y + panel.height - pad - buttonHeight, buttonWidth,
              buttonHeight};
}

void PokemonActivity::openItemPanel() {
  itemPanelOpen_ = true;
  itemPanelChoice_ = 0;
  requestUpdate();
}

void PokemonActivity::closeItemPanel() {
  itemPanelOpen_ = false;
  itemPanelChoice_ = 0;
  requestUpdate();
}

// The highlighted item's name and description (word-wrapped, at most two
// lines); once the item is selected, Use/Cancel (or OK) buttons underneath.
void PokemonActivity::renderItemPanel() {
  char title[48] = "";
  char text[192] = "";
  if (screen_ == Screen::Moveset) {
    if (focusedRecord_.recordId == 0 || selected_ < 0 || selected_ >= static_cast<int>(pokemon::BATTLE_MOVE_SLOTS))
      return;
    const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(focusedRecord_);
    const pokemon::MoveData* move = pokemon::moveData(entry.moves[selected_]);
    if (move == nullptr) return;
    snprintf(title, sizeof(title), "%s", move->name);
    moveInfoText(*move, pokemon::maxPpFor(move->pp, entry.ppUp[selected_]), text, sizeof(text));
  } else if (screen_ == Screen::MovesetPick) {
    if (focusedRecord_.recordId == 0) return;
    movesetPickInfo(selected_, service_.peekBattleMoves(focusedRecord_), title, sizeof(title), text, sizeof(text));
  } else {
    const int local = selected_ - pageStart();
    if (local < 0 || local >= rowCount_) return;
    snprintf(title, sizeof(title), "%s", labels_[local].data());
    snprintf(text, sizeof(text), "%s", subtitles_[local].data());
  }
  const Rect panel = itemPanelRect();
  renderer.fillRect(panel.x, panel.y, panel.width, panel.height, false);
  renderer.drawRoundedRect(panel.x, panel.y, panel.width, panel.height, 2, 6, true);

  constexpr int pad = 10;
  const int textX = panel.x + pad;
  const int maxWidth = panel.width - 2 * pad;
  int y = panel.y + pad;
  const std::string name = renderer.truncatedText(UI_12_FONT_ID, title, maxWidth, EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, textX, y, name.c_str(), true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(UI_12_FONT_ID) + 4;

  // Greedy word wrap: each line takes as many words as fit; the last allowed
  // line gets whatever is left (ellipsized if it still doesn't fit).
  const int lineHeight = renderer.getLineHeight(UI_10_FONT_ID);
  const char* rest = text;
  for (int line = 0; line < infoPanelTextLines() && *rest != '\0'; ++line, y += lineHeight) {
    const bool last = line == infoPanelTextLines() - 1;
    if (last || renderer.getTextWidth(UI_10_FONT_ID, rest) <= maxWidth) {
      const std::string clipped = renderer.truncatedText(UI_10_FONT_ID, rest, maxWidth);
      renderer.drawText(UI_10_FONT_ID, textX, y, clipped.c_str());
      break;
    }
    const char* split = nullptr;
    for (const char* space = strchr(rest, ' '); space != nullptr; space = strchr(space + 1, ' ')) {
      char head[192];
      snprintf(head, sizeof(head), "%.*s", static_cast<int>(space - rest), rest);
      if (renderer.getTextWidth(UI_10_FONT_ID, head) > maxWidth) break;
      split = space;
    }
    if (split == nullptr) {  // one word wider than the panel
      const std::string clipped = renderer.truncatedText(UI_10_FONT_ID, rest, maxWidth);
      renderer.drawText(UI_10_FONT_ID, textX, y, clipped.c_str());
      break;
    }
    char head[192];
    snprintf(head, sizeof(head), "%.*s", static_cast<int>(split - rest), rest);
    renderer.drawText(UI_10_FONT_ID, textX, y, head);
    rest = split + 1;
  }

  if (!itemPanelOpen_ || !showsItemPanel()) return;
  const bool canUse = itemPanelCanUse();
  for (int index = 0; index < itemPanelButtonCount(); ++index) {
    const char* label = tr(STR_POKEMON_CANCEL);
    if (!canUse) {
      label = tr(STR_OK);
    } else if (index == 0) {
      label = tr(STR_POKEMON_USE);
      if (screen_ == Screen::MovesetPick) {
        // The trailing row forgets the slot's move instead of learning one.
        label = selected_ == logicalCount() - 1 ? tr(STR_POKEMON_FORGET) : tr(STR_POKEMON_LEARN);
      }
    }
    drawGridButton(itemPanelButtonRect(index), index == itemPanelChoice_, label);
  }
}

void PokemonActivity::renderPartyRowHealth(const int rowY, const pokemon::PokemonRecord& record) {
  const pokemon::BaseStats* stats = pokemon::baseStatsFor(record.speciesId);
  // ensureIvEv(), not peekIvEv() - the party list's max-HP figure should
  // reflect a Pokemon's real (rolled) IV as soon as it's on the team, not
  // stay at the IV-less-0 default until its first battle rolls one. This must
  // come BEFORE peekBattleMoves(): a Pokemon with no battle entry yet gets a
  // synthesized full-HP value computed from whatever IV is persisted at that
  // moment, so peeking first made it fall short of the real (higher) max HP
  // and drew a phantom "wounded" bar on the row's first render (Summary
  // orders these two calls the same way, for the same reason).
  const pokemon::IvEvEntry ivEv = service_.ensureIvEv(record.recordId, pokemon::isRecordShiny(record));
  const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(record);
  constexpr size_t hpIndex = static_cast<size_t>(pokemon::StatIndex::Hp);
  const uint16_t maxHp = stats == nullptr ? 1
                                          : pokemon::battleMaxHp(stats->hp, pokemon::levelForXp(record.totalXp),
                                                                 ivEv.iv[hpIndex], ivEv.ev[hpIndex]);

  // Matches the generic list widget's own sidePadding for artwork rows
  // (pokemonListPresentation()) - the icon sits at ROW_ICON_X and this
  // starts right after it, both clearing the selection triangle now reserved
  // at the row's own left edge (markerInset=4) instead of squeezed in
  // between icon and text.
  const int textX = listBounds_.x + artTextX();
  const int textRight = listBounds_.x + listBounds_.width - 8;
  constexpr int barH = 8;

  int barY;
  int hpTextY;
  int statusY;
  int barX;
  int barW;
  // A bar that stretched to fill the whole remaining line read as too
  // long/heavy for what is otherwise a compact two-line row - cap it at a
  // reasonable width instead of always maximizing it, while still letting
  // it shrink further on a narrower screen.
  constexpr int maxBarW = 130;
  constexpr int hpTextReserve = 56;
  constexpr int statusReserve = 44;
  barW = std::min(maxBarW, std::max(40, textRight - textX - hpTextReserve - statusReserve));
  const int lineHeight1 = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineHeight2 = renderer.getLineHeight(UI_10_FONT_ID);
  constexpr int lineGap = 8;
  const int blockTop = rowY + pokemon::pokemonCenteredOffset(rowHeight_, lineHeight1 + lineGap + lineHeight2);
  const int line2Top = blockTop + lineHeight1 + lineGap;

  char meta[32];  // the Arabic label alone is 14 bytes; 16 cut the digits off
  snprintf(meta, sizeof(meta), "%s %u", tr(STR_POKEMON_LEVEL), pokemon::levelForXp(record.totalXp));
  const int metaWidth = renderer.getTextWidth(UI_12_FONT_ID, meta);
  char gender[8];
  genderShinySuffix(gender, sizeof(gender), record.gender, pokemon::isRecordShiny(record),
                    record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data());
  const int genderWidth = gender[0] == '\0' ? 0 : renderer.getTextWidth(UI_12_FONT_ID, gender) + nameSignGap();
  const int nameMaxWidth = std::max(0, textRight - textX - metaWidth - genderWidth - 10);
  const std::string name = renderer.truncatedText(
      UI_12_FONT_ID, record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data(),
      nameMaxWidth, EpdFontFamily::BOLD);
  const int nameWidth = renderer.getTextWidth(UI_12_FONT_ID, name.c_str(), EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, textX, blockTop, name.c_str(), true, EpdFontFamily::BOLD);
  if (gender[0] != '\0') renderer.drawText(UI_12_FONT_ID, textX + nameWidth + nameSignGap(), blockTop, gender);
  renderer.drawText(UI_12_FONT_ID, textRight - metaWidth, blockTop, meta);

  barX = textX;
  barY = line2Top + std::max(0, (lineHeight2 - barH) / 2);
  hpTextY = line2Top;
  statusY = line2Top;

  renderer.drawRect(barX, barY, barW, barH, true);
  const int filled = maxHp == 0 ? 0 : (barW - 2) * std::min<uint16_t>(entry.currentHp, maxHp) / maxHp;
  if (filled > 0) renderer.fillRect(barX + 1, barY + 1, filled, barH - 2, true);

  char hpText[16];
  snprintf(hpText, sizeof(hpText), "%u/%u", entry.currentHp, maxHp);
  renderer.drawText(UI_10_FONT_ID, barX + barW + 8, hpTextY, hpText);

  // A persisted Confusion is stale except on the Pokemon fighting right now.
  const bool staleConfusion = entry.status == pokemon::Ailment::Confusion && !isActiveBattler(record.recordId);
  if (entry.status != pokemon::Ailment::None && !staleConfusion) {
    const char* status = statusAbbrev(entry.status);
    renderer.drawText(UI_10_FONT_ID, textRight - renderer.getTextWidth(UI_10_FONT_ID, status, EpdFontFamily::BOLD),
                      statusY, status, true, EpdFontFamily::BOLD);
  }
}

// Screen::ItemTarget while picking who to teach a TM/HM to
// (BagCategory::Machine) - same two-line shape as renderPartyRowHealth()
// (full name/level/gender on top, sharing the icon's left edge), but the
// second line says whether this Pokemon can learn the move instead of
// showing an HP bar: "already knows it" (teaching again would be a no-op -
// matches teachMove()'s own AlreadyKnown outcome) takes priority over
// "can learn it" (canLearnViaMachine()); neither line is drawn for a
// species that can't learn this move at all, same as everywhere else in
// this file that just silently omits inapplicable info.
void PokemonActivity::renderPartyRowMachineCapability(const int rowY, const pokemon::PokemonRecord& record) {
  const int textX = listBounds_.x + artTextX();
  const int textRight = listBounds_.x + listBounds_.width - 8;

  const int lineHeight1 = renderer.getLineHeight(UI_12_FONT_ID);
  const int lineHeight2 = renderer.getLineHeight(UI_10_FONT_ID);
  constexpr int lineGap = 8;
  const int blockTop = rowY + pokemon::pokemonCenteredOffset(rowHeight_, lineHeight1 + lineGap + lineHeight2);
  const int line2Top = blockTop + lineHeight1 + lineGap;

  char meta[32];  // the Arabic label alone is 14 bytes; 16 cut the digits off
  snprintf(meta, sizeof(meta), "%s %u", tr(STR_POKEMON_LEVEL), pokemon::levelForXp(record.totalXp));
  const int metaWidth = renderer.getTextWidth(UI_12_FONT_ID, meta);
  char gender[8];
  genderShinySuffix(gender, sizeof(gender), record.gender, pokemon::isRecordShiny(record),
                    record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data());
  const int genderWidth = gender[0] == '\0' ? 0 : renderer.getTextWidth(UI_12_FONT_ID, gender) + nameSignGap();
  const int nameMaxWidth = std::max(0, textRight - textX - metaWidth - genderWidth - 10);
  const std::string name = renderer.truncatedText(
      UI_12_FONT_ID, record.nickname[0] == '\0' ? speciesName(record.speciesId) : record.nickname.data(),
      nameMaxWidth, EpdFontFamily::BOLD);
  const int nameWidth = renderer.getTextWidth(UI_12_FONT_ID, name.c_str(), EpdFontFamily::BOLD);
  renderer.drawText(UI_12_FONT_ID, textX, blockTop, name.c_str(), true, EpdFontFamily::BOLD);
  if (gender[0] != '\0') renderer.drawText(UI_12_FONT_ID, textX + nameWidth + nameSignGap(), blockTop, gender);
  renderer.drawText(UI_12_FONT_ID, textRight - metaWidth, blockTop, meta);

  if (bagCategory_ == BagCategory::Evolution) {
    // Which species this stone/Link Cable turns this Pokemon into, if any -
    // the same findEvolution() rule useEvolutionItem() itself checks.
    for (const pokemon::EvolutionRule& rule : pokemon::evolutionsFor(record.speciesId)) {
      if (rule.trigger != pokemon::EvolutionTrigger::Item || rule.item != selectedItem_) continue;
      char line[64];
      snprintf(line, sizeof(line), tr(STR_POKEMON_EVOLVES_INTO), speciesName(rule.targetSpeciesId));
      renderer.drawText(UI_10_FONT_ID, textX, line2Top, line);
      break;
    }
    return;
  }

  const pokemon::BattleRecordEntry entry = service_.peekBattleMoves(record);
  bool alreadyKnown = false;
  for (size_t slot = 0; slot < pokemon::BATTLE_MOVE_SLOTS; ++slot) {
    if (entry.moves[slot] == selectedMachineMoveId_) {
      alreadyKnown = true;
      break;
    }
  }
  const char* capability =
      alreadyKnown                                                          ? tr(STR_POKEMON_MACHINE_ALREADY_KNOWS)
      : pokemon::canLearnViaMachine(record.speciesId, selectedMachineMoveId_) ? tr(STR_POKEMON_MACHINE_CAN_LEARN)
                                                                              : "";
  if (capability[0] != '\0') renderer.drawText(UI_10_FONT_ID, textX, line2Top, capability);
}

void PokemonActivity::renderHeaderAndHints() {
  if (screen_ == Screen::PokedexDetail) {
    const auto labels = mappedInput.mapLabels(tr(STR_BACK), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
    return;
  }
  char pcTitleBuffer[32];
  const char* title = tr(STR_POKEMON);
  if (screen_ == Screen::Party || screen_ == Screen::Move || screen_ == Screen::ItemTarget)
    title = tr(STR_POKEMON_PARTY);
  else if (screen_ == Screen::Pc || screen_ == Screen::PcOrder) {
    // ownedCount is every record (party + Box); partyCount of those are in
    // the party, so the remainder is exactly what's actually sitting in the
    // Box - the same count the resolveEncounter() capacity gate checks.
    const uint32_t boxCount = snapshot_.ownedCount - snapshot_.partyCount;
    snprintf(pcTitleBuffer, sizeof(pcTitleBuffer), tr(STR_POKEMON_PC_BOX_WITH_COUNT), boxCount,
             pokemon::PC_BOX_MAX_RECORDS);
    title = pcTitleBuffer;
  }
  else if (screen_ == Screen::Bag)
    title = tr(STR_POKEMON_BAG);
  else if (screen_ == Screen::BagEvolution)
    title = tr(STR_POKEMON_BAG_EVOLUTION);
  else if (screen_ == Screen::BagMedicine)
    title = tr(STR_POKEMON_BAG_MEDICINE);
  else if (screen_ == Screen::BagBalls || screen_ == Screen::BattleBalls)
    title = tr(STR_POKEMON_BAG_BALLS);
  else if (screen_ == Screen::BagMachine)
    title = tr(STR_POKEMON_BAG_MACHINES);
  else if (screen_ == Screen::Pokedex)
    title = tr(STR_POKEDEX);
  else if (screen_ == Screen::Summary || screen_ == Screen::Actions)
    title = tr(STR_POKEMON_SUMMARY);
  else if (screen_ == Screen::Moveset || screen_ == Screen::MovesetPick || screen_ == Screen::TmReplaceSlot ||
           screen_ == Screen::PpUpSlot || screen_ == Screen::EtherSlot || screen_ == Screen::BattleMoves)
    title = tr(STR_POKEMON_MOVES);
  else if (screen_ == Screen::Battle)
    title = tr(STR_POKEMON_BATTLE);
  else if (screen_ == Screen::BattleBag)
    title = tr(STR_POKEMON_BAG);
  else if (screen_ == Screen::BattleSwitch)
    title = tr(STR_POKEMON_SWITCH);
  else if (screen_ == Screen::GymList)
    title = tr(STR_POKEMON_GYM_BATTLE);
  else if (screen_ == Screen::Badges)
    title = tr(STR_POKEMON_TRAINER_CARD);
  else if (screen_ == Screen::HallOfFame)
    title = tr(STR_POKEMON_HALL_OF_FAME);
  else if (screen_ == Screen::Settings || screen_ == Screen::ResetFirst || screen_ == Screen::ResetFinal)
    title = tr(STR_POKEMON_SETTINGS);
  else if (screen_ == Screen::PcReleaseConfirm)
    title = tr(STR_POKEMON_PC_BOX);
  else if (screen_ == Screen::EvolveConfirm)
    title = tr(STR_POKEMON_SUMMARY);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware())
    TouchHeaderBackButton::draw(renderer, uiTarget_, header, title, false);
  else {
    // The Inkdex header (status line, page title, rule), as on every other button-reader screen.
    GUI.drawHeader(renderer, header, title);
  }
  const auto labels = mappedInput.mapLabels(tr(STR_BACK), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
}

void PokemonActivity::render(RenderLock&&) {
  renderer.clearScreen();
  renderHeaderAndHints();
  uiReady_ = false;
  app_.render();
  uiReady_ = true;
  renderFocused();
  if (isChoiceButtonScreen()) renderChoiceButtons();
  // Hairlines across the whole row under each list row, as in the new UI's lists.
  if (isListScreen()) {
    for (int local = 0; local + 1 < rowCount_; ++local) {
      renderer.fillRect(listBounds_.x, listBounds_.y + (local + 1) * rowHeight_ - 1, listBounds_.width, 1, true);
    }
  }
  renderRowArt();
  if (showsInfoPanel()) renderItemPanel();
  renderer.displayBuffer(cleanRefreshNeeded_ ? HalDisplay::HALF_REFRESH : HalDisplay::FAST_REFRESH);
  cleanRefreshNeeded_ = false;
}

#endif
