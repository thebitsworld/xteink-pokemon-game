#include "WelcomeActivity.h"

#include <Arduino.h>
#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <InkUi.h>
#include <Logging.h>
#include <WiFi.h>

#include <algorithm>
#include <cstdio>
#include <string>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "MappedInputManager.h"
#include "ReleaseNotes.h"
#include "SilentRestart.h"
#include "activities/ActivityManager.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/CompactHeader.h"
#include "components/InkTheme.h"
#include "components/TouchActionButtons.h"
#include "components/TouchHeaderBackButton.h"
#include "components/TouchRegistry.h"
#include "components/UITheme.h"
#include "fontIds.h"
#if CROSSINK_AI
#include "activities/ai/AiSettingsActivity.h"
#endif

namespace {
constexpr int BUTTON_SKIP = 900;
constexpr int BUTTON_NEXT = 901;

// The two touch buttons along the bottom: Skip all, Next (Start reading on the last step).
TouchActionButtons::Layout bottomButtons(const GfxRenderer& renderer) {
  const auto& t = inkTheme(renderer);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int h = TouchActionButtons::defaultHeight();
  const int gap = TouchActionButtons::defaultGap();
  const int x = safe.x + t.margin;
  const int w = std::max(2, safe.width - 2 * t.margin);
  const int y = safe.y + safe.height - t.gap - h;
  TouchActionButtons::Layout layout;
  layout.container = Rect{x, y, w, h};
  const int half = (w - gap) / 2;
  layout.buttons[0] = Rect{x, y, half, h};
  layout.buttons[1] = Rect{x + half + gap, y, w - half - gap, h};
  layout.count = 2;
  return layout;
}
}  // namespace

WelcomeActivity::WelcomeActivity(GfxRenderer& renderer, MappedInputManager& mappedInput, const bool fromSettings)
    : Activity("Welcome", renderer, mappedInput), fromSettings(fromSettings) {}

// The steps this reader has: Sound and AI only where there is one of them, the games only in builds with them.
void WelcomeActivity::buildSteps() {
  steps.clear();
  steps.push_back(Step::Language);
  steps.push_back(Step::Wifi);
  steps.push_back(Step::Fonts);
  steps.push_back(Step::Sleep);
  steps.push_back(Step::Books);
#if defined(CROSSINK_ENABLE_POKEMON)
  steps.push_back(Step::Pokemon);
#endif
#if defined(CROSSINK_ENABLE_VANQUYEN)
  steps.push_back(Step::VanQuyen);
#endif
#if CROSSINK_AUDIOBOOK || CROSSINK_TTS || CROSSINK_AI_VOICE || CROSSINK_ASK_AI
  steps.push_back(Step::SoundAi);
#endif
  steps.push_back(Step::Features);
  steps.push_back(Step::Tips);
}

void WelcomeActivity::onEnter() {
  Activity::onEnter();
  buildSteps();
  // A guide left for Settings or a download comes back where it was.
  if (!fromSettings && APP_STATE.welcomeStep >= 1 && APP_STATE.welcomeStep <= stepCount()) {
    step = APP_STATE.welcomeStep - 1;
  }
  activityManager.markWelcomeShown();
  buildItems();
  requestUpdate();
}

StrId WelcomeActivity::stepTitle() const {
  switch (steps[step]) {
    case Step::Language:
      return StrId::STR_WELCOME_LANG_TITLE;
    case Step::Wifi:
      return StrId::STR_WELCOME_WIFI_TITLE;
    case Step::Fonts:
      return StrId::STR_WELCOME_FONTS_TITLE;
    case Step::Sleep:
      return StrId::STR_WELCOME_SLEEP_TITLE;
    case Step::Books:
      return StrId::STR_WELCOME_BOOKS_TITLE;
    case Step::Pokemon:
      return StrId::STR_POKEMON;
    case Step::VanQuyen:
      return StrId::STR_VANQUYEN;
    case Step::SoundAi:
#if CROSSINK_AUDIOBOOK || CROSSINK_TTS
      return StrId::STR_WELCOME_SOUND_TITLE;
#else
      return StrId::STR_WELCOME_AI_TITLE;
#endif
    case Step::Features:
      return StrId::STR_WELCOME_FEATURES_TITLE;
    case Step::Tips:
      break;
  }
  return StrId::STR_WELCOME_TIPS_TITLE;
}

