#include "OtaUpdateActivity.h"

#include <GfxRenderer.h>
#include <I18n.h>
#include <InkUi.h>
#include <WiFi.h>

#include <string>

#include "AppVersion.h"
#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "SilentRestart.h"
#include "activities/network/WifiSelectionActivity.h"
#include "components/CompactHeader.h"
#include "components/InkTheme.h"
#include "components/TouchActionButtons.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "network/OtaUpdater.h"

namespace {
bool hasActiveWifiConnection() { return WiFi.status() == WL_CONNECTED && WiFi.localIP() != IPAddress(0, 0, 0, 0); }

StrId failureMessageFor(const OtaUpdater::OtaUpdaterError error) {
  if (error == OtaUpdater::HASH_MISMATCH_ERROR) return StrId::STR_UPDATE_HASH_MISMATCH;
  if (error == OtaUpdater::WRONG_DEVICE_ERROR) return StrId::STR_FIRMWARE_WRONG_DEVICE;
  if (error == OtaUpdater::SD_CARD_FULL_ERROR) return StrId::STR_SD_CARD_FULL;
  if (error == OtaUpdater::FLASH_VERIFY_ERROR) return StrId::STR_FIRMWARE_VERIFY_FAILED;
  return StrId::STR_UPDATE_FAILED;
}

TouchActionButtons::Layout getOtaActionLayout(const GfxRenderer& renderer) {
  constexpr int sideMargin = 24;
  constexpr int bottomMargin = 12;
  const int totalHeight = TouchActionButtons::defaultHeight() * 2 + TouchActionButtons::defaultGap();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  return TouchActionButtons::vertical(Rect{safe.x + sideMargin, safe.y + safe.height - bottomMargin - totalHeight,
                                           std::max(1, safe.width - sideMargin * 2), totalHeight},
                                      2);
}
}  // namespace

void OtaUpdateActivity::onWifiSelectionComplete(const bool success) {
  if (!success) {
    LOG_ERR("OTA", "WiFi connection failed, exiting");
    finish();
    return;
  }

  {
    RenderLock lock(*this);
    state = CHECKING_FOR_UPDATE;
  }
  if (requestUpdateAndWait() != RequestUpdateResult::Rendered) {
    LOG_ERR("OTA", "Checking update screen could not be rendered synchronously; aborting update check");
    {
      RenderLock lock(*this);
      state = FAILED;
    }
    requestUpdate(true);
    return;
  }

  const auto res = updater.checkForUpdate();
  // NO_UPDATE: the release has no image for this reader. Not a failure.
  if (res != OtaUpdater::OK && res != OtaUpdater::NO_UPDATE) {
    LOG_DBG("OTA", "Update check failed: %d", res);
    {
      RenderLock lock(*this);
      state = FAILED;
    }
    requestUpdate(true);
    return;
  }

  if (!updater.isUpdateNewer()) {
    {
      RenderLock lock(*this);
      state = NO_UPDATE;
    }
    requestUpdate(true);
    return;
  }

  {
    RenderLock lock(*this);
    state = WAITING_CONFIRMATION;
  }
  requestUpdate(true);
}

void OtaUpdateActivity::onEnter() {
  Activity::onEnter();
  sdFontSystem.releaseLoadedFont(renderer);

  if (hasActiveWifiConnection()) {
    onWifiSelectionComplete(true);
    return;
  }

  // Turn on WiFi immediately
  WiFi.mode(WIFI_STA);

  // Launch WiFi selection subactivity
  startActivityForResult(std::make_unique<WifiSelectionActivity>(renderer, mappedInput),
                         [this](const ActivityResult& result) { onWifiSelectionComplete(!result.isCancelled); });
}

void OtaUpdateActivity::onExit() {
  Activity::onExit();

  // Success path reboots via the SHUTTING_DOWN state's plain ESP.restart()
  // (loop() above) so the new firmware boots normally. Back-out paths land
  // here with wifi still active; silent-restart to free the LWIP/mbedTLS
  // fragmentation, same as the other wifi activities.
  if (WiFi.getMode() != WIFI_MODE_NULL) {
    WiFi.disconnect(false);
    delay(30);
    silentRestart();
  }
}

