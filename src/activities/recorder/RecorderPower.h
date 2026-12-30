#pragma once

// What the rest of the firmware asks the voice recorder (xteink-pokemon, CROSSINK_VOICE_RECORDER, PLAN 128). A running
// recording is never cut by the idle timer; Power stops it and saves it, whatever the key is set to.

#if CROSSINK_VOICE_RECORDER

namespace voicerec {

// The microphone is on (or opening, or the file is being closed).
bool recording();
// A recording runs or plays: no idle sleep, full CPU speed.
bool keepsAwake();
// A Power press. True when it stopped a recording.
bool stopByPower();
// Main loop, every pass: the battery's end, a long pause.
void tick();
// Something else takes the speaker and the microphone: a recording being played pauses, its place kept.
void releaseSpeaker();
// Before deep sleep: everything saved and closed.
void stopForSleep();

}  // namespace voicerec

#endif  // CROSSINK_VOICE_RECORDER
