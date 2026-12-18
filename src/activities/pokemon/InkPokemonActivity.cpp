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

constexpr int COMING_ROWS = 6;
constexpr int GYM_BADGES = 8;
constexpr size_t MAX_WILD_LINES = 4;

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
  focus = -1;  // load() puts it on the button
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
  badges = 0;
  waiting.clear();
  if (hasStarter) {
    for (int i = 0; i < GYM_BADGES; ++i) badges += (snapshot->state.battleProgress >> i) & 1;
    // One line per kind: the trainers counted, each wild Pokémon named, then evolution, a move, items.
    int trainers = 0;
    bool evolution = false, move = false, item = false;
    std::vector<std::string> wild;
    char line[80];
    for (const auto& event : snapshot->state.pendingEvents) {
      switch (event.kind) {
        case pokemon::PendingEventKind::None:
          break;
        case pokemon::PendingEventKind::Trainer:
          ++trainers;
          break;
        case pokemon::PendingEventKind::Encounter:
          if (wild.size() < MAX_WILD_LINES) {
            snprintf(line, sizeof(line), tr(STR_INK_WILD_LV), speciesName(event.speciesId),
                     static_cast<int>(event.level));
            wild.emplace_back(line);
          }
          break;
        case pokemon::PendingEventKind::Evolution:
          evolution = true;
          break;
        case pokemon::PendingEventKind::MoveLearn:
          move = true;
          break;
        default:
          item = true;
          break;
      }
    }
    if (trainers == 1) {
      waiting.emplace_back(tr(STR_INK_TRAINER_WAITING));
    } else if (trainers > 1) {
      snprintf(line, sizeof(line), tr(STR_INK_TRAINERS_WAITING), trainers);
      waiting.emplace_back(line);
    }
    for (auto& w : wild) waiting.push_back(std::move(w));
    if (evolution) waiting.emplace_back(tr(STR_INK_EVENT_EVOLUTION));
    if (move) waiting.emplace_back(tr(STR_INK_EVENT_MOVE));
    if (item) waiting.emplace_back(tr(STR_INK_EVENT_ITEM));
  }
  hasEvents = !waiting.empty();
  targets.clear();
  if (hasStarter) {
    targets.push_back(T_LEADER);
    targets.push_back(T_PARTY);
  }
  if (hasEvents) targets.push_back(T_EVENT);
  targets.push_back(T_GAME);
  const int n = static_cast<int>(targets.size());
  focus = focus < 0 ? n - 1 : std::clamp(focus, 0, n - 1);
}

bool InkPokemonActivity::focused(const int target) const {
  return !inkTheme(renderer).touch && focus >= 0 && focus < static_cast<int>(targets.size()) &&
         targets[focus] == target;
}

void InkPokemonActivity::open(const int target) {
  using Section = PokemonActivity::Section;
  Section section = Section::Menu;
  switch (target) {
    case T_LEADER:
    case T_PARTY:
      if (hasStarter) section = Section::Party;
      break;
    case T_GYMS:
      if (hasStarter) section = Section::Gyms;
      break;
    case T_EVENT:
      section = Section::Event;
      break;
    case T_GAME:
      break;  // the game's menu (or its own flow to pick the first Pokémon)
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

void InkPokemonActivity::leave(const InkTab tab) {
  if (tab == InkTab::Today) {
    finish();  // Home is underneath
    return;
  }
  openInkTab(tab);
}

void InkPokemonActivity::loop() {
  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id != static_cast<int>(InkTab::Pokemon)) leave(static_cast<InkTab>(id));
    return;
  }
  if (mappedInput.wasItemTapped(id)) {
    open(id);
    return;
  }
  using Button = MappedInputManager::Button;
  // inkKeys(): a tab change, or a step through the parts (a move, a side key or a page).
  const InkKeys keys = inkKeys(mappedInput, longHandled, sidePager);
  if (keys.tab) {
    leave(inkTabNeighbour(InkTab::Pokemon, keys.tab));
    return;
  }
  if (keys.swallowed) return;
  const int n = static_cast<int>(targets.size());
  if (const int step = keys.move ? keys.move : (keys.side ? keys.side : keys.page); n > 0 && step) {
    focus = (focus + (step < 0 ? n - 1 : 1)) % n;
    requestUpdate();
    return;
  }
  if (n > 0 && mappedInput.wasReleased(Button::Confirm)) {
    open(targets[focus]);
    return;
  }
  if (mappedInput.wasReleased(Button::Back)) finish();
}

