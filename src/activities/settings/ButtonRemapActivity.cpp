#include "ButtonRemapActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>

#include <cstdio>
#include <string>
#include <vector>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "components/InkTheme.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace {
// UI steps correspond to logical roles in order: Back, Confirm, Left, Right.
constexpr uint8_t kRoleCount = 4;
// Marker used when a role has not been assigned yet.
constexpr uint8_t kUnassigned = 0xFF;
// Duration to show temporary error text when reassigning a button.
constexpr unsigned long kErrorDisplayMs = 1500;

// The prompt above the list, wrapped onto two lines where one is too narrow (the X3 cut the Vietnamese text short).
// Drawn in the sub-header's bold body font, with its side margins.
std::vector<std::string> promptLines(const GfxRenderer& renderer) {
  const auto& t = inkTheme(renderer);
  const int width = renderer.getScreenWidth() - 2 * t.margin;
  return renderer.wrappedText(t.body.id, tr(STR_REMAP_PROMPT), width, 2, EpdFontFamily::BOLD);
}

// How far the second prompt line pushes the list and hints down.
int promptExtraHeight(const GfxRenderer& renderer) {
  const auto lines = promptLines(renderer).size();
  return lines > 1 ? static_cast<int>(lines - 1) * renderer.getLineHeight(inkTheme(renderer).body.id) : 0;
}
}  // namespace

namespace fui = freeink::ui;

ButtonRemapActivity::ButtonRemapActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                         const bool isReaderMode, const bool headerReaderContext)
    : Activity("ButtonRemap", renderer, mappedInput),
      readerMode(isReaderMode),
      headerReaderContext(headerReaderContext),
      ui(renderer) {}

void ButtonRemapActivity::onEnter() {
  Activity::onEnter();

  // Start with all roles unassigned to avoid duplicate blocking.
  currentStep = 0;
  tempMapping[0] = kUnassigned;
  tempMapping[1] = kUnassigned;
  tempMapping[2] = kUnassigned;
  tempMapping[3] = kUnassigned;
  errorMessage.clear();
  errorUntil = 0;
  refreshListItems();
  ui.reset();
  ui.app.setScreen(&ButtonRemapActivity::listScreen, this);
  requestUpdate();
}

void ButtonRemapActivity::onExit() { Activity::onExit(); }

void ButtonRemapActivity::loop() {
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
    finish();
    return;
  }
  // Clear any temporary warning after its timeout.
  if (errorUntil > 0 && millis() > errorUntil) {
    errorMessage.clear();
    errorUntil = 0;
    requestUpdate();
    return;
  }

  // Side buttons:
  // - Up: reset mapping to defaults and exit.
  // - Down: cancel without saving.
  if (mappedInput.wasPressed(MappedInputManager::Button::Up)) {
    // Persist default mapping immediately so the user can recover quickly.
    if (readerMode) {
      SETTINGS.readerFrontButtonsEnabled = 0;  // Revert to system mapping
      SETTINGS.readerFrontButtonBack = CrossPointSettings::FRONT_HW_BACK;
      SETTINGS.readerFrontButtonConfirm = CrossPointSettings::FRONT_HW_CONFIRM;
      SETTINGS.readerFrontButtonLeft = CrossPointSettings::FRONT_HW_LEFT;
      SETTINGS.readerFrontButtonRight = CrossPointSettings::FRONT_HW_RIGHT;
    } else {
      SETTINGS.frontButtonBack = CrossPointSettings::FRONT_HW_BACK;
      SETTINGS.frontButtonConfirm = CrossPointSettings::FRONT_HW_CONFIRM;
      SETTINGS.frontButtonLeft = CrossPointSettings::FRONT_HW_LEFT;
      SETTINGS.frontButtonRight = CrossPointSettings::FRONT_HW_RIGHT;
    }
    SETTINGS.saveToFile();
    finish();
    return;
  }

  if (mappedInput.wasPressed(MappedInputManager::Button::Down)) {
    // Exit without changing settings.
    finish();
    return;
  }

  {
    // Make sure UI done rendering before accepting another assignment.
    // This avoids rapid double-presses that can advance the step without a visible redraw.
    RenderLock lock(*this);

    // Wait for a front button press to assign to the current role.
    const int pressedButton = mappedInput.getPressedFrontButton();
    if (pressedButton < 0) {
      return;
    }

    // Update temporary mapping and advance the remap step.
    // Only accept the press if this hardware button isn't already assigned elsewhere.
    if (!validateUnassigned(static_cast<uint8_t>(pressedButton))) {
      requestUpdate();
      return;
    }
    tempMapping[currentStep] = static_cast<uint8_t>(pressedButton);
    currentStep++;

    if (currentStep >= kRoleCount) {
      // All roles assigned; save to settings and exit.
      applyTempMapping();
      SETTINGS.saveToFile();
      finish();
      return;
    }

    requestUpdate();
  }
}