StrId WelcomeActivity::stepBody() const {
  switch (steps[step]) {
    case Step::Language:
      return StrId::STR_WELCOME_LANG_BODY;
    case Step::Wifi:
      return StrId::STR_WELCOME_WIFI_BODY;
    case Step::Fonts:
      return StrId::STR_WELCOME_FONTS_BODY;
    case Step::Sleep:
      return StrId::STR_WELCOME_SLEEP_BODY;
    case Step::Books:
      return StrId::STR_WELCOME_BOOKS_BODY;
    case Step::Pokemon:
      return StrId::STR_WELCOME_POKEMON_BODY;
    case Step::VanQuyen:
      return StrId::STR_WELCOME_VQ_BODY;
    case Step::SoundAi:
#if CROSSINK_AUDIOBOOK || CROSSINK_TTS
      return StrId::STR_WELCOME_SOUND_BODY;
#else
      return StrId::STR_WELCOME_AI_BODY;
#endif
    case Step::Features:
      return StrId::STR_WELCOME_FEATURES_BODY;
    case Step::Tips:
      break;
  }
  return StrId::STR_WELCOME_TIPS_BODY;
}

void WelcomeActivity::buildItems() {
  items.clear();
  const auto note = [&](const StrId text) {
    Item item;
    item.kind = Kind::Note;
    item.label = text;
    items.push_back(item);
  };
  const auto action = [&](const Act act, const StrId label, const StrId detail = StrId::_COUNT) {
    Item item;
    item.kind = Kind::Action;
    item.act = act;
    item.label = label;
    item.detail = detail;
    items.push_back(item);
  };
  const auto toggle = [&](const Act act, const StrId label, const StrId detail) {
    Item item;
    item.kind = Kind::Toggle;
    item.act = act;
    item.label = label;
    item.detail = detail;
    items.push_back(item);
  };
  const auto radio = [&](const StrId label, const uint8_t value) {
    Item item;
    item.kind = Kind::Radio;
    item.act = Act::SleepScreen;
    item.label = label;
    item.value = value;
    items.push_back(item);
  };
  (void)toggle;

  switch (steps[step]) {
    case Step::Language:
      action(Act::LanguagePicker, StrId::STR_LANGUAGE);
      action(Act::LanguageDownloads, StrId::STR_DOWNLOAD_LANGUAGES);
      break;
    case Step::Wifi:
      action(Act::Wifi, StrId::STR_WELCOME_WIFI_CONNECT);
      break;
    case Step::Fonts:
      action(Act::DownloadFonts, StrId::STR_DOWNLOAD_FONTS, StrId::STR_WELCOME_FONTS_RESTART);
      note(StrId::STR_WELCOME_FONTS_SITE);
      note(StrId::STR_WELCOME_FONTS_WEB);
#if CROSSINK_SCALABLE_FONTS
      note(StrId::STR_WELCOME_FONTS_TTF_OK);
#else
      note(StrId::STR_WELCOME_FONTS_TTF);
#endif
      note(StrId::STR_WELCOME_FONTS_PICK);
      note(StrId::STR_WELCOME_DICTIONARY_NOTE);
      break;
    case Step::Sleep:
      radio(StrId::STR_DARK, CrossPointSettings::DARK);
      radio(StrId::STR_LIGHT, CrossPointSettings::LIGHT);
      radio(StrId::STR_COVER, CrossPointSettings::COVER);
      radio(StrId::STR_SLEEP_BOOK_CARD, CrossPointSettings::MINIMAL_SLEEP);
      radio(StrId::STR_READING_STATS, CrossPointSettings::READING_STATS_SLEEP);
      radio(StrId::STR_CUSTOM, CrossPointSettings::CUSTOM);
#if defined(CROSSINK_ENABLE_VANQUYEN)
      radio(StrId::STR_VANQUYEN, CrossPointSettings::VANQUYEN_SLEEP);
#endif
      note(StrId::STR_WELCOME_SLEEP_CUSTOM);
      break;
    case Step::Books:
#if FREEINK_CAP_USB_MSC
      note(StrId::STR_WELCOME_BOOKS_USB);
#endif
      note(StrId::STR_WELCOME_BOOKS_CARD);
      action(Act::FileTransfer, StrId::STR_FILE_TRANSFER, StrId::STR_WELCOME_BOOKS_WIFI);
      note(StrId::STR_WELCOME_BOOKS_MORE);
      break;
    case Step::Pokemon:
#if defined(CROSSINK_ENABLE_POKEMON)
      toggle(Act::FeaturePokemon, StrId::STR_POKEMON, StrId::STR_WELCOME_POKEMON_DESC);
      note(StrId::STR_WELCOME_POKEMON_START);
      note(StrId::STR_WELCOME_POKEMON_READ);
      note(StrId::STR_WELCOME_POKEMON_ART);
#endif
      break;
    case Step::VanQuyen:
#if defined(CROSSINK_ENABLE_VANQUYEN)
      toggle(Act::FeatureVanQuyen, StrId::STR_VANQUYEN, StrId::STR_WELCOME_VANQUYEN_DESC);
      note(StrId::STR_WELCOME_VQ_HOW);
      note(StrId::STR_WELCOME_VQ_OPEN);
      note(StrId::STR_WELCOME_VQ_ART);
#endif
      break;
    case Step::SoundAi:
#if CROSSINK_AUDIOBOOK
      note(StrId::STR_WELCOME_AUDIOBOOK_NOTE);
#endif
#if CROSSINK_TTS
      note(StrId::STR_WELCOME_VOICES_NOTE);
#endif
#if CROSSINK_AUDIOBOOK || CROSSINK_TTS
      note(StrId::STR_WELCOME_SOUND_OUTPUT);
#endif
#if CROSSINK_AI
      action(Act::AiSettings, StrId::STR_AI_ASSISTANT, StrId::STR_WELCOME_AI_DESC);
      note(StrId::STR_WELCOME_AI_KEY);
#endif
#if CROSSINK_AI_VOICE
      note(StrId::STR_WELCOME_ASSISTANT_NOTE);
#endif
      break;
    case Step::Features:
#if defined(CROSSINK_ENABLE_POKEMON) && defined(CROSSINK_ENABLE_LUA_APPS)
      toggle(Act::FeatureApps, StrId::STR_APPS_TITLE, StrId::STR_WELCOME_APPS_DESC);
#endif
      toggle(Act::FeatureSlideshow, StrId::STR_SLIDESHOW, StrId::STR_WELCOME_SLIDESHOW_DESC);
#if CROSSINK_DESK
      if (halClock.isAvailable()) note(StrId::STR_WELCOME_DESK_NOTE);  // no Desk without an RTC (the X4)
#endif
#if CROSSINK_GAMEBOY
      note(StrId::STR_WELCOME_GAMEBOY_NOTE);
#endif
#if CROSSINK_BLUETOOTH
      note(StrId::STR_WELCOME_BLUETOOTH_NOTE);
#endif
      note(StrId::STR_WELCOME_STATS_NOTE);
      break;
    case Step::Tips:
      if (mappedInput.hasTouch()) {
        note(StrId::STR_WELCOME_TIP_TABS_TOUCH);
        note(StrId::STR_WELCOME_TIP_PAGES_TOUCH);
      } else {
        note(StrId::STR_WELCOME_TIP_TABS_KEYS);
        note(StrId::STR_WELCOME_TIP_PAGES_KEYS);
      }
      note(StrId::STR_WELCOME_TIP_TODAY);
      note(StrId::STR_WELCOME_TIP_AGAIN);
      break;
  }
  focus = 0;
  while (focus < static_cast<int>(items.size()) && !focusable(items[focus])) ++focus;
  if (focus >= static_cast<int>(items.size())) focus = -1;
  scrollY = 0;
  followFocus = true;
  itemRects.assign(items.size(), Rect{0, 0, 0, 0});
}

