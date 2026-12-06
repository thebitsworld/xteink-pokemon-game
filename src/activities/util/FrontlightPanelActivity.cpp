#include "FrontlightPanelActivity.h"

#include <CrossInkHalFrontlight.h>
#include <FsHelpers.h>
#include <GfxRenderer.h>
#include <I18n.h>
#include <Memory.h>

#include <algorithm>
#include <array>
#include <cstdio>

#include "CrossPointSettings.h"
#include "FilenameFontSystem.h"
#include "MappedInputManager.h"
#include "activities/ActivityManager.h"
#include "activities/RenderLock.h"
#include "activities/home/BookActions.h"
#include "activities/settings/SettingsActivity.h"
#include "components/DrawerHandle.h"
#include "components/HeaderDate.h"
#include "components/ReaderBookSummary.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "components/icons/frontlightHeaderIcons.h"
#include "components/icons/listIcons.h"
#include "components/icons/readingStatsIcons.h"
#include "components/icons/tablerIcons.h"
#include "components/icons/touchscreenStateIcons.h"
#include "WifiControl.h"
#include "activities/settings/PlusHeadsetActivity.h"
#include "platform/PlusAudio.h"
#if CROSSINK_BLUETOOTH
#include "BluetoothInput.h"
#endif
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookPlayerActivity.h"
#include "activities/audiobook/AudiobookSession.h"
#endif
#include "util/ReaderBookProgress.h"

namespace fui = freeink::ui;

namespace {
constexpr fui::ActionId ACTION_BRIGHTNESS = 1;
constexpr fui::ActionId ACTION_WARMTH = 2;
constexpr fui::ActionId ACTION_TOGGLE = 3;
constexpr fui::ActionId ACTION_BRIGHTNESS_STEP = 4;
constexpr fui::ActionId ACTION_WARMTH_STEP = 5;
constexpr fui::ActionId ACTION_QUICK = 6;
constexpr fui::ActionId ACTION_DISMISS = 7;
constexpr fui::ActionId ACTION_VOLUME = 8;
constexpr fui::ActionId ACTION_VOLUME_STEP = 9;
constexpr fui::ActionId ACTION_AUDIOBOOK = 10;
constexpr int BRIGHTNESS_STEP = 5;
constexpr int FINE_STEP = 1;
constexpr int HEADER_ICON_SIZE = 24;
constexpr int HEADER_BUTTON_WIDTH = 64;
constexpr int HEADER_CONTENT_BOTTOM_GAP = 8;
constexpr int ACTION_BAR_HEIGHT = 58;
// xteink-pokemon (settings regroup, 2026-12-06): the quick actions. Switches sit in a row of labelled tiles under the
// header, shortcuts to other screens in the labelled bar at the bottom. The numbers are the ACTION_QUICK values.
constexpr int QUICK_STATS = 0;
constexpr int QUICK_SYNC = 1;
constexpr int QUICK_DARK = 2;
constexpr int QUICK_SETTINGS = 3;
constexpr int QUICK_TOUCH = 4;
constexpr int QUICK_WIFI = 5;
constexpr int QUICK_BLUETOOTH = 6;
constexpr int QUICK_SOUND = 7;  // Metalio Plus: the Sound output page
constexpr int QUICK_COUNT = 8;
constexpr int TILE_ICON = 24;
constexpr int TILE_PAD = 6;
constexpr int TILE_GAP = 6;

struct QuickTile {
  int index;
  fui::BitmapRef icon;
  const char* label;
  bool on;
};

// The switch tiles, in order: Wi-Fi, Bluetooth, touch, dark screen, sound output (Plus). Returns how many.
int quickTiles(std::array<QuickTile, 5>& tiles) {
  int count = 0;
  tiles[count++] = {QUICK_WIFI, fui::bitmapFromIcon(icon_wifi_24), tr(STR_WIFI_RADIO), wifictl::stayConnected()};
#if CROSSINK_BLUETOOTH
  tiles[count++] = {QUICK_BLUETOOTH, fui::bitmapFromIcon(icon_radio_tower_24), tr(STR_BLUETOOTH),
                    SETTINGS.bluetoothEnabled != 0};
#endif
  tiles[count++] = {QUICK_TOUCH,
                    fui::bitmapFromIcon(SETTINGS.disableReaderTouchscreen ? icon_device_tablet_off_24
                                                                          : icon_device_tablet_24),
                    tr(STR_QP_TOUCH), SETTINGS.disableReaderTouchscreen == 0};
  tiles[count++] = {QUICK_DARK, fui::bitmapFromIcon(icon_tabler_moon_filled_24), tr(STR_QP_DARK),
                    SETTINGS.screenInverted != 0};
  if (plusaudio::available()) {
    tiles[count++] = {QUICK_SOUND, fui::bitmapFromIcon(icon_sliders_horizontal_24), tr(STR_QP_HEADSET), false};
  }
  return count;
}

int16_t quickTileRowHeight(const fui::DrawTarget& target, const fui::ThemeTokens& theme) {
  return static_cast<int16_t>(TILE_PAD * 2 + TILE_ICON + 2 + target.lineHeight(theme.smallText.font));
}

uint8_t percentFromPermille(const int16_t permille) {
  int value = (static_cast<int>(permille) * 100 + 500) / 1000;
  if (value < 0) value = 0;
  if (value > 100) value = 100;
  return static_cast<uint8_t>(value);
}

fui::SheetProps frontlightSheetProps() {
  fui::SheetProps sheet;
  sheet.anchor = fui::SheetEdge::Top;
  sheet.dismissAction = ACTION_DISMISS;
  sheet.radius = 0;
  return sheet;
}
}  // namespace

