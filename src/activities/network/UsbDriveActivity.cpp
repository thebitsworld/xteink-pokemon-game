#include "UsbDriveActivity.h"

#include <Arduino.h>
#include <HalStorage.h>
#include <I18n.h>
#include <LibraryBuilder.h>
#include <SdCardFontSystem.h>

#include "FilenameFontSystem.h"
#include "MappedInputManager.h"
#include "SilentRestart.h"
#include "activities/boot_sleep/ImageFolderIndex.h"
#include "components/CompactHeader.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "fontIds.h"
#include "platform/PlusUsbAudio.h"

#if (FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC) && !defined(SIMULATOR)
#include <BatteryMonitor.h>
#endif
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
#include <soc/reg_base.h>
#include <soc/soc.h>

#include <MetalioPlusBoard.h>
extern "C" bool tud_connected(void);
extern "C" bool tud_mounted(void);
extern "C" bool tud_suspended(void);
#endif

void UsbDriveActivity::sampleUsbDiag() {
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  if (millis() - usbDiagAt < 500) return;
  usbDiagAt = millis();
  // Synopsys DWC OTG (S31 HS): GOTGCTL bit 19 B-session valid (VBUS), bit 16 connector ID (1 = B/device side),
  // bit 21 current mode (1 = host); DSTS bits 1-2 enumerated speed (0 HS, 1/3 FS), bit 0 suspended.
  const uint32_t gotgctl = REG_READ(DR_REG_USB_OTGHS_BASE + 0x000);
  const uint32_t gintsts = REG_READ(DR_REG_USB_OTGHS_BASE + 0x014);
  const uint32_t dsts = REG_READ(DR_REG_USB_OTGHS_BASE + 0x808);
  const uint32_t dctl = REG_READ(DR_REG_USB_OTGHS_BASE + 0x804);
  char next[sizeof(usbDiag)];
  uint8_t c[2] = {0, 0};
  const int batMa = freeink::metalio_plus::readRegisters(0x55, 0x0C, c, 2) ? static_cast<int16_t>(c[0] | (c[1] << 8)) : 0;
  snprintf(next, sizeof(next), "bat %dmA vbus %u id %u host %u disc %u | reset %u cfg %u susp %u spd %u", batMa,
           static_cast<unsigned>((gotgctl >> 19) & 1),
           static_cast<unsigned>((gotgctl >> 16) & 1),
           static_cast<unsigned>((gintsts >> 0) & 1), static_cast<unsigned>((dctl >> 1) & 1),
           tud_connected() ? 1u : 0u, tud_mounted() ? 1u : 0u, tud_suspended() ? 1u : 0u,
           static_cast<unsigned>((dsts >> 1) & 3));
  // The battery current moves on every sample: redraw at most every 3 s.
  static unsigned long drawnAt = 0;
  if (strcmp(next, usbDiag) != 0 && millis() - drawnAt >= 3000) {
    strcpy(usbDiag, next);
    LOG_INF("USB", "diag %s", usbDiag);
    drawnAt = millis();
    requestUpdate();
  }
#endif
}

bool UsbDriveActivity::cableGone() {
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  // The battery discharging is the sign. The host going quiet is not: with the controller's VBUS forced, a pulled
  // cable leaves the bus neither suspended nor reset (seen on the unit). The charger's VBUS_STAT is no use either: it
  // reads 0 with a cable in once its USB detection is done (MetalioPlusLogic.h, shouldCutBatfet). A PC, awake or
  // asleep, powers the unit while the cable is in, so the gauge's Current() stays at or above zero.
  constexpr unsigned long kCableGoneMs = 2000;
  constexpr int kDischargeMa = -15;
  static unsigned long checkedAt = 0;  // the gauge shares the I2C bus: four reads a second at most
  if (millis() - checkedAt < 250) return cableGoneSince != 0 && millis() - cableGoneSince >= kCableGoneMs;
  checkedAt = millis();
  uint8_t c[2] = {0, 0};
  const bool read = freeink::metalio_plus::readRegisters(0x55, 0x0C, c, 2);  // BQ27220 Current(), mA, signed
  const int ma = read ? static_cast<int16_t>(c[0] | (c[1] << 8)) : 0;
  if (!read || ma >= kDischargeMa) {
    if (cableGoneSince != 0) LOG_INF("USB", "cable check: battery %d mA (read %d)", ma, read);
    cableGoneSince = 0;
    return false;
  }
  if (cableGoneSince == 0) LOG_INF("USB", "cable check: battery %d mA, cable gone?", ma);
  if (cableGoneSince == 0) cableGoneSince = millis() | 1;
  return millis() - cableGoneSince >= kCableGoneMs;
#elif (FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC) && !defined(SIMULATOR)
  // xteink-pokemon (X4 Pro; X4 Classic, the same charger STAT on GPIO21): the S3's controller has no VBUS sense, so
  // a pulled cable only leaves the bus suspended - as a sleeping computer does, which must keep the drive. A sleeping computer still powers the port, so the
  // charger's STAT pin (GPIO21) tells them apart: suspended and not charging for 2 s is a pulled cable. (Only a full
  // battery while the computer sleeps would also end the session.)
  constexpr unsigned long kCableGoneMs = 2000;
  static unsigned long checkedAt = 0;
  if (millis() - checkedAt < 250) return cableGoneSince != 0 && millis() - cableGoneSince >= kCableGoneMs;
  checkedAt = millis();
  static const BatteryMonitor battery;
  const bool suspended = Storage.usbDriveHostSuspended();
  const bool charging = battery.isCharging();
  if (!suspended || charging) {
    if (cableGoneSince != 0) LOG_INF("USB", "cable check: suspended %d charging %d", suspended, charging);
    cableGoneSince = 0;
    return false;
  }
  if (cableGoneSince == 0) {
    LOG_INF("USB", "cable check: host suspended and not charging, cable gone?");
    cableGoneSince = millis() | 1;
  }
  return millis() - cableGoneSince >= kCableGoneMs;
#else
  return false;
#endif
}

