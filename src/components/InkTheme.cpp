#include "InkTheme.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <HalGPIO.h>
#include <HalPowerManager.h>
#include <CrossInkHalFrontlight.h>

#include <algorithm>

#include "AppCapabilities.h"
#include "DeviceCapabilities.h"
#include "CrossPointSettings.h"
#include "UiFontSystem.h"
#include "activities/Activity.h"
#include "activities/ActivityManager.h"
#include "FeatureToggles.h"
#include "components/HeaderDate.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"
#include "components/themes/inkdex/InkdexTheme.h"
#include "fontIds.h"
#include <I18n.h>
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookPower.h"
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
ink::Theme theme;
bool built = false;
int builtStep = 0;  // the font step the theme was built with
bool builtUiFont = false;  // and whether an SD card UI font was on

// Settings > Display > UI text size (PLAN 177): Small = every UI text a size down.
int wantedFontStep() {
  int step = SETTINGS.uiTextSize == 1 ? -1 : 0;
#ifdef CROSSINK_UI_FONT_STEP
  step = CROSSINK_UI_FONT_STEP;  // trial builds: every UI text a size up or down
#endif
#ifdef SIMULATOR
  // Simulator trials (scripts/dev/sim_ui_shots.sh): the same from the environment.
  if (const char* env = std::getenv("CROSSINK_UI_FONT_STEP")) step = std::atoi(env);
#endif
  return step;
}
}  // namespace

const ink::Theme& inkUiTheme() { return theme; }

const ink::Theme& inkTheme(const GfxRenderer& renderer) {
  // Built once, and again when the UI text size changes (the next screen drawn takes the new sizes).
  const int step = wantedFontStep();
  const bool uiFont = uiFontSystem.usesThemeIds();
  if (built && step == builtStep && uiFont == builtUiFont) return theme;
  ink::FontIds fonts;
  fonts.step = step;
  fonts.size10 = NOTOSANS_10_FONT_ID;
  fonts.size12 = NOTOSANS_12_FONT_ID;
  fonts.size14 = NOTOSANS_14_FONT_ID;
  fonts.size16 = NOTOSANS_16_FONT_ID;
  if (uiFont) {
    // The built-in ids belong to the reader too: the theme moves to copies that carry the chosen font.
    fonts.size10 = INK_UI_10_FONT_ID;
    fonts.size12 = INK_UI_12_FONT_ID;
    fonts.size14 = INK_UI_14_FONT_ID;
    fonts.size16 = INK_UI_16_FONT_ID;
  }
  ink::Device device = ink::Device::X4;
  const int longSide = std::max(renderer.getScreenWidth(), renderer.getScreenHeight());
  if (longSide >= 1200) {
    device = ink::Device::Plus;
#if CROSSINK_INK_LARGE_FONTS
    // No 10/12 pt reading faces on the Plus (all_faces.h).
    fonts.size10 = INK_UI_10_FONT_ID;
    fonts.size12 = INK_UI_12_FONT_ID;
    fonts.size14 = INK_UI_14_FONT_ID;
    fonts.size16 = INK_UI_16_FONT_ID;
    fonts.size18 = INK_UI_18_FONT_ID;  // also the screen titles: no 22 pt on the Plus (PLAN 185)
#endif
  } else if (gpio.deviceIsX3()) {
    device = ink::Device::X3;
  }
  theme = ink::themeFor(device, CROSSINK_APP_CAP_TOUCH != 0, fonts);
  built = true;
  builtStep = step;
  builtUiFont = uiFont;
  // Screens drawn through the theme layer (GUI.*) take the same sizes.
  UITheme::getInstance().useInkMetrics(InkdexTheme::metricsFor(theme, renderer));
  return theme;
}

void drawInkBrandScreen(const GfxRenderer& renderer, const char* status) {
  const auto& t = inkTheme(renderer);
  const int sw = renderer.getScreenWidth(), sh = renderer.getScreenHeight();
  const int size = ink::mm(t, 30.0f);
  const int cy = sh / 2 - ink::mm(t, 4.0f);
  ink::brandMark(renderer, sw / 2, cy, size, true);
  ink::textCentred(renderer, t.title, 0, sw, cy + size / 2 + ink::mm(t, 6.0f), "Inkdex", true);
  if (status && *status) ink::textCentred(renderer, t.caption, 0, sw, sh - ink::mm(t, 8.0f), status, true);
}