FrontlightPanelActivity::FrontlightPanelActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                                 FrontlightPanelContext context)
    : Activity("FrontlightPanel", renderer, mappedInput),
      context(std::move(context)),
      drawerState(this->context.drawerState),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

void FrontlightPanelActivity::onEnter() {
  Activity::onEnter();
  if (context.activeReaderBook) {
    RenderLock lock(*this);
    filenameFontSystem.ensureLoaded(renderer);
  }

  // The HAL is the live source of truth; SETTINGS only mirrors it for boot.
  brightness = Frontlight.brightness();
  warmth = Frontlight.warmth();
  observedLightOn = Frontlight.isOn();
  initialInversion = SETTINGS.screenInverted;
  initialTouchscreenDisabled = SETTINGS.disableReaderTouchscreen;
  mappedInput.setReaderTouchscreenOverride(true);
  // Picco also locks touch outside readers. Keep this recovery panel usable,
  // preserving an outer recovery session when the drawer is nested.
  previousTouchscreenRecoveryOverride = mappedInput.isTouchscreenRecoveryOverrideEnabled();
  mappedInput.setTouchscreenRecoveryOverride(true);

  uiReady = false;
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_BRIGHTNESS, &FrontlightPanelActivity::onBrightnessEvent, this);
  app.on(ACTION_WARMTH, &FrontlightPanelActivity::onWarmthEvent, this);
  app.on(ACTION_TOGGLE, &FrontlightPanelActivity::onToggleEvent, this);
  app.on(ACTION_BRIGHTNESS_STEP, &FrontlightPanelActivity::onBrightnessStepEvent, this);
  app.on(ACTION_WARMTH_STEP, &FrontlightPanelActivity::onWarmthStepEvent, this);
  app.on(ACTION_QUICK, &FrontlightPanelActivity::onQuickActionEvent, this);
  app.on(ACTION_DISMISS, &FrontlightPanelActivity::onDismissEvent, this);
  app.on(ACTION_VOLUME, &FrontlightPanelActivity::onVolumeEvent, this);
  app.on(ACTION_VOLUME_STEP, &FrontlightPanelActivity::onVolumeStepEvent, this);
  app.on(ACTION_AUDIOBOOK, &FrontlightPanelActivity::onAudiobookEvent, this);
  volume = initialVolume = SETTINGS.plusSpeakerVolume;
  app.setScreen(&FrontlightPanelActivity::panelScreen, this);
  prepareReaderDetailsLayout();
  requestUpdate();
}

void FrontlightPanelActivity::onExit() {
  // Debounced persistence: one SPIFFS write on close, never per slider tick.
  const bool inversionChanged = initialInversion != static_cast<bool>(SETTINGS.screenInverted);
  const bool touchscreenChanged = initialTouchscreenDisabled != static_cast<bool>(SETTINGS.disableReaderTouchscreen);
  const bool frontlightChanged = !context.showReaderDetails &&
                                 (SETTINGS.frontlightBrightness != brightness || SETTINGS.frontlightWarmth != warmth ||
                                  SETTINGS.frontlightOn != (Frontlight.isOn() ? 1 : 0));
  const bool volumeChanged = volume != initialVolume;
  if (volumeChanged) SETTINGS.plusSpeakerVolume = volume;
  if (frontlightChanged || inversionChanged || touchscreenChanged || volumeChanged) {
    if (!context.showReaderDetails) {
      SETTINGS.frontlightBrightness = brightness;
      SETTINGS.frontlightWarmth = warmth;
      SETTINGS.frontlightOn = Frontlight.isOn() ? 1 : 0;
    }
    // The drawer can be opened over a dictionary or another reader child.
    // Find the owning reader so its per-book values stay out of the global file.
    activityManager.persistGlobalSettings();
  }
  mappedInput.setReaderTouchscreenOverride(false);
  mappedInput.setTouchscreenRecoveryOverride(previousTouchscreenRecoveryOverride);
  Activity::onExit();
}

void FrontlightPanelActivity::onExternalFrontlightChange() {
  brightness = Frontlight.brightness();
  warmth = Frontlight.warmth();
  observedLightOn = Frontlight.isOn();
  requestUpdate();
}

void FrontlightPanelActivity::onBrightnessEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<FrontlightPanelActivity*>(user);
  if (event.dragPermille < 0) return;
  self->brightness = percentFromPermille(event.dragPermille);
  Frontlight.setBrightness(self->brightness);
  // Adjusting brightness while off is an obvious "I want light" intent.
  Frontlight.setOn(true);
  self->observedLightOn = true;
}

void FrontlightPanelActivity::onWarmthEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<FrontlightPanelActivity*>(user);
  if (event.dragPermille < 0) return;
  self->warmth = percentFromPermille(event.dragPermille);
  Frontlight.setWarmth(self->warmth);
}

void FrontlightPanelActivity::onBrightnessStepEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->adjustBrightness(event.value * FINE_STEP);
}

void FrontlightPanelActivity::onWarmthStepEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->adjustWarmth(event.value * FINE_STEP);
}

// xteink-pokemon: the speaker volume (Metalio Plus), in steps of 10; applied at once, saved when the panel closes.
void FrontlightPanelActivity::setVolume(const int percent) {
  const int next = std::clamp((percent + 5) / 10 * 10, 0, 100);
  if (next == volume) return;
  volume = static_cast<uint8_t>(next);
  plusaudio::setVolume(volume);
  requestUpdate();
}

void FrontlightPanelActivity::onVolumeEvent(const fui::ActionEvent& event, void* user) {
  if (event.dragPermille < 0) return;
  static_cast<FrontlightPanelActivity*>(user)->setVolume(event.dragPermille / 10);
}

