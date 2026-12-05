#include "InkPokemonActivity.h"

#if defined(CROSSINK_ENABLE_POKEMON)

#include <GfxRenderer.h>
#include <I18n.h>
#include <InkUi.h>
#include <Memory.h>
#include <PokemonGame.h>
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
constexpr int MAX_EVENT_ROWS = 3;
constexpr int COMING_ROWS = 6;

ink::Tabs tabs() {
  return {{tr(STR_INK_TODAY), tr(STR_TAB_LIBRARY), tr(STR_POKEMON), tr(STR_INK_APPS), tr(STR_SETTINGS_TITLE)},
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

// The game's "coming up" counters: misses since the last guaranteed find, per track.
struct ComingRow {
  const char* label;
  uint8_t misses;
  uint8_t threshold;
};

ComingRow comingRow(const pokemon::PokemonState& s, int index) {
  switch (index) {
    case 0:
      return {tr(STR_POKEMON_ENCOUNTER), s.encounterMisses, pokemon::ENCOUNTER_MISSES_BEFORE_GUARANTEE};
    case 1:
      return {tr(STR_POKEMON_FIGHT), s.trainerMisses, pokemon::TRAINER_MISSES_BEFORE_GUARANTEE};
    case 2:
      return {tr(STR_POKEMON_BAG_BALLS), s.ballMisses, pokemon::BALL_MISSES_BEFORE_GUARANTEE};
    case 3:
      return {tr(STR_POKEMON_BAG_MEDICINE), s.medicineMisses, pokemon::ITEM_TRACK_MISSES_BEFORE_GUARANTEE};
    case 4:
      return {tr(STR_POKEMON_BAG_MACHINES), s.machineMisses, pokemon::ITEM_TRACK_MISSES_BEFORE_GUARANTEE};
    default:
      return {tr(STR_POKEMON_BAG_EVOLUTION),
              std::min<uint8_t>(s.itemMisses, pokemon::HOURLY_ITEM_MISSES_BEFORE_GUARANTEE),
              pokemon::HOURLY_ITEM_MISSES_BEFORE_GUARANTEE};
  }
}

}  // namespace

InkPokemonActivity::InkPokemonActivity(GfxRenderer& renderer, MappedInputManager& mappedInput)
    : Activity("PokemonTab", renderer, mappedInput) {}

void InkPokemonActivity::onEnter() {
  Activity::onEnter();
  longHandled = inkTabKeyStillHeld(mappedInput);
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
  buildBlocks();
  targets.clear();
  for (const auto& b : blocks) {
    if (b.target != T_NONE && std::find(targets.begin(), targets.end(), b.target) == targets.end()) {
      targets.push_back(b.target);
    }
    if (b.target2 != T_NONE) targets.push_back(b.target2);
  }
  focus = std::clamp(focus, 0, std::max(0, static_cast<int>(targets.size()) - 1));
  scroll = std::clamp(scroll, 0, std::max(0, contentHeight() - (areaBottom() - areaTop())));
}

// The page as a column of blocks; heights from the theme so every device gets the same millimetres.
void InkPokemonActivity::buildBlocks() {
  const auto& t = inkTheme(renderer);
  blocks.clear();
  const int overlineH = renderer.getLineHeight(t.caption.id) + t.gap / 2;
  if (!hasStarter) {
    blocks.push_back({BlockKind::Leader, ink::mm(t, 22.0f) + t.gap, T_STARTER, T_NONE, 0});
    return;
  }
  const int leaderH = std::max(ink::mm(t, 16.0f), renderer.getLineHeight(t.title.id) +
                                                      2 * renderer.getLineHeight(t.secondary.id) + t.pad) +
                      2 * t.pad;
  blocks.push_back({BlockKind::Leader, leaderH + t.gap, T_LEADER, T_NONE, 0});

  const int slots = static_cast<int>(pokemon::PARTY_SIZE);
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int s = (w - (slots - 1) * (t.gap / 2)) / slots;
  blocks.push_back({BlockKind::Overline, overlineH, T_NONE, T_NONE, 0});
  blocks.push_back({BlockKind::Party, s + renderer.getLineHeight(t.caption.id) + t.gap, T_PARTY, T_NONE, 0});

  blocks.push_back({BlockKind::Overline, overlineH, T_NONE, T_NONE, 1});
  int shown = 0, index = 0;
  for (const auto& event : snapshot->state.pendingEvents) {
    if (event.kind != pokemon::PendingEventKind::None && shown < MAX_EVENT_ROWS) {
      blocks.push_back({BlockKind::Event, t.rowH, shown == 0 ? T_EVENT : T_NONE, T_NONE, index});
      ++shown;
    }
    ++index;
  }
  if (shown == 0) {
    blocks.push_back({BlockKind::Quiet, t.rowH, T_NONE, T_NONE, 0});
  } else if (pokemon::pendingEventCount(snapshot->state) > static_cast<size_t>(shown)) {
    blocks.push_back({BlockKind::More, renderer.getLineHeight(t.caption.id) + t.pad / 2, T_NONE, T_NONE, shown});
  }

  // The game's own menu, two sections a row.
  blocks.push_back({BlockKind::Overline, t.gap / 2 + overlineH, T_NONE, T_NONE, 2});
  const int tileH = t.controlH + t.pad + t.gap / 2;
  blocks.push_back({BlockKind::Tiles, tileH, T_BAG, T_POKEDEX, 0});
  blocks.push_back({BlockKind::Tiles, tileH, T_PC, T_PC_ORDER, 0});
  blocks.push_back({BlockKind::Tiles, tileH, T_GYMS, T_CARD, 0});
  blocks.push_back({BlockKind::Tiles, tileH, T_SETTINGS, T_NONE, 0});

  blocks.push_back({BlockKind::ComingTitle, t.gap / 2 + overlineH, T_NONE, T_NONE, 0});
  for (int i = 0; i < COMING_ROWS; ++i) {
    blocks.push_back({BlockKind::Coming, renderer.getLineHeight(t.secondary.id) + t.pad / 2, T_NONE, T_NONE, i});
  }
}

int InkPokemonActivity::areaTop() const {
  const auto& t = inkTheme(renderer);
  if (t.touch) return t.statusH + renderer.getLineHeight(t.title.id) + t.gap;
  return t.statusH + t.tabStripH + t.gap + t.focusGap + t.focus;
}

int InkPokemonActivity::areaBottom() const {
  const auto& t = inkTheme(renderer);
  return t.touch ? renderer.getScreenHeight() - t.tabBarH : renderer.getScreenHeight() - t.hintBarH;
}

int InkPokemonActivity::contentHeight() const {
  int h = 0;
  for (const auto& b : blocks) h += b.height;
  return h;
}

// Scrolls just enough to show the block holding `target`.
void InkPokemonActivity::scrollTo(const int target) {
  const int visible = areaBottom() - areaTop();
  int y = 0;
  for (const auto& b : blocks) {
    if (b.target == target || b.target2 == target) {
      if (y < scroll) scroll = y;
      if (y + b.height > scroll + visible) scroll = y + b.height - visible;
      break;
    }
    y += b.height;
  }
  scroll = snappedScroll(std::clamp(scroll, 0, std::max(0, contentHeight() - visible)));
}

// Only whole blocks are drawn, so a scroll that starts inside a block (the tall leader card) left its height blank at
// the top: start at the next block instead (the previous one when moving towards the top).
int InkPokemonActivity::snappedScroll(const int value, const bool towardsTop) const {
  int y = 0;
  for (const auto& b : blocks) {
    if (y >= value) return y;
    if (towardsTop && y + b.height > value) return y;
    y += b.height;
  }
  return value;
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
    case T_PC:
      section = Section::Pc;
      break;
    case T_PC_ORDER:
      section = Section::PcOrder;
      break;
    case T_GYMS:
      section = Section::Gyms;
      break;
    case T_CARD:
      section = Section::TrainerCard;
      break;
    case T_SETTINGS:
      section = Section::Settings;
      break;
    case T_STARTER:
      break;  // the game's own flow picks the first Pokémon
    default:
      return;
  }
  auto game = makeUniqueNoThrow<PokemonActivity>(renderer, mappedInput, section);
  if (!game) return;
  startActivityForResult(std::move(game), [this](const ActivityResult&) {
    load();
    requestUpdate();
  });
}