void formatInkStatus(char* left, const size_t leftSize, char* right, const size_t rightSize) {
  if (leftSize == 0 || rightSize == 0) return;
  left[0] = '\0';
  if (halClock.isAvailable()) halClock.formatTime(left, leftSize, SETTINGS.clockUtcOffsetQ, SETTINGS.clockFormat == 1);
  char date[32];
  if (formatHeaderDateText(date, sizeof(date))) {
    const size_t used = strlen(left);
    snprintf(left + used, leftSize - used, "%s%s", used ? " · " : "", date);
  }
#if CROSSINK_AUDIOBOOK
  // An audiobook playing in the background (Apps > Audiobooks goes back to it).
  if (audiobook::keepsAwake()) {
    const size_t used = strlen(left);
    snprintf(left + used, leftSize - used, "%s%s", used ? " · " : "", tr(STR_ABK_PLAYING));
  }
#endif
  snprintf(right, rightSize, "%u%%", static_cast<unsigned>(powerManager.getBatteryPercentage()));
}

void drawInkStatusBar(const GfxRenderer& renderer) {
  char clock[64];
  char battery[8];
  formatInkStatus(clock, sizeof(clock), battery, sizeof(battery));
  ink::statusBar(renderer, inkTheme(renderer), clock, battery);
}

namespace {
int pendingTab = -1;
int tabBadges[INK_TAB_KINDS] = {};

bool tabShown(const InkTab tab) {
  switch (tab) {
    case InkTab::Pokemon:
      return features::pokemonGame() && SETTINGS.tabPokemon;
    case InkTab::VanQuyen:
      return features::vanQuyen() && SETTINGS.tabVanQuyen;
    case InkTab::Photo:
      return features::slideshow() && SETTINGS.tabPhoto;
    case InkTab::Settings:
      return SETTINGS.tabSettings || !settingsTabOptional();
    default:
      return true;
  }
}

const char* tabLabel(const InkTab tab) {
  switch (tab) {
    case InkTab::Today:
      return tr(STR_INK_TODAY);
    case InkTab::Library:
      return tr(STR_TAB_LIBRARY);
    case InkTab::Pokemon:
      return tr(STR_POKEMON);
    case InkTab::VanQuyen:
      return tr(STR_VANQUYEN);
    case InkTab::Photo:
      return tr(STR_SLIDESHOW);
    case InkTab::Apps:
      return tr(STR_INK_APPS);
    case InkTab::Settings:
      break;
  }
  return tr(STR_SETTINGS_TITLE);
}

ink::Icon tabIcon(const InkTab tab) {
  switch (tab) {
    case InkTab::Today:
      return ink::Icon::Today;
    case InkTab::Library:
      return ink::Icon::Library;
    case InkTab::Pokemon:
      return ink::Icon::Pokemon;
    case InkTab::VanQuyen:
      return ink::Icon::VanQuyen;
    case InkTab::Photo:
      return ink::Icon::Photo;
    case InkTab::Apps:
      return ink::Icon::Apps;
    case InkTab::Settings:
      break;
  }
  return ink::Icon::Settings;
}
}  // namespace

bool settingsTabOptional() {
#if CROSSINK_APP_CAP_TOUCH
  return Frontlight.present();  // the pull-down panel (top-edge swipe) has Settings
#else
  return false;
#endif
}

int inkTabs(InkTab out[ink::MAX_TABS]) {
  int n = 0;
  for (int i = 0; i < INK_TAB_KINDS && n < ink::MAX_TABS; ++i) {
    const auto tab = static_cast<InkTab>(i);
    if (tabShown(tab)) out[n++] = tab;
  }
  return n;
}

InkTab inkTabNeighbour(const InkTab current, const int step) {
  InkTab tabs[ink::MAX_TABS];
  const int n = inkTabs(tabs);
  int at = 0;
  for (int i = 0; i < n; ++i) {
    if (tabs[i] == current) at = i;
  }
  const int dir = step < 0 ? -1 : 1;
  for (int k = 1; k <= n; ++k) {
    const InkTab next = tabs[((at + dir * k) % n + n) % n];
    if (next != InkTab::Photo) return next;
  }
  return current;
}

void setInkTabBadge(const InkTab tab, const int badge) { tabBadges[static_cast<int>(tab)] = badge; }