void FrontlightPanelActivity::onVolumeStepEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<FrontlightPanelActivity*>(user);
  self->setVolume(self->volume + event.value * 10);
}

// xteink-pokemon: an audiobook left playing in the background (owner, 2026-12-06: no way to reach it once the player
// was closed) gets its controls here, under the volume.
bool FrontlightPanelActivity::showsAudiobook() const {
#if CROSSINK_AUDIOBOOK
  return audiobook::session().isOpen();
#else
  return false;
#endif
}

void FrontlightPanelActivity::onAudiobookEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->audiobookAction(event.value);
}

void FrontlightPanelActivity::audiobookAction(const int which) {
#if CROSSINK_AUDIOBOOK
  auto& book = audiobook::session();
  if (!book.isOpen()) return;
  switch (which) {
    case 0: {
      auto player = makeUniqueNoThrow<AudiobookPlayerActivity>(renderer, mappedInput);
      if (!player) return;
      startActivityForResult(std::move(player), [this](const ActivityResult&) { close(); });
      return;
    }
    case 1:
      book.changeChapter(-1);
      break;
    case 2:
      book.skip(-30);
      break;
    case 3:
      book.togglePlay();
      break;
    case 4:
      book.skip(30);
      break;
    case 5:
      book.changeChapter(+1);
      break;
    default:
      return;
  }
  requestUpdate();
#else
  (void)which;
#endif
}

void FrontlightPanelActivity::onToggleEvent(const fui::ActionEvent&, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->toggleLight();
}

void FrontlightPanelActivity::onQuickActionEvent(const fui::ActionEvent& event, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->activateQuickAction(event.value);
}

void FrontlightPanelActivity::onDismissEvent(const fui::ActionEvent&, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->close();
}

void FrontlightPanelActivity::adjustBrightness(const int delta) {
  int next = static_cast<int>(brightness) + delta;
  if (next < 0) next = 0;
  if (next > 100) next = 100;
  if (next == brightness) return;
  brightness = static_cast<uint8_t>(next);
  Frontlight.setBrightness(brightness);
  Frontlight.setOn(true);
  observedLightOn = true;
  requestUpdate();
}

void FrontlightPanelActivity::adjustWarmth(const int delta) {
  int next = static_cast<int>(warmth) + delta;
  if (next < 0) next = 0;
  if (next > 100) next = 100;
  if (next == warmth) return;
  warmth = static_cast<uint8_t>(next);
  Frontlight.setWarmth(warmth);
  requestUpdate();
}

void FrontlightPanelActivity::toggleLight() {
  Frontlight.setOn(!Frontlight.isOn());
  observedLightOn = Frontlight.isOn();
  requestUpdate();
}

void FrontlightPanelActivity::toggleReaderTouchscreen() {
  SETTINGS.disableReaderTouchscreen = SETTINGS.disableReaderTouchscreen ? 0 : 1;
  BookActions::showTouchscreenToast(renderer, activityManager.isReaderActivity(),
                                    BookActions::TouchscreenToggleSource::FrontlightDrawer);
  requestUpdate();
}

void FrontlightPanelActivity::close() {
  FrontlightPanelResult result;
  result.state = drawerState;
  result.activeEpub = context.activeEpub;
  result.ttfRenderingChanged = ttfRenderingChanged;
  result.bookPath = context.bookPath;
  setResult(ActivityResult(std::move(result)));
  finish();
}

void FrontlightPanelActivity::openReadingStats() {
  if (!context.showReadingStatsAction || !SETTINGS.shouldTrackReadingStats()) return;
  if (!context.readingStatsActivity && context.sourceActivity) {
    context.readingStatsActivity = context.sourceActivity->createFrontlightReadingStatsActivity();
  }
  if (!context.readingStatsActivity) return;
  startActivityForResult(std::move(context.readingStatsActivity), [this](const ActivityResult&) { close(); });
}

void FrontlightPanelActivity::openGlobalSettings() {
  // A drawer over Settings must not end the outer screen's edit session.
  const bool startedGlobalEdit = activityManager.beginGlobalSettingsEdit();
  auto settings = makeUniqueNoThrow<SettingsActivity>(renderer, mappedInput, true, true);
  if (!settings) {
    LOG_ERR("LIGHT", "OOM opening Settings from frontlight panel");
    if (startedGlobalEdit) activityManager.endGlobalSettingsEdit();
    return;
  }
  startActivityForResult(std::move(settings), [this, startedGlobalEdit](const ActivityResult& result) {
    if (const auto* options = std::get_if<TtfRenderOptionsResult>(&result.data)) {
      ttfRenderingChanged = ttfRenderingChanged || options->activeFamilyChanged;
    }
    if (startedGlobalEdit) activityManager.endGlobalSettingsEdit();
    close();
  });
}

void FrontlightPanelActivity::openSyncDialog() {
  static constexpr std::array<StrId, 3> OPTIONS = {StrId::STR_SYNC_BOOK, StrId::STR_NEARBY_POSITION_SYNC,
                                                   StrId::STR_SEND_NEARBY_BOOK};
  drawerState.syncDialogOpen = true;
  const bool canSyncBookProgress = FsHelpers::hasEpubExtension(context.bookPath);
  const bool canSendBook = !context.bookPath.empty();
  optionPopup.show(StrId::STR_SYNC_AND_TRANSFER, OPTIONS.data(), OPTIONS.size(), canSyncBookProgress ? 0 : 2,
                   [this](const int index) {
                     drawerState.syncDialogOpen = false;
                     FrontlightPanelResult panelResult;
                     panelResult.state = drawerState;
                     panelResult.activeEpub = context.activeEpub;
                     panelResult.bookPath = context.bookPath;
                     if (index == 0) panelResult.action = FrontlightPanelAction::SyncProgress;
                     if (index == 1) panelResult.action = FrontlightPanelAction::NearbyPositionSync;
                     if (index == 2) panelResult.action = FrontlightPanelAction::SendNearbyBook;
                     setResult(ActivityResult(std::move(panelResult)));
                     finish();
                   });
  optionPopup.setDisabledOptions({!canSyncBookProgress, !canSyncBookProgress, !canSendBook});
  optionPopup.setCancelCallback([this] { closeSyncDialog(); });
  requestUpdate();
}

