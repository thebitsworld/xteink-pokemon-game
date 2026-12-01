#pragma once

// Bluetooth controllers and page turners (BLE HID, X4 Pro). Built on the SDK's
// BleKeyboardHost, the way Ink-boy reads a controller in its emulator: every
// button edge is a raw code (where the report differs from its rest frame),
// mapped to one of eight controls. Up/Down/Left/Right/A/B are injected into
// MappedInputManager as the front buttons, so menus, the reader and the Pokemon
// game follow the controller with no code of their own; the Game Boy screen
// also reads Start and Select through heldControls().
//
// A control is found by the code learned for it (Settings > System > Bluetooth
// > Controller buttons), else by the key the report carries: arrows / WASD,
// Enter / X / K = A, Esc / Backspace / Z / J = B, Space = Start, Tab = Select,
// Page Down / Page Up = Right / Left (page turners turn pages).

#include <cstdint>

class MappedInputManager;

namespace bt {

enum Control : uint8_t { Up, Down, Left, Right, A, B, Start, Select, ControlCount };

constexpr uint8_t controlBit(const Control control) { return static_cast<uint8_t>(1u << control); }

// Where the reader is, for the X3/X4 radio policy (policyTick()).
// Rendering: in the reader while a page renders (the radio keeps its state).
enum class Place : uint8_t { Other, Reader, Rendering, Pairing };

#if CROSSINK_BLUETOOTH

// Starts the radio when Settings has Bluetooth on (setup()). allowStart false
// (Back held at power-on) leaves it off for this boot, an escape when it
// keeps the reader from working.
void begin(bool allowStart = true);
// The Settings switch: starts or stops the radio and saves the setting.
bool setEnabled(bool on);
// Once per loop: on X3/X4 starts or stops the radio for `place` (it runs only
// in the reader, after the page is shown, and on the Bluetooth screen). No-op
// on the S3, whose radio runs whenever it is switched on.
void policyTick(Place place);
// A key of the device was pressed: wakes a radio stopped for idleness.
void noteDeviceInput();
// X3/X4: the radio is up and holds RAM the reader's optional work would need.
bool holdsReaderHeap();
bool running();
// Why the last start failed ("init 120K/80K": the step, free internal RAM and
// its largest block; no step when it was short of RAM), or "".
const char* lastStartError();
// The last start failed for want of a large enough RAM block (X3/X4).
bool lastStartWasMemory();
// Once per loop, after MappedInputManager::update(): reads the controller and
// injects this frame's button edges.
void pump(const MappedInputManager& input);
// Controls held on the controller (controlBit() bits).
uint8_t heldControls();
// Before deep sleep: the radio goes down so it cannot wake the panel later.
void stopForSleep();
// The ESP32-C3 readers (X3/X4) have no PSRAM: a Lua app needs the tens of KB
// the radio holds, so it pauses while one runs and comes back after. No-ops
// on the S3 readers.
void pauseForMemory();
void resumeAfterMemory();
// Desk's Wi-Fi (weather, the PC agent) does not start beside the radio on the X4 Pro either (esp_wifi_init
// ESP_ERR_NO_MEM, 58 KB free / 31 KB block at Home): Desk stops it on every reader while it is open. The radio comes
// back from pump() once Desk has closed and stillBusy() (Desk's network job, which may outlive it) returns false.
void pauseForWifi();
void resumeAfterWifi(bool (*stillBusy)());

// Learning the controller's buttons: while on, presses are kept for
// takeLearnedPress() and not injected.
void setLearning(bool on);
bool takeLearnedPress(uint32_t& code);
uint32_t learnedCode(Control control);
void setLearnedCodes(const uint32_t (&codes)[ControlCount]);
void clearLearnedCodes();
bool hasLearnedCodes();
// True when two learned codes name the same controller button (a touch-mapping
// pad's taps land a little apart each time).
bool sameButton(uint32_t a, uint32_t b);

#else

inline void begin(bool = true) {}
inline bool running() { return false; }
inline void pump(const MappedInputManager&) {}
inline uint8_t heldControls() { return 0; }
inline void stopForSleep() {}
inline void pauseForMemory() {}
inline void resumeAfterMemory() {}
inline void pauseForWifi() {}
inline void resumeAfterWifi(bool (*)()) {}
inline void policyTick(Place) {}
inline void noteDeviceInput() {}
inline bool holdsReaderHeap() { return false; }

#endif

}  // namespace bt
