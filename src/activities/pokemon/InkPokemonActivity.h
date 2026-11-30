#pragma once

#if defined(CROSSINK_ENABLE_POKEMON)

#include <memory>
#include <vector>

#include "activities/Activity.h"
#include "activities/pokemon/PokemonActivity.h"
#include "pokemon/PokemonService.h"

// The new UI's Pokémon tab (design approved 2026-11-30): the leading Pokémon, the party, what is waiting on the road,
// and the bag, Pokédex, gyms and settings. Each part opens PokemonActivity on that section; leaving it comes back
// here.
class InkPokemonActivity final : public Activity {
 public:
  InkPokemonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput);
  void onEnter() override;
  void onExit() override;
  void loop() override;
  void render(RenderLock&&) override;

 private:
  enum Target : int { T_LEADER = 0, T_PARTY, T_EVENT, T_BAG, T_POKEDEX, T_GYMS, T_SETTINGS, T_STARTER };

  std::unique_ptr<pokemon::PokemonSnapshot> snapshot;
  bool loaded = false;
  bool hasStarter = false;
  std::vector<int> targets;  // focus order (button devices)
  int focus = 0;
  bool longHandled = false;

  void load();
  void open(int target);
  void leave(int tab);
};

#endif