void FrontlightPanelActivity::closeSyncDialog() {
  drawerState.syncDialogOpen = false;
  close();
}

void FrontlightPanelActivity::activateQuickAction(const int index) {
  if (index < 0 || index >= QUICK_COUNT) return;
  if (index == QUICK_STATS && !context.showReadingStatsAction) return;
  drawerState.selectedAction = static_cast<int8_t>(index);
  switch (index) {
    case 0:
      openReadingStats();
      return;
    case 1:
      openSyncDialog();
      return;
    case 2:
      SETTINGS.screenInverted = SETTINGS.screenInverted ? 0 : 1;
      display.setInverted(SETTINGS.screenInverted != 0);
      requestUpdate();
      return;
    case 3:
      openGlobalSettings();
      return;
    case 4:
      toggleReaderTouchscreen();
      return;
    case 5: {
      // xteink-pokemon: Wi-Fi stays connected (or goes off) until the button is pressed again.
      const std::string message = wifictl::toggleStayConnected();
      BookActions::drawToast(renderer, message.c_str());
      delay(800);
      requestUpdate();
      return;
    }
    case QUICK_BLUETOOTH:
#if CROSSINK_BLUETOOTH
      // xteink-pokemon: the remotes' radio, as Settings > Connections > Remotes & controllers switches it.
      if (!bt::setEnabled(!bt::running())) {
        BookActions::drawToast(renderer, tr(STR_BT_START_FAILED));
        delay(800);
      }
      requestUpdate();
#endif
      return;
    case QUICK_SOUND:
      // xteink-pokemon: the Plus's Sound output page (speaker, Bluetooth headphones, USB-C earbuds).
      if (!plusaudio::available()) return;
      startActivityForResult(std::make_unique<PlusHeadsetActivity>(renderer, mappedInput),
                             [this](const ActivityResult&) {
                               SETTINGS.saveToFile();
                               requestUpdate();
                             });
      return;
  }
}

bool FrontlightPanelActivity::handleHomeGesture() {
  if (context.activeReaderBook) {
    activityManager.goHome();
    return true;
  }
  close();
  return true;
}

void FrontlightPanelActivity::loop() {
  if (optionPopup.handleInput(mappedInput, [this] { requestUpdate(); })) return;

  // A power-button shortcut can change the light globally while this panel is
  // open. Keep the panel's state and eventual persistence in sync.
  if (!context.showReaderDetails && observedLightOn != Frontlight.isOn()) {
    observedLightOn = Frontlight.isOn();
    requestUpdate();
  }

  const Rect homeButton = homeButtonRect();
  if (context.activeReaderBook &&
      mappedInput.wasTapInRect(homeButton.x, homeButton.y, homeButton.width, homeButton.height)) {
    activityManager.goHome();
    return;
  }

  if (DrawerHandle::wasDismissSwipe(mappedInput, drawerHandleRect, fui::SheetEdge::Top)) {
    close();
    return;
  }

  fui::InputSnapshot snap{};
  if (uiReady) {
    snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchHeld || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) {
        if (event.dragPermille >= 0) draggingSlider = true;
        return;
      }
    }
    if (draggingSlider) {
      // Drag ended (possibly off the slider): swallow the release's swipe so
      // it can't double as the left-edge back gesture and close the panel.
      if (!snap.touchHeld) draggingSlider = false;
      return;
    }
  }

  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) {
    close();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    if (!context.showReaderDetails) toggleLight();
    return;
  }

  if (context.showReaderDetails) return;

  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Left},
                                       [this] { adjustBrightness(-BRIGHTNESS_STEP); });
  buttonNavigator.onPressAndContinuous({MappedInputManager::Button::Right},
                                       [this] { adjustBrightness(BRIGHTNESS_STEP); });
}

Rect FrontlightPanelActivity::homeButtonRect() const {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  return Rect{header.x + header.width - HEADER_BUTTON_WIDTH, header.y, HEADER_BUTTON_WIDTH, header.height};
}