bool WelcomeActivity::focusable(const Item& item) const { return item.kind != Kind::Note; }

bool WelcomeActivity::isOn(const Item& item) const {
  switch (item.act) {
    case Act::SleepScreen:
      return SETTINGS.sleepScreen == item.value;
    case Act::FeaturePokemon:
      return SETTINGS.pokemonGameEnabled != 0;
    case Act::FeatureVanQuyen:
      return SETTINGS.vanQuyenEnabled != 0;
    case Act::FeatureApps:
      return SETTINGS.applicationsEnabled != 0;
    case Act::FeatureSlideshow:
      return SETTINGS.slideshowEnabled != 0;
    default:
      return false;
  }
}

const char* WelcomeActivity::labelOf(const Item& item) const {
  if (item.literal) return item.literal;
  return I18N.get(item.label);
}

// Up / Down: the next row that takes a key; past the last one (or on a step with none) the page scrolls instead, so
// the notes under the rows can be read on a small screen.
void WelcomeActivity::moveFocus(const int delta) {
  const auto& t = inkTheme(renderer);
  const int n = static_cast<int>(items.size());
  int next = -1;
  if (focus >= 0) {
    for (int i = focus + delta; i >= 0 && i < n; i += delta) {
      if (focusable(items[i])) {
        next = i;
        break;
      }
    }
  }
  followFocus = true;
  if (next >= 0) {
    focus = next;
  } else if (delta > 0 && scrollY + viewH < contentH) {
    scrollY += t.rowH * 2;
    followFocus = false;
  } else if (delta < 0 && scrollY > 0) {
    scrollY = std::max(0, scrollY - t.rowH * 2);
    followFocus = false;
  } else if (focus >= 0) {
    // At an end with nothing more to show: wrap round to the other end's row.
    for (int i = delta > 0 ? 0 : n - 1; i >= 0 && i < n; i += delta) {
      if (focusable(items[i])) {
        focus = i;
        scrollY = delta > 0 ? 0 : scrollY;
        break;
      }
    }
  }
  requestUpdate();
}

