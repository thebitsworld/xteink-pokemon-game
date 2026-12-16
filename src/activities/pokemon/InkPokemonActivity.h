#pragma once

#if defined(CROSSINK_ENABLE_POKEMON)

#include <memory>
#include <vector>

#include "activities/Activity.h"
#include "components/InkTheme.h"
#include "activities/pokemon/PokemonActivity.h"
#include "pokemon/PokemonService.h"

// The new UI's Pokémon tab (design approved 2026-11-30): the leading Pokémon, the party, what is waiting on the road,
// every section of the game's own menu, and its "coming up" counters. Each section opens PokemonActivity there;
// leaving it comes back here. The page scrolls (swipe, or the focus on button devices) when it is taller than the
// screen.
class InkPokemonActivity final : public Activity {
 public:
  InkPokemonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum Target : int {
    T_NONE = -1,
    T_LEADER = 0,
    T_PARTY,
    T_EVENT,
    T_BAG,
    T_POKEDEX,
    T_PC,
    T_PC_ORDER,
    T_GYMS,
    T_CARD,
    T_SETTINGS,
    T_STARTER,
  };
  enum class BlockKind : uint8_t { Leader, Party, Overline, Event, Quiet, More, Tiles, ComingTitle, Coming };
  struct Block {
    BlockKind kind;
    int height;
    int target;     // T_NONE when not selectable
    int target2;    // Tiles: the right-hand tile
    int index;      // Event / Coming: which one
  };

  std::unique_ptr<pokemon::PokemonSnapshot> snapshot;
  bool loaded = false;
  bool hasStarter = false;
  std::vector<Block> blocks;
  std::vector<int> targets;  // focus order (button devices)
  int focus = 0;
  int scroll = 0;  // px of content above the visible area
  bool longHandled = false;
  InkSidePager sidePager;  // inkKeys(): a held key's page steps

  void load();
  void buildBlocks();
  int areaTop() const;
  int areaBottom() const;
  int contentHeight() const;
  int snappedScroll(int value, bool towardsTop = false) const;
  void scrollTo(int target);
  void open(int target);
  void leave(InkTab tab);
};

#endif
