#include "QuickPanelTilesActivity.h"

#include <I18n.h>

#include <string>

#include "CrossPointSettings.h"
#include "components/InkTheme.h"

void QuickPanelTilesActivity::onEnter() {
  Activity::onEnter();
  popup.setDismissOnOutsideTouchDown(true);
  draftHidden = SETTINGS.quickPanelHidden;
  kinds.clear();
  for (int i = 0; i < QUICK_TILE_KINDS; ++i) {
    const auto kind = static_cast<QuickTileKind>(i);
    if (quickTileAvailable(kind)) kinds.push_back(kind);
  }
  showList(0);
}

void QuickPanelTilesActivity::showList(const int selected) {
  std::vector<std::string> rows;
  rows.reserve(kinds.size());
  for (const QuickTileKind kind : kinds) {
    rows.emplace_back(std::string(I18N.get(quickTileLabel(kind))) + ": " +
                      (quickTileHidden(draftHidden, kind) ? tr(STR_QP_HIDDEN) : tr(STR_QP_SHOWN)));
  }
  popup.showConfirmed(
      StrId::STR_QP_TILES, rows, selected,
      [this](const int index) {
        if (index < 0 || static_cast<size_t>(index) >= kinds.size()) return;
        draftHidden ^= static_cast<uint8_t>(1U << static_cast<uint8_t>(kinds[static_cast<size_t>(index)]));
        showList(index);
      },
      [this] {
        SETTINGS.quickPanelHidden = draftHidden;
        SETTINGS.saveToFile();
        finish();
      },
      [this] { finish(); });
  requestUpdate();
}

void QuickPanelTilesActivity::loop() {
  if (popup.handleInput(mappedInput, [this] { requestUpdate(); })) return;
  if (mappedInput.wasReleased(MappedInputManager::Button::Back)) finish();
}

void QuickPanelTilesActivity::render(RenderLock&&) {
  renderer.clearScreen();
  drawInkStatusBar(renderer);
  ink::screenTitle(renderer, inkTheme(renderer), inkTheme(renderer).statusH, tr(STR_QP_TILES));
  popup.processRender(renderer, mappedInput);
}