void WelcomeActivity::rememberStep() {
  if (fromSettings) return;
  APP_STATE.welcomeStep = static_cast<uint8_t>(step + 1);
  APP_STATE.saveToFile();
}

void WelcomeActivity::goToStep(const int next) {
  if (next >= stepCount()) {
    finishGuide();
    return;
  }
  step = std::max(0, next);
  rememberStep();
  buildItems();
  requestUpdate();
}

void WelcomeActivity::finishGuide() {
  if (!fromSettings) {
    APP_STATE.welcomeStep = WELCOME_DONE;
    // A new install has nothing new to read about: What's New waits for the next update.
    APP_STATE.releaseNotesSeen = RELEASE_NOTES_REVISION;
    APP_STATE.saveToFile();
  }
  SETTINGS.saveToFile();
  finish();
}

// The language picker and the language downloads live in Settings > System > Device; the guide comes back over
// Home at this step.
void WelcomeActivity::leaveForSettings(const bool languageDownloads) {
  rememberStep();
  SETTINGS.saveToFile();
  if (!fromSettings) activityManager.resumeWelcomeOnHome();
  if (languageDownloads) {
    activityManager.goToSettings(false, true);
  } else {
    activityManager.goToSettingsLanguagePicker();
  }
}

void WelcomeActivity::activate(const int index) {
  if (index < 0 || index >= static_cast<int>(items.size())) return;
  Item& item = items[index];
  focus = index;
  switch (item.act) {
    case Act::LanguagePicker:
      leaveForSettings(false);
      return;
    case Act::LanguageDownloads:
      leaveForSettings(true);
      return;
    case Act::Wifi:
      startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput, false),
                             [](const ActivityResult&) {
                               SETTINGS.saveToFile();
                               // As in Settings: only the credentials are kept; nothing here needs the connection.
                               if (WiFi.getMode() == WIFI_MODE_NULL) return;
                               WiFi.disconnect(false);
                               delay(30);
                               if (!WiFi.mode(WIFI_OFF)) LOG_ERR("WLC", "Failed to stop WiFi after the Wi-Fi step");
                             });
      return;
    case Act::DownloadFonts:
      // The font page runs after a restart into network mode; Home brings the guide back at this step.
      rememberStep();
      SETTINGS.saveToFile();
      silentRestartToManageFonts();
      return;
    case Act::FileTransfer:
      rememberStep();
      SETTINGS.saveToFile();
      silentRestartToNetwork(NetworkBootTarget::FILE_TRANSFER);
      return;
    case Act::AiSettings:
