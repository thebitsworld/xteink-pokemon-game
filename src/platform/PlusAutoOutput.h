#pragma once

// xteink-pokemon: the Plus picks its sound output by itself when playback starts (owner's choice, 2026-12-06).
// Neither headphone kind can be seen while idle: a USB-C dongle shows nothing until the port has 5 V, and Bluetooth
// headphones link only while the audio chip is in its headset mode. So just before PlusAudio opens for an audiobook
// or read aloud, choose() looks, USB-C first (owner's order):
//   1. USB-C earbuds already playing, or headphones already connected: nothing to do;
//   2. plus_usb_audio::probe(): the boost on, ~2.5 s for a device to enumerate; found -> they play;
//   3. a saved Bluetooth headset: connect, up to 10 s; linked -> it plays (PlusAudio's open() wakes its stream);
//   4. else the speaker.
// It blocks the caller (an audio task) for up to ~13 s when nothing is there; `cancel` (may be null) ends the wait.
// With `bluetooth` it reads the saved headset from NVS, so not on a task whose stack is in PSRAM (flash is read with the
// cache off): use openFromTask() there. Without, it only
// posts to the USB task and reads its state.
// Callers: audiobooks, read aloud, the AI's spoken answers (USB-C, then Bluetooth) and the voice assistant (USB-C only).
// Off the Plus it does nothing.

#include <atomic>

namespace plus_auto_output {

/** Before plusaudio::open() for playback. `bluetooth` false: USB-C only (Bluetooth's headset mode has no microphone). */
void choose(bool bluetooth, const std::atomic<bool>* cancel);

/**
 * Opens plusaudio for a player, blocking: picks the output first (`pick`: choose() with Bluetooth), or, after the output
 * was changed or lost under the player, takes what is set now once the headphones have settled (up to 15 s), so that a
 * change the user made stays. Not on a task whose stack is in PSRAM. plusaudio::cancelOpen() ends the wait, and `quit`
 * the parts before it.
 */
bool open(bool pick, const std::atomic<bool>& quit);
/** open() for a task whose stack is in PSRAM: it runs on a short task of its own. `quit` alone ends it. */
bool openFromTask(bool pick, const std::atomic<bool>& quit);

}  // namespace plus_auto_output
