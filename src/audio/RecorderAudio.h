#pragma once

// What the voice recorder's microphone and playback tasks share (xteink-pokemon, CROSSINK_VOICE_RECORDER, PLAN 128).

#if CROSSINK_VOICE_RECORDER

#include <WavFile.h>

#include <atomic>
#include <cstdint>
#include <string>

namespace voicerec {

constexpr const char* RECORDINGS_DIR = "/recordings";

// A task for the card and plusaudio, its stack in PSRAM (never a flash or NVS write in it), on the audio core.
// fn ends with endAudioTask().
bool startAudioTask(void (*fn)(void*), const char* name, void* self);
void endAudioTask();

// Main loop: the audiobook and read aloud stop and give the speaker (and with it the microphone) back.
// False when something else holds it.
bool takeSpeaker();

// In an audio task, blocks: picks the output when `choose` (USB-C, the saved headphones, else the speaker; without it
// what is set now stays) and opens it. The work runs in a short task with an internal stack: the saved headphones are
// read from NVS, which a PSRAM stack must not do. plusaudio::cancelOpen() and `quit` end the wait.
bool openSpeaker(bool choose, const std::atomic<bool>& quit);

// Reads the header of a recording. A header a power cut left behind is put right on the card first.
WavInfo openRecording(const std::string& path);

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
