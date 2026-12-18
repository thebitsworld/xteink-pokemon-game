#pragma once

#if defined(CROSSINK_ENABLE_POKEMON)

#include <memory>
#include <string>
#include <vector>

#include "activities/Activity.h"
#include "components/InkTheme.h"
#include "activities/pokemon/PokemonActivity.h"
#include "pokemon/PokemonService.h"

// The Pokémon tab's page (design approved 2026-12-18): the leading Pokémon, the party with the badges beside its
// title, what waits on the road, the six "coming up" counters, and a button that opens the game. It fits one screen:
// the parts grow on a large screen (the art, the gaps) and the waiting lines shrink on a small one. Left / Right go to
// the next tab on button readers; the focus starts on the button. A tap (or Confirm on a focused part) opens the game
// there: the party, the gyms, the first waiting event.
class InkPokemonActivity final : public Activity {
 public:
  InkPokemonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum Target : int { T_LEADER = 0, T_PARTY, T_GYMS, T_EVENT, T_GAME };

  std::unique_ptr<pokemon::PokemonSnapshot> snapshot;
  bool loaded = false;
  bool hasStarter = false;
  int badges = 0;
  std::vector<std::string> waiting;  // one line per kind of event, the fights first
  bool hasEvents = false;
  std::vector<int> targets;  // focus order (button readers)
  int focus = 0;
  bool longHandled = false;
  InkSidePager sidePager;  // inkKeys(): a held key's page steps

  void load();
  void open(int target);
  void leave(InkTab tab);
  bool focused(int target) const;
};

#endif