void UsbDriveActivity::onEnter() {
  Activity::onEnter();
  state = State::Unsupported;
  preparing = true;
  startFailed = false;
  restartRequested = false;
  forcedDisconnectRequested = false;
  hostWaitStartedAt = 0;
  startFailureStartedAt = 0;
  forcedDisconnectRequestedAt = 0;

  // Paint the instruction screen before detaching the filesystem and exposing
  // its block device to the host. The two operations must never overlap.
  requestUpdateAndWait();
  {
    RenderLock lock(*this);
    filenameFontSystem.suspend(renderer);
  }
#ifndef SIMULATOR
  // The host can replace fonts without going through firmware file APIs.
  sdFontSystem.markRegistryDirty();
  // Invalidate while FAT is still mounted. USB writes bypass firmware hooks,
  // and endUsbDrive() leaves the filesystem detached until the reboot.
  ImageFolderIndex::invalidate();
  plus_usb_audio::stopForUsbDrive();  // the Plus's USB-C port: earbuds off, the drive takes the OTG controller
  if (!Storage.beginUsbDrive()) {
    LOG_ERR("USB", "Unable to start USB Drive");
    preparing = false;
    startFailed = true;
    state = State::IoError;
    startFailureStartedAt = millis();
    requestUpdate();
    return;
  }

#endif
  preparing = false;
  state = State::WaitingForHost;
  hostWaitStartedAt = millis();
  requestUpdate();
}

void UsbDriveActivity::onExit() {
  library::invalidateLibraryIndex("usb_drive");
#ifndef SIMULATOR
  if (!restartRequested) Storage.endUsbDrive();
#endif
  filenameFontSystem.resume();
  Activity::onExit();
}

void UsbDriveActivity::loop() {
#ifndef SIMULATOR
  if (!startFailed) {
    const auto storageState = Storage.usbDriveState();
    const State nextState = static_cast<State>(storageState);
    if (nextState != state) {
      const bool messageChanged = state != State::Connected || nextState != State::Accessed;
      state = nextState;
      if (messageChanged) requestUpdate();
    }
  }
#endif

  // Test builds keep the line on the connected screen too (the serial port is off while the drive is up).
#if CROSSINK_SERIAL_INPUT
  if (state == State::WaitingForHost || state == State::Connected || state == State::Accessed) sampleUsbDiag();
#else
  if (state == State::WaitingForHost) sampleUsbDiag();
#endif

  if ((state == State::Connected || state == State::Accessed) && cableGone()) {
    LOG_INF("USB", "USB Drive cable pulled without eject");
    restartToHome();
    return;
  }

  // USB suspend also occurs while a computer sleeps with the card mounted.
  // Keep ownership with that host until eject or a confirmed disconnect.

  if (state == State::WaitingForHost && millis() - hostWaitStartedAt >= HOST_WAIT_TIMEOUT_MS) {
    LOG_INF("USB", "USB Drive host wait timed out");
    restartToHome();
    return;
  }

  if (startFailed && millis() - startFailureStartedAt >= START_FAILURE_TIMEOUT_MS) {
    LOG_INF("USB", "USB Drive startup failure timed out");
    restartToHome();
    return;
  }

  if (forcedDisconnectRequested) {
    if (millis() - forcedDisconnectRequestedAt >= FORCED_DISCONNECT_TIMEOUT_MS) {
      LOG_ERR("USB", "USB Drive host disconnect grace period ended; draining storage");
      restartToHome();
    }
    return;
  }

  if (!startFailed && state == State::IoError) {
    forcedDisconnectRequested = true;
    forcedDisconnectRequestedAt = millis();
    LOG_ERR("USB", "USB Drive I/O error; disconnecting host");
#ifndef SIMULATOR
    if (!Storage.disconnectUsbDriveHost()) {
      LOG_ERR("USB", "Unable to request USB Drive host disconnect");
    }
#endif
    return;
  }

  const bool canExitWithInput = state == State::WaitingForHost || state == State::IoError;
  if (canExitWithInput) {
    if (TouchHeaderBackButton::wasTapped(mappedInput, renderer) ||
        mappedInput.wasPressed(MappedInputManager::Button::Back) ||
        mappedInput.wasPressed(MappedInputManager::Button::Power) || mappedInput.wasHomeGesture()) {
      restartToHome();
      return;
    }
    if (state == State::WaitingForHost) return;
  }

  if (state == State::Ejected || state == State::Disconnected || state == State::Unsupported) {
    restartToHome();
  }
}