int FrontlightPanelActivity::computePanelBottom() {
  // Mirror buildPanelScreen's takeTop/spacer sequence so the frame, content
  // margin, and dismiss threshold land on the same edge.
  const auto tokens = uiThemeTokens(uiTarget);
  const int16_t lh = uiTarget.lineHeight(tokens.bodyText.font);
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
  showChapterLine = showsBookProgress() && !context.bookDetails.chapter.empty();
  if (context.showReaderDetails) {
    const int16_t titleLh = uiTarget.lineHeight(tokens.titleText.font);
    y += tokens.spaceLg * 2;
    y += titleLh * static_cast<int>(readerTitleLines.size());
    if (!readerTitleLines.empty()) y += tokens.spaceLg;
    if (!context.bookDetails.chapter.empty() || !context.bookDetails.author.empty()) {
      y += lh + tokens.spaceLg;
    }
    y += lh;
    y += tokens.spaceLg * 3 + quickTileRowHeight(uiTarget, tokens) + TILE_GAP + ACTION_BAR_HEIGHT;
    const auto sheet = frontlightSheetProps();
    return y + DrawerHandle::bandHeight(sheet);
  }
  // The warmth row adds one row, its label line, and one gap of each size.
  // The speaker volume (Metalio Plus) takes a label line and a slider row like the warmth.
  const int warmthRows = static_cast<int>(Frontlight.hasColorTemperature()) + (plusaudio::available() ? 1 : 0) +
                         (showsAudiobook() ? 1 : 0);  // the audiobook: a title line and a button row
  const int rowCount = 2 + warmthRows;
  const int largeGapCount = 3 + warmthRows;
  const int smallGapCount = 1 + warmthRows;
  const auto sheet = frontlightSheetProps();
  const auto safe = uiTarget.deviceContext().safeArea;
  const int maxBottom = renderer.getScreenHeight() - safe.bottom;
  const int tileRow = quickTileRowHeight(uiTarget, tokens);
  const auto bottom = [&] {
    return y + bookSummaryHeight() + tileRow + rowCount * panelRowHeight + warmthRows * lh +
           largeGapCount * panelSpaceLg + smallGapCount * panelSpaceSm + ACTION_BAR_HEIGHT +
           DrawerHandle::bandHeight(sheet);
  };
  const int minRowHeight = std::max<int>(tokens.minTouchSize, lh);
  const auto fit = [&] {
    panelRowHeight = tokens.rowHeight;
    panelSpaceSm = tokens.spaceSm;
    panelSpaceLg = tokens.spaceLg;
    // Preserve Large text, the action bar, and the close handle. Spend less on
    // blank spacing first, then on the two-line list padding these single-line
    // controls inherited from the shared theme.
    while (bottom() > maxBottom && panelSpaceLg > 2) --panelSpaceLg;
    while (bottom() > maxBottom && panelSpaceSm > 2) --panelSpaceSm;
    while (bottom() > maxBottom && panelRowHeight > minRowHeight) --panelRowHeight;
  };
  fit();
  // The chapter line is the only optional content; give it up before the
  // handle would be pushed off screen.
  if (bottom() > maxBottom && showChapterLine) {
    showChapterLine = false;
    fit();
  }
  return std::min(bottom(), maxBottom);
}

void FrontlightPanelActivity::prepareReaderDetailsLayout() {
  readerTitleLines.clear();
  if (!context.showReaderDetails || context.bookDetails.title.empty()) return;
  const auto tokens = uiThemeTokens(uiTarget);
  const int16_t sideInset = static_cast<int16_t>(tokens.spaceLg * 2);
  const int width = std::max<int>(1, renderer.getScreenWidth() - sideInset * 2);
  readerTitleLines = renderer.wrappedText(renderer.filenameFontId(uiScaleSpec().titleFontId),
                                          context.bookDetails.title.c_str(), width, 2, EpdFontFamily::BOLD);
}

void FrontlightPanelActivity::drawReaderDetails(UiApp::ScreenType& screen) {
  FilenameUiFontScope fonts(uiTarget, renderer);
  const auto& theme = screen.theme();
  const fui::Insets sideInset{0, static_cast<int16_t>(theme.spaceLg * 2), 0, static_cast<int16_t>(theme.spaceLg * 2)};
  screen.spacer(static_cast<int16_t>(theme.spaceLg * 2));

  fui::TextStyle title = theme.titleText;
  title.bold = true;
  title.align = fui::TextAlign::Center;
  const int16_t titleLh = screen.target().lineHeight(title.font);
  for (const std::string& line : readerTitleLines) {
    screen.target().text(screen.takeTop(titleLh).inset(sideInset), line.c_str(), title);
  }
  if (!readerTitleLines.empty()) screen.spacer(theme.spaceLg);

  const char* subtitle =
      !context.bookDetails.chapter.empty() ? context.bookDetails.chapter.c_str() : context.bookDetails.author.c_str();
  fui::TextStyle body = theme.bodyText;
  body.align = fui::TextAlign::Center;
  const int16_t bodyLh = screen.target().lineHeight(body.font);
  if (subtitle[0] != '\0') {
    const std::string visible = renderer.truncatedText(renderer.filenameFontId(uiScaleSpec().bodyFontId), subtitle,
                                                       screen.body().width - sideInset.left - sideInset.right);
    screen.target().text(screen.takeTop(bodyLh, theme.spaceLg).inset(sideInset), visible.c_str(), body);
  }

  char progress[48];
  std::snprintf(progress, sizeof(progress), "%d%% %s", context.bookDetails.progressPercent, tr(STR_COMPLETE));
  screen.target().text(screen.takeTop(bodyLh).inset(sideInset), progress, body);
  screen.spacer(static_cast<int16_t>(theme.spaceLg * 3));
}

void FrontlightPanelActivity::panelScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<FrontlightPanelActivity*>(user)->buildPanelScreen(screen);
}

void FrontlightPanelActivity::buildPanelScreen(UiApp::ScreenType& screen) {
  const auto& theme = screen.theme();
  const fui::SheetProps sheet = frontlightSheetProps();
  const auto safe = screen.device().safeRect();
  const fui::Rect sheetRect{safe.x, safe.y, safe.width,
                            static_cast<int16_t>(std::max(0, std::min<int>(panelBottom, safe.bottom()) - safe.y))};
  fui::sheet(screen.frame(), sheetRect, sheet);
  // Body spans from below the header to the sheet's content edge. The grabber
  // owns the remaining band at the bottom of this top-anchored drawer.
  const fui::Rect sheetContent = fui::sheetContentRect(sheetRect, sheet);
  drawerHandleRect = DrawerHandle::registerTap(screen.frame(), sheetContent, sheet, ACTION_DISMISS);
  const int16_t bottomInset = static_cast<int16_t>(renderer.getScreenHeight() - sheetContent.bottom());
  setUiContentMargin(
      screen, renderer,
      fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput) + bookSummaryHeight()),
                  0, bottomInset, 0});

  const fui::Rect actionBar = screen.takeBottom(ACTION_BAR_HEIGHT);
