#include "InkPokemonActivity.h"

#if defined(CROSSINK_ENABLE_POKEMON)

#include <GfxRenderer.h>
#include <I18n.h>
#include <InkUi.h>
#include <Memory.h>
#include <PokemonSpecies.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "MappedInputManager.h"
#include "components/InkArt.h"
#include "components/InkTheme.h"
#include "components/TouchRegistry.h"
#include "components/pokemon/PokemonArtPath.h"

namespace {

constexpr int TAB_TODAY = 0, TAB_POKEMON = 2;
constexpr unsigned long HOLD_MS = 600;
constexpr int MAX_EVENT_ROWS = 3;

ink::Tabs tabs() {
  return {{tr(STR_INK_TODAY), tr(STR_LIBRARY), tr(STR_POKEMON), tr(STR_INK_APPS), tr(STR_SETTINGS_TITLE)},
          TAB_POKEMON};
}

std::string displayName(const pokemon::PokemonRecord& record) {
  const size_t len = strnlen(record.nickname.data(), record.nickname.size());
  if (len) return std::string(record.nickname.data(), len);
  const auto* species = pokemon::speciesData(record.speciesId);
  return species ? species->name : "???";
}

const char* speciesName(uint16_t speciesId) {
  const auto* species = pokemon::speciesData(speciesId);
  return species ? species->name : "???";
}

// One line for a waiting event, and whether it is a fight.
void describeEvent(const pokemon::PendingEvent& event, char* out, size_t len, bool& battle) {
  battle = false;
  switch (event.kind) {
    case pokemon::PendingEventKind::Trainer:
      battle = true;
      snprintf(out, len, tr(STR_INK_TRAINER_LV), static_cast<int>(event.level));
      break;
    case pokemon::PendingEventKind::Encounter:
      battle = true;
      snprintf(out, len, tr(STR_INK_WILD_LV), speciesName(event.speciesId), static_cast<int>(event.level));
      break;
    case pokemon::PendingEventKind::Evolution:
      snprintf(out, len, "%s", tr(STR_INK_EVENT_EVOLUTION));
      break;
    case pokemon::PendingEventKind::MoveLearn:
      snprintf(out, len, "%s", tr(STR_INK_EVENT_MOVE));
      break;
    default:
      snprintf(out, len, "%s", tr(STR_INK_EVENT_ITEM));
      break;
  }
}

}  // namespace

InkPokemonActivity::InkPokemonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PokemonTab", renderer, mappedInput) {}

void InkPokemonActivity::onEnter() {
  Activity::onEnter();
  renderer.setOrientation(GfxRenderer::Orientation::Portrait);
  load();
  requestUpdate();
}

void InkPokemonActivity::onExit() {
  snapshot.reset();
  Activity::onExit();
}

void InkPokemonActivity::load() {
  if (!snapshot) snapshot = makeUniqueNoThrow<pokemon::PokemonSnapshot>();
  loaded = snapshot && pokemon::devicePokemonService().loadSnapshot(*snapshot) == pokemon::ServiceStatus::Ok;
  hasStarter = loaded && snapshot->partyCount > 0;
  targets.clear();
  if (!hasStarter) {
    targets.push_back(T_STARTER);
  } else {
    targets.insert(targets.end(), {T_LEADER, T_PARTY});
    if (pokemon::pendingEventFront(snapshot->state) != nullptr) targets.push_back(T_EVENT);
    targets.insert(targets.end(), {T_BAG, T_POKEDEX, T_GYMS, T_SETTINGS});
  }
  focus = std::clamp(focus, 0, static_cast<int>(targets.size()) - 1);
}

void InkPokemonActivity::open(const int target) {
  using Section = PokemonActivity::Section;
  Section section = Section::Menu;
  switch (target) {
    case T_LEADER:
    case T_PARTY:
      section = Section::Party;
      break;
    case T_EVENT:
      section = Section::Event;
      break;
    case T_BAG:
      section = Section::Bag;
      break;
    case T_POKEDEX:
      section = Section::Pokedex;
      break;
    case T_GYMS:
      section = Section::Gyms;
      break;
    case T_SETTINGS:
      section = Section::Settings;
      break;
    default:  // T_STARTER: the game's own flow picks the first Pokémon
      break;
  }
  auto game = makeUniqueNoThrow<PokemonActivity>(renderer, mappedInput, section);
  if (!game) return;
  startActivityForResult(std::move(game), [this](const ActivityResult&) {
    load();
    requestUpdate();
  });
}

void InkPokemonActivity::leave(const int tab) {
  if (tab != TAB_TODAY) setInkPendingTab(tab);
  finish();
}