void UsbDriveActivity::render(RenderLock&&) {
  renderer.clearScreen();
  const char* title = tr(STR_USB_DRIVE);
  const bool canExitWithInput = state == State::WaitingForHost || state == State::IoError;
  if (mappedInput.hasTouchHardware() && canExitWithInput) {
    TouchHeaderBackButton::drawCompact(renderer, title);
  } else {
    CompactHeader::drawTitle(renderer, title);
  }

  if (preparing) {
    renderMessage(tr(STR_USB_DRIVE_PREPARING), tr(STR_USB_DRIVE_EJECT_HINT));
  } else if (forcedDisconnectRequested) {
    renderMessage(tr(STR_USB_DRIVE_ERROR));
  } else
    switch (state) {
      case State::WaitingForHost:
        renderMessage(tr(STR_USB_DRIVE_WAITING), usbDiag[0] ? usbDiag : nullptr);
        break;
      case State::Connected:
      case State::Accessed:
        renderMessage(tr(STR_USB_DRIVE_CONNECTED), tr(STR_USB_DRIVE_EJECT_HINT));
#if CROSSINK_SERIAL_INPUT
        if (usbDiag[0]) renderer.drawCenteredText(UI_10_FONT_ID, renderer.getScreenHeight() * 3 / 4, usbDiag);
#endif
        break;
      case State::IoError:
        renderMessage(startFailed ? tr(STR_USB_DRIVE_START_ERROR) : tr(STR_USB_DRIVE_ERROR));
        break;
      case State::Ejected:
      case State::Disconnected:
      case State::Unsupported:
        break;
    }

  if (state == State::WaitingForHost || state == State::IoError) {
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4);
  }
  renderer.displayBuffer(screenTransitionRefresh.modeFor(0));
}

void UsbDriveActivity::renderMessage(const char* message, const char* detail) const {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const auto safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  const Rect textArea{safe.x + metrics.contentSidePadding, safe.y, safe.width - metrics.contentSidePadding * 2,
                      safe.height};
  int y = safe.y + safe.height / 2 - renderer.getLineHeight(UI_10_FONT_ID);
  y += UITheme::drawCenteredWrappedText(renderer, textArea, UI_10_FONT_ID, y, message, 2, true, EpdFontFamily::BOLD);
  if (detail) {
    y += metrics.verticalSpacing;
    UITheme::drawCenteredWrappedText(renderer, textArea, UI_10_FONT_ID, y, detail, 3);
  }
}

void UsbDriveActivity::restartToHome() {
  if (restartRequested) return;
  restartRequested = true;
#ifndef SIMULATOR
  if (startFailed && Storage.ready()) {
    // A failed pre-handoff flush still belongs to the firmware. Keep that
    // mount alive and leave normally instead of resetting around the failure.
    activityManager.goHome();
    return;
  }
  if (!Storage.endUsbDrive()) {
    LOG_ERR("USB", "USB Drive flush failed; retaining storage for retry");
    restartRequested = false;
    forcedDisconnectRequestedAt = millis();
    state = State::IoError;
    requestUpdate();
    return;
  }
#endif
#ifdef SIMULATOR
  activityManager.goHome();
#else
  delay(20);
  restartToHomeAfterStorageHandoff();
#endif
}