#if CROSSINK_AI
      startActivityForResult(std::make_unique<AiSettingsActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) { requestUpdate(); });
#endif
      return;
    case Act::SleepScreen:
      SETTINGS.sleepScreen = item.value;
      SETTINGS.saveToFile();
      break;
    case Act::FeaturePokemon:
      SETTINGS.pokemonGameEnabled = SETTINGS.pokemonGameEnabled ? 0 : 1;
      SETTINGS.saveToFile();
      break;
    case Act::FeatureVanQuyen:
      SETTINGS.vanQuyenEnabled = SETTINGS.vanQuyenEnabled ? 0 : 1;
      SETTINGS.saveToFile();
      break;
    case Act::FeatureApps:
      SETTINGS.applicationsEnabled = SETTINGS.applicationsEnabled ? 0 : 1;
      SETTINGS.saveToFile();
      break;
    case Act::FeatureSlideshow:
      SETTINGS.slideshowEnabled = SETTINGS.slideshowEnabled ? 0 : 1;
      SETTINGS.saveToFile();
      break;
    case Act::None:
      break;
  }
  requestUpdate();
}

void WelcomeActivity::loop() {
  using Button = MappedInputManager::Button;
  if (mappedInput.hasTouch()) {
    int id = -1;
    if (mappedInput.wasItemTapped(id)) {
      activate(id);
      return;
    }
    int x = 0, y = 0;
    if (mappedInput.wasScreenTapped(x, y)) {
      const int button = TouchActionButtons::indexAt(bottomButtons(renderer), x, y);
      if (button == 0) {
        finishGuide();
        return;
      }
      if (button == 1) {
        goToStep(step + 1);
        return;
      }
      if (step > 0 && TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
        goToStep(step - 1);
        return;
      }
    }
    const auto swipe = mappedInput.wasSwipe();
    if (swipe == MappedInputManager::SwipeDir::Left) {
      goToStep(step + 1);
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Right && step > 0) {
      goToStep(step - 1);
      return;
    }
    if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
      const auto& t = inkTheme(renderer);
      scrollY = std::max(0, scrollY + (swipe == MappedInputManager::SwipeDir::Up ? 1 : -1) * t.rowH * 3);
      requestUpdate();
      return;
    }
  }
  // Keys (also on touch readers with buttons): Up / Down move, Confirm acts, Left / Right change step, Back leaves.
  if (mappedInput.wasPressed(Button::Up)) {
    moveFocus(-1);
    return;
  }
  if (mappedInput.wasPressed(Button::Down)) {
    moveFocus(1);
    return;
  }
  // Only Left / Right change step: on the X3 the page keys are Up / Down too, and moved the focus and the step at once.
  if (mappedInput.wasReleased(Button::Right)) {
    goToStep(step + 1);
    return;
  }
  if (mappedInput.wasReleased(Button::Left)) {
    if (step > 0) goToStep(step - 1);
    return;
  }
  if (mappedInput.wasReleased(Button::Confirm)) {
    // Nothing to choose on this step (or no row focused): Confirm goes on.
    if (focus >= 0) {
      activate(focus);
    } else {
      goToStep(step + 1);
    }
    return;
  }
  if (mappedInput.wasPressed(Button::Back)) backSeen = true;
  if (mappedInput.wasReleased(Button::Back) && backSeen) {
    backSeen = false;
    finishGuide();
  }
}

