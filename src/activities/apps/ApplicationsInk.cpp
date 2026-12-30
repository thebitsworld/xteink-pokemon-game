// New UI for the Applications tab. The app list, launchers and guides are ApplicationsActivity's.
#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalStorage.h>
#include <I18n.h>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/UITheme.h"
// After the headers it relies on (it is header-only and normally included late).
#include "ApplicationsActivity.h"


#include <InkUi.h>

#include <cstdio>

#include "components/InkTheme.h"
#include "components/TouchRegistry.h"

namespace {

constexpr unsigned long HOLD_MS = 600;

// A framed square button with an icon, as in the Library title.
void iconButton(const GfxRenderer& r, const ink::Theme& t, int x, int y, int size, ink::Icon icon) {
  r.drawRoundedRect(x, y, size, size, t.border, t.radius, true);
  ink::icon(r, icon, x + size / 2, y + size / 2, size * 2 / 3, t.border);
}

#if CROSSINK_VOICE_RECORDER
void drawMicrophone(const GfxRenderer& r, const int cx, const int cy, const int size) {
  const int stroke = std::max(2, size / 14);
  const int headW = size * 3 / 8, headH = size * 5 / 8;
  const int cupW = size * 5 / 8, cupH = size * 5 / 8;
  const int top = cy - size / 2;
  // The holder: a round frame, its upper part cleared, then the head over it.
  r.drawRoundedRect(cx - cupW / 2, top + size / 5, cupW, cupH, stroke, cupW / 2, true);
  r.fillRect(cx - cupW / 2, top + size / 5, cupW, cupH / 2 - stroke, false);
  r.drawRoundedRect(cx - headW / 2, top, headW, headH, stroke, headW / 2, true);
  const int stem = top + size / 5 + cupH;
  r.fillRect(cx - stroke / 2, stem, stroke, top + size - stem, true);
  r.fillRect(cx - size / 5, top + size - stroke, size * 2 / 5, stroke, true);
}
#endif

}  // namespace

std::vector<int> ApplicationsActivity::inkGridApps() const {
  std::vector<int> apps;
  apps.reserve(visibleApps.size());
  // Touch: the Store and App Settings are title buttons. Buttons have no way to reach a title button, so there they
  // are the grid's last tiles (refreshMenuList() appends them last).
  const bool storeTiles = !inkTheme(renderer).touch;
  for (int i = 0; i < static_cast<int>(visibleApps.size()); ++i) {
    const auto& app = visibleApps[i];
    if (app.gameBoy) continue;  // the card
    const bool tile = app.pokemon || app.vanQuyen || app.slideshow || app.pulseTest || app.desk || app.deskProbe ||
                      app.assistant || app.audiobooks || app.recorder || app.plugins || storeTiles;
    if (app.builtIn && !tile) continue;
    apps.push_back(i);
  }
  return apps;
}

int ApplicationsActivity::inkCardApp() const {
  for (int i = 0; i < static_cast<int>(visibleApps.size()); ++i) {
    if (visibleApps[i].gameBoy) return i;
  }
  return -1;
}

void ApplicationsActivity::inkLayout(std::vector<InkTile>& tiles, int& perPage, Rect& card, int& gridTop,
                                     int& gridBottom) const {
  const auto& t = inkTheme(renderer);
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  int y = inkContentTop(renderer);
  if (t.touch) y += std::max(renderer.getLineHeight(t.title.id), t.controlH) + t.gap;
  card = Rect{};
  if (inkCardApp() >= 0) {
    card = Rect{t.margin, y, w, t.bigRowH};
    y += t.bigRowH + t.gap;
  }
  y += renderer.getLineHeight(t.caption.id) + t.gap / 2;  // overline
  gridTop = y;
  const int bottom = inkContentBottom(renderer);
  gridBottom = bottom - renderer.getLineHeight(t.caption.id) - t.gap / 2;  // page line

  constexpr int COLUMNS = 3;
  const int tileW = (w - (COLUMNS - 1) * t.gap) / COLUMNS;
  const int tileH = ink::mm(t, 9.0f) + 2 * renderer.getLineHeight(t.caption.id) + t.pad * 2;
  const int rows = std::max(1, (gridBottom - gridTop + t.gap) / (tileH + t.gap));
  perPage = rows * COLUMNS;

  const auto apps = inkGridApps();
  tiles.clear();
  const int first = inkPage * perPage;
  for (int i = first; i < static_cast<int>(apps.size()) && i < first + perPage; ++i) {
    const int slot = i - first;
    InkTile tile;
    tile.app = apps[i];
    tile.rect = Rect{t.margin + (slot % COLUMNS) * (tileW + t.gap), gridTop + (slot / COLUMNS) * (tileH + t.gap), tileW,
                     tileH};
    const int g = t.controlH * 3 / 4;
    tile.guide = visibleApps[tile.app].hasGuide ? Rect{tile.rect.x + tileW - g, tile.rect.y, g, g} : Rect{};
    tiles.push_back(tile);
  }
}