void OtaUpdateActivity::render(RenderLock&&) {
  // The Inkdex look of the other Settings pages: their header, then the state as a card title at the margin, the
  // versions as list rows, an ink progress bar, and the key hints (xteink-pokemon; was centred generic text).
  const auto& t = inkTheme(renderer);
  // The header's edges: the margin inside the safe area.
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const int x = safe.x + t.margin;
  const int w = safe.width - 2 * t.margin;

  float updaterProgress = 0;
  if (state == UPDATE_IN_PROGRESS) {
    updaterProgress = updater.getTotalSize() > 0 ? static_cast<float>(updater.getProcessedSize()) /
                                                       static_cast<float>(updater.getTotalSize())
                                                 : 0.0f;
    // Only update every 2% at the most
    if (static_cast<int>(updaterProgress * 50) == lastUpdaterPercentage / 2) {
      return;
    }
    lastUpdaterPercentage = static_cast<int>(updaterProgress * 100);
  }

  renderer.clearScreen();

  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput);
  const bool canGoBack = state == WAITING_CONFIRMATION || state == FAILED || state == NO_UPDATE;
  if (mappedInput.hasTouchHardware()) {
    if (canGoBack) {
      TouchHeaderBackButton::draw(renderer, header, tr(STR_CHECK_UPDATES), false);
    } else {
      CompactHeader::drawTitle(renderer, tr(STR_CHECK_UPDATES));
    }
  } else {
    GUI.drawHeader(renderer, header, tr(STR_CHECK_UPDATES));
  }
  int y = TouchHeaderBackButton::contentTop(renderer, mappedInput) + t.gap;

  // The state, as a card title; a line under it in the secondary face (wrapped to three lines).
  const auto stateTitle = [&](const char* title) {
    const auto lines = renderer.wrappedText(t.cardTitle.id, title, w, 2, t.cardTitle.style);
    for (const auto& line : lines) {
      ink::text(renderer, t.cardTitle, x, y, line.c_str());
      y += renderer.getLineHeight(t.cardTitle.id);
    }
    y += t.gap / 2;
  };
  const auto note = [&](const char* text) {
    const auto lines = renderer.wrappedText(t.secondary.id, text, w, 3, t.secondary.style);
    for (const auto& line : lines) {
      ink::text(renderer, t.secondary, x, y, line.c_str());
      y += renderer.getLineHeight(t.secondary.id);
    }
    y += t.gap;
  };
  // "Current Version: " as a row label.
  const auto rowLabel = [](const char* label) {
    std::string s(label);
    while (!s.empty() && (s.back() == ' ' || s.back() == ':')) s.pop_back();
    return s;
  };
  const auto versionRows = [&](const bool withNew) {
    ink::row(renderer, t, x, y, w, rowLabel(tr(STR_CURRENT_VERSION)).c_str(), AppVersion::version());
    y += t.rowH;
    if (withNew) {
      ink::row(renderer, t, x, y, w, rowLabel(tr(STR_NEW_VERSION)).c_str(), updater.getLatestVersion().c_str());
      y += t.rowH;
    }
    y += t.gap;
  };

  if (state == CHECKING_FOR_UPDATE) {
    stateTitle(tr(STR_CHECKING_UPDATE));
    versionRows(false);
  } else if (state == WAITING_CONFIRMATION) {
    stateTitle(tr(STR_NEW_UPDATE));
    versionRows(true);

    if (mappedInput.hasTouch()) {
      const auto actions = getOtaActionLayout(renderer);
      const char* labels[] = {tr(STR_UPDATE), tr(STR_CANCEL)};
      TouchActionButtons::draw(renderer, actions, labels, 0, -1, UI_10_FONT_ID);
    }

    const auto labels = mappedInput.mapLabels(tr(STR_CANCEL), tr(STR_UPDATE), "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state == UPDATE_IN_PROGRESS) {
    stateTitle(tr(STR_UPDATING));
    const int pct = static_cast<int>(updaterProgress * 100);
    char pctText[8];
    snprintf(pctText, sizeof(pctText), "%d%%", pct);
    const int pctW = ink::textWidth(renderer, t.secondary, pctText);
    const int barH = ink::mm(t, 2.0f);
    const int lineH = renderer.getLineHeight(t.secondary.id);
    ink::progressBar(renderer, t, x, y + (lineH - barH) / 2, w - pctW - t.pad, barH, pct * 10);
    ink::text(renderer, t.secondary, x + w - pctW, y, pctText);
    y += lineH + t.gap / 2;
    // The combined staging-and-flashing work, in bytes.
    note((std::to_string(updater.getProcessedSize()) + " / " + std::to_string(updater.getTotalSize())).c_str());
  } else if (state == NO_UPDATE) {
    stateTitle(tr(STR_NO_UPDATE));
    versionRows(false);
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state == FAILED) {
    stateTitle(I18n::getInstance().get(failureMessage));
    versionRows(false);
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  } else if (state == FINISHED) {
    stateTitle(tr(STR_UPDATE_COMPLETE));
    note(tr(STR_POWER_ON_HINT));
  }

  renderer.displayBuffer(screenTransitionRefresh.modeFor(static_cast<uint8_t>(state)));
}

