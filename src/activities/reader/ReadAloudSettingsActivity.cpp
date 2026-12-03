#include "ReadAloudSettingsActivity.h"

#if CROSSINK_TTS

#include <GfxRenderer.h>
#include <I18n.h>
#include <PcmPipeline.h>

#include <algorithm>
#include <cstdio>
#include <memory>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "activities/util/OptionSelectionActivity.h"
#include "audio/ReadAloudService.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"

namespace fui = freeink::ui;

namespace {
using namespace readaloud;

constexpr fui::ActionId ACTION_ROW = 1;
constexpr StrId VOICE_LABELS[] = {StrId::STR_TTS_VOICE_AUTO, StrId::STR_TTS_VOICE_ENGLISH,
                                  StrId::STR_TTS_VOICE_VIETNAMESE, StrId::STR_TTS_VOICE_VIETNAMESE_ENGLISH};
constexpr StrId SIZE_LABELS[] = {StrId::STR_TTS_SIZE_S, StrId::STR_TTS_SIZE_M};
constexpr StrId HIGHLIGHT_LABELS[] = {StrId::STR_TTS_HIGHLIGHT_UNDERLINE, StrId::STR_TTS_HIGHLIGHT_SHADE_LIGHT,
                                      StrId::STR_TTS_HIGHLIGHT_SHADE_DARK, StrId::STR_STATE_OFF};
static_assert(std::size(VOICE_LABELS) == VOICE_CHOICE_COUNT, "voice labels");
static_assert(std::size(SIZE_LABELS) == VOICE_SIZE_COUNT, "size labels");
static_assert(std::size(HIGHLIGHT_LABELS) == HIGHLIGHT_STYLE_COUNT, "highlight labels");
constexpr StrId ROW_NAMES[] = {StrId::STR_TTS_VOICE, StrId::STR_TTS_SIZE, StrId::STR_TTS_SPEED,
                               StrId::STR_TTS_HIGHLIGHT};

std::string speedText(const uint8_t index) {
  char text[16];
  snprintf(text, sizeof(text), "%gx", static_cast<double>(audiobook::playbackSpeed(index)));
  return text;
}

uint8_t clampIndex(const uint8_t value, const size_t count) {
  return static_cast<uint8_t>(std::min<size_t>(value, count - 1));
}

std::vector<std::string> labelsOf(const StrId* ids, const size_t count) {
  std::vector<std::string> labels;
  labels.reserve(count);
  for (size_t i = 0; i < count; ++i) labels.emplace_back(I18N.get(ids[i]));
  return labels;
}
}  // namespace

ReadAloudSettingsActivity::ReadAloudSettingsActivity(GfxRenderer& renderer, MappedInputManager& input)
    : Activity("ReadAloudSettings", renderer, input),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

void ReadAloudSettingsActivity::onEnter() {
  Activity::onEnter();
  selectedIndex = 0;
  topIndex = 0;
  refreshValues();
  applySharedUiTheme(app, uiTarget);
  app.on(ACTION_ROW, &ReadAloudSettingsActivity::onRowEvent, this);
  app.setScreen(&ReadAloudSettingsActivity::listScreen, this);
  requestUpdate();
}

void ReadAloudSettingsActivity::onExit() {
  SETTINGS.saveToFile();
  Activity::onExit();
}

void ReadAloudSettingsActivity::refreshValues() {
  values[RowVoice] = I18N.get(VOICE_LABELS[clampIndex(SETTINGS.readAloudVoice, VOICE_CHOICE_COUNT)]);
  values[RowSize] = I18N.get(SIZE_LABELS[clampIndex(SETTINGS.readAloudVoiceSize, VOICE_SIZE_COUNT)]);
  values[RowSpeed] = speedText(SETTINGS.readAloudSpeed);
  values[RowHighlight] = I18N.get(HIGHLIGHT_LABELS[clampIndex(SETTINGS.readAloudHighlight, HIGHLIGHT_STYLE_COUNT)]);
}

void ReadAloudSettingsActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<ReadAloudSettingsActivity*>(user);
  if (event.value < 0 || event.value >= ROW_COUNT) return;
  self->selectedIndex = event.value;
  self->app.clearTapFlash();
  self->activate(event.value);
  self->requestUpdate();
}