int drawInkTabs(const GfxRenderer& renderer, const InkTab selected) {
  const auto& t = inkTheme(renderer);
  InkTab tabs[ink::MAX_TABS];
  ink::TabSet set;
  set.count = inkTabs(tabs);
  for (int i = 0; i < set.count; ++i) {
    set.items[i].icon = tabIcon(tabs[i]);
    set.items[i].label = tabLabel(tabs[i]);
    set.items[i].badge = tabBadges[static_cast<int>(tabs[i])];
    if (tabs[i] == selected) set.selected = i;
  }
  if (t.touch) {
    const int top = ink::tabBar(renderer, t, set);
    auto& touch = TouchRegistry::getInstance();
    for (int i = 0; i < set.count; ++i) {
      int x, y, w, h;
      ink::tabBarCell(renderer, t, set, i, x, y, w, h);
      touch.add(Rect{x, y, w, h}, static_cast<int>(tabs[i]), TouchRegistry::Tab);
    }
    return top;
  }
  ink::tabStrip(renderer, t, ink::tabStripTop(renderer, t), set);
  return inkContentBottom(renderer);
}

int inkContentTop(const GfxRenderer& renderer) {
  const auto& t = inkTheme(renderer);
  return t.statusH + (t.touch ? 0 : t.gap / 2);
}

int inkContentBottom(const GfxRenderer& renderer) {
  const auto& t = inkTheme(renderer);
  return t.touch ? renderer.getScreenHeight() - t.tabBarH : ink::tabStripTop(renderer, t) - t.gap / 2;
}

void setInkPendingTab(const InkTab tab) { pendingTab = static_cast<int>(tab); }

void openInkTab(const InkTab tab) {
  // Library and Settings replace the whole stack; Pokémon, Vạn Quyển and Apps sit on Home, which opens them before
  // it draws; the slideshow opens its settings sheet. A game switched off has no tab: Today instead (PLAN 181: its
  // tab used to stay and hang the reader).
  if (!tabShown(tab)) {
    activityManager.goHome();
    return;
  }
  switch (tab) {
    case InkTab::Library:
      activityManager.goToLibrary();
      break;
    case InkTab::Settings:
      activityManager.goToSettings();
      break;
    case InkTab::Today:
      activityManager.goHome();
      break;
    case InkTab::Photo:
      activityManager.goToSlideshow();
      break;
    default:
      pendingTab = static_cast<int>(tab);
      activityManager.goHome();
      break;
  }
}

bool inkTabKeyStillHeld(const MappedInputManager& input) {
  return input.isPressed(MappedInputManager::Button::Left) || input.isPressed(MappedInputManager::Button::Right);
}

void inkForgetTabHoldWhenUp(const MappedInputManager& input, bool& handled) {
  using Button = MappedInputManager::Button;
  if (handled && !input.isPressed(Button::Left) && !input.isPressed(Button::Right) &&
      !input.wasReleased(Button::Left) && !input.wasReleased(Button::Right)) {
    handled = false;
  }
}

int inkTabStep(const MappedInputManager& input, bool& held) {
  using Button = MappedInputManager::Button;
  inkForgetTabHoldWhenUp(input, held);
  for (const Button button : {Button::Left, Button::Right}) {
    if (!input.wasReleased(button)) continue;
    if (held) {
      held = false;
      return INK_TAB_SWALLOWED;
    }
    return button == Button::Left ? -1 : 1;
  }
  return 0;
}

int inkSidePageStep(const MappedInputManager& input, InkSidePager& pager) {
  using Button = MappedInputManager::Button;
  for (const Button button : {Button::Up, Button::Down}) {
    if (input.wasReleased(button)) {
      if (!pager.fired) return 0;
      pager = InkSidePager{};
      return INK_TAB_SWALLOWED;
    }
  }
  for (const Button button : {Button::Up, Button::Down}) {
    if (!input.isPressed(button)) continue;
    const unsigned long held = input.getHeldTime();
    if (held < INK_PAGE_HOLD_MS) return 0;
    if (pager.fired && held - pager.firedAtHeldMs < INK_PAGE_REPEAT_MS) return 0;
    pager.fired = true;
    pager.firedAtHeldMs = held;
    return button == Button::Up ? -1 : 1;
  }
  if (pager.fired) pager = InkSidePager{};  // both up and the release missed (a screen switch): start over
  return 0;
}

namespace {
bool frontPairMoves() { return deviceUsesHorizontalSideButtonsForMenus(gpio); }

// The side key's tab hold outlives the screen it was pressed on: each tab it opens keeps counting from it.
struct SideTabHold {
  bool fired = false;
  unsigned long firedAtHeldMs = 0;
} sideTabHold;
}  // namespace

const char* inkFrontHintPrev() { return frontPairMoves() ? "^" : "<"; }
const char* inkFrontHintNext() { return frontPairMoves() ? "v" : ">"; }