#ifdef SIMULATOR
  simulatorActionBarTop = actionBar.y;
#endif
  // Shortcuts to other screens: icon and name side by side.
  {
    const bool showStats = context.showReadingStatsAction;
    const std::array<int, 3> order = {QUICK_STATS, QUICK_SYNC, QUICK_SETTINGS};
    const std::array<fui::BitmapRef, 3> icons = {fui::bitmapFromIcon(icon_reading_stats_24),
                                                 fui::bitmapFromIcon(icon_transfer_24),
                                                 fui::bitmapFromIcon(icon_sliders_horizontal_24)};
    const std::array<const char*, 3> labels = {tr(STR_QP_STATS), tr(STR_QP_SYNC), tr(STR_SETTINGS_TITLE)};
    const int16_t first = showStats ? 0 : 1;
    const int16_t slotCount = static_cast<int16_t>(3 - first);
    const int16_t slotWidth = static_cast<int16_t>(actionBar.width / slotCount);
    fui::TextStyle caption = theme.smallText;
    const int16_t captionLh = screen.target().lineHeight(caption.font);
    for (int16_t slotIndex = 0; slotIndex < slotCount; ++slotIndex) {
      const size_t i = static_cast<size_t>(first + slotIndex);
      const int16_t x = static_cast<int16_t>(actionBar.x + slotIndex * slotWidth);
      const int16_t width = slotIndex == slotCount - 1 ? static_cast<int16_t>(actionBar.right() - x) : slotWidth;
      const fui::Rect slot{x, actionBar.y, width, actionBar.height};
      screen.frame().hit(slot, ACTION_QUICK, order[i]);
      const int16_t textW = std::min<int16_t>(
          static_cast<int16_t>(renderer.getTextWidth(caption.font, labels[i])),
          static_cast<int16_t>(std::max(0, width - TILE_ICON - TILE_GAP * 3)));
      const int16_t groupW = static_cast<int16_t>(TILE_ICON + TILE_GAP + textW);
      const int16_t gx = static_cast<int16_t>(slot.x + std::max(0, (width - groupW) / 2));
      screen.target().bitmap(fui::Rect{gx, slot.y, TILE_ICON, slot.height}, icons[i], fui::BitmapMode::Center);
      screen.target().text(fui::Rect{static_cast<int16_t>(gx + TILE_ICON + TILE_GAP),
                                     static_cast<int16_t>(slot.y + (slot.height - captionLh) / 2), textW, captionLh},
                           labels[i], caption);
    }
  }
  screen.target().fill(fui::Rect{actionBar.x, actionBar.y, actionBar.width, 1}, fui::Paint::solid(fui::Color::Black));

  // Switches: labelled tiles, filled black while on. Under the header; with the book details, above the shortcuts.
  const auto drawTiles = [&](const fui::Rect row) {
    std::array<QuickTile, 5> tiles{};
    const int count = quickTiles(tiles);
    if (count <= 0) return;
    const int16_t tileW = static_cast<int16_t>((row.width - TILE_GAP * (count - 1)) / count);
    fui::TextStyle caption = theme.smallText;
    caption.align = fui::TextAlign::Center;
    const int16_t captionLh = screen.target().lineHeight(caption.font);
    const uint8_t radius = static_cast<uint8_t>(std::min<int>(theme.controlRadius, 10));
    for (int i = 0; i < count; ++i) {
      const QuickTile& tile = tiles[static_cast<size_t>(i)];
      const int16_t x = static_cast<int16_t>(row.x + i * (tileW + TILE_GAP));
      const int16_t w = i == count - 1 ? static_cast<int16_t>(row.right() - x) : tileW;
      const fui::Rect cell{x, row.y, w, row.height};
      if (tile.on) {
        screen.target().fill(cell, fui::Paint::solid(fui::Color::Black), radius);
      } else {
        screen.target().stroke(cell, fui::Paint::solid(fui::Color::Black), 1, radius);
      }
      const fui::Rect iconRect{x, static_cast<int16_t>(row.y + TILE_PAD), w, TILE_ICON};
      fui::TextStyle label = caption;
      if (tile.on) label.color = fui::Color::White;
      screen.target().bitmap(iconRect, tile.icon, fui::BitmapMode::Center,
                             fui::Paint::solid(tile.on ? fui::Color::White : fui::Color::Black));
      screen.target().text(fui::Rect{static_cast<int16_t>(x + 2), static_cast<int16_t>(iconRect.bottom() + 2),
                                     static_cast<int16_t>(std::max(0, w - 4)), captionLh},
                           tile.label, label);
      screen.frame().hit(cell, ACTION_QUICK, tile.index);
    }
  };
  const fui::Insets sideInset{0, static_cast<int16_t>(theme.spaceLg * 2), 0, static_cast<int16_t>(theme.spaceLg * 2)};
  const int16_t tileRowH = quickTileRowHeight(screen.target(), theme);

  if (context.showReaderDetails) {
    drawTiles(screen.takeBottom(tileRowH, TILE_GAP).inset(sideInset));
    drawReaderDetails(screen);
    return;
  }

  const int16_t lh = screen.target().lineHeight(theme.bodyText.font);
  const int16_t rowH = panelRowHeight;
  char line[112];  // the audiobook line holds a title

  screen.spacer(panelSpaceLg);
  drawTiles(screen.takeTop(tileRowH, panelSpaceLg).inset(sideInset));

  // Header row: "Brightness NN%" on the left, a tappable bulb icon on the right
  // that toggles the light — `lightbulb` when on, `lightbulb-off` when off (the
  // icon itself is the state indicator). Sharing a row with the label frees the
  // whole bottom toggle row, shrinking the panel.
  const fui::Rect headerRow = screen.takeTop(rowH, panelSpaceSm).inset(sideInset);
  snprintf(line, sizeof(line), "%s  %u%%", tr(STR_BRIGHTNESS), static_cast<unsigned>(brightness));
  const fui::BitmapRef lightIcon = fui::bitmapFromIcon(Frontlight.isOn() ? icon_lightbulb_28 : icon_lightbulb_off_28);
  const int16_t iconW = static_cast<int16_t>(lightIcon.width);
  const int16_t iconH = static_cast<int16_t>(lightIcon.height);
  const fui::Rect iconRect{static_cast<int16_t>(headerRow.x + headerRow.width - iconW),
                           static_cast<int16_t>(headerRow.y + (rowH - iconH) / 2), iconW, iconH};
  const fui::Rect labelRect{headerRow.x, static_cast<int16_t>(headerRow.y + (rowH - lh) / 2),
                            static_cast<int16_t>(headerRow.width - iconW - theme.spaceMd), lh};
  screen.target().text(labelRect, line, theme.bodyText);
  // Keep the visible glyph aligned to the content inset, but let its touch
  // target fill the otherwise blank right edge and the adjacent row gaps.
  // This makes the control more forgiving without reaching the brightness
  // slider below.
  const int16_t hitW = static_cast<int16_t>(iconW + panelSpaceLg * 4);
  const fui::Rect hitRect{static_cast<int16_t>(headerRow.right() - hitW),
                          static_cast<int16_t>(headerRow.y - panelSpaceSm),
                          static_cast<int16_t>(hitW + sideInset.right), static_cast<int16_t>(rowH + panelSpaceSm * 2)};
  screen.frame().hit(hitRect, ACTION_TOGGLE);
  screen.target().bitmap(iconRect, lightIcon, fui::BitmapMode::Center);

  addStepSlider(screen, screen.takeTop(rowH, panelSpaceLg).inset(sideInset), brightness, ACTION_BRIGHTNESS,
                ACTION_BRIGHTNESS_STEP);

  if (Frontlight.hasColorTemperature()) {
    snprintf(line, sizeof(line), "%s  %u%%", tr(STR_WARMTH), static_cast<unsigned>(warmth));
    screen.target().text(screen.takeTop(lh, panelSpaceSm).inset(sideInset), line, theme.bodyText);
    addStepSlider(screen, screen.takeTop(rowH, panelSpaceLg).inset(sideInset), warmth, ACTION_WARMTH,
                  ACTION_WARMTH_STEP);
  }

  if (plusaudio::available()) {
    snprintf(line, sizeof(line), "%s  %u%%", tr(STR_PLUS_SPEAKER_VOLUME), static_cast<unsigned>(volume));
    screen.target().text(screen.takeTop(lh, panelSpaceSm).inset(sideInset), line, theme.bodyText);
    addStepSlider(screen, screen.takeTop(rowH, panelSpaceLg).inset(sideInset), volume, ACTION_VOLUME,
                  ACTION_VOLUME_STEP);
  }

