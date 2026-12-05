#pragma once

// xteink-pokemon: Bluetooth headphones on the Metalio E-INK4 Plus. The Bluetooth audio chip (BH1098G) has a mode 2
// that sends the ESP's I2S audio (the same 16 kHz mono stream PlusAudio plays) to a Bluetooth headset (A2DP): AT+TX=1,
// 700 ms, AT+MODE=2; AT+INQUIRING scans, AT+CONNECT=<address> connects, AT+BTSCO=0 + AT+PP=1 start music once per link.
// Protocol and timings from the vendor's docs/ble_chip-audio-protocol and EchoPoint (lib/MetalioBtModule): 2 s between
// mode switches, scans 20 s, connects 15 s.
//
// One task owns the chip's AT port while headphones are in use (mode 2) or a scan/connect runs; with the speaker in use
// it lets the port go. A headset that drops the link, a failed connect, or useSpeaker() puts the chip back in mode 1.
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
/** The connected (or last tried) headset. */
Device current();

/** Scan for headsets (switching to mode 2 first); found ones are in devices(). */
void startScan();
/** Copies up to `max` devices found by the last scan; returns how many. */
int devices(Device* out, int max);
/** Connect to `device` (mode 2 first); saved and used again at boot once connected. */
void connect(const Device& device);
/** Back to the board's speaker (mode 1); the saved headset stays saved but is not reconnected at boot. */
void useSpeaker();
/** Speaker, and the saved headset forgotten. */
void forget();
/** The saved headset (last connected), false when none. */
bool saved(Device& out);

/** After leaving the headphones screen: back to the speaker unless connected or connecting. */
void leaveScreen();

/**
 * Milliseconds since AT+PP=1 went to the connected headset; -2 while it is still due (connected, waiting for the
 * hands-free link); -1 when none was sent on this link.
 */
int64_t musicStartedMsAgo();

}  // namespace plus_headset
