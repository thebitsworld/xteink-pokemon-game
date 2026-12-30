#pragma once

// Metalio E-INK4 Plus microphone and speaker (xteink-pokemon, ported from inkdesk-metalio's metalio_bsp
// metalio_audio.cc and metalio_bt_uart.cc, after CloudZao v2.0.83, MIT). Through the Bluetooth audio chip in mode 1
// (local amplifier + microphone): mono 16-bit PCM at 16 kHz both ways. The chip clocks I2S (the ESP is the slave,
// GPIO42 BCLK / 43 WS / 44 DOUT / 45 DIN); UART1 (GPIO39 TX / 38 RX, 115200) sets the mode once per boot. The
// amplifier (TCA9555 P0.4) is on only while playing. Nothing runs until plusaudio::open(); close() frees the I2S
// channels, DMA buffers and the 2 s PSRAM queues. Tried in inkdesk on the device (29 Nov 2026): speech clear both ways.
//
// Only on the Plus (FREEINK_DEVICE_METALIO_PLUS); available() is false elsewhere and every call does nothing.

#include <cstddef>
#include <cstdint>

namespace plusaudio {

constexpr int kRate = 16000;

bool available();
#ifdef SIMULATOR
void simulatorSetAvailable(bool on);  // the voice recorder's smoke test: a speaker for the reminder's alert
#endif
/**
 * Mode 1 if not yet confirmed since boot, I2S duplex, queues, the I/O task. Blocks up to ~3 s. Idempotent. In mode 2
 * (Bluetooth headphones, PlusHeadset) TX only, the chip clocking it as in mode 1; without a clock it asks
 * PlusHeadset for play (plus_headset::ensureClock) and tries once more, ~1.8 s later. Still none while PlusHeadset's
 * retry rounds run (plus_headset::waitingForSound): waits for them - up to a few minutes - and opens on whatever they
 * end with (the headphones, or the speaker after the last round), unless cancelOpen() is called meanwhile.
 */
bool open();
/** An open() waiting for the headphones' retry rounds returns false soon (a player or read aloud stopping). */
void cancelOpen();
void close();
bool isOpen();

bool captureStart();
void captureStop();
/** Up to `samples` captured samples, waiting up to `timeoutMs` for at least one. 0 on timeout. */
size_t read(int16_t* dst, size_t samples, uint32_t timeoutMs);
/** Samples lost since captureStart(): nobody read for longer than the queue holds (6 s). */
size_t captureDropped();

/** Queue samples for the speaker (amplifier on first), waiting up to `timeoutMs` for room; returns how many. */
size_t write(const int16_t* src, size_t samples, uint32_t timeoutMs);
size_t playPending();
void playFlush();
/** Wait up to `timeoutMs` for the queue to play out, then the amplifier off. True if it drained. */
bool playFinish(uint32_t timeoutMs);

/** Peak level since the last call, 0..100, of what is played, else of what is captured. */
int level();
/** Software volume 0..100 (applied as (v/100)^2). open() takes Settings' plusSpeakerVolume. */
void setVolume(int percent);
int volume();
/** Volume up or down by `steps` x 10 %, saved to Settings and applied at once; returns the new percent. */
int stepVolume(int steps);
/** Since the last open(): blocks read from RX, frames the TX DMA took, and whether TX paces the loop (mode 2). */
void debugCounts(uint32_t& rxBlocks, uint32_t& txFrames, bool& txPaced);
/**
 * Closes an open stream before the chip changes mode (PlusHeadset): the next open() makes a fresh channel for the new
 * mode, as EchoPoint does per stream. Waits at most ~0.5 s for open()/close() in another task.
 */
void releaseForModeSwitch();
/** Times the TX DMA ran out of samples since the last open() (it then sends silence). */
uint32_t txUnderruns();
/** Whether the chip clocks I2S now (edges on BCLK within 2 ms), open or not. */
bool clockRunning();

/** This unit's panel calibration as the factory wrote it into the Bluetooth chip (slot 470). */
struct PanelCalibration {
  uint16_t mv = 0;      // VCOM magnitude (the panel runs at minus this); 0 = no valid record
  char panel[80] = {};  // panel code, e.g. "E0470A14-AF_TEST"
  char chipVersion[32] = {};  // AT+GVER answer, "" when the chip did not give one
  const char* error = nullptr;  // why there is no record: "uart busy", "no mode-1 reply", "no RDATA reply",
                                // "chip said ERROR", "record invalid"; nullptr when mv is set
};
/**
 * Read only (AT+RX/AT+MODE/AT+GVER/AT+RDATA=470, never a write): mode 1 if not yet confirmed, the chip version, then
 * the record. Shares the UART lock with open(); blocks up to ~15 s. Old chip firmware (< 1.08) has no record.
 */
bool readPanelCalibration(PanelCalibration& out);

/**
 * Power-cycles the Bluetooth/audio chip as the vendor's BT reset does: its rail (P1.4, shared with 4G and the
 * amplifier) low for 3 s with the motor draining it, then back. Blocks ~3.2 s and holds panel scans off meanwhile.
 * For a chip that stopped answering its UART.
 */
bool resetChipPower();

}  // namespace plusaudio