void InkPokemonActivity::leave(const int tab) {
  if (tab == TAB_TODAY) {
    finish();  // Home is underneath
    return;
  }
  openInkTab(tab);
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
  const int visible = areaBottom() - areaTop();
  const int maxScroll = std::max(0, contentHeight() - visible);
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
    const bool down = swipe == MappedInputManager::SwipeDir::Up;
    const int next = snappedScroll(std::clamp(scroll + (down ? 1 : -1) * visible * 2 / 3, 0, maxScroll), !down);
    if (next != scroll) {
      scroll = next;
      requestUpdate();
    }
    return;
  }
  using Button = MappedInputManager::Button;
  // Left/Right change tab (the strip at the top), Up/Down move the focus.
  if (const int step = inkTabStep(mappedInput, longHandled)) {
    if (step != INK_TAB_SWALLOWED) leave(step < 0 ? 1 : 3);
    return;
  }
  const int n = static_cast<int>(targets.size());
  if (n > 0 && (mappedInput.wasReleased(Button::Up) || mappedInput.wasReleased(Button::PageBack))) {
    focus = (focus + n - 1) % n;
    scrollTo(targets[focus]);
    requestUpdate();
    return;
  }
  if (n > 0 && (mappedInput.wasReleased(Button::Down) || mappedInput.wasReleased(Button::PageForward))) {
    focus = (focus + 1) % n;
    scrollTo(targets[focus]);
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

  if (t.touch) {
    ink::tabBar(renderer, t, tabs());
    for (int i = 0; i < ink::TAB_COUNT; ++i) {
      int x, y, w, h;
      ink::tabBarCell(renderer, t, i, x, y, w, h);
      touch.add(Rect{x, y, w, h}, i, TouchRegistry::Tab);
    }
    ink::screenTitle(renderer, t, t.statusH, tr(STR_POKEMON));
  } else {
    ink::tabStrip(renderer, t, t.statusH, tabs());
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), "<", ">"};
    ink::keyHints(renderer, t, hints);
  }
  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int top = areaTop(), bottom = areaBottom();
  const auto focused = [&](int target) {
    return !t.touch && target != T_NONE && focus < static_cast<int>(targets.size()) && targets[focus] == target;
  };

  int y = top - scroll;
  for (const auto& b : blocks) {
    const int by = y;
    y += b.height;
    // Only whole blocks are drawn, so nothing runs under the title or the tab bar.
    if (by < top || by + b.height > bottom + 1) continue;
    switch (b.kind) {
      case BlockKind::Leader: {
        const int h = b.height - t.gap;
        ink::card(renderer, t, x, by, w, h, focused(b.target));
        touch.add(Rect{x, by, w, h}, b.target, TouchRegistry::Item);
        if (!hasStarter) {
          ink::icon(renderer, ink::Icon::Pokemon, x + t.pad + h / 3, by + h / 2, h / 2, t.border);
          const int tx = x + h * 2 / 3 + t.gap, tw = x + w - t.pad - tx;
          const int lh = renderer.getLineHeight(t.cardTitle.id);
          const auto lines = renderer.wrappedText(t.cardTitle.id, tr(STR_INK_PICK_STARTER), tw, 2, t.cardTitle.style);
          int ty = by + (h - lh * static_cast<int>(lines.size())) / 2;
          for (const auto& line : lines) {
            ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
            ty += lh;
          }
          break;
        }
        const auto& leader = snapshot->party[0];
        const auto progress = pokemon::levelXpProgress(leader.totalXp);
        const int art = ink::mm(t, 16.0f);
        const int ax = x + t.pad, ay = by + (h - art) / 2;
        char path[64]{};
        if (!inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(leader.speciesId, true, path, sizeof(path)), ax,
                             ay, art, art)) {
          ink::icon(renderer, ink::Icon::Pokemon, ax + art / 2, ay + art / 2, art * 2 / 3, t.border);
        }
        const int textH = renderer.getLineHeight(t.title.id) + 2 * renderer.getLineHeight(t.secondary.id) + t.pad;
        const int tx = ax + art + t.gap, tw = x + w - t.pad - tx;
        int ty = by + (h - textH) / 2;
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
        break;
      }
      case BlockKind::Overline: {
        char label[48];
        if (b.index == 0) {
          snprintf(label, sizeof(label), tr(STR_INK_PARTY_COUNT), static_cast<int>(snapshot->partyCount),
                   static_cast<int>(pokemon::PARTY_SIZE));
        } else if (b.index == 1) {
          snprintf(label, sizeof(label), "%s", tr(STR_INK_ON_THE_ROAD));
        } else {
          snprintf(label, sizeof(label), "%s", tr(STR_INK_GAME));
        }
        ink::overline(renderer, t, x, by + b.height - renderer.getLineHeight(t.caption.id) - t.gap / 2, label);
        break;
      }
      case BlockKind::Party: {
        const int slots = static_cast<int>(pokemon::PARTY_SIZE);
        const int gap = t.gap / 2;
        const int s = (w - (slots - 1) * gap) / slots;
        const int lh = renderer.getLineHeight(t.caption.id);
        if (focused(T_PARTY)) {
          const int o = t.focusGap + t.focus;
          renderer.drawRoundedRect(x - o, by - o, w + 2 * o, s + lh + 2 * o, t.focus, t.radius + o, true);
        }
        for (int i = 0; i < slots; ++i) {
          const int sx = x + i * (s + gap);
          renderer.drawRoundedRect(sx, by, s, s, t.hairline + 1, t.radius, true);
          if (i >= snapshot->partyCount) continue;
          const auto& member = snapshot->party[i];
          // The large 1-bit art, cropped: the small sprites are grey and blur at this size.
          char path[64]{};
          inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(member.speciesId, true, path, sizeof(path)), sx + 3,
                          by + 3, s - 6, s - 6);
          char lv[12];
          snprintf(lv, sizeof(lv), "Lv %d", static_cast<int>(pokemon::levelForXp(member.totalXp)));
          ink::textCentred(renderer, t.caption, sx, s, by + s + lh / 2, lv);
        }
        touch.add(Rect{x, by, w, s + lh}, T_PARTY, TouchRegistry::Item);
        break;
      }
      case BlockKind::Event: {
        char text[64];
        bool battle = false;
        describeEvent(snapshot->state.pendingEvents[b.index], text, sizeof(text), battle);
        ink::row(renderer, t, x, by, w, text, battle ? tr(STR_INK_BATTLE) : tr(STR_OPEN),
                 {focused(b.target), true, true});
        touch.add(Rect{x, by, w, t.rowH}, T_EVENT, TouchRegistry::Item);
        break;
      }
      case BlockKind::Quiet:
        ink::row(renderer, t, x, by, w, tr(STR_INK_ROAD_QUIET), nullptr, {false, false, true});
        break;
      case BlockKind::More: {
        char more[40];
        snprintf(more, sizeof(more), tr(STR_INK_MORE_WAITING),
                 static_cast<int>(pokemon::pendingEventCount(snapshot->state)) - b.index);
        ink::text(renderer, t.caption, x, by + t.pad / 4, more);
        break;
      }
      case BlockKind::Tiles: {
        const int gap = t.gap / 2;
        const int tw = (w - gap) / 2;
        const int th = b.height - t.gap / 2;
        for (int side = 0; side < 2; ++side) {
          const int target = side == 0 ? b.target : b.target2;
          if (target == T_NONE) continue;
          const int tx = x + side * (tw + gap);
          char value[24] = "";
          const char* label = "";
          switch (target) {
            case T_BAG: {
              int items = 0;
              for (const auto c : snapshot->state.bagCounts) items += c;
              for (const auto c : snapshot->state.itemCounts) items += c;
              label = tr(STR_POKEMON_BAG);
              snprintf(value, sizeof(value), "%d", items);
              break;
            }
            case T_POKEDEX:
              label = tr(STR_POKEDEX);
              snprintf(value, sizeof(value), "%d/%d",
                       static_cast<int>(pokemon::countMarkedSpecies(snapshot->state.caughtSpecies)),
                       static_cast<int>(pokemon::KANTO_SPECIES_COUNT));
              break;
            case T_PC:
              label = tr(STR_POKEMON_PC_BOX);
              // ownedCount counts the party too; the PC Box screen lists the rest.
              snprintf(value, sizeof(value), "%lu",
                       static_cast<unsigned long>(snapshot->ownedCount > snapshot->partyCount
                                                      ? snapshot->ownedCount - snapshot->partyCount
                                                      : 0));
              break;
            case T_PC_ORDER:
              label = tr(STR_POKEMON_PC_SORT);
              break;
            case T_GYMS: {
              int badges = 0;
              for (int i = 0; i < 8; ++i) badges += (snapshot->state.battleProgress >> i) & 1;
              label = tr(STR_POKEMON_GYM_BATTLE);
              snprintf(value, sizeof(value), "%d/8", badges);
              break;
            }
            case T_CARD:
              label = tr(STR_POKEMON_TRAINER_CARD);
              break;
            default:
              label = tr(STR_POKEMON_SETTINGS);
              break;
          }
          const bool sel = focused(target);
          if (sel) renderer.fillRoundedRect(tx, by, tw, th, t.radius, Color::Black);
          renderer.drawRoundedRect(tx, by, tw, th, t.border, t.radius, true);
          const int cy = by + th / 2;
          const int vw = value[0] ? ink::textWidth(renderer, t.secondary, value) : 0;
          ink::textFit(renderer, t.body, tx + t.pad, ink::textTopForCentre(renderer, t.body, cy), label,
                       tw - 2 * t.pad - (vw ? vw + t.pad : 0), !sel);
          if (vw) {
            ink::text(renderer, t.secondary, tx + tw - t.pad - vw, ink::textTopForCentre(renderer, t.secondary, cy),
                      value, !sel);
          }
          touch.add(Rect{tx, by, tw, th}, target, TouchRegistry::Item);
        }
        break;
      }
      case BlockKind::ComingTitle:
        ink::overline(renderer, t, x, by + b.height - renderer.getLineHeight(t.caption.id) - t.gap / 2,
                      tr(STR_INK_COMING_UP));
        break;
      case BlockKind::Coming: {
        const ComingRow row = comingRow(snapshot->state, b.index);
        const uint8_t misses = std::min(row.misses, row.threshold);
        const int cy = by + b.height / 2;
        const int labelW = w * 2 / 5;
        ink::textFit(renderer, t.secondary, x, ink::textTopForCentre(renderer, t.secondary, cy), row.label, labelW);
        char frac[12];
        snprintf(frac, sizeof(frac), "%u/%u", misses, row.threshold);
        const int fw = ink::textWidth(renderer, t.secondary, "00/00");
        const int barX = x + labelW + t.pad;
        const int barW = w - labelW - t.pad - fw - t.pad;
        const int barH = ink::mm(t, 1.2f);
        ink::progressBar(renderer, t, barX, cy - barH / 2, barW, barH,
                         row.threshold ? 1000 * misses / row.threshold : 0);
        ink::text(renderer, t.secondary, x + w - fw, ink::textTopForCentre(renderer, t.secondary, cy), frac);
        break;
      }
    }
  }

  // Scroll mark when the page is taller than the screen.
  const int visible = bottom - top;
  const int total = contentHeight();
  if (total > visible) {
    const int thumbH = std::max(t.pad * 2, visible * visible / total);
    const int thumbY = top + (visible - thumbH) * scroll / std::max(1, total - visible);
    renderer.fillRect(renderer.getScreenWidth() - t.margin / 2 - t.border, thumbY, t.border, thumbH, true);
  }
  renderer.displayBuffer();
}

#endif