// The app's own 32x32 icon at a whole multiple (the legacy icon format is pre-rotated for portrait), or a line icon
// scaled to fit for the built-ins.
void ApplicationsActivity::drawAppIcon(const AppEntry& app, const int cx, const int cy, const int size) const {
  if (app.hasIcon) {
    const int scale = std::max(1, size / ICON_SIZE);
    const int x0 = cx - ICON_SIZE * scale / 2, y0 = cy - ICON_SIZE * scale / 2;
    constexpr int stride = (ICON_SIZE + 7) / 8;
    for (int row = 0; row < ICON_SIZE; ++row) {
      for (int col = 0; col < ICON_SIZE; ++col) {
        const bool black = ((app.iconData[row * stride + col / 8] >> (7 - col % 8)) & 1) == 0;
        if (black) renderer.fillRect(x0 + (ICON_SIZE - 1 - row) * scale, y0 + col * scale, scale, scale, true);
      }
    }
    return;
  }
#if CROSSINK_VOICE_RECORDER
  if (app.recorder) {
    drawMicrophone(renderer, cx, cy, size);
    return;
  }
#endif
  const freeink::Icon& icon = app.pokemon                                   ? icon_pokeball_32
                              : app.vanQuyen                                ? icon_landmark_32
                              : app.gameBoy                                 ? icon_gamepad_32
                              : app.slideshow                               ? icon_image_32
                              : app.audiobooks                              ? icon_book_open_32
                              : app.plugins                                 ? icon_puzzle_32
                              : app.builtIn && app.icon == UIIcon::Settings ? icon_cog_32
                              : app.builtIn                                 ? icon_lyra_library_32
                                                                            : icon_book_32;
  auto target = makeUiTarget(renderer);
  target.bitmap(freeink::ui::Rect{static_cast<int16_t>(cx - size / 2), static_cast<int16_t>(cy - size / 2),
                                  static_cast<int16_t>(size), static_cast<int16_t>(size)},
                freeink::ui::bitmapFromIcon(icon), freeink::ui::BitmapMode::Contain);
}

void ApplicationsActivity::openGuideFor(const int index) {
  if (index < 0 || index >= static_cast<int>(visibleApps.size())) return;
  const auto& app = visibleApps[index];
  const std::string guide = GuideViewerActivity::guidePathFor(app.dir);
  if (guide.empty()) return;
  startActivityForResult(std::make_unique<GuideViewerActivity>(renderer, mappedInput, guide, app.name),
                         [this](const ActivityResult&) { requestUpdate(); });
}