void WelcomeActivity::render(RenderLock&&) {
  const auto& t = inkTheme(renderer);
  auto& touch = TouchRegistry::getInstance();
  const bool hasTouch = mappedInput.hasTouch();
  renderer.clearScreen();

  char stepLine[48];
  std::snprintf(stepLine, sizeof(stepLine), tr(STR_WELCOME_STEP_FORMAT), step + 1, stepCount());
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware() && step > 0) {
    TouchHeaderBackButton::draw(renderer, header, I18N.get(stepTitle()), false, 0, stepLine);
  } else if (mappedInput.hasTouchHardware()) {
    CompactHeader::drawTitle(renderer, I18N.get(stepTitle()));
  } else {
    GUI.drawHeader(renderer, header, I18N.get(stepTitle()));
  }

  const int x = t.margin;
  const int w = renderer.getScreenWidth() - 2 * t.margin;
  const int top = TouchHeaderBackButton::contentTop(renderer, mappedInput) + t.gap / 2;
  int bottom = renderer.getScreenHeight() - t.gap;
  TouchActionButtons::Layout buttons;
  if (hasTouch) {
    buttons = bottomButtons(renderer);
    bottom = buttons.container.y - t.gap;
  } else {
    bottom = renderer.getScreenHeight() - t.hintBarH - t.gap;
  }

  const int secondaryH = renderer.getLineHeight(t.secondary.id);
  const int bodyH = renderer.getLineHeight(t.body.id);
  // Measure first (the rows' heights), then keep the focused row on the screen, then draw.
  struct Block {
    std::vector<std::string> lines;  // Note text, or the detail under a label
    int h = 0;
  };
  std::vector<Block> blocks(items.size());
  const auto intro = renderer.wrappedText(t.secondary.id, I18N.get(stepBody()), w, 8, t.secondary.style);
  contentH = 0;
  if (!hasTouch || step == 0) contentH += secondaryH;  // the "Step n of 7" line where the header has none
  contentH += static_cast<int>(intro.size()) * secondaryH + t.gap;
  const int controlW = ink::mm(t, 12.0f);
  for (size_t i = 0; i < items.size(); ++i) {
    const Item& item = items[i];
    Block& b = blocks[i];
    if (item.kind == Kind::Note) {
      // Notes in the secondary face: the longer steps (Pokémon, Vạn Quyển, sound) fit more on a screen.
      b.lines = renderer.wrappedText(t.secondary.id, I18N.get(item.label), w - t.pad, 8, t.secondary.style);
      b.h = static_cast<int>(b.lines.size()) * secondaryH + t.gap;
    } else {
      const int textW = w - 2 * t.pad - controlW;
      if (item.detail != StrId::_COUNT) {
        b.lines = renderer.wrappedText(t.secondary.id, I18N.get(item.detail), textW, 4, t.secondary.style);
      }
      // The frame (b.h less a half-pad gap) keeps a pad under the last line.
      b.h = std::max(t.rowH, bodyH + static_cast<int>(b.lines.size()) * secondaryH + 2 * t.pad);
    }
    contentH += b.h;
  }
  // A step taller than the screen keeps a line at the bottom that says there is more (see below).
  const int moreH = renderer.getLineHeight(t.caption.id) + t.gap / 2;
  viewH = std::max(1, bottom - top);
  if (contentH > viewH) {
    bottom -= moreH;
    viewH = std::max(1, bottom - top);
  }
  // Where each item starts, relative to the content's top.
  std::vector<int> starts(items.size());
  {
    int cy = ((!hasTouch || step == 0) ? secondaryH : 0) + static_cast<int>(intro.size()) * secondaryH + t.gap;
    for (size_t i = 0; i < items.size(); ++i) {
      starts[i] = cy;
      cy += blocks[i].h;
    }
  }
  if (!hasTouch && focus >= 0 && followFocus) {
    if (starts[focus] - scrollY < 0) scrollY = starts[focus];
    if (starts[focus] + blocks[focus].h - scrollY > viewH && blocks[focus].h <= viewH) {
      scrollY = starts[focus] + blocks[focus].h - viewH;
    }
  }
  scrollY = std::clamp(scrollY, 0, std::max(0, contentH - viewH));

  int y = top - scrollY;
  const auto visible = [&](const int ty, const int th) { return ty >= top && ty + th <= bottom; };
  if (!hasTouch || step == 0) {
    if (visible(y, secondaryH)) ink::text(renderer, t.caption, x, y, stepLine);
    y += secondaryH;
  }
  for (const auto& line : intro) {
    if (visible(y, secondaryH)) ink::text(renderer, t.secondary, x, y, line.c_str());
    y += secondaryH;
  }
  y += t.gap;

  for (size_t i = 0; i < items.size(); ++i) {
    const Item& item = items[i];
    const Block& b = blocks[i];
    const int iy = top - scrollY + starts[i];
    itemRects[i] = Rect{0, 0, 0, 0};
    if (!visible(iy, std::min(b.h, viewH))) continue;
    if (item.kind == Kind::Note) {
      // A short dash, then the text, indented.
      int ly = iy;
      renderer.fillRect(x, iy + secondaryH / 2, t.pad / 2, 2, true);
      for (const auto& line : b.lines) {
        ink::text(renderer, t.secondary, x + t.pad, ly, line.c_str());
        ly += secondaryH;
      }
      continue;
    }
    const bool selected = !hasTouch && static_cast<int>(i) == focus;
    const Rect r{x, iy, w, b.h - t.pad / 2};
    itemRects[i] = r;
    if (selected) {
      renderer.fillRoundedRect(r.x, r.y, r.width, r.height, t.radius, Color::Black);
    } else {
      renderer.drawRoundedRect(r.x, r.y, r.width, r.height, t.hairline, t.radius, true);
    }
    const bool black = !selected;
    const int textTop = r.y + (b.lines.empty() ? (r.height - bodyH) / 2 : t.pad / 2);
    ink::text(renderer, t.body, r.x + t.pad, textTop, labelOf(item), black);
    int dy = textTop + bodyH;
    for (const auto& line : b.lines) {
      ink::text(renderer, t.secondary, r.x + t.pad, dy, line.c_str(), black);
      dy += secondaryH;
    }
    const int cx = r.x + r.width - t.pad;
    const int cy = r.y + r.height / 2;
    if (item.kind == Kind::Toggle) {
      ink::toggle(renderer, t, cx, cy, isOn(item), selected);
    } else if (item.kind == Kind::Radio) {
      ink::radio(renderer, t, cx - ink::mm(t, 2.0f), cy, isOn(item), selected);
    } else {
      // Action: a value (the language in use) and a chevron.
      int vx = cx;
      ink::icon(renderer, ink::Icon::Chevron, vx - ink::mm(t, 1.0f), cy, ink::mm(t, 2.4f), 2, black);
      vx -= ink::mm(t, 3.0f);
      if (item.act == Act::LanguagePicker) {
        const char* name = I18N.getName();
        const int nw = ink::textWidth(renderer, t.secondary, name);
        ink::text(renderer, t.secondary, vx - nw, cy - secondaryH / 2, name, black);
      }
    }
    if (hasTouch) touch.add(r, static_cast<int>(i), TouchRegistry::Item);
  }

  if (scrollY + viewH < contentH) {
    // More below: the way to see it.
    ink::textCentred(renderer, t.caption, 0, renderer.getScreenWidth(), bottom + moreH / 2,
                     hasTouch ? tr(STR_WELCOME_MORE_TOUCH) : tr(STR_WELCOME_MORE_KEYS));
  }

  if (hasTouch) {
    const char* labels[] = {tr(STR_WELCOME_SKIP_ALL),
                            step + 1 < stepCount() ? tr(STR_WELCOME_NEXT) : tr(STR_WELCOME_FINISH)};
    TouchActionButtons::draw(renderer, buttons, labels, 1, -1, t.body.id);
  } else {
    const char* hints[4] = {tr(STR_WELCOME_SKIP), focus >= 0 ? tr(STR_SELECT) : tr(STR_WELCOME_NEXT),
                            step > 0 ? "<" : nullptr, ">"};
    ink::keyHints(renderer, t, hints);
  }
  renderer.displayBuffer();
}
