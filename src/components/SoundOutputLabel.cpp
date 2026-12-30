#include "SoundOutputLabel.h"

#if CROSSINK_AUDIOBOOK

#include <I18n.h>

#include <cstdio>

#include "platform/PlusHeadset.h"
#include "platform/PlusUsbAudio.h"

void formatSoundOutput(char* text, const size_t size) {
  using UsbState = plus_usb_audio::State;
  const UsbState usbState = plus_usb_audio::available() ? plus_usb_audio::state() : UsbState::Off;
  if (usbState == UsbState::Playing) {
    const plus_usb_audio::Info info = plus_usb_audio::info();
    std::snprintf(text, size, "%s", info.name[0] ? info.name : tr(STR_USBA_ROW));
  } else if (usbState == UsbState::Starting || usbState == UsbState::Waiting) {
    std::snprintf(text, size, "%s", tr(STR_USBA_ROW));
  } else if (plus_headset::retryRound() > 0) {
    std::snprintf(text, size, tr(STR_HS_RETRYING), plus_headset::retryRound(), plus_headset::maxRetryRounds());
  } else if (plus_headset::connected()) {
    const plus_headset::Device device = plus_headset::current();
    std::snprintf(text, size, "%s", device.name[0] ? device.name : device.address);
  } else {
    std::snprintf(text, size, "%s", tr(STR_HS_SPEAKER));
  }
}

#endif  // CROSSINK_AUDIOBOOK