#if CROSSINK_AUDIOBOOK
  if (showsAudiobook()) {
    auto& book = audiobook::session();
    // The title line opens the player; the row under it: previous chapter, -30 s, play/pause, +30 s, next chapter.
    snprintf(line, sizeof(line), "%s · %s", book.title().c_str(),
             book.playing() ? tr(STR_ABK_PLAYING) : tr(STR_ABK_PAUSED));
    const fui::Rect titleRow = screen.takeTop(lh, panelSpaceSm).inset(sideInset);
    screen.target().text(titleRow, line, theme.bodyText);
    screen.frame().hit(titleRow, ACTION_AUDIOBOOK, 0, fui::InputTouch);
    const fui::Rect row = screen.takeTop(rowH, panelSpaceLg).inset(sideInset);
    const char* labels[5] = {"|<", "-30", book.playing() ? tr(STR_ABK_PAUSE) : tr(STR_ABK_PLAY), "+30", ">|"};
    fui::TextStyle glyph = theme.bodyText;
    glyph.align = fui::TextAlign::Center;
    const int16_t glyphLh = screen.target().lineHeight(glyph.font);
    const int16_t cellW = static_cast<int16_t>(row.width / 5);
    for (int i = 0; i < 5; ++i) {
      const fui::Rect cell{static_cast<int16_t>(row.x + i * cellW), row.y, cellW, row.height};
      screen.target().text(fui::Rect{cell.x, static_cast<int16_t>(row.y + (row.height - glyphLh) / 2), cellW, glyphLh},
                           labels[i], glyph);
      screen.frame().hit(cell, ACTION_AUDIOBOOK, i + 1, fui::InputTouch);
    }
  }
#endif

  screen.spacer(panelSpaceLg);
#ifdef SIMULATOR
  simulatorContentBottom = screen.contentRect().y;
#endif
}