int inkGameButtonHeight(const GfxRenderer& renderer) {
  const auto& t = inkTheme(renderer);
  return std::max(t.controlH + t.pad, renderer.getLineHeight(t.cardTitle.id) + t.pad);
}

void drawInkGameButton(const GfxRenderer& renderer, const int x, const int y, const int w, const char* label,
                       const bool focused) {
  const auto& t = inkTheme(renderer);
  const int h = inkGameButtonHeight(renderer);
  renderer.fillRoundedRect(x, y, w, h, h / 2, Color::Black);
  if (focused) {
    const int o = t.focusGap + t.focus;
    renderer.drawRoundedRect(x - o, y - o, w + 2 * o, h + 2 * o, t.focus, h / 2 + o, true);
  }
  char text[64];
  snprintf(text, sizeof(text), "%s \xE2\x80\xBA", label);  // "›"
  const ink::Font bold{t.cardTitle.id, EpdFontFamily::BOLD};
  const int tw = std::min(ink::textWidth(renderer, bold, text), w - 2 * t.pad);
  ink::textFit(renderer, bold, x + (w - tw) / 2, ink::textTopForCentre(renderer, bold, y + h / 2), text, tw, false);
}

void drawInkBulletLine(const GfxRenderer& renderer, const int x, const int y, const int w, const char* text) {
  const auto& t = inkTheme(renderer);
  char line[96];
  snprintf(line, sizeof(line), "\xE2\x80\xA2 %s", text);  // "• "
  ink::textFit(renderer, t.body, x, y, line, w);
}

InkKeys inkKeys(const MappedInputManager& input, bool& tabHeld, InkSidePager& pager) {
  using Button = MappedInputManager::Button;
  InkKeys keys;
  if (!frontPairMoves()) {
    if (const int step = inkTabStep(input, tabHeld)) {
      if (step == INK_TAB_SWALLOWED) {
        keys.swallowed = true;
      } else {
        keys.tab = step;
      }
      return keys;
    }
    if (const int step = inkSidePageStep(input, pager)) {
      if (step == INK_TAB_SWALLOWED) {
        keys.swallowed = true;
      } else {
        keys.page = step;
      }
      return keys;
    }
    if (input.wasReleased(Button::Up) || input.wasReleased(Button::PageBack)) keys.move = -1;
    if (input.wasReleased(Button::Down) || input.wasReleased(Button::PageForward)) keys.move = 1;
    return keys;
  }

  // Front pair (Left/Right): a press moves, a hold pages.
  for (const Button button : {Button::Left, Button::Right}) {
    if (!input.wasReleased(button)) continue;
    if (pager.fired) {
      pager = InkSidePager{};
      keys.swallowed = true;
    } else {
      keys.move = button == Button::Left ? -1 : 1;
    }
    return keys;
  }
  for (const Button button : {Button::Left, Button::Right}) {
    if (!input.isPressed(button)) continue;
    const unsigned long held = input.getHeldTime();
    if (held >= INK_PAGE_HOLD_MS && (!pager.fired || held - pager.firedAtHeldMs >= INK_PAGE_REPEAT_MS)) {
      pager.fired = true;
      pager.firedAtHeldMs = held;
      keys.page = button == Button::Left ? -1 : 1;
      return keys;
    }
  }
  if (pager.fired && !input.isPressed(Button::Left) && !input.isPressed(Button::Right)) pager = InkSidePager{};

  // Side keys (Up/Down): a press steps sideways or pages, a hold changes tab.
  for (const Button button : {Button::Up, Button::Down}) {
    if (!input.wasReleased(button)) continue;
    if (sideTabHold.fired) {
      sideTabHold = SideTabHold{};
      keys.swallowed = true;
    } else {
      keys.side = button == Button::Up ? -1 : 1;
    }
    return keys;
  }
  for (const Button button : {Button::Up, Button::Down}) {
    if (!input.isPressed(button)) continue;
    const unsigned long held = input.getHeldTime();
    if (held >= INK_PAGE_HOLD_MS && (!sideTabHold.fired || held - sideTabHold.firedAtHeldMs >= INK_PAGE_REPEAT_MS)) {
      sideTabHold.fired = true;
      sideTabHold.firedAtHeldMs = held;
      keys.tab = button == Button::Up ? -1 : 1;
      return keys;
    }
    return keys;  // held, not long enough yet
  }
  if (sideTabHold.fired) sideTabHold = SideTabHold{};  // both up and the release missed (a screen switch)
  return keys;
}

int takeInkPendingTab() {
  const int tab = pendingTab;
  pendingTab = -1;
  return tab;
}
