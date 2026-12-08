#pragma once

// xteink-pokemon: USB-C earbuds on the Metalio E-INK4 Plus (CROSSINK_USB_AUDIO). Digital USB-C earbuds or a USB-C DAC
// dongle (USB Audio Class 1 or 2) on the reader's USB-C port; a passive USB-C-to-3.5 mm adapter cannot work (the board
// has no analog path on the port). How (as mzhBIT/MyPaperS31 does it on this board, docs/S31_USB_AUDIO.md there):
//   1. the charger's 5 V boost on (BoardMetalioPlus chargerOtgOn: the owner's one charger exception, refused while a
//      cable or a PC is on the port);
//   2. the port's data lines from the USB-Serial/JTAG (the serial console) to the OTG controller (ANA_SW, GPIO36);
//   3. IDF's USB host, enumerate, pick a PCM playback alternate (lib/UsbAudio UacDescriptors.h), set its rate;
//   4. isochronous OUT transfers fed from a PSRAM ring; PlusAudio's 16 kHz mono stream goes there, resampled, instead
//      of to the speaker (PlusAudio routes inside: read aloud, AI and audiobooks need no change).
// Unplugging the earbuds, stop(), sleep, a restart, or another output undo it in reverse: host down, the lines back to
// the serial port, the boost off and charging on. While it runs there is no serial console and no USB Drive.
// Only on the Plus with CROSSINK_USB_AUDIO; the Plus simulator gets a stub that plays nothing (for the UI).

#include <cstddef>
#include <cstdint>

namespace plus_usb_audio {

enum class State : uint8_t {
  Off,        // speaker (or Bluetooth headphones)
  Starting,   // boost, cable switch, USB host
  Waiting,    // host up, nothing enumerated yet
  Playing,    // a USB audio device takes PlusAudio's output
  Stopping,
  Failed,     // the last start failed; error() says why
};

enum class Error : uint8_t {
  None,
  ExternalPower,  // a charger or a PC is on the port (unplug it first)
  ChargerRefused, // the charger did not answer, is another part, or did not boost
  UsbDriveBusy,   // USB Drive is running
  HostFailed,     // the USB host did not start (memory?)
  NoDevice,       // nothing enumerated in time
  NotAudio,       // a USB device without audio playback (or a passive adapter: nothing enumerates then)
  Unsupported,    // audio, but no format this firmware can send
  DeviceError,    // a control request failed
  Unplugged,      // the earbuds were pulled
  PowerLost,      // the boost stopped or a cable appeared while playing
};

struct Info {
  char name[48] = {};  // the device's product string (UTF-8), or "USB audio"
  uint32_t rate = 0;
  uint8_t channels = 0;
  uint8_t bits = 0;
  uint8_t uacVersion = 0;
  bool highSpeed = false;
};

bool available();
State state();
Error error();
Info info();
/** Changes on every state change, so a screen knows when to redraw. */
uint32_t generation();

/** Start (asynchronous): the steps above, ~1-10 s. Bluetooth headphones go back to the speaker first. */
void start();
/** start() for an automatic output choice (plus_auto_output): waits ~2.5 s for a device, and finding none (or a
 * charger or PC on the port) ends quietly in Off, not Failed. */
void probe();
/** Back to the speaker (asynchronous). */
void stop();
/** Synchronous stop for sleep, deep sleep and USB Drive: everything off before it returns (up to ~2 s). */
void stopNow();
/** USB Drive takes the port (until its restart): stopNow(), and start() refused from then on. */
void stopForUsbDrive();
/** At boot, before HalSystem::begin() clears the log ring: when the last reset came in the middle of a session, keeps
 * what the session left in RTC memory and the last log lines for begin(). */
void captureResetEvidence(int resetReason, const char* resetName);
/** At boot (SD card up): a boost a reset left on is switched off (charger CTRL3 EN_OTG), charging on; the reset report
 * captureResetEvidence() kept goes to /crash_report.txt. */
void begin();

/** True while PlusAudio's output goes to USB (state Playing). */
bool routing();
/** PlusAudio's I/O task: 16 kHz mono samples, volume already applied. */
void pushMono(const int16_t* samples, size_t count);
/** Audio queued for the device, in ms (PlusAudio's playFinish waits for it). */
uint32_t bufferedMs();

}  // namespace plus_usb_audio