void FrontlightPanelActivity::drawHeader() {
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);

  char date[32] = {};
  const char* title = context.showReaderDetails ? "" : tr(STR_FRONTLIGHT);
  int titleFontId = UI_12_FONT_ID;
  if (context.showReaderDetails) {
    if (formatHeaderDateText(date, sizeof(date))) title = date;
    titleFontId = UI_10_FONT_ID;
  } else if (context.activeReaderBook && !context.bookTitle.empty()) {
    title = context.bookTitle.c_str();
    titleFontId = renderer.filenameFontId(UI_10_FONT_ID);
  } else if (formatHeaderDateText(date, sizeof(date))) {
    title = date;
    titleFontId = UI_10_FONT_ID;
  }

  // Reuse the normal header chrome so the drawer retains its separator, clock,
  // and battery indicator. The date remains deliberately smaller than a page
  // title, matching its secondary status role.
  // The panel is a global overlay even when it was opened from a reader. Its
  // clock and battery therefore follow the outside-reader visibility settings.
  GUI.drawHeader(renderer, header, "", nullptr, false);
  // Keep the title/date in the header's lower lane. The status chrome above
  // owns the clock and battery, so centering across the whole header crowds it.
  const int headerBottom = header.y + header.height;
  const int titleY = headerBottom - HEADER_CONTENT_BOTTOM_GAP - renderer.getLineHeight(titleFontId);
  const bool showBookTitle = !context.showReaderDetails && context.activeReaderBook && !context.bookTitle.empty();
  if (showBookTitle) {
    const auto tokens = uiThemeTokens(uiTarget);
    const Rect homeButton = homeButtonRect();
    const int titleX = header.x + tokens.headerSidePadding;
    const int titleRight = homeButton.x - tokens.spaceSm;
    const int titleWidth = std::max(0, titleRight - titleX);
    const std::string visibleTitle = renderer.truncatedText(titleFontId, title, titleWidth, EpdFontFamily::BOLD);
    renderer.drawText(titleFontId, titleX, titleY, visibleTitle.c_str(), true, EpdFontFamily::BOLD);
  } else {
    UITheme::drawCenteredText(renderer, header, titleFontId, titleY, title, true);
  }

  if (context.activeReaderBook) {
    const Rect button = homeButtonRect();
    uiTarget.bitmap(fui::Rect{static_cast<int16_t>(button.x + (button.width - HEADER_ICON_SIZE) / 2),
                              static_cast<int16_t>(headerBottom - HEADER_CONTENT_BOTTOM_GAP - HEADER_ICON_SIZE),
                              HEADER_ICON_SIZE, HEADER_ICON_SIZE},
                    fui::bitmapFromIcon(icon_home_24), fui::BitmapMode::Center);
  }
}

bool FrontlightPanelActivity::showsBookProgress() const {
  return context.activeReaderBook && !context.showReaderDetails && !context.bookDetails.title.empty();
}

const char* FrontlightPanelActivity::bookSummaryChapter() const {
  return showChapterLine ? context.bookDetails.chapter.c_str() : nullptr;
}

int FrontlightPanelActivity::bookSummaryHeight() const {
  return showsBookProgress() ? ReaderBookSummary::height(renderer, bookSummaryChapter()) : 0;
}

void FrontlightPanelActivity::drawBookProgress() {
  if (!showsBookProgress()) return;
  const int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
  char progress[96];
  formatReaderBookProgress(progress, sizeof(progress), context.bookDetails.chapterPage,
                           context.bookDetails.chapterPageCount, context.bookDetails.chapterPageCountEstimated,
                           context.bookDetails.progressPercent);
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  ReaderBookSummary::draw(renderer, Rect{safe.x, y, safe.width, 0}, bookSummaryChapter(), progress);
}

void FrontlightPanelActivity::addStepSlider(UiApp::ScreenType& screen, const fui::Rect& row, const uint8_t value,
                                            const fui::ActionId sliderAction, const fui::ActionId stepAction) {
  const auto& theme = screen.theme();
  const int16_t stepWidth = row.height;
  const fui::Rect minusHit{row.x, row.y, stepWidth, row.height};
  const fui::Rect plusHit{static_cast<int16_t>(row.right() - stepWidth), row.y, stepWidth, row.height};

  fui::TextStyle glyph = theme.bodyText;
  glyph.align = fui::TextAlign::Center;
  const int16_t lineHeight = screen.target().lineHeight(glyph.font);
  const int16_t glyphY = static_cast<int16_t>(row.y + (row.height - lineHeight) / 2);
  screen.target().text(fui::Rect{minusHit.x, glyphY, stepWidth, lineHeight}, "-", glyph);
  screen.target().text(fui::Rect{plusHit.x, glyphY, stepWidth, lineHeight}, "+", glyph);
  screen.frame().hit(minusHit, stepAction, -1, fui::InputTouch);
  screen.frame().hit(plusHit, stepAction, +1, fui::InputTouch);

  fui::SliderProps slider;
  slider.value = value;
  slider.max = 100;
  slider.action = sliderAction;
  slider.inputMask = fui::InputTouch | fui::InputDrag;
  const int16_t sideGap = static_cast<int16_t>(stepWidth + theme.spaceSm);
  fui::slider(screen.frame(), row.inset(fui::Insets{0, sideGap, 0, sideGap}), slider);
}

void FrontlightPanelActivity::render(RenderLock&&) {
  // Overlay drop-down: keep the framebuffer content (the reader/menu we opened
  // over) intact below the panel; only the fitted panel is repainted. No full
  // clearScreen — same as the theme popups draw over the current frame.
  panelBottom = computePanelBottom();
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  drawHeader();
  drawBookProgress();

  // The dialog is the topmost layer.
  if (optionPopup.isActive()) optionPopup.render(renderer);

  renderer.displayBuffer();
}

#ifdef SIMULATOR
freeink::ui::Rect FrontlightPanelActivity::simulatorQuickActionRect(const int index) const {
  freeink::ui::Interaction hit;
  for (int y = 0; y < renderer.getScreenHeight(); y += 4) {
    for (int x = 0; x < renderer.getScreenWidth(); x += 4) {
      if (app.hitPublished(x, y, ACTION_QUICK, hit) && hit.value == index) return hit.rect;
    }
  }
  return {};
}
#endif