void ReadAloudSettingsActivity::activate(const int row) {
  uint8_t CrossPointSettings::* field = nullptr;
  std::vector<std::string> options;
  uint8_t current = 0;
  switch (row) {
    case RowVoice:
      field = &CrossPointSettings::readAloudVoice;
      options = labelsOf(VOICE_LABELS, VOICE_CHOICE_COUNT);
      current = clampIndex(SETTINGS.readAloudVoice, VOICE_CHOICE_COUNT);
      break;
    case RowSize:
      field = &CrossPointSettings::readAloudVoiceSize;
      options = labelsOf(SIZE_LABELS, VOICE_SIZE_COUNT);
      current = clampIndex(SETTINGS.readAloudVoiceSize, VOICE_SIZE_COUNT);
      break;
    case RowSpeed:
      field = &CrossPointSettings::readAloudSpeed;
      for (uint8_t i = 0; i < audiobook::PLAYBACK_SPEED_COUNT; ++i) options.push_back(speedText(i));
      current = clampIndex(SETTINGS.readAloudSpeed, audiobook::PLAYBACK_SPEED_COUNT);
      break;
    case RowHighlight:
      field = &CrossPointSettings::readAloudHighlight;
      options = labelsOf(HIGHLIGHT_LABELS, HIGHLIGHT_STYLE_COUNT);
      current = clampIndex(SETTINGS.readAloudHighlight, HIGHLIGHT_STYLE_COUNT);
      break;
    default:
      return;
  }
  const size_t count = options.size();
  startActivityForResult(std::make_unique<OptionSelectionActivity>(renderer, mappedInput, "ReadAloudOption",
                                                                   ROW_NAMES[row], std::move(options), current,
                                                                   false, true),
                         [this, field, count](const ActivityResult& result) {
                           if (!result.isCancelled) {
                             const auto index = std::get<OptionSelectionResult>(result.data).index;
                             if (index < count) SETTINGS.*field = index;
                           }
                           refreshValues();
                           requestUpdate();
                         });
}

void ReadAloudSettingsActivity::loop() {
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
    finish();
    return;
  }
  if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
    activate(selectedIndex);
    requestUpdate();
    return;
  }
  if (uiReady) {
    const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
    if (snap.touchPressed || snap.touchReleased) {
      const auto event = app.route(snap);
      if (app.invalidated()) requestUpdate();
      if (event) return;
    }
  }
  const auto moveSelection = [this](const int index) {
    selectedIndex = index;
    topIndex = followListSelection(selectedIndex, topIndex, visibleRows, ROW_COUNT);
    requestUpdate();
  };
  buttonNavigator.onNext(
      [this, &moveSelection] { moveSelection(ButtonNavigator::nextIndex(selectedIndex, ROW_COUNT)); });
  buttonNavigator.onPrevious(
      [this, &moveSelection] { moveSelection(ButtonNavigator::previousIndex(selectedIndex, ROW_COUNT)); });
}

void ReadAloudSettingsActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<ReadAloudSettingsActivity*>(user)->buildListScreen(screen);
}

void ReadAloudSettingsActivity::buildListScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  screen.setContentMargin(
      fui::Insets{static_cast<int16_t>(metrics.topPadding + TouchHeaderBackButton::height(metrics, mappedInput)), 0,
                  static_cast<int16_t>(metrics.buttonHintsHeight), 0});
  screen.spacer(static_cast<int16_t>(metrics.verticalSpacing));
  fui::ListItem items[ROW_COUNT]{};
  for (int i = 0; i < ROW_COUNT; ++i) {
    items[i].label = I18N.get(ROW_NAMES[i]);
    items[i].subtitle = values[i].c_str();
    items[i].actionValue = static_cast<int16_t>(i);
  }
  fui::ListProps props;
  props.items = items;
  props.count = ROW_COUNT;
  props.selectedIndex = static_cast<int16_t>(selectedIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch;
  const auto shown = configureUiList(props, screen.theme(), screen.body(), UiListRowType::WithSubtitle);
  visibleRows = shown > 0 ? shown : 1;
  topIndex = scrollListBy(topIndex, 0, visibleRows, ROW_COUNT);
  props.topIndex = static_cast<uint16_t>(topIndex);
  screen.list(props);
}

void ReadAloudSettingsActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_TTS_SETTINGS), false);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_TTS_SETTINGS));
  }
  uiReady = false;
  app.render();
  uiReady = true;
  const auto hints =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_UP), tr(STR_DIR_DOWN));
  GUI.drawButtonHints(renderer, hints.btn1, hints.btn2, hints.btn3, hints.btn4);
  renderer.displayBuffer();
}

#endif  // CROSSINK_TTS
