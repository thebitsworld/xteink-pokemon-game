#pragma once

// xteink-pokemon: Bluetooth headphones on the Metalio E-INK4 Plus. The Bluetooth audio chip (BH1098G) has a mode 2
// that sends the ESP's I2S audio (the same 16 kHz mono stream PlusAudio plays) to a Bluetooth headset (A2DP): AT+TX=1,
// 700 ms, AT+MODE=2; AT+INQUIRING scans, AT+CONNECT=<address> connects, AT+BTSCO=0 + AT+PP=1 start music once per link.
// Protocol, timings and order from EchoPoint (lib/MetalioBtModule, src HalAudio), which plays clean on the owner's unit:
// 2 s between mode switches, scans 20 s, connects 15 s, the music commands at once on "CONNECT SUCCESS". The chip then
// clocks I2S in mode 2 as in mode 1 (the ESP stays the slave, PlusAudio) - but only while the headset's stream plays:
// AT+PP=1 toggles it, so it goes out once per link and EchoPoint's wake steps follow (look for the clock on BCLK, wait,
// drop the link and connect again, look again).
// The chip plays for a headset only some of the time (EchoPoint: 5 of 22 tries): while headphones are wanted, a link
// that fails or whose wake steps end without a clock starts a retry round (speaker mode, headset mode, connect, the
// wake steps again), at most 5 rounds, then the speaker (gaveUp()).
//
// One task owns the chip's AT port while headphones are in use (mode 2) or a scan/connect runs; with the speaker in use
// it lets the port go. A failed connect, a dropped link the chip does not restore within 15 s, or useSpeaker() puts the
// chip back in mode 1.
// The last connected headset is kept in NVS ("plus_hs") and reconnected at boot when it was in use at power-off.
// Only on the Plus; available() is false elsewhere and every call does nothing.

#include <cstddef>
#include <cstdint>

namespace plus_headset {

enum class Link : uint8_t {
  Speaker,     // mode 1 (or not yet switched): the board's speaker
  Switching,   // a mode switch is running
  Scanning,    // looking for headphones
  Ready,       // mode 2 without a headset (after a scan)
  Connecting,  // connecting (or the chip reconnecting by itself)
  Connected,   // audio goes to the headphones
  Failed,      // the last connect failed (back on the speaker)
};

struct Device {
  char address[13] = {};  // 12 hex digits
  char name[32] = {};     // may be empty
};

constexpr int kMaxDevices = 12;

bool available();
/** At boot (after the panel record was read): reconnect the saved headset when it was in use. */
void begin();

Link link();
/** Changes on every state change or found device, so a screen knows when to redraw. */
uint32_t generation();
/** Headphones connected: what PlusAudio plays goes to them. */
bool connected();
/**
 * The connected headphones just went away and the chip may bring them back: PlusAudio keeps its samples meanwhile. After
 * 1.5 s without them the stream is closed, as by a change of the output.
 */
bool dropped();
/** The connected (or last tried) headset. */
Device current();

/** Scan for headsets (switching to mode 2 first); found ones are in devices(). */
void startScan();
/** Copies up to `max` devices found by the last scan; returns how many. */
int devices(Device* out, int max);
/** Connect to `device` (mode 2 first); saved and used again at boot once connected. */
void connect(const Device& device);
/**
 * Connected but PlusAudio found no I2S clock: AT+PP=1 once more (it toggles the headset's play state) unless the pins
 * show a clock by now or a check is already due. Does nothing unless connected.
 */
void ensureClock();
/** Connected: AT+PP=1 once more (it toggles the headset's play/pause). For trying a link without a clock. */
void playToggle();
/** Back to the board's speaker (mode 1); the saved headset stays saved but is not reconnected at boot. */
void useSpeaker();
/** useSpeaker() without touching NVS (the boot preference stays): for plus_auto_output, which may run on a task whose
 * stack is in PSRAM (the AI's), where a flash write must not happen. */
void stopTrying();
/** Speaker, and the saved headset forgotten. */
void forget();
/** The saved headset (last connected), false when none. */
bool saved(Device& out);

/** After leaving the headphones screen: back to the speaker unless connected or connecting. */
void leaveScreen();

/** Milliseconds since AT+PP=1 went to the connected headset; -1 when none was sent on this link. */
int64_t musicStartedMsAgo();

/** The retry round running (1..maxRetryRounds()), 0 when none. */
int retryRound();
int maxRetryRounds();
/** The last rounds found no sound and went back to the speaker (until the next connect, scan or speaker choice). */
bool gaveUp();
/** Headphones wanted and no I2S clock seen yet on this link: the link or a retry round may still bring it. */
bool waitingForSound();

}  // namespace plus_headset