void ApplicationsActivity::renderInk() {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  renderer.clearScreen();
  drawInkStatusBar(renderer);

  std::vector<InkTile> tiles;
  int perPage = 0, gridTop = 0, gridBottom = 0;
  Rect card;
  inkLayout(tiles, perPage, card, gridTop, gridBottom);
  const auto apps = inkGridApps();
  const int pages = std::max(1, (static_cast<int>(apps.size()) + perPage - 1) / perPage);
  inkPage = std::clamp(inkPage, 0, pages - 1);
  const bool hasCard = card.width > 0;

  if (t.touch) {
    drawInkTabs(renderer, InkTab::Apps);
    // Title with App Settings and the Store on the right.
    const int titleTop = t.statusH;
    const int rowH = std::max(renderer.getLineHeight(t.title.id), t.controlH);
    ink::text(renderer, t.title, t.margin, ink::textTopForCentre(renderer, t.title, titleTop + rowH / 2),
              tr(STR_INK_APPS));
    const int b = t.controlH;
    const int by = titleTop + (rowH - b) / 2;
    const char* storeLabel = tr(STR_INK_STORE);
    const int storeW = ink::textWidth(renderer, t.secondary, storeLabel) + b * 3 / 4 + t.pad;
    const int sx = renderer.getScreenWidth() - t.margin - storeW;
    renderer.drawRoundedRect(sx, by, storeW, b, t.border, t.radius, true);
    ink::icon(renderer, ink::Icon::Apps, sx + b / 2, by + b / 2, b / 2, t.border);
    ink::text(renderer, t.secondary, sx + b * 3 / 4, ink::textTopForCentre(renderer, t.secondary, by + b / 2),
              storeLabel);
    touch.add(Rect{sx, titleTop, storeW, rowH}, INK_ID_STORE, TouchRegistry::Item);
    const int gx = sx - t.gap - b;
    iconButton(renderer, t, gx, by, b, ink::Icon::Settings);
    touch.add(Rect{gx, titleTop, b, rowH}, INK_ID_APP_SETTINGS, TouchRegistry::Item);
  } else {
    const char* hints[4] = {tr(STR_BACK), tr(STR_OPEN), inkFrontHintPrev(), inkFrontHintNext()};
    ink::keyHints(renderer, t, hints);
    drawInkTabs(renderer, InkTab::Apps);
  }

  // Button devices walk: [card], tiles on this page, then Store and App Settings as two extra stops.
  const int cardItems = hasCard ? 1 : 0;
  if (hasCard) {
    const int app = inkCardApp();
    const auto& a = visibleApps[app];
    ink::categoryRow(renderer, t, card.x, card.y, card.width, ink::Icon::Apps, a.name.c_str(),
                     a.detail.c_str(), !t.touch && inkFocus == 0);
    touch.add(card, INK_ID_CARD, TouchRegistry::Item);
  }

  char overline[64];
  snprintf(overline, sizeof(overline), tr(STR_INK_GAMES_AND_TOOLS), static_cast<int>(apps.size()));
  ink::overline(renderer, t, t.margin, gridTop - renderer.getLineHeight(t.caption.id) - t.gap / 2, overline);

  // App icons are 32 px drawn at a whole multiple: 7 mm is 60 px on the 219 PPI X4 panels, which drew them at 1x
  // (tiny). Double them there; the tile (9 mm for the icon) has room.
  const int iconSize = std::max(ink::mm(t, 7.0f), 2 * ICON_SIZE);
  for (int i = 0; i < static_cast<int>(tiles.size()); ++i) {
    const auto& tile = tiles[i];
    const auto& app = visibleApps[tile.app];
    const Rect& r = tile.rect;
    const bool focused = !t.touch && inkFocus == cardItems + i;
    renderer.drawRoundedRect(r.x, r.y, r.width, r.height, focused ? t.focus : t.border, t.radius, true);
    drawAppIcon(app, r.x + r.width / 2, r.y + t.pad + iconSize / 2, iconSize);
    // A word wider than the tile ("Backgammon" on the X3) cannot wrap: the small font then, not an ellipsis.
    ink::Font nameFont = t.caption;
    {
      const std::string& name = app.name;
      size_t start = 0;
      while (start < name.size()) {
        size_t end = name.find(' ', start);
        if (end == std::string::npos) end = name.size();
        if (ink::textWidth(renderer, nameFont, name.substr(start, end - start).c_str()) > r.width - t.pad) {
          nameFont = ink::Font{SMALL_FONT_ID, EpdFontFamily::REGULAR};
          break;
        }
        start = end + 1;
      }
    }
    const int lh = renderer.getLineHeight(nameFont.id);
    int ty = r.y + t.pad + iconSize + t.pad / 2;
    for (const auto& line : renderer.wrappedText(nameFont.id, app.name.c_str(), r.width - t.pad, 2)) {
      ink::textCentred(renderer, nameFont, r.x, r.width, ty + lh / 2, line.c_str());
      ty += lh;
    }
    if (!app.supported) {
      // Made for another reader: struck through, and it does not open.
      renderer.fillRect(r.x + t.pad, r.y + r.height / 2, r.width - 2 * t.pad, t.border, true);
    }
    if (tile.guide.width > 0) {
      const int g = tile.guide.width;
      const int cx = tile.guide.x + g / 2, cy = tile.guide.y + g / 2;
      renderer.fillRoundedRect(cx - g / 3, cy - g / 3, g * 2 / 3, g * 2 / 3, g / 3, Color::White);
      renderer.drawRoundedRect(cx - g / 3, cy - g / 3, g * 2 / 3, g * 2 / 3, t.border, g / 3, true);
      ink::textCentred(renderer, ink::Font{t.caption.id, EpdFontFamily::BOLD}, cx - g / 3, g * 2 / 3, cy, "?");
    }
    touch.add(r, i, TouchRegistry::Item);
    // The badge after its tile: hit tests take the last rect added, so a tap on "?" opens the guide.
    if (tile.guide.width > 0) touch.add(tile.guide, INK_ID_GUIDE + i, TouchRegistry::Item);
  }

  // Page line: what a long press does, and the page.
  const int ly = gridBottom + (renderer.getLineHeight(t.caption.id) + t.gap / 2) / 2;
  ink::text(renderer, t.caption, t.margin, ink::textTopForCentre(renderer, t.caption, ly), tr(STR_INK_HOLD_FOR_GUIDE));
  if (pages > 1) {
    char label[24];
    snprintf(label, sizeof(label), "%d / %d", inkPage + 1, pages);
    const int pw = ink::textWidth(renderer, t.caption, label);
    ink::text(renderer, t.caption, renderer.getScreenWidth() - t.margin - pw,
              ink::textTopForCentre(renderer, t.caption, ly), label);
  }
  renderer.displayBuffer();
}