// Laid out to fit the screen between the title and the button: the parts at their smallest first; what is left
// shows more waiting lines, then grows the art, then the gaps. Without the room the counters go first.
void InkPokemonActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();
  drawInkStatusBar(renderer);
  if (!t.touch) {
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
    ink::keyHints(renderer, t, hints);
  }
  const int bottom = drawInkTabs(renderer, InkTab::Pokemon);
  int y = ink::screenTitle(renderer, t, inkContentTop(renderer), tr(STR_POKEMON));

  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int ring = t.touch ? 0 : t.focusGap + t.focus;
  const int btnH = inkGameButtonHeight(renderer);
  const int btnY = bottom - t.gap / 2 - ring - btnH;
  const int capH = renderer.getLineHeight(t.caption.id);
  const int secH = renderer.getLineHeight(t.secondary.id);
  const int bodyH = renderer.getLineHeight(t.body.id);
  const int titleH = renderer.getLineHeight(t.title.id);
  const int under = t.gap / 3;  // between an overline and what it names

  char buttonLabel[48];
  snprintf(buttonLabel, sizeof(buttonLabel), tr(STR_INK_PLAY_GAME), tr(STR_POKEMON));
  const auto ringAround = [&](const int rx, const int ry, const int rw, const int rh) {
    const int o = t.focusGap + t.focus;
    renderer.drawRoundedRect(rx - o, ry - o, rw + 2 * o, rh + 2 * o, t.focus, t.radius + o, true);
  };

  if (!hasStarter) {
    // The first Pokémon is still to pick: one card that says so, then the button.
    const int h = std::min(ink::mm(t, 22.0f), btnY - t.gap - y - ring);
    y += ring;
    ink::card(renderer, t, x, y, w, h);
    ink::icon(renderer, ink::Icon::Pokemon, x + t.pad + h / 3, y + h / 2, h / 2, t.border);
    const int tx = x + h * 2 / 3 + t.gap, tw = x + w - t.pad - tx;
    const int lh = renderer.getLineHeight(t.cardTitle.id);
    const auto lines = renderer.wrappedText(t.cardTitle.id, tr(STR_INK_PICK_STARTER), tw, 2, t.cardTitle.style);
    int ty = y + (h - lh * static_cast<int>(lines.size())) / 2;
    for (const auto& line : lines) {
      ink::text(renderer, t.cardTitle, tx, ty, line.c_str());
      ty += lh;
    }
    touch.add(Rect{x, y, w, h}, T_GAME, TouchRegistry::Item);
    drawInkGameButton(renderer, x, btnY, w, buttonLabel, focused(T_GAME));
    touch.add(Rect{x, btnY, w, btnH}, T_GAME, TouchRegistry::Item);
    renderer.displayBuffer();
    return;
  }

  // --- Sizes at their smallest ---
  int art = ink::mm(t, 8.0f);
  const int textBlock = titleH + secH + t.pad / 2;
  const auto cardHeight = [&](const int a) { return std::max(a, textBlock) + 2 * t.pad; };
  const int slots = static_cast<int>(pokemon::PARTY_SIZE);
  const int slotGap = t.gap / 2;
  const int slot = std::min((w - (slots - 1) * slotGap) / slots, ink::mm(t, 13.0f));
  char partyLabel[48];
  snprintf(partyLabel, sizeof(partyLabel), tr(STR_INK_PARTY_COUNT), static_cast<int>(snapshot->partyCount),
           static_cast<int>(pokemon::PARTY_SIZE));
  char badgeLabel[32];
  snprintf(badgeLabel, sizeof(badgeLabel), tr(STR_INK_BADGES), badges);
  const int dot = std::max(6, capH / 2);
  const int dotGap = std::max(2, dot / 3);
  const int badgesW = ink::textWidth(renderer, t.caption, badgeLabel) + t.gap / 3 + GYM_BADGES * dot +
                      (GYM_BADGES - 1) * dotGap;
  const bool badgesOwnLine = ink::textWidth(renderer, t.caption, partyLabel) + t.gap + badgesW > w;
  const int partyH = capH + (badgesOwnLine ? capH + under : 0) + under + slot + capH;
  const int colGap = t.gap;
  // Two columns when the widest label, a short bar and "00/00" fit in half the width (every reader so far).
  int labelNeed = 0;
  for (int i = 0; i < COMING_ROWS; ++i) {
    labelNeed = std::max(labelNeed, ink::textWidth(renderer, t.secondary, comingRow(snapshot->state, i).label));
  }
  const int fracW = ink::textWidth(renderer, t.secondary, "00/00");
  const bool twoColumns = (w - colGap) / 2 >= labelNeed + fracW + t.pad + t.pad / 2 + ink::mm(t, 4.0f);
  const int comingRowH = secH;
  const int comingH = capH + under + (twoColumns ? COMING_ROWS / 2 : COMING_ROWS) * comingRowH;
  const int waitingTop = capH + under;

  int gapY = t.gap;
  const int avail = btnY - t.gap - ring - y;
  bool showComing = true;
  int fixed = cardHeight(art) + partyH + waitingTop + bodyH + comingH + 3 * gapY + 2 * ring;
  if (fixed > avail) {
    showComing = false;
    fixed -= comingH + gapY;
  }
  int extra = std::max(0, avail - fixed);
  const int lineCount = std::max<int>(1, static_cast<int>(waiting.size()));
  const int lines = std::min(lineCount, 1 + extra / bodyH);
  extra -= (lines - 1) * bodyH;
  // A larger screen: the art grows (up to 22 mm), then the gaps (up to 5 mm more each).
  const int grow = std::min(extra / 2, std::max(0, ink::mm(t, 22.0f) - art));
  const int before = cardHeight(art);
  art += grow;
  extra -= cardHeight(art) - before;
  gapY += std::min(extra / (showComing ? 4 : 3), ink::mm(t, 5.0f));

  // --- The leading Pokémon ---
  y += ring;
  const int cardH = cardHeight(art);
  ink::card(renderer, t, x, y, w, cardH, focused(T_LEADER));
  touch.add(Rect{x, y, w, cardH}, T_LEADER, TouchRegistry::Item);
  {
    const auto& leader = snapshot->party[0];
    const auto progress = pokemon::levelXpProgress(leader.totalXp);
    const int ax = x + t.pad, ay = y + (cardH - art) / 2;
    char path[64]{};
    if (!inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(leader.speciesId, true, path, sizeof(path)), ax, ay,
                         art, art)) {
      ink::icon(renderer, ink::Icon::Pokemon, ax + art / 2, ay + art / 2, art * 2 / 3, t.border);
    }
    const int tx = ax + art + t.gap, tw = x + w - t.pad - tx;
    int ty = y + (cardH - textBlock) / 2;
    ink::textFit(renderer, t.title, tx, ty, displayName(leader).c_str(), tw);
    ty += titleH + t.pad / 2;
    char lv[16];
    snprintf(lv, sizeof(lv), "Lv %d", static_cast<int>(progress.level));
    const ink::Font lvFont{t.secondary.id, EpdFontFamily::BOLD};
    const int lvW = ink::textWidth(renderer, lvFont, lv);
    ink::text(renderer, lvFont, tx, ty, lv);
    char tail[24];
    if (progress.required == 0) {
      snprintf(tail, sizeof(tail), "%s", tr(STR_INK_MAX_LEVEL));
    } else {
      snprintf(tail, sizeof(tail), "%d%%", static_cast<int>(100ull * progress.earned / progress.required));
    }
    const int tailW = ink::textWidth(renderer, t.secondary, tail);
    const int barX = tx + lvW + t.pad, barW = tx + tw - tailW - t.pad - barX;
    if (barW > t.gap && progress.required) {
      const int barH = ink::mm(t, 1.4f);
      ink::progressBar(renderer, t, barX, ty + secH / 2 - barH / 2, barW, barH,
                       static_cast<int>(1000ull * progress.earned / progress.required));
    }
    ink::text(renderer, t.secondary, tx + tw - tailW, ty, tail);
  }
  y += cardH + ring + gapY;

  // --- The party, the badges beside its title (or under it) ---
  {
    ink::overline(renderer, t, x, y, partyLabel);
    const int by = badgesOwnLine ? y + capH + under : y;
    int bx = badgesOwnLine ? x : x + w - badgesW;
    ink::text(renderer, t.caption, bx, by, badgeLabel);
    bx += ink::textWidth(renderer, t.caption, badgeLabel) + t.gap / 3;
    const int dy = by + (capH - dot) / 2;
    for (int i = 0; i < GYM_BADGES; ++i) {
      const int dx = bx + i * (dot + dotGap);
      if (i < badges) {
        renderer.fillRoundedRect(dx, dy, dot, dot, dot / 2, Color::Black);
      } else {
        renderer.drawRoundedRect(dx, dy, dot, dot, std::max(1, t.border - 1), dot / 2, true);
      }
    }
    touch.add(Rect{badgesOwnLine ? x : x + w - badgesW, by, badgesW, capH}, T_GYMS, TouchRegistry::Item);
    y = (badgesOwnLine ? by : y) + capH + under;
    const int lh = capH;
    for (int i = 0; i < slots; ++i) {
      const int sx = x + i * (slot + slotGap);
      renderer.drawRoundedRect(sx, y, slot, slot, t.hairline + 1, t.radius, true);
      if (i >= snapshot->partyCount) continue;
      const auto& member = snapshot->party[i];
      // The large 1-bit art, cropped: the small sprites are grey and blur at this size.
      char path[64]{};
      inkDrawPixelArt(renderer, pokemon::pokemonSpeciesArtPath(member.speciesId, true, path, sizeof(path)), sx + 3,
                      y + 3, slot - 6, slot - 6);
      char lv[12];
      snprintf(lv, sizeof(lv), "Lv %d", static_cast<int>(pokemon::levelForXp(member.totalXp)));
      ink::textCentred(renderer, t.caption, sx, slot, y + slot + lh / 2, lv);
    }
    const int rowW = slots * slot + (slots - 1) * slotGap;
    if (focused(T_PARTY)) ringAround(x, y, rowW, slot + lh);
    touch.add(Rect{x, y, rowW, slot + lh}, T_PARTY, TouchRegistry::Item);
    y += slot + lh;
  }
  y += gapY;

  // --- What waits on the road ---
  {
    char label[48];
    const int count = static_cast<int>(pokemon::pendingEventCount(snapshot->state));
    if (count > 0) {
      snprintf(label, sizeof(label), "%s (%d)", tr(STR_INK_WAITING), count);
    } else {
      snprintf(label, sizeof(label), "%s", tr(STR_INK_WAITING));
    }
    ink::overline(renderer, t, x, y, label);
    const int listTop = y + capH + under;
    int ly = listTop;
    if (!hasEvents) {
      ink::textFit(renderer, t.secondary, x, ly + (bodyH - secH) / 2, tr(STR_INK_ROAD_QUIET), w);
      ly += bodyH;
    } else {
      const int total = static_cast<int>(waiting.size());
      const bool cut = total > lines;
      const int shown = cut ? lines - 1 : total;
      for (int i = 0; i < shown; ++i) {
        drawInkBulletLine(renderer, x, ly, w, waiting[i].c_str());
        ly += bodyH;
      }
      if (cut) {
        char more[48];
        snprintf(more, sizeof(more), tr(STR_INK_MORE_WAITING), total - shown);
        drawInkBulletLine(renderer, x, ly, w, more);
        ly += bodyH;
      }
      if (focused(T_EVENT)) ringAround(x, listTop, w, ly - listTop);
      touch.add(Rect{x, listTop, w, ly - listTop}, T_EVENT, TouchRegistry::Item);
    }
    y = ly;
  }

  // --- Coming up: two columns where they fit ---
  if (showComing) {
    y += gapY;
    ink::overline(renderer, t, x, y, tr(STR_INK_COMING_UP));
    y += capH + under;
    const int colW = twoColumns ? (w - colGap) / 2 : w;
    const int labelW = std::min(colW / 2, labelNeed);
    for (int i = 0; i < COMING_ROWS; ++i) {
      const int col = twoColumns ? i / (COMING_ROWS / 2) : 0;
      const int rowIndex = twoColumns ? i % (COMING_ROWS / 2) : i;
      const int cx = x + col * (colW + colGap);
      const int cy = y + rowIndex * comingRowH + comingRowH / 2;
      const ComingRow row = comingRow(snapshot->state, i);
      const uint8_t misses = std::min(row.misses, row.threshold);
      ink::textFit(renderer, t.secondary, cx, ink::textTopForCentre(renderer, t.secondary, cy), row.label, labelW);
      char frac[12];
      snprintf(frac, sizeof(frac), "%u/%u", misses, row.threshold);
      const int barX = cx + labelW + t.pad;
      const int barW = colW - labelW - t.pad - t.pad / 2 - fracW;
      const int barH = ink::mm(t, 1.2f);
      if (barW > t.gap) {
        ink::progressBar(renderer, t, barX, cy - barH / 2, barW, barH,
                         row.threshold ? 1000 * misses / row.threshold : 0);
      }
      const int fw = ink::textWidth(renderer, t.secondary, frac);
      ink::text(renderer, t.secondary, cx + colW - fw, ink::textTopForCentre(renderer, t.secondary, cy), frac);
    }
  }

  drawInkGameButton(renderer, x, btnY, w, buttonLabel, focused(T_GAME));
  touch.add(Rect{x, btnY, w, btnH}, T_GAME, TouchRegistry::Item);
  renderer.displayBuffer();
}

#endif