void OtaUpdateActivity::runUpdateInstall() {
  {
    RenderLock lock(*this);
    failureMessage = StrId::STR_UPDATE_FAILED;
    state = UPDATE_IN_PROGRESS;
  }
  if (requestUpdateAndWait() != RequestUpdateResult::Rendered) {
    LOG_ERR("OTA", "Update progress screen could not be rendered synchronously; aborting OTA install");
    {
      RenderLock lock(*this);
      state = FAILED;
    }
    requestUpdate(true);
    return;
  }
  const auto res = updater.installUpdate(
      [](void* ctx) {
        // immediate=true notifies the render task directly. The default deferred path only
        // sets a flag consumed at the end of ActivityManager::loop(), which never runs while
        // installUpdate() blocks this task.
        static_cast<OtaUpdateActivity*>(ctx)->requestUpdate(true);
      },
      this);

  if (res != OtaUpdater::OK) {
    LOG_DBG("OTA", "Update failed: %d", res);
    {
      RenderLock lock(*this);
      failureMessage = failureMessageFor(res);
      state = FAILED;
    }
    requestUpdate();
    return;
  }

  {
    RenderLock lock(*this);
    state = FINISHED;
  }
  const auto renderResult = requestUpdateAndWait();
  if (renderResult == RequestUpdateResult::Rendered) {
    // Hold the completion screen briefly so the user sees it, then restart.
    delay(3000);
  } else {
    LOG_ERR("OTA", "Completion screen could not be rendered synchronously; restarting without sync confirmation");
  }
  {
    RenderLock lock(*this);
    state = SHUTTING_DOWN;
  }
}

void OtaUpdateActivity::loop() {
  if ((state == WAITING_CONFIRMATION || state == FAILED || state == NO_UPDATE) &&
      TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
    finish();
    return;
  }

  if (state == WAITING_CONFIRMATION) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasScreenTapped(x, y)) {
      const auto actions = getOtaActionLayout(renderer);
      const int action = TouchActionButtons::indexAt(actions, x, y);
      if (action == 0) {
        runUpdateInstall();
        return;
      }
      if (action == 1) {
        finish();
        return;
      }
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      runUpdateInstall();
      return;
    }

    if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
      finish();
    }

    return;
  }

  if (state == FAILED) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
      finish();
    }
    return;
  }

  if (state == NO_UPDATE) {
    int x = 0;
    int y = 0;
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) || mappedInput.wasScreenTapped(x, y)) {
      finish();
    }
    return;
  }

  if (state == SHUTTING_DOWN) {
    ESP.restart();
  }
}