bool ApplicationsActivity::loopInk() {
  const auto& t = inkTheme(renderer);
  std::vector<InkTile> tiles;
  int perPage = 0, gridTop = 0, gridBottom = 0;
  Rect card;
  inkLayout(tiles, perPage, card, gridTop, gridBottom);
  const int gridApps = static_cast<int>(inkGridApps().size());
  const int pages = std::max(1, (gridApps + perPage - 1) / perPage);
  const int cardItems = card.width > 0 ? 1 : 0;
  const int items = cardItems + static_cast<int>(tiles.size());
  using Button = MappedInputManager::Button;

  const auto leave = [this](const InkTab tab) {
    if (tab == InkTab::Today) {
      finish();  // Home is underneath
      return;
    }
    openInkTab(tab);
  };
  const auto itemApp = [&](const int item) {
    if (item < cardItems) return inkCardApp();
    const int tile = item - cardItems;
    return tile >= 0 && tile < static_cast<int>(tiles.size()) ? tiles[tile].app : -1;
  };
  // Buttons wrap (past the last tile of the last page comes the card of the first page, and back); swipes stop at
  // either end.
  const auto turn = [&](const int delta, const bool wrap) {
    int next = inkPage + delta;
    const bool wrapped = next < 0 || next >= pages;
    if (wrapped && !wrap) return;
    next = (next + pages) % pages;
    inkPage = next;
    const int tilesOnPage = std::max(0, std::min(perPage, gridApps - next * perPage));
    if (delta > 0) {
      inkFocus = wrapped ? 0 : cardItems;
    } else {
      inkFocus = std::max(0, cardItems + tilesOnPage - 1);
    }
    requestUpdate();
  };

  int id = 0;
  if (mappedInput.wasTabTapped(id)) {
    if (id != static_cast<int>(InkTab::Apps)) leave(static_cast<InkTab>(id));
    return true;
  }
  int tx = 0, ty = 0;
  if (mappedInput.wasScreenLongPress(tx, ty)) {
    if (TouchRegistry::getInstance().hitTest(tx, ty, TouchRegistry::Item, id) && id >= 0 &&
        id < static_cast<int>(tiles.size())) {
      openGuideFor(tiles[id].app);
    }
    return true;
  }
  if (mappedInput.wasItemTapped(id)) {
    if (id == INK_ID_STORE) {
      startActivityForResult(std::make_unique<AppStoreActivity>(renderer, mappedInput), [this](const ActivityResult&) {
        refreshMenuList();
        requestUpdate();
      });
    } else if (id == INK_ID_APP_SETTINGS) {
      startActivityForResult(std::make_unique<AppSettingsActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               refreshMenuList();
                               requestUpdate();
                             });
    } else if (id == INK_ID_CARD) {
      launchApp(inkCardApp());
    } else if (id >= INK_ID_GUIDE && id < INK_ID_GUIDE + static_cast<int>(tiles.size())) {
      openGuideFor(tiles[id - INK_ID_GUIDE].app);
    } else if (id >= 0 && id < static_cast<int>(tiles.size())) {
      launchApp(tiles[id].app);
    }
    return true;
  }
  const auto swipe = mappedInput.wasSwipe();
  if (swipe == MappedInputManager::SwipeDir::Up) {
    turn(1, false);
    return true;
  }
  if (swipe == MappedInputManager::SwipeDir::Down) {
    turn(-1, false);
    return true;
  }

  // Buttons (inkKeys()): a tab change, a page of tiles (a held key, or a side key on button readers), a move of one
  // tile (turning the page at either end); holding Confirm opens the guide.
  const InkKeys keys = inkKeys(mappedInput, inkTabKeyHeld, inkSidePager);
  if (keys.tab) {
    leave(inkTabNeighbour(InkTab::Apps, keys.tab));
    return true;
  }
  if (keys.swallowed) return true;
  if (const int step = keys.page ? keys.page : keys.side) {
    turn(step, true);
    return true;
  }
  if (keys.move) {
    const int next = inkFocus + keys.move;
    if (next < 0) {
      turn(-1, true);
    } else if (next >= items) {
      turn(1, true);
    } else {
      inkFocus = next;
      requestUpdate();
    }
    return true;
  }
  if (mappedInput.isPressed(Button::Confirm) && mappedInput.getHeldTime() >= HOLD_MS && !inkLongHandled) {
    inkLongHandled = true;
    openGuideFor(itemApp(inkFocus));
    return true;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    if (inkLongHandled) {
      inkLongHandled = false;
    } else if (itemApp(inkFocus) >= 0) {
      launchApp(itemApp(inkFocus));
    }
    return true;
  }
  if (mappedInput.wasReleased(Button::Back)) {
    finish();
    return true;
  }
  (void)t;
  return true;
}