void InkPokemonActivity::loop() {
  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id != TAB_POKEMON) leave(id);
    return;
  }
  if (mappedInput.wasItemTapped(id)) {
    open(id);
    return;
  }
  using Button = MappedInputManager::Button;
  for (const Button button : {Button::Left, Button::Right}) {
    if (mappedInput.isPressed(button) && mappedInput.getHeldTime() >= HOLD_MS && !longHandled) {
      longHandled = true;
      leave(button == Button::Left ? 1 : 3);
      return;
    }
    if (mappedInput.wasReleased(button)) {
      if (longHandled) {
        longHandled = false;
        return;
      }
    }
  }
  const int n = static_cast<int>(targets.size());
  if (n > 0 && (mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::Left) ||
                mappedInput.wasReleased(Button::PageBack))) {
    focus = (focus + n - 1) % n;
    requestUpdate();
    return;
  }
  if (n > 0 && (mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::Right) ||
                mappedInput.wasReleased(Button::PageForward))) {
    focus = (focus + 1) % n;
    requestUpdate();
    return;
  }
  if (n > 0 && mappedInput.wasReleased(Button::Confirm)) {
    open(targets[focus]);
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) finish();
}

void InkPokemonActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();
  drawInkStatusBar(renderer);

  int top = t.statusH;
  if (t.touch) {
    ink::tabBar(renderer, t, tabs());
    for (int i = 0; i < ink::TAB_COUNT; ++i) {
      int x, y, w, h;
      ink::tabBarCell(renderer, t, i, x, y, w, h);
      touch.add(Rect{x, y, w, h}, i, TouchRegistry::Tab);
    }
    top = ink::screenTitle(renderer, t, top, tr(STR_POKEMON));
  } else {
    top = ink::tabStrip(renderer, t, top, tabs()) + t.gap;
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), "<", ">"};
    ink::keyHints(renderer, t, hints);
  }
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int ring = t.touch ? 0 : t.focusGap + t.focus;
  const auto focused = [&](int target) {
    return !t.touch && focus < static_cast<int>(targets.size()) && targets[focus] == target;
  };
  int y = top + ring;

  if (!loaded || !hasStarter) {
    const int h = ink::mm(t, 22.0f);
    ink::card(renderer, t, x, y, w, h, focused(T_STARTER));
    ink::icon(renderer, ink::Icon::Pokemon, x + t.pad + h / 3, y + h / 2, h / 2, t.border);
    const int tx = x + h * 2 / 3 + t.gap, tw = x + w - t.pad - tx;
    const int lh = renderer.getLineHeight(t.cardTitle.id);
    const auto lines = renderer.wrappedText(t.cardTitle.id, tr(STR_INK_PICK_STARTER), tw, 2, t.cardTitle.style);
    int ty = y + (h - lh * static_cast<int>(lines.size())) / 2;
    for (const auto& line : lines) {
      ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
      ty += lh;
    }
    touch.add(Rect{x, y, w, h}, T_STARTER, TouchRegistry::Item);
    renderer.displayBuffer();
    return;
  }

  // Leader card.
  const auto& leader = snapshot->party[0];
  const auto progress = pokemon::levelXpProgress(leader.totalXp);
  {
    const int art = ink::mm(t, 16.0f);
    const int textH = renderer.getLineHeight(t.title.id) + renderer.getLineHeight(t.secondary.id) * 2 + t.pad;
    const int h = std::max(art, textH) + 2 * t.pad;
    ink::card(renderer, t, x, y, w, h, focused(T_LEADER));
    char path[64]{};
    const int ax = x + t.pad, ay = y + (h - art) / 2;
    if (!inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(leader.speciesId, true, path, sizeof(path)), ax, ay,
                         art, art)) {
      ink::icon(renderer, ink::Icon::Pokemon, ax + art / 2, ay + art / 2, art * 2 / 3, t.border);
    }
    const int tx = ax + art + t.gap, tw = x + w - t.pad - tx;
    int ty = y + (h - textH) / 2;
    ink::textFit(renderer, t.title, tx, ty, displayName(leader).c_str(), tw);
    ty += renderer.getLineHeight(t.title.id);
    char line[64];
    snprintf(line, sizeof(line), "Lv %d", static_cast<int>(progress.level));
    ink::text(renderer, t.secondary, tx, ty, line);
    ty += renderer.getLineHeight(t.secondary.id) + t.pad / 2;
    if (progress.required == 0) {
      snprintf(line, sizeof(line), "%s", tr(STR_INK_MAX_LEVEL));
    } else {
      snprintf(line, sizeof(line), "%lu/%lu XP", static_cast<unsigned long>(progress.earned),
               static_cast<unsigned long>(progress.required));
    }
    const int lw = ink::textWidth(renderer, t.secondary, line);
    const int cy = ty + renderer.getLineHeight(t.secondary.id) / 2;
    const int barH = ink::mm(t, 1.4f);
    const int permille = progress.required ? static_cast<int>(1000ull * progress.earned / progress.required) : 1000;
    ink::progressBar(renderer, t, tx, cy - barH / 2, tw - lw - t.pad, barH, permille);
    ink::text(renderer, t.secondary, tx + tw - lw, ty, line);
    touch.add(Rect{x, y, w, h}, T_LEADER, TouchRegistry::Item);
    y += h + t.gap + ring;
  }

  // Party: six slots.
  {
    char label[48];
    snprintf(label, sizeof(label), tr(STR_INK_PARTY_COUNT), static_cast<int>(snapshot->partyCount),
             static_cast<int>(pokemon::PARTY_SIZE));
    y = ink::overline(renderer, t, x, y, label) + t.gap / 2;
    const int slots = static_cast<int>(pokemon::PARTY_SIZE);
    const int gap = t.gap / 2;
    const int s = (w - (slots - 1) * gap) / slots;
    const int lh = renderer.getLineHeight(t.caption.id);
    const int rowH = s + lh;
    if (focused(T_PARTY)) {
      const int o = t.focusGap + t.focus;
      renderer.drawRoundedRect(x - o, y - o, w + 2 * o, rowH + 2 * o, t.focus, t.radius + o, true);
    }
    for (int i = 0; i < slots; ++i) {
      const int sx = x + i * (s + gap);
      renderer.drawRoundedRect(sx, y, s, s, t.hairline + 1, t.radius, true);
      if (i < snapshot->partyCount) {
        const auto& member = snapshot->party[i];
        char path[64]{};
        inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(member.speciesId, false, path, sizeof(path)), sx + 2,
                        y + 2, s - 4, s - 4);
        char lv[12];
        snprintf(lv, sizeof(lv), "Lv %d", static_cast<int>(pokemon::levelForXp(member.totalXp)));
        ink::textCentred(renderer, t.caption, sx, s, y + s + lh / 2, lv);
      }
    }
    touch.add(Rect{x, y, w, rowH}, T_PARTY, TouchRegistry::Item);
    y += rowH + t.gap + ring;
  }

  // On the road: what is waiting, oldest first.
  {
    y = ink::overline(renderer, t, x, y, tr(STR_INK_ON_THE_ROAD)) + t.gap / 4;
    int shown = 0;
    const size_t pending = pokemon::pendingEventCount(snapshot->state);
    for (const auto& event : snapshot->state.pendingEvents) {
      if (event.kind == pokemon::PendingEventKind::None || shown >= MAX_EVENT_ROWS) continue;
      char text[64];
      bool battle = false;
      describeEvent(event, text, sizeof(text), battle);
      ink::row(renderer, t, x, y, w, text, battle ? tr(STR_INK_BATTLE) : tr(STR_OPEN),
               {focused(T_EVENT) && shown == 0, true, true});
      touch.add(Rect{x, y, w, t.rowH}, T_EVENT, TouchRegistry::Item);
      y += t.rowH;
      ++shown;
    }
    if (shown == 0) {
      ink::row(renderer, t, x, y, w, tr(STR_INK_ROAD_QUIET), nullptr, {false, false, true});
      y += t.rowH;
    } else if (pending > static_cast<size_t>(shown)) {
      char more[32];
      snprintf(more, sizeof(more), tr(STR_INK_MORE_WAITING), static_cast<int>(pending - shown));
      ink::text(renderer, t.caption, x, y + t.pad / 4, more);
      y += renderer.getLineHeight(t.caption.id) + t.pad / 2;
    }
    y += t.gap / 2;
  }

  // The rest of the game.
  {
    char bag[24], dex[24], gyms[24];
    int items = 0;
    for (const auto c : snapshot->state.bagCounts) items += c;
    for (const auto c : snapshot->state.itemCounts) items += c;
    snprintf(bag, sizeof(bag), "%d", items);
    snprintf(dex, sizeof(dex), "%d / %d", static_cast<int>(pokemon::countMarkedSpecies(snapshot->state.caughtSpecies)),
             static_cast<int>(pokemon::KANTO_SPECIES_COUNT));
    int badges = 0;
    for (int i = 0; i < 8; ++i) badges += (snapshot->state.battleProgress >> i) & 1;
    snprintf(gyms, sizeof(gyms), "%d / 8", badges);
    struct {
      int target;
      const char* label;
      const char* value;
    } rows[] = {{T_BAG, tr(STR_POKEMON_BAG), bag},
                {T_POKEDEX, tr(STR_POKEDEX), dex},
                {T_GYMS, tr(STR_POKEMON_GYM_BATTLE), gyms},
                {T_SETTINGS, tr(STR_POKEMON_SETTINGS), nullptr}};
    const int bottom =
        t.touch ? renderer.getScreenHeight() - t.tabBarH : renderer.getScreenHeight() - t.hintBarH;
    for (const auto& r : rows) {
      if (y + t.rowH > bottom) break;
      ink::row(renderer, t, x, y, w, r.label, r.value, {focused(r.target), true, true});
      touch.add(Rect{x, y, w, t.rowH}, r.target, TouchRegistry::Item);
      y += t.rowH;
    }
  }
  renderer.displayBuffer();
}

#endif