void ButtonRemapActivity::render(RenderLock&&) {
  const auto labelForHardware = [&](uint8_t hardwareIndex) -> const char* {
    for (uint8_t i = 0; i < kRoleCount; i++) {
      if (tempMapping[i] == hardwareIndex) {
        return getRoleName(i);
      }
    }
    return "-";
  };

  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto pageWidth = renderer.getScreenWidth();
  const auto pageHeight = renderer.getScreenHeight();

  renderer.clearScreen();

  const char* header = readerMode ? tr(STR_REMAP_FRONT_BUTTONS_READER) : tr(STR_REMAP_FRONT_BUTTONS);
  const Rect headerRect = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, headerRect, header, headerReaderContext);
  } else {
    GUI.drawHeader(renderer, headerRect, header, nullptr, headerReaderContext);
  }
  {
    // The sub-header's look (bold body font at its margin), on up to two lines.
    const auto& t = inkTheme(renderer);
    const ink::Font font{t.body.id, EpdFontFamily::BOLD};
    const int lineHeight = renderer.getLineHeight(t.body.id);
    int y = TouchHeaderBackButton::contentTop(renderer, mappedInput);
    for (const auto& line : promptLines(renderer)) {
      ink::text(renderer, font, t.margin, y, line.c_str());
      y += lineHeight;
    }
  }

  const int topOffset = TouchHeaderBackButton::contentTop(renderer, mappedInput) + metrics.tabBarHeight +
                        promptExtraHeight(renderer) + metrics.verticalSpacing;
  ui.render();

  // Temporary warning banner for duplicates.
  if (!errorMessage.empty()) {
    GUI.drawHelpText(
        renderer,
        Rect{0, pageHeight - UITheme::getButtonHintsReserve(renderer) - metrics.contentSidePadding - 15, pageWidth, 20},
        errorMessage.c_str());
  }

  // Provide side button actions at the bottom of the screen (split across two lines).
  GUI.drawHelpText(renderer,
                   Rect{0, topOffset + 4 * metrics.listRowHeight + 4 * metrics.verticalSpacing, pageWidth, 20},
                   tr(STR_REMAP_RESET_HINT));
  GUI.drawHelpText(renderer,
                   Rect{0, topOffset + 4 * metrics.listRowHeight + 5 * metrics.verticalSpacing + 20, pageWidth, 20},
                   tr(STR_REMAP_CANCEL_HINT));

  // Live preview of logical labels under front buttons.
  // This mirrors the on-device front button order: Back, Confirm, Left, Right.
  GUI.drawButtonHints(renderer, labelForHardware(CrossPointSettings::FRONT_HW_BACK),
                      labelForHardware(CrossPointSettings::FRONT_HW_CONFIRM),
                      labelForHardware(CrossPointSettings::FRONT_HW_LEFT),
                      labelForHardware(CrossPointSettings::FRONT_HW_RIGHT));
  renderer.displayBuffer();
}

void ButtonRemapActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<ButtonRemapActivity*>(user)->buildListScreen(screen);
}

void ButtonRemapActivity::buildListScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const int topOffset = TouchHeaderBackButton::contentTop(renderer, mappedInput) + metrics.tabBarHeight +
                        promptExtraHeight(renderer) + metrics.verticalSpacing;
  setUiContentMargin(
      screen, renderer,
      fui::Insets{static_cast<int16_t>(topOffset), 0,
                  static_cast<int16_t>(UITheme::getButtonHintsReserve(renderer) + metrics.verticalSpacing), 0});

  refreshListItems();

  fui::ListProps props;
  props.items = listItems.data();
  props.count = listItems.size();
  props.selectedIndex = currentStep;
  props.inputMask = fui::InputNone;
  props.labelText = screen.theme().bodyText;
  props.valueText = screen.theme().smallText;
  const fui::Rect listRect = screen.body();
  configureUiList(props, screen.theme(), listRect);
  screen.list(props);
}

void ButtonRemapActivity::refreshListItems() {
  for (uint8_t index = 0; index < kRoleCount; ++index) {
    const uint8_t assignedButton = tempMapping[index];
    listItems[index] = fui::ListItem{};
    listItems[index].label = getRoleName(index);
    listItems[index].value = assignedButton == kUnassigned ? tr(STR_UNASSIGNED) : getHardwareName(assignedButton);
  }
}

void ButtonRemapActivity::applyTempMapping() {
  // Commit temporary mapping into settings (logical role -> hardware).
  if (readerMode) {
    SETTINGS.readerFrontButtonsEnabled = 1;  // Activate reader-specific mapping
    SETTINGS.readerFrontButtonBack = tempMapping[0];
    SETTINGS.readerFrontButtonConfirm = tempMapping[1];
    SETTINGS.readerFrontButtonLeft = tempMapping[2];
    SETTINGS.readerFrontButtonRight = tempMapping[3];
  } else {
    SETTINGS.frontButtonBack = tempMapping[0];
    SETTINGS.frontButtonConfirm = tempMapping[1];
    SETTINGS.frontButtonLeft = tempMapping[2];
    SETTINGS.frontButtonRight = tempMapping[3];
  }
}

bool ButtonRemapActivity::validateUnassigned(const uint8_t pressedButton) {
  // Block reusing a hardware button already assigned to another role.
  for (uint8_t i = 0; i < kRoleCount; i++) {
    if (tempMapping[i] == pressedButton && i != currentStep) {
      errorMessage = tr(STR_ALREADY_ASSIGNED);
      errorUntil = millis() + kErrorDisplayMs;
      return false;
    }
  }
  return true;
}

const char* ButtonRemapActivity::getRoleName(const uint8_t roleIndex) const {
  switch (roleIndex) {
    case 0:
      std::snprintf(roleNameStorage.data(), roleNameStorage.size(), "%s",
                    mappedInput.resolveLabel(mappedInput.withBackArrow(tr(STR_BACK))));
      return roleNameStorage.data();
    case 1:
      return tr(STR_CONFIRM);
    case 2:
      return tr(STR_DIR_LEFT);
    case 3:
    default:
      return tr(STR_DIR_RIGHT);
  }
}

const char* ButtonRemapActivity::getHardwareName(const uint8_t buttonIndex) const {
  switch (buttonIndex) {
    case CrossPointSettings::FRONT_HW_BACK:
      return tr(STR_HW_BACK_LABEL);
    case CrossPointSettings::FRONT_HW_CONFIRM:
      return tr(STR_HW_CONFIRM_LABEL);
    case CrossPointSettings::FRONT_HW_LEFT:
      return tr(STR_HW_LEFT_LABEL);
    case CrossPointSettings::FRONT_HW_RIGHT:
      return tr(STR_HW_RIGHT_LABEL);
    default:
      return "Unknown";
  }
}
